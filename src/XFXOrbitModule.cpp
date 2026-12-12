#include "XFXOrbit.hpp"
#include "types.h"
#include "dsp.h"
#include "properties.h"
#include "routing.h"
#include "simd.h"
#include "effects.h"
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
static const char* kEffectNames[] = {"Compressor", "EQ", "Chorus", "Phaser", "Distortion", "Delay", "Reverb"};
// Chain LCD geometry. Segment14's widest names (COMP, CHOR, PHSR, DIST) are 2.6 em.
// 9 px, with the harness treating glyphs as 15% wider, leaves 5 px beside that advance.
static const float kChainFontPx = 9.f;
static const float kChainBoxX = 16.f;
static const float kChainBoxY = 216.f;
static const float kChainBoxW = 283.f;
static const float kChainBoxH = 22.f;
static const float kChainGap = 3.f;
static const float kChainPad = 2.f;
// A click that jitters by less than this stays a bypass toggle.
static const float kChainDragPx = 4.f;
// Half of a pill. The outline height is the slot, so a radius of 0.5*height is a capsule.
static const float kChainRadius = 0.25f;

// GCC 16 on MinGW aborts in IRA on a vectorized V4SI equality of a short int array
// (issue #4, orbitCheckChain). A volatile index keeps the compare scalar. The
// optimize attribute is GCC-only; clang defines __GNUC__ and does not get it.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("no-tree-vectorize")))
#endif
static bool orbitSameInts(const int* a, const int* b, int n) {
	for (volatile int i = 0; i < n; ++i) {
		if (a[i] != b[i]) return false;
	}
	return true;
}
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
// Free phaser rate: 0.01 Hz at knob 0, 10 Hz at knob 1, log. 0.5 Hz is the old 4/4 division at 120 BPM.
static const float kPhaserHzMin = 0.01f;
static const float kPhaserHzOctaves = 3.f; // 0.01 * 10^3 = 10

static float phaserDivisionRatio(int index) {
	static const float ratio[22] = {
		32.f / 4.f, 16.f / 4.f, 12.f / 4.f, 8.f / 4.f, 7.f / 4.f, 3.f / 2.f, 5.f / 4.f, 1.f,
		3.f / 4.f, 0.5f, 3.f / 8.f, 0.25f, 3.f / 16.f, 1.f / 6.f, 0.125f, 3.f / 32.f,
		1.f / 12.f, 1.f / 16.f, 1.f / 24.f, 1.f / 32.f, 1.f / 64.f, 1.f / 128.f
	};
	index = clamp(index, 0, 21);
	return ratio[index];
}

static float phaserHzFromIndex(int index) {
	// One bar at 120 BPM is 0.5 Hz, then divided by the note ratio.
	float hz = 0.5f / phaserDivisionRatio(index);
	if (hz < kPhaserHzMin) hz = kPhaserHzMin;
	if (hz > 10.f) hz = 10.f;
	return hz;
}

static float phaserNormFromHz(float hz) {
	if (hz < kPhaserHzMin) hz = kPhaserHzMin;
	float v = std::log10(hz / kPhaserHzMin) / kPhaserHzOctaves;
	return clamp(v, 0.f, 1.f);
}
static const char* kDistMode[] = {"Saturate", "Soft Clip", "Hard Clip", "Fold Back", "Sine", "Decimate", "Quantize"};
static const char* kPhaserShape[] = {"Off", "Sine", "Tri", "Saw", "Square", "Random"};
static const char* kPhaserOffset[] = {"0", "90", "180", "270"};
static const char* kDelayModeName[] = {"Normal", "Ping Pong", "Reverse"};

