// Headless audio check for the Orbit effect chain. No Rack UI.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "types.h"
#include "dsp.h"
#include "properties.h"
#include "routing.h"
#include "simd.h"
#include "effects.h"

static int g_fails = 0;

static bool bad(float x) {
	if (!std::isfinite(x)) return true;
	if (x != 0.f && std::fpclassify(x) == FP_SUBNORMAL) return true;
	return false;
}

static void fail(const char* msg) {
	std::printf("FAIL %s\n", msg);
	g_fails++;
}

struct Run {
	data_t props;
	routing_t routing;
	effects_t* fx;
	Run() : fx(0) {}
	void build() {
		props.prime();
		fx = new effects_t(&props, &routing);
	}
	~Run() { delete fx; }
	void silence_all() {
		props.fx_comp_enable = props.fx_eq_enable = props.fx_chorus_enable = 0;
		props.fx_phaser_enable = props.fx_dist_enable = props.fx_delay_enable = props.fx_reverb_enable = 0;
	}
};

static void render(Run& r, int sr, int n, std::vector<float>& outL, float amp = 0.25f) {
	outL.assign(n, 0.f);
	float peak = 0.f;
	for (int i = 0; i < n; i++) {
		float s = amp * std::sin(2.f * 3.14159265f * 220.f * i / sr);
		// a short burst, then a quieter tail, so delays and reverb have something to ring
		if (i > sr / 5) s *= 0.2f;
		r.props.play_pos += 15360.f * (r.props.tempo / 60.f) / sr;
		if (r.props.play_pos > 15360.f * 64.f) r.props.play_pos -= 15360.f * 64.f;
		r.props.tick(64);
		float4x32 in = {s, 0.7f * s, 0.f, 0.f};
		float4x32 sc = {s, s, 0.f, 0.f};
		float4x32 o = r.fx->tick(in, sc, true);
		if (bad(o[0]) || bad(o[1])) {
			fail("non-finite or denormal sample");
			return;
		}
		if (std::fabs(o[0]) > 12.f || std::fabs(o[1]) > 12.f) {
			fail("level above 12 (DSP units, input 0.25)");
			return;
		}
		peak = std::max(peak, std::fabs(o[0]));
		outL[i] = o[0];
	}
	(void)peak;
}

static float rms(const std::vector<float>& v) {
	double s = 0;
	for (float x : v) s += x * (double)x;
	return std::sqrt(s / v.size());
}

static void one_effect(const char* name, int which, int sr) {
	INTERNAL_SAMPLE_RATE = sr;
	Run r;
	r.silence_all();
	r.props.fx_comp_mix_with_mod = 1.f;
	r.props.fx_eq_mix_with_mod = 1.f;
	r.props.fx_chorus_mix = 1.f;
	r.props.fx_phaser_mix_with_mod = 1.f;
	r.props.fx_dist_mix_with_mod = 1.f;
	r.props.fx_delay_mix_with_mod = 0.6f;
	r.props.fx_reverb_mix_with_mod = 0.7f;
	r.props.fx_dist_amount_1_with_mod = 0.8f;
	r.props.fx_dist_balance_with_mod = 0.f;
	r.props.fx_comp_threshold_with_mod = 0.25f;
	r.props.fx_comp_ratio_with_mod = 0.7f;
	r.props.fx_delay_feedback_with_mod = 0.45f;
	r.props.fx_delay_free = 1;
	r.props.fx_delay_left_free = 0.08f;
	r.props.fx_delay_right_free = 0.11f;
	switch (which) {
		case 0: r.props.fx_comp_enable = 1; break;
		case 1: r.props.fx_eq_enable = 1; r.props.fx_eq_mid_gain_with_mod = 0.8f; break;
		case 2: r.props.fx_chorus_enable = 1; r.props.fx_chorus_depth = 0.6f; break;
		case 3: r.props.fx_phaser_enable = 1; break;
		case 4: r.props.fx_dist_enable = 1; break;
		case 5: r.props.fx_delay_enable = 1; break;
		case 6: r.props.fx_reverb_enable = 1; break;
	}
	r.build();
	std::vector<float> y;
	render(r, sr, sr / 2, y);
	float e = rms(y);
	std::printf("%-10s %5d Hz  rms %.5f\n", name, sr, e);
	if (e < 1e-4f) fail("effect produced near-silence");
}

static void test_bypass(int sr) {
	INTERNAL_SAMPLE_RATE = sr;
	Run r;
	r.silence_all();
	r.build();
	const int n = 1000;
	for (int i = 0; i < n; i++) {
		float s = 0.3f * std::sin(0.07f * i);
		float4x32 in = {s, -0.5f * s, 0.f, 0.f};
		float4x32 o = r.fx->tick(in, in, false);
		if (std::fabs(o[0] - s) > 1e-6f || std::fabs(o[1] + 0.5f * s) > 1e-6f) {
			fail("bypass did not pass audio unchanged");
			return;
		}
	}
	std::printf("bypass   %5d Hz  exact\n", sr);
}

