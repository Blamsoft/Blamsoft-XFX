#include "XFXOrbit.hpp"
#include "types.h"
#include "dsp.h"
#include "properties.h"
#include "routing.h"
#include "simd.h"
#include "effects.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#if defined(__SSE__)
#include <xmmintrin.h>
#include <pmmintrin.h>
#endif

static void enableFlushToZero() {
#if defined(__SSE__)
	_MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
	_MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
#elif defined(__aarch64__) || defined(__arm64__)
	// ARM FPSCR/FPCR flush-to-zero. There is no SSE MXCSR on arm64.
	uint64_t fpcr;
	__asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
	fpcr |= (1ULL << 24);
	__asm__ __volatile__("msr fpcr, %0" :: "r"(fpcr));
#endif
}

static const char* kLcdNames[] = {"COMP", "EQ", "CHOR", "PHSR", "DIST", "DEL", "REV"};
static const int kDelayModeMap[] = {
	FX_DELAY_MODE_NORMAL_100PERCENT_SPREAD,
	FX_DELAY_MODE_PING_PONG_LEFT_100PERCENT_SPREAD,
	FX_DELAY_MODE_REVERSE_100PERCENT_SPREAD
};
static const char* kDelayDiv[] = {
	"4/4", "3/4", "1/2", "3/8", "1/4", "3/16", "1/4T", "1/8", "3/32", "1/8T", "1/16", "1/16T", "1/32", "1/64", "1/128"
};
static const char* kPhaserDiv[] = {
	"32/4", "16/4", "12/4", "8/4", "7/4", "3/2", "5/4", "4/4", "3/4", "1/2", "3/8", "1/4", "3/16", "1/4T", "1/8", "3/32", "1/8T", "1/16", "1/16T", "1/32", "1/64", "1/128"
};
static const char* kDistMode[] = {"Saturate", "Soft Clip", "Hard Clip", "Fold Back", "Sine", "Decimate", "Quantize"};
static const char* kPhaserShape[] = {"Off", "Sine", "Tri", "Saw", "Square", "Random"};
static const char* kPhaserOffset[] = {"0", "90", "180", "270"};
static const char* kDelayModeName[] = {"Normal", "Ping Pong", "Reverse"};

static const float kTabX[] = {12.f, 53.11f, 80.36f, 133.10f, 185.99f, 222.40f, 255.66f};
static const float kTabW[] = {39.61f, 25.76f, 51.24f, 51.40f, 34.91f, 31.77f, 32.34f};

// Knob centres from make_mockups.py. Medium knobs are 39.74 px, small are 33.45 px.
struct KnobSpot { int param; int tab; float cx, cy; bool small; };

struct XFXOrbitModule : Module {
	enum ParamIds {
		COMP_INPUT, COMP_THRESHOLD, COMP_KNEE, COMP_RATIO, COMP_ATTACK, COMP_RELEASE, COMP_OUTPUT, COMP_MIX,
		EQ_LOW_FREQ, EQ_MID_FREQ, EQ_HIGH_FREQ, EQ_MID_Q, EQ_LOW_GAIN, EQ_MID_GAIN, EQ_HIGH_GAIN, EQ_MIX,
		CHORUS_DELAY, CHORUS_RATE, CHORUS_DEPTH, CHORUS_FEEDBACK, CHORUS_SPREAD, CHORUS_MIX,
		PHASER_STAGES, PHASER_RATE, PHASER_FREQ, PHASER_FEEDBACK, PHASER_SHAPE, PHASER_OFFSET, PHASER_SPREAD, PHASER_MIX,
		DIST_MODE1, DIST_AMOUNT1, DIST_TONE1, DIST_BALANCE, DIST_MODE2, DIST_AMOUNT2, DIST_TONE2, DIST_MIX,
		DEL_MODE, DEL_LEFT, DEL_RIGHT, DEL_FEEDBACK, DEL_MOD_AMT, DEL_TONE, DEL_WIDTH, DEL_MOD_RATE, DEL_MIX,
		REV_MID, REV_LOW, REV_CROSS, REV_DAMP, REV_PRE, REV_MOD_AMT, REV_MOD_RATE, REV_MIX,
		CV_ATTEN1, CV_ATTEN2, CV_ATTEN3,
		NUM_PARAMS
	};
	enum InputIds { SIDE_INPUT, SYNC_INPUT, CV1_INPUT, CV2_INPUT, CV3_INPUT, IN_L_INPUT, IN_R_INPUT, NUM_INPUTS };
	enum OutputIds { OUT_L_OUTPUT, OUT_R_OUTPUT, NUM_OUTPUTS };
	enum LightIds { NUM_LIGHTS };

	data_t props;
	routing_t routing;
	effects_t* effects;
	int tab;
	int order[7];
	int enabled[7];
	int cvAssign[3];
	int oversample; // 0, 1, 2 -> 1x, 2x, 4x
	int shownTab;
	bool syncHigh;
	float syncPeriod;
	float syncTime;
	float resampPhase;
	float holdL, holdR;
	int hostRate;
	int dspRate;