// Tab hit targets from scripts/make_panel.py (21 HP, gap 4, span x=14..301).
static const float kTabX[] = {14.f, 57.03f, 86.22f, 140.88f, 195.71f, 234.04f, 269.24f};
static const float kTabW[] = {39.03f, 25.18f, 50.66f, 50.82f, 34.33f, 31.19f, 31.76f};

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
	// UI thread owns order[] and enabled[]. Audio reads this snapshot so a live
	// reorder never publishes a half-updated permutation.
	// bits 0..20: order, 3 bits per slot. bits 21..27: enabled[fx].
	std::atomic<uint32_t> chainBits;
	int cvAssign[3];
	int oversample; // 0, 1, 2 -> 1x, 2x, 4x
	int shownTab;
	bool syncHigh;
	float syncPeriod;
	float syncTime;
	float resampPhase;
	float holdL, holdR;
	float cvSum[3];
	int hostRate;
	int dspRate;

	struct OrbitQuantity : ParamQuantity {
		enum Kind { LIN, POW10, POW2, ENUM, TIME, RATE } kind = LIN;
		float a = 0, b = 1, c = 0;
		// Note divisions while a clock is patched into SYNC. No cable means Hz or ms.
		bool showsDivision() const {
			if (kind != TIME && kind != RATE) return false;
			XFXOrbitModule* m = dynamic_cast<XFXOrbitModule*>(module);
			return m && m->syncClocked();
		}
		int divisionCount() const {
			return paramId == PHASER_RATE ? 22 : 15;
		}
		float divisionSpan() const {
			return paramId == PHASER_RATE ? 21.f : 14.f;
		}
		const char* divisionName(int index) const {
			if (index < 0 || index >= divisionCount()) return "";
			return paramId == PHASER_RATE ? kPhaserDiv[index] : kDelayDiv[index];
		}
		void setDivisionIndex(int index) {
			int n = divisionCount();
			index = clamp(index, 0, n - 1);
			setValue((float)index / divisionSpan());
		}
		float getDisplayValue() override {
			float v = getValue();
			if (kind == TIME) {
				if (showsDivision())
					return (float)(int)std::round(clamp(v, 0.f, 1.f) * 14.f);
				return 0.0064f * std::pow(2.f / 0.0064f, v) * 1000.f;
			}
			if (kind == RATE) {
				if (showsDivision())
					return (float)(int)std::round(clamp(v, 0.f, 1.f) * divisionSpan());
				return a * std::pow(10.f, b + c * v);
			}
			if (kind == LIN) return a + b * v;
			if (kind == POW10) return a * std::pow(10.f, b + c * v);
			if (kind == POW2) return a * std::pow(2.f, b * v);
			return v;
		}
		void setDisplayValue(float displayValue) override {
			if (showsDivision()) {
				setDivisionIndex((int)std::round(displayValue));
				return;
			}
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
			int id = paramId;
			if (id == PHASER_STAGES) {
				int n = (int)std::round(getValue());
				return n >= 7 ? "Chorus" : string::f("%d", n);
			}
			if (id == PHASER_SHAPE) return kPhaserShape[(int)std::round(clamp(getValue(), 0.f, 5.f))];
			if (id == PHASER_OFFSET) return kPhaserOffset[(int)std::round(clamp(getValue(), 0.f, 3.f))];
			if (id == DIST_MODE1 || id == DIST_MODE2) return kDistMode[(int)std::round(clamp(getValue(), 0.f, 6.f))];
			if (id == DEL_MODE) return kDelayModeName[(int)std::round(clamp(getValue(), 0.f, 2.f))];
			if (showsDivision())
				return divisionName((int)std::round(clamp(getValue(), 0.f, 1.f) * divisionSpan()));
			return ParamQuantity::getDisplayValueString();
		}
		std::string getUnit() override {
			if (showsDivision()) return " div";
			return ParamQuantity::getUnit();
		}
		void setDisplayValueString(std::string s) override {
			if (!showsDivision()) {
				ParamQuantity::setDisplayValueString(s);
				return;
			}
			std::string t = s;
			for (char& c : t) c = (char)std::tolower((unsigned char)c);
			while (!t.empty() && std::isspace((unsigned char)t.front())) t.erase(t.begin());
			while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back();
			if (t.size() >= 4 && t.compare(t.size() - 4, 4, " div") == 0)
				t = t.substr(0, t.size() - 4);
			while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back();
			for (int i = 0; i < divisionCount(); i++) {
				std::string name = divisionName(i);
				for (char& c : name) c = (char)std::tolower((unsigned char)c);
				if (t == name) {
					setDivisionIndex(i);
					return;
				}
			}
			char* end = NULL;
			float v = std::strtof(t.c_str(), &end);
			if (end != t.c_str()) {
				while (*end && std::isspace((unsigned char)*end)) end++;
				if (*end == 0)
					setDivisionIndex((int)std::round(v));
			}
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

		lin(COMP_INPUT, 0.5f, "Compressor - Input", " dB", -12.f, 24.f);
		lin(COMP_THRESHOLD, 0.7f, "Compressor - Threshold", " dB", -36.f, 36.f);
		lin(COMP_KNEE, 0.003611111f, "Compressor - Knee", " dB", 0.f, 36.f);
		pow2(COMP_RATIO, 0.21f, "Compressor - Ratio", ":1", 1.f, 4.f);
		lin(COMP_ATTACK, 0.343434343f, "Compressor - Attack", " ms", 1.f, 99.f);
		lin(COMP_RELEASE, 0.314545455f, "Compressor - Release", " ms", 50.f, 550.f);
		lin(COMP_OUTPUT, 0.5f, "Compressor - Output", " dB", -12.f, 24.f);
		lin(COMP_MIX, 1.f, "Compressor - Mix", "%", 0.f, 100.f);

		pow10(EQ_LOW_FREQ, 0.5f, "EQ - Low Frequency", " Hz", 2.f, 1.f, 1.f);
		pow10(EQ_MID_FREQ, 0.5f, "EQ - Mid Frequency", " Hz", 1.f, 2.f, 2.f);
		pow10(EQ_HIGH_FREQ, 0.5f, "EQ - High Frequency", " Hz", 2.f, 3.f, 1.f);
		lin(EQ_MID_Q, 0.444444444f, "EQ - Mid Q", "", 0.2f, 1.8f);
		lin(EQ_LOW_GAIN, 0.5f, "EQ - Low Gain", " dB", -24.f, 48.f);
		lin(EQ_MID_GAIN, 0.5f, "EQ - Mid Gain", " dB", -24.f, 48.f);
		lin(EQ_HIGH_GAIN, 0.5f, "EQ - High Gain", " dB", -24.f, 48.f);
		lin(EQ_MIX, 1.f, "EQ - Mix", "%", 0.f, 100.f);

		lin(CHORUS_DELAY, 10.f / 30.f, "Chorus - Delay", " ms", 0.f, 30.f);
		configParam<OrbitQuantity>(CHORUS_RATE, 0.f, 1.f, 0.5f, "Chorus - Rate", " Hz");
		((OrbitQuantity*)paramQuantities[CHORUS_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[CHORUS_RATE])->a = 2.f;
		((OrbitQuantity*)paramQuantities[CHORUS_RATE])->b = -1.f;
		((OrbitQuantity*)paramQuantities[CHORUS_RATE])->c = 2.f;
		lin(CHORUS_DEPTH, 0.1f, "Chorus - Depth", "%", 0.f, 100.f);
		lin(CHORUS_FEEDBACK, 0.5f, "Chorus - Feedback", "%", -90.f, 180.f);
		lin(CHORUS_SPREAD, 1.f, "Chorus - Spread", "%", 0.f, 100.f);
		lin(CHORUS_MIX, 0.25f, "Chorus - Mix", "%", 0.f, 100.f);

		stepped(PHASER_STAGES, 1.f, 7.f, 5.f, "Phaser - Stages", "");
		configParam<OrbitQuantity>(PHASER_RATE, 0.f, 1.f, phaserNormFromHz(0.5f), "Phaser - Rate", " Hz");
		((OrbitQuantity*)paramQuantities[PHASER_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[PHASER_RATE])->a = kPhaserHzMin;
		((OrbitQuantity*)paramQuantities[PHASER_RATE])->b = 0.f;
		((OrbitQuantity*)paramQuantities[PHASER_RATE])->c = kPhaserHzOctaves;
		pow10(PHASER_FREQ, 0.5f, "Phaser - Frequency", " Hz", 1.6f, 1.f, 3.096910013008056f);
		lin(PHASER_FEEDBACK, 0.510204082f, "Phaser - Feedback", "%", 0.f, 98.f);
		stepped(PHASER_SHAPE, 0.f, 5.f, 2.f, "Phaser - Shape", "");
		stepped(PHASER_OFFSET, 0.f, 3.f, 1.f, "Phaser - Offset", "°");
		lin(PHASER_SPREAD, 1.f, "Phaser - Spread", "%", 0.f, 100.f);
		lin(PHASER_MIX, 0.5f, "Phaser - Mix", "%", 0.f, 100.f);

		stepped(DIST_MODE1, 0.f, 6.f, 0.f, "Distortion - Mode 1", "");
		lin(DIST_AMOUNT1, 0.25f, "Distortion - Amount 1", "%", 0.f, 100.f);
		lin(DIST_TONE1, 0.5f, "Distortion - Tone 1", "%", -100.f, 200.f);
		lin(DIST_BALANCE, 0.f, "Distortion - D1-D2", "%", -100.f, 200.f);
		stepped(DIST_MODE2, 0.f, 6.f, 0.f, "Distortion - Mode 2", "");
		lin(DIST_AMOUNT2, 0.25f, "Distortion - Amount 2", "%", 0.f, 100.f);
		lin(DIST_TONE2, 0.5f, "Distortion - Tone 2", "%", -100.f, 200.f);
		lin(DIST_MIX, 1.f, "Distortion - Mix", "%", 0.f, 100.f);

		stepped(DEL_MODE, 0.f, 2.f, 0.f, "Delay - Mode", "");
		configParam<OrbitQuantity>(DEL_LEFT, 0.f, 1.f, 0.5f, "Delay - Left Time", " ms");
		((OrbitQuantity*)paramQuantities[DEL_LEFT])->kind = OrbitQuantity::TIME;
		configParam<OrbitQuantity>(DEL_RIGHT, 0.f, 1.f, 0.5f, "Delay - Right Time", " ms");
		((OrbitQuantity*)paramQuantities[DEL_RIGHT])->kind = OrbitQuantity::TIME;
		lin(DEL_FEEDBACK, 39.f / 110.f, "Delay - Feedback", "%", 0.f, 110.f);
		lin(DEL_MOD_AMT, 0.2f, "Delay - Mod Amount", "%", 0.f, 100.f);
		lin(DEL_TONE, 0.5f, "Delay - Tone", "%", -100.f, 200.f);
		lin(DEL_WIDTH, 1.f, "Delay - Width", "", 0.f, 10.f);
		configParam<OrbitQuantity>(DEL_MOD_RATE, 0.f, 1.f, 0.215682f, "Delay - Mod Rate", " Hz");
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->a = 2.f;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->b = -1.f;
		((OrbitQuantity*)paramQuantities[DEL_MOD_RATE])->c = 2.f;
		lin(DEL_MIX, 0.25f, "Delay - Mix", "%", 0.f, 100.f);

		pow2(REV_MID, 0.5f, "Reverb - Mid Time", " s", 0.5f, 6.f);
		pow2(REV_LOW, 0.597494f, "Reverb - Low Time", " s", 0.5f, 6.f);
		pow10(REV_CROSS, 0.880939f, "Reverb - Crossover", " Hz", 50.f, 0.f, 1.301029995663981f);
		pow10(REV_DAMP, 0.5162f, "Reverb - Damping", " kHz", 1.5f, 0.f, 1.166331421766525f);
		lin(REV_PRE, 0.08f, "Reverb - Pre-delay", " ms", 0.f, 250.f);
		lin(REV_MOD_AMT, 0.38f, "Reverb - Mod Amount", "%", 0.f, 100.f);
		configParam<OrbitQuantity>(REV_MOD_RATE, 0.f, 1.f, 0.440598f, "Reverb - Mod Rate", " Hz");
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->kind = OrbitQuantity::RATE;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->a = 5.f;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->b = -1.f;
		((OrbitQuantity*)paramQuantities[REV_MOD_RATE])->c = 1.602059991327963f;
		lin(REV_MIX, 0.25f, "Reverb - Mix", "%", 0.f, 100.f);

		configParam(CV_ATTEN1, -1.f, 1.f, 0.f, "CV 1 - Trim", "%", 0.f, 100.f, 0.f);
		configParam(CV_ATTEN2, -1.f, 1.f, 0.f, "CV 2 - Trim", "%", 0.f, 100.f, 0.f);
		configParam(CV_ATTEN3, -1.f, 1.f, 0.f, "CV 3 - Trim", "%", 0.f, 100.f, 0.f);

		configInput(SIDE_INPUT, "Sidechain");
		configInput(SYNC_INPUT, "Sync clock");
		configInput(CV1_INPUT, "CV 1");
		configInput(CV2_INPUT, "CV 2");
		configInput(CV3_INPUT, "CV 3");
		inputInfos[CV1_INPUT]->description = "Unassigned";
		inputInfos[CV2_INPUT]->description = "Unassigned";
		inputInfos[CV3_INPUT]->description = "Unassigned";
		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right");
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");

		shownTab = -1;
		cvAssign[0] = cvAssign[1] = cvAssign[2] = -1;
		setDefaultChain();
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

	void onReset(const ResetEvent& e) override {
		// ParamQuantity::reset goes through the engine. The headless harness has none.
		if (APP && APP->engine)
			Module::onReset(e);
		cvAssign[0] = cvAssign[1] = cvAssign[2] = -1;
		oversample = 0;
		setDefaultChain();
		refreshCvPorts();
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
		// Marks the phaser rate knob as 0–1 Hz. Absent on patches that stored a division index.
		json_object_set_new(root, "phaserRateHz", json_true());
		// Delay feedback is percent/110. Absent on patches that stored percent/95.
		json_object_set_new(root, "delayFeedback110", json_true());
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
		for (int i = 0; i < 3; i++) {
			if (cvAssign[i] < -1 || cvAssign[i] >= CV_ATTEN1) cvAssign[i] = -1;
		}
		// Saved alpha patches keep their enabled/order/tab. Only a missing key stays on the fresh-module default.
		// Phaser rate used to be a division index 0–21. Map that to the free Hz of the same division at 120 BPM.
		if (!json_object_get(root, "phaserRateHz")) {
			float stored = params[PHASER_RATE].getValue();
			float nearest = std::round(stored);
			if (nearest >= 0.f && nearest <= 21.f && std::fabs(stored - nearest) < 0.001f)
				params[PHASER_RATE].setValue(phaserNormFromHz(phaserHzFromIndex((int)nearest)));
		}
		// The knob is still 0..1. Old saves meant percent/95, so 60% was 60/95. Rescale onto percent/110
		// so that same knob position still reads 60%, not 60/95*110.
		if (!json_object_get(root, "delayFeedback110")) {
			float stored = params[DEL_FEEDBACK].getValue();
			params[DEL_FEEDBACK].setValue(stored * (95.f / 110.f));
		}
		publishChain();
		refreshCvPorts();
	}

	void applyChain() {
		int liveOrder[7];
		int liveEnabled[7];
		loadChain(liveOrder, liveEnabled);
		for (int slot = 0; slot < 7; slot++) {
			int fx = liveOrder[slot];
			if (fx < 0 || fx > 6) continue;
			int on = liveEnabled[fx];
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
				v += params[CV_ATTEN1 + i].getValue() * 0.1f * cvSum[i];
		}
		v = clamp(v, minV, maxV);
		if (integer) v = std::round(v);
		return v;
	}

	void pullParams() {
		for (int i = 0; i < 3; i++)
			cvSum[i] = inputs[CV1_INPUT + i].isConnected() ? inputs[CV1_INPUT + i].getVoltageSum() : 0.f;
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
		{
			float cr = readParam(CHORUS_RATE, 0, 1, false);
			props.fx_chorus_rate = cr;
			if (syncClocked()) {
				props.fx_chorus_sync = 1;
				props.fx_chorus_rate_div = (int)std::round(cr * 14.f);
			}
			else {
				props.fx_chorus_sync = 0;
			}
		}
		props.fx_chorus_depth = readParam(CHORUS_DEPTH, 0, 1, false);
		props.fx_chorus_feedback = readParam(CHORUS_FEEDBACK, 0, 1, false);
		props.fx_chorus_spread = readParam(CHORUS_SPREAD, 0, 1, false);
		props.fx_chorus_mix = readParam(CHORUS_MIX, 0, 1, false);

		props.fx_phaser_num_stages = (int)readParam(PHASER_STAGES, 1, 7, true);
		{
			// CV offsets the 0–1 knob, then the log curve or the division list.
			float ph = readParam(PHASER_RATE, 0, 1, false);
			if (syncClocked()) {
				props.fx_phaser_free = 0;
				props.fx_phaser_rate = (int)std::round(ph * 21.f);
			}
			else {
				props.fx_phaser_free = 1;
				props.fx_phaser_rate_hz = kPhaserHzMin * std::pow(10.f, kPhaserHzOctaves * ph);
			}
		}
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
		float delayMod = readParam(DEL_MOD_RATE, 0, 1, false);
		float reverbMod = readParam(REV_MOD_RATE, 0, 1, false);
		bool leftSync = syncClocked();
		bool rightSync = leftSync;
		bool delayModSync = leftSync;
		bool reverbModSync = leftSync;
		props.fx_delay_left_sync = leftSync ? 1 : 0;
		props.fx_delay_right_sync = rightSync ? 1 : 0;
		props.fx_delay_mod_sync = delayModSync ? 1 : 0;
		props.fx_reverb_mod_sync = reverbModSync ? 1 : 0;
		props.sync_on = (delayModSync || reverbModSync) ? 1 : 0;
		props.fx_delay_free = (leftSync || rightSync) ? 0 : 1;
		if (leftSync)
			props.fx_delay_left_time = (int)std::round(left * 14.f);
		else
			props.fx_delay_left_free = 0.0064f * std::pow(2.f / 0.0064f, left);
		if (rightSync)
			props.fx_delay_right_time = (int)std::round(right * 14.f);
		else
			props.fx_delay_right_free = 0.0064f * std::pow(2.f / 0.0064f, right);
		if (delayModSync)
			props.fx_delay_mod_rate_div = (int)std::round(delayMod * 14.f);
		if (reverbModSync)
			props.fx_reverb_mod_rate_div = (int)std::round(reverbMod * 14.f);
		props.fx_delay_feedback_with_mod = readParam(DEL_FEEDBACK, 0, 1, false);
		props.fx_delay_mod_amt_with_mod = readParam(DEL_MOD_AMT, 0, 1, false);
		props.fx_delay_tone_with_mod = readParam(DEL_TONE, 0, 1, false);
		props.fx_delay_width = readParam(DEL_WIDTH, 0, 1, false);
		props.fx_delay_mod_rate_with_mod = delayMod;
		props.fx_delay_mix_with_mod = readParam(DEL_MIX, 0, 1, false);

		props.fx_reverb_low_time_with_mod = readParam(REV_LOW, 0, 1, false);
		props.fx_reverb_mid_time_with_mod = readParam(REV_MID, 0, 1, false);
		props.fx_reverb_crossover_with_mod = readParam(REV_CROSS, 0, 1, false);
		props.fx_reverb_damping_with_mod = readParam(REV_DAMP, 0, 1, false);
		props.fx_reverb_delay_with_mod = readParam(REV_PRE, 0, 1, false);
		props.fx_reverb_mod_amt_with_mod = readParam(REV_MOD_AMT, 0, 1, false);
		props.fx_reverb_mod_rate_with_mod = reverbMod;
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
		props.play_pos += 15360.0 * ((double)props.tempo / 60.0) / (double)INTERNAL_SAMPLE_RATE;
		if (props.play_pos > 15360.0 * 256.0) props.play_pos -= 15360.0 * 256.0;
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
		float L = inLCon ? inputs[IN_L_INPUT].getVoltageSum() : 0.f;
		float R = inRCon ? inputs[IN_R_INPUT].getVoltageSum() : 0.f;
		if (inLCon && !inRCon) R = L;
		if (inRCon && !inLCon) L = R;
		float side = inputs[SIDE_INPUT].isConnected() ? inputs[SIDE_INPUT].getVoltageSum() : 0.f;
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

	void publishChain() {
		uint32_t bits = 0;
		for (int i = 0; i < 7; i++)
			bits |= (uint32_t)(order[i] & 7) << (3 * i);
		for (int i = 0; i < 7; i++)
			if (enabled[i]) bits |= 1u << (21 + i);
		chainBits.store(bits, std::memory_order_release);
	}

	void loadChain(int outOrder[7], int outEnabled[7]) const {
		uint32_t bits = chainBits.load(std::memory_order_acquire);
		for (int i = 0; i < 7; i++)
			outOrder[i] = (int)((bits >> (3 * i)) & 7);
		for (int i = 0; i < 7; i++)
			outEnabled[i] = (int)((bits >> (21 + i)) & 1);
	}

	// Fresh instance and Initialize: legend order, only Reverb enabled, REV tab selected.
	void setDefaultChain() {
		tab = 6;
		for (int i = 0; i < 7; i++) {
			order[i] = i;
			enabled[i] = (i == 6) ? 1 : 0;
		}
		publishChain();
	}

	void setChainOrder(const int src[7]) {
		for (int i = 0; i < 7; i++) order[i] = src[i];
		publishChain();
	}

	int indexOfEffect(int fx) const {
		for (int i = 0; i < 7; i++)
			if (order[i] == fx) return i;
		return -1;
	}

	void toggleSlot(int slot) {
		if (slot < 0 || slot > 6) return;
		int fx = order[slot];
		enabled[fx] = enabled[fx] ? 0 : 1;
		publishChain();
	}

	void toggleEffect(int fx) {
		if (fx < 0 || fx > 6) return;
		enabled[fx] = enabled[fx] ? 0 : 1;
		publishChain();
	}

	// Remove the effect at `from` and insert it at `to`, shifting the others. Publishes one snapshot.
	bool moveSlot(int from, int to) {
		if (from == to || from < 0 || to < 0 || from > 6 || to > 6) return false;
		int id = order[from];
		if (from < to) {
			for (int i = from; i < to; i++) order[i] = order[i + 1];
			order[to] = id;
		}
		else {
			for (int i = from; i > to; i--) order[i] = order[i - 1];
			order[to] = id;
		}
		publishChain();
		return true;
	}

	// Live drag. `slot` is where the pointer is (clamped to the end slots, including outside the display).
	// The dragged effect steps one slot at a time so every slot the pointer passes is applied, both directions.
	// Returns true if the order changed.
	bool dragEffectToSlot(int dragFx, int slot) {
		if (dragFx < 0 || dragFx > 6) return false;
		if (slot < 0) slot = 0;
		if (slot > 6) slot = 6;
		bool moved = false;
		for (int guard = 0; guard < 8; guard++) {
			int from = indexOfEffect(dragFx);
			if (from < 0 || from == slot) break;
			int step = from < slot ? from + 1 : from - 1;
			if (!moveSlot(from, step)) break;
			moved = true;
		}
		return moved;
	}

	void refreshCvPorts() {
		for (int i = 0; i < 3; i++) {
			int id = CV1_INPUT + i;
			if (!inputInfos[id]) continue;
			int p = cvAssign[i];
			if (p < 0 || p >= CV_ATTEN1 || !paramQuantities[p]) {
				inputInfos[id]->name = string::f("CV %d", i + 1);
				inputInfos[id]->description = "Unassigned";
			}
			else {
				std::string label = paramQuantities[p]->name;
				inputInfos[id]->name = string::f("CV %d: %s", i + 1, label.c_str());
				inputInfos[id]->description = label;
			}
		}
	}
};

static const KnobSpot kKnobs[] = {
	{XFXOrbitModule::COMP_INPUT, 0, 52.5f, 100, false},
	{XFXOrbitModule::COMP_THRESHOLD, 0, 122.5f, 100, false},
	{XFXOrbitModule::COMP_KNEE, 0, 192.5f, 100, false},
	{XFXOrbitModule::COMP_RATIO, 0, 262.5f, 100, false},
	{XFXOrbitModule::COMP_ATTACK, 0, 52.5f, 160, false},
	{XFXOrbitModule::COMP_RELEASE, 0, 122.5f, 160, false},
	{XFXOrbitModule::COMP_OUTPUT, 0, 192.5f, 160, false},
	{XFXOrbitModule::COMP_MIX, 0, 262.5f, 160, false},

	{XFXOrbitModule::EQ_LOW_FREQ, 1, 52.5f, 100, false},
	{XFXOrbitModule::EQ_MID_FREQ, 1, 122.5f, 100, false},
	{XFXOrbitModule::EQ_HIGH_FREQ, 1, 192.5f, 100, false},
	{XFXOrbitModule::EQ_MID_Q, 1, 262.5f, 100, false},
	{XFXOrbitModule::EQ_LOW_GAIN, 1, 52.5f, 160, false},
	{XFXOrbitModule::EQ_MID_GAIN, 1, 122.5f, 160, false},
	{XFXOrbitModule::EQ_HIGH_GAIN, 1, 192.5f, 160, false},
	{XFXOrbitModule::EQ_MIX, 1, 262.5f, 160, false},

	{XFXOrbitModule::CHORUS_DELAY, 2, 52.5f, 100, false},
	{XFXOrbitModule::CHORUS_RATE, 2, 122.5f, 100, false},
	{XFXOrbitModule::CHORUS_DEPTH, 2, 192.5f, 100, false},
	{XFXOrbitModule::CHORUS_FEEDBACK, 2, 262.5f, 100, false},
	{XFXOrbitModule::CHORUS_SPREAD, 2, 122.5f, 160, false},
	{XFXOrbitModule::CHORUS_MIX, 2, 192.5f, 160, false},

	{XFXOrbitModule::PHASER_STAGES, 3, 52.5f, 100, true},
	{XFXOrbitModule::PHASER_RATE, 3, 122.5f, 100, false},
	{XFXOrbitModule::PHASER_FREQ, 3, 192.5f, 100, false},
	{XFXOrbitModule::PHASER_FEEDBACK, 3, 262.5f, 100, false},
	{XFXOrbitModule::PHASER_SHAPE, 3, 52.5f, 160, true},
	{XFXOrbitModule::PHASER_OFFSET, 3, 122.5f, 160, false},
	{XFXOrbitModule::PHASER_SPREAD, 3, 192.5f, 160, false},
	{XFXOrbitModule::PHASER_MIX, 3, 262.5f, 160, false},

	{XFXOrbitModule::DIST_MODE1, 4, 52.5f, 100, true},
	{XFXOrbitModule::DIST_AMOUNT1, 4, 122.5f, 100, false},
	{XFXOrbitModule::DIST_TONE1, 4, 192.5f, 100, false},
	{XFXOrbitModule::DIST_BALANCE, 4, 262.5f, 100, false},
	{XFXOrbitModule::DIST_MODE2, 4, 52.5f, 160, true},
	{XFXOrbitModule::DIST_AMOUNT2, 4, 122.5f, 160, false},
	{XFXOrbitModule::DIST_TONE2, 4, 192.5f, 160, false},
	{XFXOrbitModule::DIST_MIX, 4, 262.5f, 160, false},

	{XFXOrbitModule::DEL_MODE, 5, 33.5f, 100, true},
	{XFXOrbitModule::DEL_LEFT, 5, 95.5f, 100, true},
	{XFXOrbitModule::DEL_RIGHT, 5, 157.5f, 100, true},
	{XFXOrbitModule::DEL_FEEDBACK, 5, 219.5f, 100, true},
	{XFXOrbitModule::DEL_MOD_AMT, 5, 281.5f, 100, true},
	{XFXOrbitModule::DEL_TONE, 5, 64.5f, 160, true},
	{XFXOrbitModule::DEL_WIDTH, 5, 126.5f, 160, true},
	{XFXOrbitModule::DEL_MOD_RATE, 5, 188.5f, 160, true},
	{XFXOrbitModule::DEL_MIX, 5, 250.5f, 160, true},

	{XFXOrbitModule::REV_MID, 6, 52.5f, 100, false},
	{XFXOrbitModule::REV_LOW, 6, 122.5f, 100, false},
	{XFXOrbitModule::REV_CROSS, 6, 192.5f, 100, false},
	{XFXOrbitModule::REV_DAMP, 6, 262.5f, 100, false},
	{XFXOrbitModule::REV_PRE, 6, 52.5f, 160, false},
	{XFXOrbitModule::REV_MOD_AMT, 6, 122.5f, 160, false},
	{XFXOrbitModule::REV_MOD_RATE, 6, 192.5f, 160, false},
	{XFXOrbitModule::REV_MIX, 6, 262.5f, 160, false},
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

struct XFXOrbitTrimKnob : SvgKnob {
	XFXOrbitTrimKnob() {
		// Same travel as XFX Wave's Mod 1 trim. The SVG is 20 px, which is the on-screen size.
		minAngle = -0.75 * M_PI;
		maxAngle = 0.75 * M_PI;
		setSvg(loadResSvg("res/XFXOrbitTrimKnob.svg"));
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
	ui::Tooltip* tooltip = NULL;
	void destroyTooltip() {
		if (!tooltip) return;
		if (APP && APP->scene)
			APP->scene->removeChild(tooltip);
		delete tooltip;
		tooltip = NULL;
	}
	~TabButton() { destroyTooltip(); }
	void onEnter(const event::Enter& e) override {
		Widget::onEnter(e);
		if (!settings::tooltips || !APP || !APP->scene) return;
		if (index < 0 || index > 6) return;
		destroyTooltip();
		tooltip = new ui::Tooltip;
		tooltip->text = kEffectNames[index];
		APP->scene->addChild(tooltip);
	}
	void onHover(const event::Hover& e) override {
		e.consume(this);
		if (tooltip && index >= 0 && index <= 6)
			tooltip->text = kEffectNames[index];
	}
	void onLeave(const event::Leave& e) override {
		Widget::onLeave(e);
		destroyTooltip();
	}
	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && module) {
			module->tab = index;
			e.consume(this);
		}
	}
};

struct ChainReorderAction : history::ModuleAction {
	int oldOrder[7];
	int newOrder[7];
	ChainReorderAction() { name = "reorder chain"; }
	void apply(const int src[7]) {
		if (!APP || !APP->engine) return;
		Module* m = APP->engine->getModule(moduleId);
		XFXOrbitModule* mod = dynamic_cast<XFXOrbitModule*>(m);
		if (!mod) return;
		mod->setChainOrder(src);
	}
	void undo() override { apply(oldOrder); }
	void redo() override { apply(newOrder); }
};

struct ChainDisplay : Widget {
	XFXOrbitModule* module = NULL;
	int dragFx = -1;
	bool moved = false;
	Vec pressPos;
	int undoOrder[7] = {};

	void draw(const DrawArgs& args) override {
		// Browser preview has no module. Match a fresh instance: legend order, only REV enabled.
		int order[7] = {0, 1, 2, 3, 4, 5, 6};
		int enabled[7] = {0, 0, 0, 0, 0, 0, 1};
		if (module) {
			for (int i = 0; i < 7; i++) {
				order[i] = module->order[i];
				enabled[i] = module->enabled[i];
			}
		}
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::plugin(pluginInstance, "res/Segment14.ttf"));
		nvgFontSize(args.vg, kChainFontPx);
		if (font) nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		const float gap = kChainGap;
		const float pad = kChainPad;
		float slotW = (box.size.x - 6.f * gap) / 7.f;
		float slotH = box.size.y - 2.f * pad;
		float radius = slotH * kChainRadius;
		for (int i = 0; i < 7; i++) {
			int fx = order[i];
			bool on = enabled[fx] != 0;
			float x = i * (slotW + gap);
			// Bypassed stays grey, bright enough to read. Enabled gold is a step lighter than the panel gold.
			NVGcolor col = on ? nvgRGB(0xff, 0xce, 0x3a) : nvgRGB(0xc6, 0xc6, 0xc6);
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, x, pad, slotW, slotH, radius);
			nvgStrokeColor(args.vg, col);
			nvgStrokeWidth(args.vg, (moved && fx == dragFx) ? 1.75f : 1.f);
			nvgStroke(args.vg);
			nvgFillColor(args.vg, col);
			nvgText(args.vg, x + slotW * 0.5f, box.size.y * 0.5f + 0.5f, kLcdNames[fx], NULL);
		}
	}
	int slotAt(float x) {
		// Same pitch the pills are drawn with: slot, then a gap, seven times, no trailing gap.
		float slotW = (box.size.x - 6.f * kChainGap) / 7.f;
		float pitch = slotW + kChainGap;
		if (!(pitch > 0.f)) return 0;
		if (x < 0.f) return 0;
		int s = (int)(x / pitch);
		if (s < 0) s = 0;
		if (s > 6) s = 6;
		float into = x - (float)s * pitch;
		if (into > slotW && s < 6 && into - slotW >= kChainGap * 0.5f)
			s++;
		return s;
	}
	ui::Tooltip* tooltip = NULL;
	std::string tipFor(float x) {
		int slot = slotAt(x);
		int fx = slot;
		if (module && module->order[slot] >= 0 && module->order[slot] < 7)
			fx = module->order[slot];
		return string::f("%s: click to bypass, drag to reorder", kEffectNames[fx]);
	}
	void destroyTooltip() {
		if (!tooltip) return;
		if (APP && APP->scene)
			APP->scene->removeChild(tooltip);
		delete tooltip;
		tooltip = NULL;
	}
	void onHover(const event::Hover& e) override {
		e.consume(this);
		if (tooltip)
			tooltip->text = tipFor(e.pos.x);
	}
	void onEnter(const event::Enter& e) override {
		Widget::onEnter(e);
		if (!settings::tooltips || !APP || !APP->scene) return;
		destroyTooltip();
		tooltip = new ui::Tooltip;
		tooltip->text = tipFor(0.f);
		APP->scene->addChild(tooltip);
	}
	void onLeave(const event::Leave& e) override {
		Widget::onLeave(e);
		destroyTooltip();
	}
	~ChainDisplay() { destroyTooltip(); }
	void followPointer() {
		if (!module || dragFx < 0 || !APP || !APP->scene) return;
		// mousePos is in root pixels. getAbsoluteOffset includes zoom, so divide it back out.
		float zoom = getAbsoluteZoom();
		if (!(zoom > 1e-6f)) zoom = 1.f;
		Vec local = APP->scene->getMousePos().minus(getAbsoluteOffset(Vec(0, 0))).div(zoom);
		Vec d = local.minus(pressPos);
		if (d.x * d.x + d.y * d.y < kChainDragPx * kChainDragPx) return;
		if (module->dragEffectToSlot(dragFx, slotAt(local.x)))
			moved = true;
	}
	void onButton(const event::Button& e) override {
		if (!module) return;
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			int slot = slotAt(e.pos.x);
			dragFx = module->order[slot];
			moved = false;
			pressPos = e.pos;
			for (int i = 0; i < 7; i++) undoOrder[i] = module->order[i];
			e.consume(this);
		}
	}
	void onDragMove(const event::DragMove& e) override {
		followPointer();
	}
	void onDragEnd(const event::DragEnd& e) override {
		if (!module || dragFx < 0) {
			dragFx = -1;
			return;
		}
		followPointer();
		if (!moved) {
			module->toggleEffect(dragFx);
		}
		else if (APP && APP->history && module->id >= 0) {
			bool changed = !orbitSameInts(undoOrder, module->order, 7);
			if (changed) {
				ChainReorderAction* action = new ChainReorderAction;
				action->moduleId = module->id;
				for (int i = 0; i < 7; i++) {
					action->oldOrder[i] = undoOrder[i];
					action->newOrder[i] = module->order[i];
				}
				APP->history->push(action);
			}
		}
		dragFx = -1;
		moved = false;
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
		// Fresh instance and the browser preview open on REV. A saved patch's tab is already on the module.
		int initialTab = module ? module->tab : 6;
		setPanel(panels[initialTab]);
		shown = initialTab;
		box.size = Vec(315, 380);

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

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
		addIn(46.46f, 273, XFXOrbitModule::SIDE_INPUT);
		addIn(81.89f, 273, XFXOrbitModule::SYNC_INPUT);
		addIn(117.32f, 273, XFXOrbitModule::CV1_INPUT);
		addIn(179.54f, 273, XFXOrbitModule::CV2_INPUT);
		addIn(241.75f, 273, XFXOrbitModule::CV3_INPUT);
		addParam(createParamCentered<XFXOrbitTrimKnob>(Vec(146.32f, 273), module, XFXOrbitModule::CV_ATTEN1));
		addParam(createParamCentered<XFXOrbitTrimKnob>(Vec(208.54f, 273), module, XFXOrbitModule::CV_ATTEN2));
		addParam(createParamCentered<XFXOrbitTrimKnob>(Vec(270.75f, 273), module, XFXOrbitModule::CV_ATTEN3));
		addIn(47.5f, 322, XFXOrbitModule::IN_L_INPUT);
		addIn(92.5f, 322, XFXOrbitModule::IN_R_INPUT);
		addOut(222.5f, 322, XFXOrbitModule::OUT_L_OUTPUT);
		addOut(267.5f, 322, XFXOrbitModule::OUT_R_OUTPUT);

		ChainDisplay* chain = new ChainDisplay();
		chain->module = module;
		chain->box.pos = Vec(kChainBoxX, kChainBoxY);
		chain->box.size = Vec(kChainBoxW, kChainBoxH);
		addChild(chain);

		for (int i = 0; i < knobCount; i++)
			knobs[i]->visible = knobTab[i] == initialTab;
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
		if (mod) mod->refreshCvPorts();
		applyTab(mod ? mod->tab : 6);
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
		static const struct { int first; int count; const char* name; } groups[] = {
			{XFXOrbitModule::COMP_INPUT, 8, "Compressor"},
			{XFXOrbitModule::EQ_LOW_FREQ, 8, "EQ"},
			{XFXOrbitModule::CHORUS_DELAY, 6, "Chorus"},
			{XFXOrbitModule::PHASER_STAGES, 8, "Phaser"},
			{XFXOrbitModule::DIST_MODE1, 8, "Distortion"},
			{XFXOrbitModule::DEL_MODE, 9, "Delay"},
			{XFXOrbitModule::REV_MID, 8, "Reverb"},
		};
		for (int cv = 0; cv < 3; cv++) {
			menu->addChild(createSubmenuItem(string::f("CV %d assign", cv + 1),
				m->cvAssign[cv] < 0 ? "Off" : m->paramQuantities[m->cvAssign[cv]]->name,
				[=](Menu* sub) {
					sub->addChild(createMenuItem("Off", m->cvAssign[cv] < 0 ? "✓" : "", [=]() {
						m->cvAssign[cv] = -1;
						m->refreshCvPorts();
					}));
					for (int gi = 0; gi < 7; gi++) {
						int first = groups[gi].first;
						int count = groups[gi].count;
						std::string groupName = groups[gi].name;
						sub->addChild(createSubmenuItem(groupName, "", [=](Menu* fxMenu) {
							for (int n = 0; n < count; n++) {
								int p = first + n;
								std::string mark = m->cvAssign[cv] == p ? "✓" : "";
								std::string label = m->paramQuantities[p]->name;
								fxMenu->addChild(createMenuItem(label, mark, [=]() {
									m->cvAssign[cv] = p;
									m->refreshCvPorts();
								}));
							}
						}));
					}
				}));
		}
	}
};

Model* modelXFXOrbit = createModel<XFXOrbitModule, XFXOrbitWidget>("Blamsoft-XFXOrbit");

// Harness only. The plugin build leaves this unset so GCC 16 never compiles orbitCheckChain.
#ifdef ORBIT_SELF_TEST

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
	fails += orbitWidgetFail(std::fabs(w->box.size.x - 315.f) < 0.5f, "21 HP width");
	fails += orbitWidgetFail(std::fabs(w->box.size.y - 380.f) < 0.5f, "panel height");
	fails += orbitWidgetFail(w->shown == 6, "REV tab shown");
	int visible = 0;
	int visibleRev = 0;
	for (int i = 0; i < w->knobCount; i++) {
		if (!w->knobs[i]->visible) continue;
		visible++;
		if (w->knobTab[i] == 6) visibleRev++;
	}
	fails += orbitWidgetFail(visible == 8 && visibleRev == 8, "REV tab knobs visible");
	if (!preview && w->mod) {
		fails += orbitWidgetFail(w->mod->tab == 6, "init tab is REV");
		for (int i = 0; i < 7; i++) {
			fails += orbitWidgetFail(w->mod->order[i] == i, "legend chain order");
			fails += orbitWidgetFail(w->mod->enabled[i] == (i == 6 ? 1 : 0), "only REV enabled");
		}
	}
	return fails;
}