static void test_reorder(int sr) {
	INTERNAL_SAMPLE_RATE = sr;
	auto make = [&](int compSlot, int distSlot) {
		Run* r = new Run();
		r->silence_all();
		r->props.fx_comp_enable = 1;
		r->props.fx_dist_enable = 1;
		r->props.fx_comp_slot = compSlot;
		r->props.fx_dist_slot = distSlot;
		r->props.fx_comp_mix_with_mod = 1.f;
		r->props.fx_dist_mix_with_mod = 1.f;
		r->props.fx_comp_threshold_with_mod = 0.15f;
		r->props.fx_comp_ratio_with_mod = 1.f;
		r->props.fx_comp_input_gain_with_mod = 0.9f;
		r->props.fx_dist_amount_1_with_mod = 1.f;
		r->props.fx_dist_mode_1 = FX_DIST_MODE_1_HARD_CLIP;
		r->props.fx_dist_balance_with_mod = 0.f;
		r->build();
		return r;
	};
	Run* a = make(0, 1);
	Run* b = make(1, 0);
	std::vector<float> ya, yb;
	render(*a, sr, sr / 4, ya, 0.4f);
	render(*b, sr, sr / 4, yb, 0.4f);
	double diff = 0;
	for (size_t i = 0; i < ya.size(); i++) diff += std::fabs(ya[i] - yb[i]);
	diff /= ya.size();
	std::printf("reorder  %5d Hz  mean abs diff %.5f\n", sr, diff);
	if (diff < 1e-4) fail("reorder did not change the audio");
	delete a;
	delete b;
}

static void test_all(int sr) {
	INTERNAL_SAMPLE_RATE = sr;
	Run r;
	r.props.fx_delay_free = 1;
	r.props.fx_delay_left_free = 0.05f;
	r.props.fx_delay_right_free = 0.07f;
	r.build();
	std::vector<float> y;
	render(r, sr, sr / 3, y, 0.2f);
	std::printf("chain    %5d Hz  rms %.5f\n", sr, rms(y));
}

int main() {
	const char* names[] = {"comp", "eq", "chorus", "phaser", "dist", "delay", "reverb"};
	for (int sr : {44100, 48000}) {
		for (int i = 0; i < 7; i++) one_effect(names[i], i, sr);
		test_bypass(sr);
		test_reorder(sr);
		test_all(sr);
	}
	// tiny input must not come back as a denormal
	{
		INTERNAL_SAMPLE_RATE = 48000;
		Run r;
		r.build();
		float4x32 in = {1e-40f, -1e-40f, 0.f, 0.f};
		float4x32 o = r.fx->tick(in, in, false);
		if (bad(o[0]) || bad(o[1])) fail("denormal escaped the chain");
		else std::printf("denormal flush ok (%.3g)\n", o[0]);
	}
	if (g_fails) {
		std::printf("%d failure(s)\n", g_fails);
		return 1;
	}

	// Browser preview builds the widget with module == nullptr. addOutput asserts
	// if a port's type was left as the default INPUT.
	extern int orbitCheckWidgets(const char* pluginDir);
	extern int orbitCheckChain();
	extern int orbitCheckSyncDisplay();
	extern int orbitCheckRateCv();
	extern int orbitCheckClockChoice();
	extern int orbitCheckChainFont();
	const char* pluginDir = std::getenv("ORBIT_PLUGIN_DIR");
	if (!pluginDir) pluginDir = ".";
	int widgetFails = orbitCheckWidgets(pluginDir);
	if (widgetFails) {
		std::printf("%d widget failure(s)\n", widgetFails);
		return 1;
	}
	std::printf("widget preview ok\n");
	int chainFails = orbitCheckChain();
	if (chainFails) {
		std::printf("%d chain failure(s)\n", chainFails);
		return 1;
	}
	int syncFails = orbitCheckSyncDisplay();
	if (syncFails) {
		std::printf("%d sync-display failure(s)\n", syncFails);
		return 1;
	}
	int rateCvFails = orbitCheckRateCv();
	if (rateCvFails) {
		std::printf("%d rate-cv failure(s)\n", rateCvFails);
		return 1;
	}
	int clockFails = orbitCheckClockChoice();
	if (clockFails) {
		std::printf("%d clock-choice failure(s)\n", clockFails);
		return 1;
	}
	int fontFails = orbitCheckChainFont();
	if (fontFails) {
		std::printf("%d chain-font failure(s)\n", fontFails);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