	struct OrbitQuantity : ParamQuantity {
		enum Kind { LIN, POW10, POW2, ENUM, TIME, RATE } kind = LIN;
		float a = 0, b = 1, c = 0;
		float getDisplayValue() override {
			float v = getValue();
			XFXOrbitModule* m = dynamic_cast<XFXOrbitModule*>(module);
			if (kind == TIME) {
				if (m && m->syncClocked())
					return (float)(int)std::round(clamp(v, 0.f, 1.f) * 14.f);
				return 0.0064f * std::pow(2.f / 0.0064f, v) * 1000.f;
			}
			if (kind == RATE) {
				if (m && m->syncClocked())
					return (float)(int)std::round(clamp(v, 0.f, 1.f) * 14.f);
				return a * std::pow(10.f, b + c * v);
			}
			if (kind == LIN) return a + b * v;
			if (kind == POW10) return a * std::pow(10.f, b + c * v);
			if (kind == POW2) return a * std::pow(2.f, b * v);
			return v;
		}
		void setDisplayValue(float displayValue) override {
			if (kind == ENUM) { setValue(displayValue); return; }
			if (kind == LIN) { setValue((displayValue - a) / b); return; }
			if (kind == TIME) {
				float sec = displayValue / 1000.f;
				if (sec <= 0.f) return;
				setValue(std::log(sec / 0.0064f) / std::log(2.f / 0.0064f));
				return;
			}
			if (kind == POW10 || kind == RATE) {
				if (displayValue <= 0.f || a == 0.f || c == 0.f) return;
				setValue((std::log10(displayValue / a) - b) / c);
				return;
			}
			if (kind == POW2) {
				if (displayValue <= 0.f) return;
				setValue(std::log(displayValue / a) / std::log(2.f) / b);
			}
		}
		std::string getDisplayValueString() override {
			XFXOrbitModule* m = dynamic_cast<XFXOrbitModule*>(module);
			int id = paramId;
			if (id == PHASER_STAGES) {
				int n = (int)std::round(getValue());
				return n >= 7 ? "Chorus" : string::f("%d", n);
			}
			if (id == PHASER_RATE) return kPhaserDiv[(int)std::round(clamp(getValue(), 0.f, 21.f))];
			if (id == PHASER_SHAPE) return kPhaserShape[(int)std::round(clamp(getValue(), 0.f, 5.f))];
			if (id == PHASER_OFFSET) return kPhaserOffset[(int)std::round(clamp(getValue(), 0.f, 3.f))];
			if (id == DIST_MODE1 || id == DIST_MODE2) return kDistMode[(int)std::round(clamp(getValue(), 0.f, 6.f))];
			if (id == DEL_MODE) return kDelayModeName[(int)std::round(clamp(getValue(), 0.f, 2.f))];
			if (kind == TIME || kind == RATE) {
				if (m && m->syncClocked()) {
					int idx = (int)std::round(clamp(getValue(), 0.f, 1.f) * 14.f);
					return kDelayDiv[idx];
				}
			}
			return ParamQuantity::getDisplayValueString();
		}
	};


	XFXOrbitModule() {
		enableFlushToZero();

		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);

		auto lin = [&](int id, float def, const char* name, const char* unit, float a, float b) {
			configParam<OrbitQuantity>(id, 0.f, 1.f, def, name, unit);
			auto* q = (OrbitQuantity*)paramQuantities[id];
			q->kind = OrbitQuantity::LIN;
			q->a = a; q->b = b; q->c = 0.f;
		};
		auto pow10 = [&](int id, float def, const char* name, const char* unit, float a, float b, float c) {
			configParam<OrbitQuantity>(id, 0.f, 1.f, def, name, unit);
			auto* q = (OrbitQuantity*)paramQuantities[id];
			q->kind = OrbitQuantity::POW10;
			q->a = a; q->b = b; q->c = c;
		};
		auto pow2 = [&](int id, float def, const char* name, const char* unit, float a, float b) {
			configParam<OrbitQuantity>(id, 0.f, 1.f, def, name, unit);
			auto* q = (OrbitQuantity*)paramQuantities[id];
			q->kind = OrbitQuantity::POW2;
			q->a = a; q->b = b; q->c = 0.f;
		};
		auto stepped = [&](int id, float min, float max, float def, const char* name, const char* unit) {
			configParam<OrbitQuantity>(id, min, max, def, name, unit);
			paramQuantities[id]->snapEnabled = true;
			((OrbitQuantity*)paramQuantities[id])->kind = OrbitQuantity::ENUM;
		};

		lin(COMP_INPUT, 0.5f, "Input", " dB", -12.f, 24.f);
		lin(COMP_THRESHOLD, 0.7f, "Threshold", " dB", -36.f, 36.f);
		lin(COMP_KNEE, 0.003611111f, "Knee", " dB", 0.f, 36.f);
		pow2(COMP_RATIO, 0.21f, "Ratio", ":1", 1.f, 4.f);
		lin(COMP_ATTACK, 0.343434343f, "Attack", " ms", 1.f, 99.f);
		lin(COMP_RELEASE, 0.314545455f, "Release", " ms", 50.f, 550.f);
		lin(COMP_OUTPUT, 0.5f, "Output", " dB", -12.f, 24.f);
		lin(COMP_MIX, 1.f, "Mix", "%", 0.f, 100.f);

		pow10(EQ_LOW_FREQ, 0.5f, "Low Frequency", " Hz", 2.f, 1.f, 1.f);
		pow10(EQ_MID_FREQ, 0.5f, "Mid Frequency", " Hz", 1.f, 2.f, 2.f);
		pow10(EQ_HIGH_FREQ, 0.5f, "High Frequency", " Hz", 2.f, 3.f, 1.f);
		lin(EQ_MID_Q, 0.444444444f, "Mid Q", "", 0.2f, 1.8f);
		lin(EQ_LOW_GAIN, 0.5f, "Low Gain", " dB", -24.f, 48.f);
		lin(EQ_MID_GAIN, 0.5f, "Mid Gain", " dB", -24.f, 48.f);
		lin(EQ_HIGH_GAIN, 0.5f, "High Gain", " dB", -24.f, 48.f);
		lin(EQ_MIX, 1.f, "Mix", "%", 0.f, 100.f);

		lin(CHORUS_DELAY, 10.f / 30.f, "Delay", " ms", 0.f, 30.f);
		pow10(CHORUS_RATE, 0.5f, "Rate", " Hz", 2.f, -1.f, 2.f);
		lin(CHORUS_DEPTH, 0.1f, "Depth", "%", 0.f, 100.f);
		lin(CHORUS_FEEDBACK, 0.5f, "Feedback", "%", -90.f, 180.f);
		lin(CHORUS_SPREAD, 1.f, "Spread", "%", 0.f, 100.f);
		lin(CHORUS_MIX, 0.25f, "Mix", "%", 0.f, 100.f);