static bool orbitOrderIs(XFXOrbitModule* m, const int expect[7]) {
	if (!orbitSameInts(m->order, expect, 7)) return false;
	int live[7], en[7];
	m->loadChain(live, en);
	if (!orbitSameInts(live, expect, 7)) return false;
	if (!orbitSameInts(en, m->enabled, 7)) return false;
	bool seen[7] = {};
	for (int i = 0; i < 7; i++) {
		if (expect[i] < 0 || expect[i] > 6 || seen[expect[i]]) return false;
		seen[expect[i]] = true;
	}
	return true;
}

// Live reorder: the dragged effect steps through every slot the pointer enters, both directions.
int orbitCheckChain() {
	int fails = 0;
	XFXOrbitModule* m = new XFXOrbitModule;
	const int legend[7] = {0, 1, 2, 3, 4, 5, 6};
	fails += orbitWidgetFail(orbitOrderIs(m, legend), "default order");
	fails += orbitWidgetFail(m->tab == 6 && m->enabled[6] == 1 && m->enabled[0] == 0, "default only REV");

	// Drag COMP (effect 0) one slot at a time to the right, then back left.
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 1), "step to slot 1");
	const int s1[7] = {1, 0, 2, 3, 4, 5, 6};
	fails += orbitWidgetFail(orbitOrderIs(m, s1), "order after slot 1");
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 2), "step to slot 2");
	const int s2[7] = {1, 2, 0, 3, 4, 5, 6};
	fails += orbitWidgetFail(orbitOrderIs(m, s2), "order after slot 2");
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 3), "step to slot 3");
	const int s3[7] = {1, 2, 3, 0, 4, 5, 6};
	fails += orbitWidgetFail(orbitOrderIs(m, s3), "order after slot 3");
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 1), "step back to slot 1");
	fails += orbitWidgetFail(orbitOrderIs(m, s1), "order after reversing to slot 1");

	// A jump still walks the slots in between, and matches stepping one at a time.
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 4), "jump to slot 4");
	const int s4[7] = {1, 2, 3, 4, 0, 5, 6};
	fails += orbitWidgetFail(orbitOrderIs(m, s4), "order after jump to slot 4");
	m->setChainOrder(s1);
	m->dragEffectToSlot(0, 2);
	m->dragEffectToSlot(0, 3);
	m->dragEffectToSlot(0, 4);
	fails += orbitWidgetFail(orbitOrderIs(m, s4), "stepped path matches jump");

	// Outside the display clamps to the end slots.
	fails += orbitWidgetFail(m->dragEffectToSlot(0, 99), "clamp to last slot");
	const int s6[7] = {1, 2, 3, 4, 5, 6, 0};
	fails += orbitWidgetFail(orbitOrderIs(m, s6), "order at last slot");
	fails += orbitWidgetFail(m->dragEffectToSlot(0, -5), "clamp to first slot");
	fails += orbitWidgetFail(orbitOrderIs(m, legend), "order back at legend");
	fails += orbitWidgetFail(!m->dragEffectToSlot(0, 0), "same slot is not a move");

	// Bypass toggle does not reorder. DSP reads the published snapshot.
	int before = m->enabled[0];
	m->toggleEffect(0);
	fails += orbitWidgetFail(m->enabled[0] != before, "toggle bypass");
	fails += orbitWidgetFail(orbitOrderIs(m, legend), "toggle keeps order");
	m->applyChain();
	fails += orbitWidgetFail(m->props.fx_comp_slot == 0, "dsp comp slot");
	fails += orbitWidgetFail(m->props.fx_comp_enable == m->enabled[0], "dsp comp enable");
	fails += orbitWidgetFail(m->props.fx_reverb_slot == 6 && m->props.fx_reverb_enable == 1, "dsp reverb still on");
	m->dragEffectToSlot(0, 3);
	m->applyChain();
	fails += orbitWidgetFail(m->props.fx_comp_slot == 3, "dsp follows live reorder");
	fails += orbitWidgetFail(m->props.fx_eq_slot == 0, "dsp eq shifted");

	int snapped[7];
	for (int i = 0; i < 7; i++) snapped[i] = m->order[i];
	m->dragEffectToSlot(6, 0);
	m->setChainOrder(snapped);
	fails += orbitWidgetFail(orbitOrderIs(m, snapped), "undo restores the pre-drag order");

	// Initialize restores the fresh-module chain. A saved alpha patch still loads.
	m->tab = 1;
	m->enabled[0] = 1;
	m->onReset({});
	fails += orbitWidgetFail(m->tab == 6, "reset tab is REV");
	fails += orbitWidgetFail(orbitOrderIs(m, legend), "reset order");
	for (int i = 0; i < 7; i++)
		fails += orbitWidgetFail(m->enabled[i] == (i == 6 ? 1 : 0), "reset only REV");

	json_t* root = json_object();
	json_object_set_new(root, "tab", json_integer(2));
	json_t* oj = json_array();
	json_t* ej = json_array();
	const int saved[7] = {6, 5, 4, 3, 2, 1, 0};
	for (int i = 0; i < 7; i++) {
		json_array_append_new(oj, json_integer(saved[i]));
		json_array_append_new(ej, json_integer(1));
	}
	json_object_set_new(root, "order", oj);
	json_object_set_new(root, "enabled", ej);
	m->dataFromJson(root);
	json_decref(root);
	fails += orbitWidgetFail(m->tab == 2, "saved tab loads");
	fails += orbitWidgetFail(orbitOrderIs(m, saved), "saved order loads");
	bool allOn = true;
	for (int i = 0; i < 7; i++) if (!m->enabled[i]) allOn = false;
	fails += orbitWidgetFail(allOn, "saved enables load");

	m->cvAssign[0] = XFXOrbitModule::REV_MIX;
	m->refreshCvPorts();
	fails += orbitWidgetFail(m->inputInfos[XFXOrbitModule::CV1_INPUT]->description == "Reverb - Mix", "cv port description");
	fails += orbitWidgetFail(m->paramQuantities[XFXOrbitModule::COMP_MIX]->name == "Compressor - Mix", "mix names are prefixed");
	fails += orbitWidgetFail(m->paramQuantities[XFXOrbitModule::REV_MIX]->name == "Reverb - Mix", "reverb mix name");

	delete m;
	if (!fails) std::printf("chain reorder ok\n");
	return fails;
}

static int orbitExpectStr(const std::string& got, const char* expect, const char* msg) {
	if (got == expect) return 0;
	std::fprintf(stderr, "FAIL %s: got \"%s\" expected \"%s\"\n", msg, got.c_str(), expect);
	return 1;
}

// Rack's tooltip is "Name: <value><unit>". The value the user reads is the suffix.
static int orbitExpectEnding(const std::string& got, const char* suffix, const char* msg) {
	std::string tail = suffix;
	if (got.size() >= tail.size() && got.compare(got.size() - tail.size(), tail.size(), tail) == 0)
		return 0;
	std::fprintf(stderr, "FAIL %s: got \"%s\" expected to end with \"%s\"\n", msg, got.c_str(), suffix);
	return 1;
}

static bool orbitNear(const std::string& s, float expect) {
	char* end = NULL;
	float v = std::strtof(s.c_str(), &end);
	return end != s.c_str() && std::fabs(v - expect) < 0.05f;
}

// Synced divisions read as "3/8 div". Free delay times stay in ms and free rates stay in Hz.
int orbitCheckSyncDisplay() {
	int fails = 0;
	// ParamQuantity::setValue writes through the engine. A stand-in is enough for the text field.
	Context* previous = contextGet();
	Context ctx;
	unsigned char engineInternal[0x200] = {};
	struct EngineHead { void* internal; };
	EngineHead engineHead;
	engineHead.internal = engineInternal;
	ctx.engine = reinterpret_cast<engine::Engine*>(&engineHead);
	contextSet(&ctx);

	XFXOrbitModule* m = new XFXOrbitModule;
	auto* left = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::DEL_LEFT];
	auto* right = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::DEL_RIGHT];
	auto* dRate = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::DEL_MOD_RATE];
	auto* rRate = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::REV_MOD_RATE];
	auto* phaser = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::PHASER_RATE];
	auto* chorus = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::CHORUS_RATE];

	left->setDisplayValueString("250");
	fails += orbitExpectStr(left->getUnit(), " ms", "free left unit");
	fails += orbitWidgetFail(orbitNear(left->getDisplayValueString(), 250.f), "free left reads back in ms");
	fails += orbitWidgetFail(left->getString().find("div") == std::string::npos, "free left has no div");
	fails += orbitExpectEnding(left->getString(), "250 ms", "free left full string");

	right->setDisplayValueString("80");
	fails += orbitExpectStr(right->getUnit(), " ms", "free right unit");
	fails += orbitWidgetFail(orbitNear(right->getDisplayValueString(), 80.f), "free right reads back in ms");

	dRate->setDisplayValueString("4");
	fails += orbitExpectStr(dRate->getUnit(), " Hz", "free delay rate unit");
	fails += orbitWidgetFail(orbitNear(dRate->getDisplayValueString(), 4.f), "free delay rate reads back in Hz");

	rRate->setDisplayValueString("1.5");
	fails += orbitExpectStr(rRate->getUnit(), " Hz", "free reverb rate unit");
	fails += orbitWidgetFail(orbitNear(rRate->getDisplayValueString(), 1.5f), "free reverb rate reads back in Hz");

	chorus->setDisplayValueString("2");
	fails += orbitExpectStr(chorus->getUnit(), " Hz", "chorus rate stays in Hz");

	phaser->setDisplayValueString("0.5");
	fails += orbitExpectStr(phaser->getUnit(), " Hz", "free phaser unit");
	fails += orbitWidgetFail(orbitNear(phaser->getDisplayValueString(), 0.5f), "free phaser reads back in Hz");
	fails += orbitWidgetFail(phaser->getString().find("div") == std::string::npos, "free phaser has no div");
	fails += orbitExpectEnding(phaser->getString(), "0.5 Hz", "free phaser full string");
	phaser->setDisplayValueString("2");
	fails += orbitWidgetFail(orbitNear(phaser->getDisplayValueString(), 2.f), "typing a free phaser rate");

	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 1;

	left->setDisplayValueString("3/8");
	fails += orbitExpectStr(left->getDisplayValueString(), "3/8", "synced left division");
	fails += orbitExpectStr(left->getUnit(), " div", "synced left unit");
	fails += orbitExpectEnding(left->getString(), "3/8 div", "synced left full string");
	left->setDisplayValueString("1/8T div");
	fails += orbitExpectEnding(left->getString(), "1/8T div", "synced left typed with unit");
	fails += orbitWidgetFail(left->getString().find("ms") == std::string::npos, "synced left has no ms");

	right->setDisplayValueString("1/4");
	fails += orbitExpectEnding(right->getString(), "1/4 div", "synced right full string");

	dRate->setDisplayValueString("3/16");
	fails += orbitExpectEnding(dRate->getString(), "3/16 div", "synced delay rate");
	fails += orbitWidgetFail(dRate->getString().find("Hz") == std::string::npos, "synced delay rate has no Hz");

	rRate->setDisplayValueString("1/8");
	fails += orbitExpectEnding(rRate->getString(), "1/8 div", "synced reverb rate");

	fails += orbitExpectStr(chorus->getUnit(), " div", "chorus rate follows sync");
	fails += orbitExpectEnding(chorus->getString(), "1/8 div", "chorus rate division");

	phaser->setDisplayValueString("1/8");
	fails += orbitExpectStr(phaser->getDisplayValueString(), "1/8", "synced phaser division");
	fails += orbitExpectStr(phaser->getUnit(), " div", "synced phaser unit");
	fails += orbitExpectEnding(phaser->getString(), "1/8 div", "synced phaser full string");
	phaser->setDisplayValueString("1/8T div");
	fails += orbitExpectEnding(phaser->getString(), "1/8T div", "synced phaser typed with unit");
	phaser->setDisplayValueString("4/4");
	fails += orbitExpectEnding(phaser->getString(), "4/4 div", "synced phaser 4/4");

	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 0;
	phaser->setDisplayValueString("0.25");
	fails += orbitExpectStr(phaser->getUnit(), " Hz", "phaser returns to Hz");
	fails += orbitWidgetFail(orbitNear(phaser->getDisplayValueString(), 0.25f), "typing Hz after phaser sync");

	// An alpha patch stored the division index. Index 7 (4/4) becomes 0.5 Hz, its rate at 120 BPM.
	m->params[XFXOrbitModule::PHASER_RATE].setValue(7.f);
	json_t* legacy = json_object();
	m->dataFromJson(legacy);
	json_decref(legacy);
	fails += orbitWidgetFail(orbitNear(phaser->getDisplayValueString(), 0.5f), "legacy 4/4 index maps to 0.5 Hz");
	m->params[XFXOrbitModule::PHASER_RATE].setValue(0.2f);
	json_t* current = json_object();
	json_object_set_new(current, "phaserRateHz", json_true());
	m->dataFromJson(current);
	json_decref(current);
	fails += orbitWidgetFail(std::fabs(m->params[XFXOrbitModule::PHASER_RATE].getValue() - 0.2f) < 0.001f, "new phaser rate is not remapped");

	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 0;
	left->setDisplayValueString("120");
	fails += orbitExpectStr(left->getUnit(), " ms", "unsynced left unit");
	fails += orbitWidgetFail(orbitNear(left->getDisplayValueString(), 120.f), "typing ms after sync");
	dRate->setDisplayValueString("5");
	fails += orbitExpectStr(dRate->getUnit(), " Hz", "unsynced delay rate unit");
	fails += orbitWidgetFail(orbitNear(dRate->getDisplayValueString(), 5.f), "typing Hz after sync");

	for (int i = 0; i < 3; i++) {
		float v = m->params[XFXOrbitModule::CV_ATTEN1 + i].getValue();
		fails += orbitWidgetFail(std::fabs(v) < 1e-5f, "new cv trim is centered");
		fails += orbitWidgetFail(std::fabs(m->paramQuantities[XFXOrbitModule::CV_ATTEN1 + i]->getDisplayValue()) < 0.05f, "new cv trim displays 0%");
	}
	// A saved +100% trim is the raw value 1. Loading must not rewrite it.
	m->params[XFXOrbitModule::CV_ATTEN1].setValue(1.f);
	json_t* keepTrim = json_object();
	json_object_set_new(keepTrim, "phaserRateHz", json_true());
	m->dataFromJson(keepTrim);
	json_decref(keepTrim);
	fails += orbitWidgetFail(std::fabs(m->params[XFXOrbitModule::CV_ATTEN1].getValue() - 1.f) < 1e-5f, "saved cv trim stays +100%");
	m->onReset({});
	fails += orbitWidgetFail(std::fabs(m->params[XFXOrbitModule::CV_ATTEN1].getValue()) < 1e-5f, "initialize centers cv trim");

	ctx.engine = NULL;
	contextSet(previous);
	delete m;
	if (!fails) std::printf("sync display ok\n");
	return fails;
}