		stepped(PHASER_STAGES, 1.f, 7.f, 5.f, "Stages", "");
		stepped(PHASER_RATE, 0.f, 21.f, 7.f, "Rate", "");
		pow10(PHASER_FREQ, 0.5f, "Frequency", " Hz", 1.6f, 1.f, 3.096910013008056f);
		lin(PHASER_FEEDBACK, 0.510204082f, "Feedback", "%", 0.f, 98.f);
		stepped(PHASER_SHAPE, 0.f, 5.f, 2.f, "Shape", "");
		stepped(PHASER_OFFSET, 0.f, 3.f, 1.f, "Offset", "°");
		lin(PHASER_SPREAD, 1.f, "Spread", "%", 0.f, 100.f);
		lin(PHASER_MIX, 0.5f, "Mix", "%", 0.f, 100.f);

		stepped(DIST_MODE1, 0.f, 6.f, 0.f, "Mode 1", "");
		lin(DIST_AMOUNT1, 0.25f, "Amount 1", "%", 0.f, 100.f);
		lin(DIST_TONE1, 0.5f, "Tone 1", "%", -100.f, 200.f);
		lin(DIST_BALANCE, 0.f, "D1-D2", "%", -100.f, 200.f);
		stepped(DIST_MODE2, 0.f, 6.f, 0.f, "Mode 2", "");
		lin(DIST_AMOUNT2, 0.25f, "Amount 2", "%", 0.f, 100.f);
		lin(DIST_TONE2, 0.5f, "Tone 2", "%", -100.f, 200.f);
		lin(DIST_MIX, 1.f, "Mix", "%", 0.f, 100.f);

		stepped(DEL_MODE, 0.f, 2.f, 0.f, "Mode", "");
		configParam<OrbitQuantity>(DEL_LEFT, 0.f, 1.f, 0.5f, "Left Time", " ms");
		((OrbitQuantity*)paramQuantities[DEL_LEFT])->kind = OrbitQuantity::TIME;
		configParam<OrbitQuantity>(DEL_RIGHT, 0.f, 1.f, 0.5f, "Right Time", " ms");
		((OrbitQuantity*)paramQuantities[DEL_RIGHT])->kind = OrbitQuantity::TIME;
		lin(DEL_FEEDBACK, 0.410526316f, "Feedback", "%", 0.f, 95.f);
		lin(DEL_MOD_AMT, 0.2f, "Mod Amount", "%", 0.f, 100.f);
		lin(DEL_TONE, 0.5f, "Tone", "%", -100.f, 200.f);
		lin(DEL_WIDTH, 1.f, "Width", "", 0.f, 10.f);
		configParam<OrbitQuantity>(DEL_MOD_RATE, 0.f, 1.f, 0.215682f, "Mod Rate", " Hz");
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->a = 2.f;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->b = -1.f;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->c = 2.f;
		lin(DEL_MIX, 0.25f, "Mix", "%", 0.f, 100.f);

		pow2(REV_MID, 0.5f, "Mid Time", " s", 0.5f, 6.f);
		pow2(REV_LOW, 0.597494f, "Low Time", " s", 0.5f, 6.f);
		pow10(REV_CROSS, 0.880939f, "Crossover", " Hz", 50.f, 0.f, 1.301029995663981f);
		pow10(REV_DAMP, 0.5162f, "Damping", " kHz", 1.5f, 0.f, 1.166331421766525f);
		lin(REV_PRE, 0.08f, "Pre-delay", " ms", 0.f, 250.f);
		lin(REV_MOD_AMT, 0.38f, "Mod Amount", "%", 0.f, 100.f);
		configParam<OrbitQuantity>(REV_MOD_RATE, 0.f, 1.f, 0.440598f, "Mod Rate", " Hz");
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->a = 5.f;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->b = -1.f;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->c = 1.602059991327963f;
		lin(REV_MIX, 0.25f, "Mix", "%", 0.f, 100.f);

		configParam(CV_ATTEN1, -1.f, 1.f, 1.f, "CV 1 Attenuverter", "%", 0.f, 100.f, 0.f);
		configParam(CV_ATTEN2, -1.f, 1.f, 1.f, "CV 2 Attenuverter", "%", 0.f, 100.f, 0.f);
		configParam(CV_ATTEN3, -1.f, 1.f, 1.f, "CV 3 Attenuverter", "%", 0.f, 100.f, 0.f);

		configInput(SIDE_INPUT, "Sidechain");
		configInput(SYNC_INPUT, "Sync clock");
		configInput(CV1_INPUT, "CV 1");
		configInput(CV2_INPUT, "CV 2");
		configInput(CV3_INPUT, "CV 3");
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right");
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");

		tab = 0;
		shownTab = -1;
		for (int i = 0; i < 7; i++) { order[i] = i; enabled[i] = 1; }
		cvAssign[0] = cvAssign[1] = cvAssign[2] = -1;
		oversample = 0;
		syncHigh = false;
		syncPeriod = 0.5f;
		syncTime = 0.f;
		resampPhase = 0.f;
		holdL = holdR = 0.f;
		hostRate = 48000;
		dspRate = 48000;
		INTERNAL_SAMPLE_RATE = 48000;
		applyChain();
		props.prime();
		effects = new effects_t(&props, &routing);
	}

	~XFXOrbitModule() override { delete effects; }

	bool syncClocked() { return inputs[SYNC_INPUT].isConnected(); }

	void onReset() override {
		tab = 0;
		for (int i = 0; i < 7; i++) { order[i] = i; enabled[i] = 1; }
		cvAssign[0] = cvAssign[1] = cvAssign[2] = -1;
		oversample = 0;
	}

	void onSampleRateChange() override {
		int host = (int)APP->engine->getSampleRate();
		int dsp = host > 48000 ? 48000 : host;
		if (dsp < 1) dsp = 48000;
		hostRate = host;
		if (dsp != dspRate) {
			dspRate = dsp;
			INTERNAL_SAMPLE_RATE = dsp;
			if (effects) effects->reset();
		}
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "tab", json_integer(tab));
		json_object_set_new(root, "oversample", json_integer(oversample));
		json_t* o = json_array();
		json_t* e = json_array();
		for (int i = 0; i < 7; i++) {
			json_array_append_new(o, json_integer(order[i]));
			json_array_append_new(e, json_integer(enabled[i]));
		}
		json_object_set_new(root, "order", o);
		json_object_set_new(root, "enabled", e);
		json_t* c = json_array();
		for (int i = 0; i < 3; i++) json_array_append_new(c, json_integer(cvAssign[i]));
		json_object_set_new(root, "cvAssign", c);
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* t = json_object_get(root, "tab");
		if (t) tab = (int)json_integer_value(t);
		json_t* os = json_object_get(root, "oversample");
		if (os) oversample = (int)json_integer_value(os);
		json_t* o = json_object_get(root, "order");
		json_t* e = json_object_get(root, "enabled");
		if (o && e) {
			bool seen[7] = {};
			bool ok = true;
			int tmp[7];
			for (int i = 0; i < 7; i++) {
				tmp[i] = (int)json_integer_value(json_array_get(o, i));
				enabled[i] = (int)json_integer_value(json_array_get(e, i)) ? 1 : 0;
				if (tmp[i] < 0 || tmp[i] > 6 || seen[tmp[i]]) ok = false;
				else seen[tmp[i]] = true;
			}
			if (ok) for (int i = 0; i < 7; i++) order[i] = tmp[i];
		}
		json_t* c = json_object_get(root, "cvAssign");
		if (c) for (int i = 0; i < 3; i++) cvAssign[i] = (int)json_integer_value(json_array_get(c, i));
		tab = clamp(tab, 0, 6);
		oversample = clamp(oversample, 0, 2);
	}

	void applyChain() {
		for (int slot = 0; slot < 7; slot++) {
			int fx = order[slot];
			int on = enabled[fx];
			switch (fx) {
				case 0: props.fx_comp_slot = slot; props.fx_comp_enable = on; break;
				case 1: props.fx_eq_slot = slot; props.fx_eq_enable = on; break;
				case 2: props.fx_chorus_slot = slot; props.fx_chorus_enable = on; break;
				case 3: props.fx_phaser_slot = slot; props.fx_phaser_enable = on; break;
				case 4: props.fx_dist_slot = slot; props.fx_dist_enable = on; break;
				case 5: props.fx_delay_slot = slot; props.fx_delay_enable = on; break;
				case 6: props.fx_reverb_slot = slot; props.fx_reverb_enable = on; break;
			}
		}
	}

	float readParam(int id, float minV, float maxV, bool integer) {
		float v = params[id].getValue();
		for (int i = 0; i < 3; i++) {
			if (cvAssign[i] == id && inputs[CV1_INPUT + i].isConnected())
				v += params[CV_ATTEN1 + i].getValue() * 0.1f * inputs[CV1_INPUT + i].getVoltage();
		}
		v = clamp(v, minV, maxV);
		if (integer) v = std::round(v);
		return v;
	}

	void pullParams() {
		props.fx_comp_input_gain_with_mod = readParam(COMP_INPUT, 0, 1, false);
		props.fx_comp_threshold_with_mod = readParam(COMP_THRESHOLD, 0, 1, false);
		props.fx_comp_knee_with_mod = readParam(COMP_KNEE, 0, 1, false);
		props.fx_comp_ratio_with_mod = readParam(COMP_RATIO, 0, 1, false);
		props.fx_comp_attack_with_mod = readParam(COMP_ATTACK, 0, 1, false);
		props.fx_comp_release_with_mod = readParam(COMP_RELEASE, 0, 1, false);
		props.fx_comp_output_gain_with_mod = readParam(COMP_OUTPUT, 0, 1, false);
		props.fx_comp_mix_with_mod = readParam(COMP_MIX, 0, 1, false);

		props.fx_eq_low_freq_with_mod = readParam(EQ_LOW_FREQ, 0, 1, false);
		props.fx_eq_mid_freq_with_mod = readParam(EQ_MID_FREQ, 0, 1, false);
		props.fx_eq_high_freq_with_mod = readParam(EQ_HIGH_FREQ, 0, 1, false);
		props.fx_eq_mid_q_with_mod = readParam(EQ_MID_Q, 0, 1, false);
		props.fx_eq_low_gain_with_mod = readParam(EQ_LOW_GAIN, 0, 1, false);
		props.fx_eq_mid_gain_with_mod = readParam(EQ_MID_GAIN, 0, 1, false);
		props.fx_eq_high_gain_with_mod = readParam(EQ_HIGH_GAIN, 0, 1, false);
		props.fx_eq_mix_with_mod = readParam(EQ_MIX, 0, 1, false);

		props.fx_chorus_delay = readParam(CHORUS_DELAY, 0, 1, false);
		props.fx_chorus_rate = readParam(CHORUS_RATE, 0, 1, false);
		props.fx_chorus_depth = readParam(CHORUS_DEPTH, 0, 1, false);
		props.fx_chorus_feedback = readParam(CHORUS_FEEDBACK, 0, 1, false);
		props.fx_chorus_spread = readParam(CHORUS_SPREAD, 0, 1, false);
		props.fx_chorus_mix = readParam(CHORUS_MIX, 0, 1, false);

		props.fx_phaser_num_stages = (int)readParam(PHASER_STAGES, 1, 7, true);
		props.fx_phaser_rate = (int)readParam(PHASER_RATE, 0, 21, true);
		props.fx_phaser_freq_with_mod = readParam(PHASER_FREQ, 0, 1, false);
		props.fx_phaser_feedback_with_mod = readParam(PHASER_FEEDBACK, 0, 1, false);
		props.fx_phaser_shape = (int)readParam(PHASER_SHAPE, 0, 5, true);
		props.fx_phaser_offset = (int)readParam(PHASER_OFFSET, 0, 3, true);
		props.fx_phaser_spread_with_mod = readParam(PHASER_SPREAD, 0, 1, false);
		props.fx_phaser_mix_with_mod = readParam(PHASER_MIX, 0, 1, false);

		props.fx_dist_mode_1 = (int)readParam(DIST_MODE1, 0, 6, true);
		props.fx_dist_amount_1_with_mod = readParam(DIST_AMOUNT1, 0, 1, false);
		props.fx_dist_tone_1_with_mod = readParam(DIST_TONE1, 0, 1, false);
		props.fx_dist_balance_with_mod = readParam(DIST_BALANCE, 0, 1, false);
		props.fx_dist_mode_2 = (int)readParam(DIST_MODE2, 0, 6, true);
		props.fx_dist_amount_2_with_mod = readParam(DIST_AMOUNT2, 0, 1, false);
		props.fx_dist_tone_2_with_mod = readParam(DIST_TONE2, 0, 1, false);
		props.fx_dist_mix_with_mod = readParam(DIST_MIX, 0, 1, false);

		int mode = (int)readParam(DEL_MODE, 0, 2, true);
		props.fx_delay_mode = kDelayModeMap[mode];
		float left = readParam(DEL_LEFT, 0, 1, false);
		float right = readParam(DEL_RIGHT, 0, 1, false);
		bool synced = inputs[SYNC_INPUT].isConnected();
		props.sync_on = synced ? 1 : 0;
		if (synced) {
			props.fx_delay_free = 0;
			props.fx_delay_left_time = (int)std::round(left * 14.f);
			props.fx_delay_right_time = (int)std::round(right * 14.f);
			props.fx_delay_mod_rate_div = (int)std::round(clamp(params[DEL_MOD_RATE].getValue(), 0.f, 1.f) * 14.f);
			props.fx_reverb_mod_rate_div = (int)std::round(clamp(params[REV_MOD_RATE].getValue(), 0.f, 1.f) * 14.f);
		}
		else {
			props.fx_delay_free = 1;
			props.fx_delay_left_free = 0.0064f * std::pow(2.f / 0.0064f, left);
			props.fx_delay_right_free = 0.0064f * std::pow(2.f / 0.0064f, right);
		}
		props.fx_delay_feedback_with_mod = readParam(DEL_FEEDBACK, 0, 1, false);
		props.fx_delay_mod_amt_with_mod = readParam(DEL_MOD_AMT, 0, 1, false);
		props.fx_delay_tone_with_mod = readParam(DEL_TONE, 0, 1, false);
		props.fx_delay_width = readParam(DEL_WIDTH, 0, 1, false);
		props.fx_delay_mod_rate_with_mod = readParam(DEL_MOD_RATE, 0, 1, false);
		props.fx_delay_mix_with_mod = readParam(DEL_MIX, 0, 1, false);

		props.fx_reverb_low_time_with_mod = readParam(REV_LOW, 0, 1, false);
		props.fx_reverb_mid_time_with_mod = readParam(REV_MID, 0, 1, false);
		props.fx_reverb_crossover_with_mod = readParam(REV_CROSS, 0, 1, false);
		props.fx_reverb_damping_with_mod = readParam(REV_DAMP, 0, 1, false);
		props.fx_reverb_delay_with_mod = readParam(REV_PRE, 0, 1, false);
		props.fx_reverb_mod_amt_with_mod = readParam(REV_MOD_AMT, 0, 1, false);
		props.fx_reverb_mod_rate_with_mod = readParam(REV_MOD_RATE, 0, 1, false);
		props.fx_reverb_mix_with_mod = readParam(REV_MIX, 0, 1, false);

		props.distortion_oversampling = oversample;
		props.oversampling = 0;
		applyChain();
	}

	void stepClock(float dt) {
		syncTime += dt;
		if (!inputs[SYNC_INPUT].isConnected()) {
			props.tempo = 120.f;
			return;
		}
		bool high = inputs[SYNC_INPUT].getVoltage() >= 1.f;
		if (high && !syncHigh) {
			if (syncTime > 0.02f && syncTime < 2.f) syncPeriod = syncTime;
			syncTime = 0.f;
		}
		syncHigh = high;
		props.tempo = 60.f / syncPeriod;
	}

	void dspSample(float inL, float inR, float side, float& outL, float& outR) {
		props.play_pos += 15360.f * (props.tempo / 60.f) / (float)INTERNAL_SAMPLE_RATE;
		if (props.play_pos > 15360.f * 256.f) props.play_pos -= 15360.f * 256.f;
		props.tick(64);
		float4x32 in = {inL, inR, 0.f, 0.f};
		float4x32 sc = {side, side, 0.f, 0.f};
		float4x32 o = effects->tick(in, sc, inputs[SIDE_INPUT].isConnected());
		outL = o[0];
		outR = o[1];
	}

	void process(const ProcessArgs& args) override {
		int host = (int)args.sampleRate;
		int dsp = host > 48000 ? 48000 : host;
		if (dsp != dspRate) {
			dspRate = dsp;
			INTERNAL_SAMPLE_RATE = dsp;
			effects->reset();
		}
		hostRate = host;
		stepClock(args.sampleTime);
		pullParams();

		bool inLCon = inputs[IN_L_INPUT].isConnected();
		bool inRCon = inputs[IN_R_INPUT].isConnected();
		float L = inLCon ? inputs[IN_L_INPUT].getVoltage() : 0.f;
		float R = inRCon ? inputs[IN_R_INPUT].getVoltage() : 0.f;
		if (inLCon && !inRCon) R = L;
		if (inRCon && !inLCon) L = R;
		float side = inputs[SIDE_INPUT].isConnected() ? inputs[SIDE_INPUT].getVoltage() : 0.f;
		// ±5 V is full scale inside the effect code (±1).
		L *= 0.2f; R *= 0.2f; side *= 0.2f;

		float oL, oR;
		if (host == dsp) {
			dspSample(L, R, side, oL, oR);
		}
		else {
			// Host is above 48 kHz. Run the effects at 48 kHz and hold.
			resampPhase += (float)dsp / (float)host;
			if (resampPhase >= 1.f) {
				resampPhase -= 1.f;
				dspSample(L, R, side, holdL, holdR);
			}
			oL = holdL;
			oR = holdR;
		}
		outputs[OUT_L_OUTPUT].setVoltage(oL * 5.f);
		outputs[OUT_R_OUTPUT].setVoltage(oR * 5.f);
	}

	void toggleSlot(int slot) {
		int fx = order[slot];
		enabled[fx] = enabled[fx] ? 0 : 1;
	}
	void moveSlot(int from, int to) {
		if (from == to || from < 0 || to < 0 || from > 6 || to > 6) return;
		int id = order[from];
		if (from < to) {
			for (int i = from; i < to; i++) order[i] = order[i + 1];
			order[to] = id;
		}
		else {
			for (int i = from; i > to; i--) order[i] = order[i - 1];
			order[to] = id;
		}
	}
};