// CV on phaser rate, and on delay/reverb mod rate while synced, offsets the 0–1 knob then quantizes or maps to Hz.
int orbitCheckRateCv() {
	int fails = 0;
	XFXOrbitModule* m = new XFXOrbitModule;
	m->params[XFXOrbitModule::CV_ATTEN1].setValue(1.f);
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 1;
	m->inputs[XFXOrbitModule::CV1_INPUT].setVoltage(5.f); // +0.5 at full trim

	m->cvAssign[0] = XFXOrbitModule::PHASER_RATE;
	m->params[XFXOrbitModule::PHASER_RATE].setValue(0.f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_phaser_free == 1, "phaser free while unsynced");
	float expectHz = 0.01f * std::pow(10.f, 3.f * 0.5f);
	fails += orbitWidgetFail(std::fabs(m->props.fx_phaser_rate_hz - expectHz) < 1e-4f, "phaser free CV offsets the log curve");
	m->params[XFXOrbitModule::PHASER_RATE].setValue(1.f);
	m->pullParams();
	fails += orbitWidgetFail(std::fabs(m->props.fx_phaser_rate_hz - 10.f) < 1e-4f, "phaser free CV clamps at 10 Hz");
	m->params[XFXOrbitModule::CV_ATTEN1].setValue(-1.f);
	m->params[XFXOrbitModule::PHASER_RATE].setValue(0.2f);
	m->pullParams();
	fails += orbitWidgetFail(std::fabs(m->props.fx_phaser_rate_hz - 0.01f) < 1e-4f, "phaser free CV clamps at 0.01 Hz");

	m->params[XFXOrbitModule::CV_ATTEN1].setValue(1.f);
	m->params[XFXOrbitModule::PHASER_RATE].setValue(0.f);
	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 1;
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_phaser_free == 0, "phaser synced");
	fails += orbitWidgetFail(m->props.fx_phaser_rate == (int)std::round(0.5f * 21.f), "phaser synced CV quantizes");
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 0;
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_phaser_rate == 0, "phaser synced knob alone");

	m->cvAssign[0] = XFXOrbitModule::DEL_MOD_RATE;
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 1;
	m->params[XFXOrbitModule::DEL_MOD_RATE].setValue(0.f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_delay_mod_rate_div == 7, "delay mod rate synced CV quantizes");
	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 0;
	m->pullParams();
	fails += orbitWidgetFail(std::fabs(m->props.fx_delay_mod_rate_with_mod - 0.5f) < 1e-4f, "delay mod rate free CV offsets");

	m->cvAssign[0] = XFXOrbitModule::REV_MOD_RATE;
	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 1;
	m->params[XFXOrbitModule::REV_MOD_RATE].setValue(0.f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_reverb_mod_rate_div == 7, "reverb mod rate synced CV quantizes");
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 0;
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_reverb_mod_rate_div == 0, "reverb mod rate synced knob alone");

	delete m;
	if (!fails) std::printf("rate cv ok\n");
	return fails;
}

// A SYNC cable is the only switch: patched means divisions, unpatched means Hz.
int orbitCheckClockChoice() {
	int fails = 0;
	XFXOrbitModule* m = new XFXOrbitModule;
	auto* chorus = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::CHORUS_RATE];
	m->params[XFXOrbitModule::CHORUS_RATE].setValue(0.5f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_chorus_sync == 0, "chorus is free with no clock");
	fails += orbitWidgetFail(chorus->getUnit() == " Hz", "chorus readout is Hz");

	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 1;
	m->params[XFXOrbitModule::CHORUS_RATE].setValue(0.f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_chorus_sync == 1, "chorus syncs with the clock");
	fails += orbitWidgetFail(m->props.fx_chorus_rate_div == 0, "chorus division at knob zero");
	fails += orbitWidgetFail(chorus->getUnit() == " div", "chorus readout is a division");

	m->cvAssign[0] = XFXOrbitModule::CHORUS_RATE;
	m->params[XFXOrbitModule::CV_ATTEN1].setValue(1.f);
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 1;
	m->inputs[XFXOrbitModule::CV1_INPUT].setVoltage(5.f);
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_chorus_rate_div == 7, "chorus CV quantizes while synced");

	m->inputs[XFXOrbitModule::SYNC_INPUT].channels = 0;
	m->pullParams();
	fails += orbitWidgetFail(m->props.fx_chorus_sync == 0, "unplugging SYNC returns chorus to free");
	fails += orbitWidgetFail(std::fabs(m->props.fx_chorus_rate - 0.5f) < 1e-4f, "free chorus keeps the CV offset");
	fails += orbitWidgetFail(chorus->getUnit() == " Hz", "unplugged chorus readout is Hz");

	ChainDisplay* chain = new ChainDisplay;
	chain->box.size = Vec(283, 22);
	float slotW = (283.f - 6.f * kChainGap) / 7.f;
	float pitch = slotW + kChainGap;
	for (int i = 0; i < 7; i++) {
		float center = (float)i * pitch + slotW * 0.5f;
		fails += orbitWidgetFail(chain->slotAt(center) == i, "chain slot hit matches the drawn pill");
	}
	std::string tip = chain->tipFor(4.f * pitch + slotW * 0.5f);
	fails += orbitWidgetFail(tip == "Distortion: click to bypass, drag to reorder", "chain hover tip");
	delete chain;

	delete m;
	if (!fails) std::printf("clock choice ok\n");
	return fails;
}