static const KnobSpot kKnobs[] = {
	{XFXOrbitModule::COMP_INPUT, 0, 48, 100, false},
	{XFXOrbitModule::COMP_THRESHOLD, 0, 116, 100, false},
	{XFXOrbitModule::COMP_KNEE, 0, 184, 100, false},
	{XFXOrbitModule::COMP_RATIO, 0, 252, 100, false},
	{XFXOrbitModule::COMP_ATTACK, 0, 48, 160, false},
	{XFXOrbitModule::COMP_RELEASE, 0, 116, 160, false},
	{XFXOrbitModule::COMP_OUTPUT, 0, 184, 160, false},
	{XFXOrbitModule::COMP_MIX, 0, 252, 160, false},

	{XFXOrbitModule::EQ_LOW_FREQ, 1, 48, 100, false},
	{XFXOrbitModule::EQ_MID_FREQ, 1, 116, 100, false},
	{XFXOrbitModule::EQ_HIGH_FREQ, 1, 184, 100, false},
	{XFXOrbitModule::EQ_MID_Q, 1, 252, 100, false},
	{XFXOrbitModule::EQ_LOW_GAIN, 1, 48, 160, false},
	{XFXOrbitModule::EQ_MID_GAIN, 1, 116, 160, false},
	{XFXOrbitModule::EQ_HIGH_GAIN, 1, 184, 160, false},
	{XFXOrbitModule::EQ_MIX, 1, 252, 160, false},

	{XFXOrbitModule::CHORUS_DELAY, 2, 48, 100, false},
	{XFXOrbitModule::CHORUS_RATE, 2, 116, 100, false},
	{XFXOrbitModule::CHORUS_DEPTH, 2, 184, 100, false},
	{XFXOrbitModule::CHORUS_FEEDBACK, 2, 252, 100, false},
	{XFXOrbitModule::CHORUS_SPREAD, 2, 116, 160, false},
	{XFXOrbitModule::CHORUS_MIX, 2, 184, 160, false},

	{XFXOrbitModule::PHASER_STAGES, 3, 48, 100, true},
	{XFXOrbitModule::PHASER_RATE, 3, 116, 100, true},
	{XFXOrbitModule::PHASER_FREQ, 3, 184, 100, false},
	{XFXOrbitModule::PHASER_FEEDBACK, 3, 252, 100, false},
	{XFXOrbitModule::PHASER_SHAPE, 3, 48, 160, true},
	{XFXOrbitModule::PHASER_OFFSET, 3, 116, 160, true},
	{XFXOrbitModule::PHASER_SPREAD, 3, 184, 160, false},
	{XFXOrbitModule::PHASER_MIX, 3, 252, 160, false},

	{XFXOrbitModule::DIST_MODE1, 4, 48, 100, true},
	{XFXOrbitModule::DIST_AMOUNT1, 4, 116, 100, false},
	{XFXOrbitModule::DIST_TONE1, 4, 184, 100, false},
	{XFXOrbitModule::DIST_BALANCE, 4, 252, 100, false},
	{XFXOrbitModule::DIST_MODE2, 4, 48, 160, true},
	{XFXOrbitModule::DIST_AMOUNT2, 4, 116, 160, false},
	{XFXOrbitModule::DIST_TONE2, 4, 184, 160, false},
	{XFXOrbitModule::DIST_MIX, 4, 252, 160, false},

	{XFXOrbitModule::DEL_MODE, 5, 30, 100, true},
	{XFXOrbitModule::DEL_LEFT, 5, 88, 100, true},
	{XFXOrbitModule::DEL_RIGHT, 5, 146, 100, true},
	{XFXOrbitModule::DEL_FEEDBACK, 5, 204, 100, true},
	{XFXOrbitModule::DEL_MOD_AMT, 5, 262, 100, true},
	{XFXOrbitModule::DEL_TONE, 5, 59, 160, true},
	{XFXOrbitModule::DEL_WIDTH, 5, 117, 160, true},
	{XFXOrbitModule::DEL_MOD_RATE, 5, 175, 160, true},
	{XFXOrbitModule::DEL_MIX, 5, 233, 160, true},

	{XFXOrbitModule::REV_MID, 6, 48, 100, false},
	{XFXOrbitModule::REV_LOW, 6, 116, 100, false},
	{XFXOrbitModule::REV_CROSS, 6, 184, 100, false},
	{XFXOrbitModule::REV_DAMP, 6, 252, 100, false},
	{XFXOrbitModule::REV_PRE, 6, 48, 160, false},
	{XFXOrbitModule::REV_MOD_AMT, 6, 116, 160, false},
	{XFXOrbitModule::REV_MOD_RATE, 6, 184, 160, false},
	{XFXOrbitModule::REV_MIX, 6, 252, 160, false},
};

static std::shared_ptr<window::Svg> loadResSvg(const std::string& filename) {
	// Svg::load is what Window::loadSvg calls. It does not need a Window, so the
	// module browser can build a preview before any extra UI state exists.
	return window::Svg::load(asset::plugin(pluginInstance, filename));
}

struct XFXOrbitKnob : SvgKnob {
	bool small;
	explicit XFXOrbitKnob(bool small_) : small(small_) {
		minAngle = -0.75 * M_PI;
		maxAngle = 0.75 * M_PI;
		if (small) {
			box.size = Vec(33.45, 33.45);
			setSvg(loadResSvg("res/XFXOrbitSmallKnob.svg"));
		}
		else {
			box.size = Vec(39.74, 39.74);
			setSvg(loadResSvg("res/XFXOrbitMediumKnob.svg"));
		}
	}
};

struct XFXOrbitPort : SvgPort {
	XFXOrbitPort() {
		setSvg(loadResSvg("res/XFXOrbitPort.svg"));
	}
};

struct TabButton : Widget {
	XFXOrbitModule* module;
	int index;
	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && module) {
			module->tab = index;
			e.consume(this);
		}
	}
};

struct ChainDisplay : Widget {
	XFXOrbitModule* module;
	int fromSlot = -1;
	bool moved = false;
	void draw(const DrawArgs& args) override {
		// The module browser draws this with module == nullptr. Use the power-on chain.
		int order[7] = {0, 1, 2, 3, 4, 5, 6};
		int enabled[7] = {1, 1, 1, 1, 1, 1, 1};
		int tab = 0;
		if (module) {
			for (int i = 0; i < 7; i++) {
				order[i] = module->order[i];
				enabled[i] = module->enabled[i];
			}
			tab = module->tab;
		}
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::plugin(pluginInstance, "res/Segment14.ttf"));
		nvgFontSize(args.vg, 10);
		if (font) nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		float sw = box.size.x / 7.f;
		for (int i = 0; i < 7; i++) {
			int fx = order[i];
			bool on = enabled[fx] != 0;
			if (fx == tab) {
				nvgBeginPath(args.vg);
				nvgRoundedRect(args.vg, sw * i + 1.5f, 2.f, sw - 3.f, box.size.y - 4.f, 2.f);
				nvgStrokeColor(args.vg, nvgRGB(0xf2, 0xb7, 0x05));
				nvgStrokeWidth(args.vg, 0.75f);
				nvgStroke(args.vg);
			}
			NVGcolor col = on ? nvgRGB(0xf2, 0xb7, 0x05) : nvgRGB(0x6b, 0x6b, 0x6b);
			nvgFillColor(args.vg, col);
			nvgText(args.vg, sw * (i + 0.5f), box.size.y * 0.5f + 0.6f, kLcdNames[fx], NULL);
			if (i < 6) {
				nvgBeginPath(args.vg);
				nvgMoveTo(args.vg, sw * (i + 1), 4);
				nvgLineTo(args.vg, sw * (i + 1), box.size.y - 4);
				nvgStrokeColor(args.vg, nvgRGB(0x55, 0x55, 0x55));
				nvgStrokeWidth(args.vg, 0.5f);
				nvgStroke(args.vg);
			}
		}
	}
	int slotAt(float x) {
		int s = (int)(x / (box.size.x / 7.f));
		return clamp(s, 0, 6);
	}
	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			fromSlot = slotAt(e.pos.x);
			moved = false;
			e.consume(this);
		}
	}
	void onDragMove(const event::DragMove& e) override {
		if (std::fabs(e.mouseDelta.x) + std::fabs(e.mouseDelta.y) > 0.5f) moved = true;
	}
	void onDragEnd(const event::DragEnd& e) override {
		if (!module || fromSlot < 0) return;
		Vec local = APP->scene->mousePos.minus(getAbsoluteOffset(Vec(0, 0)));
		int to = slotAt(local.x);
		if (!moved) module->toggleSlot(fromSlot);
		else module->moveSlot(fromSlot, to);
		fromSlot = -1;
	}
};