// Delay feedback is still a 0..1 knob. Old patches stored percent/95. New ones store percent/110.
int orbitCheckDelayFeedback() {
	int fails = 0;
	Context* previous = contextGet();
	Context ctx;
	unsigned char engineInternal[0x200] = {};
	struct EngineHead { void* internal; };
	EngineHead engineHead;
	engineHead.internal = engineInternal;
	ctx.engine = reinterpret_cast<engine::Engine*>(&engineHead);
	contextSet(&ctx);

	XFXOrbitModule* m = new XFXOrbitModule;
	auto* q = (XFXOrbitModule::OrbitQuantity*)m->paramQuantities[XFXOrbitModule::DEL_FEEDBACK];
	fails += orbitWidgetFail(std::fabs(q->getDisplayValue() - 39.f) < 0.05f, "fresh feedback is 39%");
	fails += orbitWidgetFail(std::fabs(q->getDisplayValue() - 110.f * m->params[XFXOrbitModule::DEL_FEEDBACK].getValue()) < 0.001f, "feedback display is percent of 110");

	// A knob saved at 60% on the old 95% scale.
	m->params[XFXOrbitModule::DEL_FEEDBACK].setValue(60.f / 95.f);
	json_t* legacy = json_object();
	m->dataFromJson(legacy);
	json_decref(legacy);
	fails += orbitWidgetFail(std::fabs(q->getDisplayValue() - 60.f) < 0.05f, "legacy 60% stays 60%");
	fails += orbitWidgetFail(std::fabs(m->params[XFXOrbitModule::DEL_FEEDBACK].getValue() - 60.f / 110.f) < 1e-4f, "legacy 60% lands on the 110 scale");

	// A new save at 60% (already percent/110) must not be scaled again.
	m->params[XFXOrbitModule::DEL_FEEDBACK].setValue(60.f / 110.f);
	json_t* current = json_object();
	json_object_set_new(current, "delayFeedback110", json_true());
	m->dataFromJson(current);
	json_decref(current);
	fails += orbitWidgetFail(std::fabs(q->getDisplayValue() - 60.f) < 0.05f, "new 60% stays 60%");

	m->params[XFXOrbitModule::DEL_FEEDBACK].setValue(1.f);
	fails += orbitWidgetFail(std::fabs(q->getDisplayValue() - 110.f) < 0.05f, "full knob is 110%");
	json_t* saved = m->dataToJson();
	fails += orbitWidgetFail(json_is_true(json_object_get(saved, "delayFeedback110")), "saves mark the 110 scale");
	json_decref(saved);

	ctx.engine = NULL;
	contextSet(previous);
	delete m;
	if (!fails) std::printf("delay feedback scale ok\n");
	return fails;
}