struct XFXOrbitWidget : ModuleWidget {
	XFXOrbitModule* mod = NULL;
	Widget* knobs[64];
	int knobTab[64];
	int knobCount = 0;
	int shown = -1;
	std::shared_ptr<window::Svg> panels[7];

	explicit XFXOrbitWidget(XFXOrbitModule* module) {
		setModule(module);
		mod = module;
		for (int i = 0; i < 7; i++)
			panels[i] = loadResSvg(string::f("res/XFXOrbitPanel%d.svg", i));
		setPanel(panels[0]);
		shown = 0;
		box.size = Vec(300, 380);

		for (int i = 0; i < 7; i++) {
			TabButton* b = new TabButton();
			b->module = module;
			b->index = i;
			b->box.pos = Vec(kTabX[i], 52);
			b->box.size = Vec(kTabW[i], 17);
			addChild(b);
		}

		for (const KnobSpot& s : kKnobs) {
			XFXOrbitKnob* k = new XFXOrbitKnob(s.small);
			float w = s.small ? 33.45f : 39.74f;
			k->box.pos = Vec(s.cx - w / 2.f, s.cy - w / 2.f);
			k->module = module;
			k->paramId = s.param;
			k->initParamQuantity();
			addParam(k);
			knobs[knobCount] = k;
			knobTab[knobCount] = s.tab;
			knobCount++;
		}

		// createInputCentered / createOutputCentered set type and portId. addOutput
		// asserts type == OUTPUT even when module is null (the module browser).
		auto addIn = [&](float cx, float cy, int id) {
			addInput(createInputCentered<XFXOrbitPort>(Vec(cx, cy), module, id));
		};
		auto addOut = [&](float cx, float cy, int id) {
			addOutput(createOutputCentered<XFXOrbitPort>(Vec(cx, cy), module, id));
		};
		addIn(40, 262, XFXOrbitModule::SIDE_INPUT);
		addIn(95, 262, XFXOrbitModule::SYNC_INPUT);
		addIn(150, 262, XFXOrbitModule::CV1_INPUT);
		addIn(205, 262, XFXOrbitModule::CV2_INPUT);
		addIn(260, 262, XFXOrbitModule::CV3_INPUT);
		addIn(40, 312, XFXOrbitModule::IN_L_INPUT);
		addIn(85, 312, XFXOrbitModule::IN_R_INPUT);
		addOut(215, 312, XFXOrbitModule::OUT_L_OUTPUT);
		addOut(260, 312, XFXOrbitModule::OUT_R_OUTPUT);

		ChainDisplay* chain = new ChainDisplay();
		chain->module = module;
		chain->box.pos = Vec(46, 210);
		chain->box.size = Vec(240, 16);
		addChild(chain);

		int tab = module ? module->tab : 0;
		for (int i = 0; i < knobCount; i++)
			knobs[i]->visible = knobTab[i] == tab;
		if (tab != shown)
			applyTab(tab);
	}

	void applyTab(int tab) {
		if (tab == shown) return;
		shown = tab;
		if (mod) mod->shownTab = tab;
		if (panels[tab]) setPanel(panels[tab]);
		for (int i = 0; i < knobCount; i++)
			knobs[i]->visible = knobTab[i] == tab;
	}

	void step() override {
		ModuleWidget::step();
		applyTab(mod ? mod->tab : 0);
	}

	void appendContextMenu(Menu* menu) override {
		XFXOrbitModule* m = dynamic_cast<XFXOrbitModule*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Distortion oversampling",
			m->oversample == 0 ? "Low (1x)" : m->oversample == 1 ? "Medium (2x)" : "High (4x)",
			[=](Menu* sub) {
				sub->addChild(createMenuItem("Low (1x)", m->oversample == 0 ? "✓" : "", [=]() { m->oversample = 0; }));
				sub->addChild(createMenuItem("Medium (2x)", m->oversample == 1 ? "✓" : "", [=]() { m->oversample = 1; }));
				sub->addChild(createMenuItem("High (4x)", m->oversample == 2 ? "✓" : "", [=]() { m->oversample = 2; }));
			}));
		for (int cv = 0; cv < 3; cv++) {
			menu->addChild(createSubmenuItem(string::f("CV %d assign", cv + 1),
				m->cvAssign[cv] < 0 ? "Off" : m->paramQuantities[m->cvAssign[cv]]->name,
				[=](Menu* sub) {
					sub->addChild(createMenuItem("Off", m->cvAssign[cv] < 0 ? "✓" : "", [=]() { m->cvAssign[cv] = -1; }));
					for (int p = 0; p < XFXOrbitModule::CV_ATTEN1; p++) {
						std::string mark = m->cvAssign[cv] == p ? "✓" : "";
						std::string label = m->paramQuantities[p]->name;
						sub->addChild(createMenuItem(label, mark, [=]() { m->cvAssign[cv] = p; }));
					}
				}));
		}
	}
};

Model* modelXFXOrbit = createModel<XFXOrbitModule, XFXOrbitWidget>("Blamsoft-XFXOrbit");

static int orbitWidgetFail(bool ok, const char* msg) {
	if (ok) return 0;
	std::fprintf(stderr, "FAIL widget: %s\n", msg);
	return 1;
}

static int orbitCheckOneWidget(XFXOrbitWidget* w, bool preview) {
	int fails = 0;
	fails += orbitWidgetFail(w->getModule() == w->mod, "module pointer");
	fails += orbitWidgetFail(preview == (w->getModule() == nullptr), preview ? "preview has no module" : "live widget has a module");
	auto outputs = w->getOutputs();
	auto inputs = w->getInputs();
	fails += orbitWidgetFail(outputs.size() == 2, "two outputs");
	fails += orbitWidgetFail(inputs.size() == (size_t)XFXOrbitModule::NUM_INPUTS, "input count");
	bool seenOut[2] = {};
	for (PortWidget* p : outputs) {
		fails += orbitWidgetFail(p->type == engine::Port::OUTPUT, "output type");
		fails += orbitWidgetFail(p->portId >= 0 && p->portId < XFXOrbitModule::NUM_OUTPUTS, "output id range");
		if (p->portId >= 0 && p->portId < 2) {
			fails += orbitWidgetFail(!seenOut[p->portId], "duplicate output id");
			seenOut[p->portId] = true;
		}
	}
	bool seenIn[16] = {};
	for (PortWidget* p : inputs) {
		fails += orbitWidgetFail(p->type == engine::Port::INPUT, "input type");
		fails += orbitWidgetFail(p->portId >= 0 && p->portId < XFXOrbitModule::NUM_INPUTS, "input id range");
		if (p->portId >= 0 && p->portId < 16) {
			fails += orbitWidgetFail(!seenIn[p->portId], "duplicate input id");
			seenIn[p->portId] = true;
		}
	}
	// SvgPanel::step reads APP->window, which the module browser has and this
	// harness does not. Construction is what the browser aborts in.
	int visible = 0;
	for (int i = 0; i < w->knobCount; i++)
		if (w->knobs[i]->visible) visible++;
	fails += orbitWidgetFail(visible == 8, "preview shows one tab of knobs");
	return fails;
}

// Constructs the browser preview (module == nullptr) and a widget with a real module.
// Rack's addOutput/addInput assert on a wrong port type or a duplicate id.
int orbitCheckWidgets(const char* pluginDir) {
	Context* previous = contextGet();
	Context ctx;
	contextSet(&ctx);

	Plugin* plugin = new Plugin;
	plugin->path = pluginDir ? pluginDir : "";
	pluginInstance = plugin;

	int fails = 0;
	XFXOrbitWidget* preview = new XFXOrbitWidget(nullptr);
	fails += orbitCheckOneWidget(preview, true);

	XFXOrbitModule* module = new XFXOrbitModule;
	XFXOrbitWidget* live = new XFXOrbitWidget(module);
	fails += orbitCheckOneWidget(live, false);

	// Rack destroys framebuffer widgets through APP->window, and a live module
	// through APP->engine. The browser has both. This check only constructs.
	(void)preview;
	(void)live;
	contextSet(previous);
	return fails;
}