// Widest names are 2.6 em. Assume macOS draws them 15% wider, and keep 5 px clear of each side of the outline.
int orbitCheckChainFont() {
	const float s = kChainFontPx;
	const float slotW = (kChainBoxW - 6.f * kChainGap) / 7.f;
	const float slotH = kChainBoxH - 2.f * kChainPad;
	const float radius = slotH * kChainRadius;
	const float halfInk = 0.38f * s;
	const float textW = 2.6f * s * 1.15f;
	const float margin = (slotW - textW) * 0.5f;
	int fails = 0;
	fails += orbitWidgetFail(halfInk < radius, "chain glyphs shorter than the capsule");
	fails += orbitWidgetFail(margin >= 5.f, "widest chain name has 5 px of side margin");
	if (fails)
		std::fprintf(stderr, "chain font %.1f px, widened text %.2f, margin %.2f\n", s, textW, margin);
	else
		std::printf("chain font %.0f px ok (widened text %.1f, margin %.1f)\n", s, textW, margin);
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

int orbitCheckPolyInputs() {
	int fails = 0;
	XFXOrbitModule* m = new XFXOrbitModule;
	for (int i = 0; i < 7; i++) m->enabled[i] = 0;
	m->publishChain();
	m->inputs[XFXOrbitModule::IN_L_INPUT].channels = 4;
	for (int c = 0; c < 4; c++) m->inputs[XFXOrbitModule::IN_L_INPUT].setVoltage(1.f, c);
	m->inputs[XFXOrbitModule::IN_R_INPUT].channels = 2;
	m->inputs[XFXOrbitModule::IN_R_INPUT].setVoltage(0.5f, 0);
	m->inputs[XFXOrbitModule::IN_R_INPUT].setVoltage(0.5f, 1);
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	for (int i = 0; i < 8000; i++) m->process(args);
	float outL = m->outputs[XFXOrbitModule::OUT_L_OUTPUT].getVoltage();
	float outR = m->outputs[XFXOrbitModule::OUT_R_OUTPUT].getVoltage();
	fails += orbitWidgetFail(std::fabs(outL - 4.f) < 1e-3f, "poly left sums to 4 V");
	fails += orbitWidgetFail(std::fabs(outR - 1.f) < 1e-3f, "poly right sums to 1 V");

	m->inputs[XFXOrbitModule::IN_L_INPUT].channels = 1;
	m->inputs[XFXOrbitModule::IN_L_INPUT].setVoltage(1.f, 0);
	m->process(args);
	fails += orbitWidgetFail(std::fabs(m->outputs[XFXOrbitModule::OUT_L_OUTPUT].getVoltage() - 1.f) < 1e-3f, "mono left stays 1 V");

	m->cvAssign[0] = XFXOrbitModule::CHORUS_MIX;
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 3;
	for (int c = 0; c < 3; c++) m->inputs[XFXOrbitModule::CV1_INPUT].setVoltage(1.f, c);
	m->params[XFXOrbitModule::CV_ATTEN1].setValue(1.f);
	m->params[XFXOrbitModule::CHORUS_MIX].setValue(0.f);
	m->pullParams();
	fails += orbitWidgetFail(std::fabs(m->props.fx_chorus_mix - 0.3f) < 1e-4f, "three CV volts sum");
	m->inputs[XFXOrbitModule::CV1_INPUT].channels = 1;
	m->inputs[XFXOrbitModule::CV1_INPUT].setVoltage(1.f, 0);
	m->pullParams();
	fails += orbitWidgetFail(std::fabs(m->props.fx_chorus_mix - 0.1f) < 1e-4f, "one CV volt is unchanged");

	for (int i = 0; i < 7; i++) m->enabled[i] = 0;
	m->enabled[0] = 1;
	m->publishChain();
	m->inputs[XFXOrbitModule::IN_L_INPUT].channels = 1;
	m->inputs[XFXOrbitModule::IN_L_INPUT].setVoltage(1.f, 0);
	m->inputs[XFXOrbitModule::SIDE_INPUT].channels = 2;
	m->inputs[XFXOrbitModule::SIDE_INPUT].setVoltage(1.f, 0);
	m->inputs[XFXOrbitModule::SIDE_INPUT].setVoltage(1.f, 1);
	bool finite = true;
	for (int i = 0; i < 200; i++) {
		m->process(args);
		float l = m->outputs[XFXOrbitModule::OUT_L_OUTPUT].getVoltage();
		float r = m->outputs[XFXOrbitModule::OUT_R_OUTPUT].getVoltage();
		if (!std::isfinite(l) || !std::isfinite(r)) finite = false;
	}
	fails += orbitWidgetFail(finite, "poly sidechain stays finite");

	delete m;
	if (!fails) std::printf("poly inputs ok\n");
	return fails;
}

int orbitCheckPlayPos() {
	int fails = 0;
	INTERNAL_SAMPLE_RATE = 48000;
	XFXOrbitModule* m = new XFXOrbitModule;
	for (int i = 0; i < 7; i++) m->enabled[i] = 0;
	m->publishChain();
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	double prev = 0.0;
	int wraps = 0;
	const int n = 130 * 48000;
	for (int i = 0; i < n; i++) {
		m->process(args);
		double p = m->props.play_pos;
		if (p + 1.0 < prev) wraps++;
		prev = p;
	}
	double beats = m->props.play_pos / 15360.0 + wraps * 256.0;
	delete m;
	fails += orbitWidgetFail(wraps == 1, "play_pos wraps once in 130 s");
	fails += orbitWidgetFail(std::fabs(beats - 260.0) < 1e-3, "play_pos matches elapsed beats");
	if (!fails) std::printf("play_pos ok (%.6f beats, %d wrap)\n", beats, wraps);
	else std::printf("play_pos beats %.6f wraps %d\n", beats, wraps);
	return fails;
}

#endif // ORBIT_SELF_TEST
