#pragma once
#include <math.h>
// Playback voices for XFX Sampler.
// Channel count and per-channel state follow Blamsoft-XFXWave (pitch channels,
// NUM_CHANNELS 16, one oscillator per channel) and Blamsoft-XFXF35 (one filter
// per channel, per-channel CV with a channel-0 fallback). The looper is shared.
// Key zones are sampler-only: each zone is a key range, a velocity range, a
// root note, and a pitch-tracking flag.

#include "sampler_pages.h"

static const int kSamplerVoices = 16;
static const int kSamplerZones = 16;
static const int kSamplerGrains = 16;
static const int kStretchFrame = 2048;
static const int kStretchHop = 1024;
static const int kBlurSize = 512;
static const int kTargetRedo = 64;
static const int kTargetDivide = 65;
static const int kTargetPhasor = 66;
static const int kTargetVelocity = 67;

class resample_t;
class circular_buffer_t;
struct SamplerSimd4;

struct SamplerZone {
	int enabled;
	int keyLo;
	int keyHi;
	float velLo;
	float velHi;
	int root;
	int track;
	// Optional second velocity layer. Disabled when layerLo > layerHi.
	float layerLo;
	float layerHi;
	float layerGain;
};

struct SamplerVoice {
	double phase;
	double readPos;
	int readValid;
	int zone;
	float level;
	double analysis;
	double stretchOrigin;
	double stretchPrevOrigin;
	int stretchAge;
	// 0 until the first analysis frame of this note exists. The overlap then
	// has a real previous frame to fade from.
	int stretchHasPrev;
	int stretchDry;
	int stretchFrame;
	int stretchHop;
	// 1 when stretchHop came from an integer cycle of a measured period.
	// The WSOLA default and the one-shot fallback must not be used as a splice.
	int stretchHopExact;
	// Samples to wait before the first RESAMPLE fill, so voices do not
	// all prime the resampler on the same sample.
	int stretchPhase;
	int stretchWait;
	double stretchPeriod;
	int stretchPeriodHold;
	double resampleCursor;
	double resampleEmitted;
	// One-shot catch-up crossfade. 0 when idle.
	int resampleFadeLeft;
	int resampleFadeLen;
	double resampleFadeJump;
	// 0 scalar resampler, 1 shared 4-lane filter. A change re-primes.
	int resampleLane;
	int loopSeam;
	int loopFadeN;
	int loopLaw;
	float loopSlip;
	int seek;
	float stretchL[kStretchFrame];
	float stretchR[kStretchFrame];
	float prevL[kStretchFrame];
	float prevR[kStretchFrame];
	uint32_t rng;
	int grainTimer;
	double grainScanPos;
	double grainPos[kSamplerGrains];
	float grainInc[kSamplerGrains];
	int grainAge[kSamplerGrains];
	int grainLen[kSamplerGrains];
	float grainPan[kSamplerGrains];
	float blurL[kBlurSize];
	float blurR[kBlurSize];
	float blurMagL[kBlurSize];
	float blurMagR[kBlurSize];
	float blurMixL[kBlurSize];
	float blurMixR[kBlurSize];
	int blurFill;
	int blurHop;
	int blurReady;
	float blurDryE;
	float blurWetE;
	// Sampler play state. 0 idle, 1 attack, 2 sustain, 3 release.
	// Mono Loop ignores these. Polyphonic Loop uses release so a gate drop fades.
	int envStage;
	float env;
	int gateWas;
	int tailLeft;
	float tailL;
	float tailR;
	float lastL;
	float lastR;
	double played;
	int endTrig;
	int ratioNote;
	float ratioPitch;
	int ratioRoot;
	float cachedRatio;
	float noteVel;
	SamplerVoice() : phase(0.0), zone(-1), level(1.f), analysis(0.0), stretchAge(0), rng(1), grainTimer(0), blurFill(0), blurHop(0) {
		reset();
	}
	void reset() {
		phase = 0.0;
		readPos = 0.0;
		readValid = 0;
		zone = -1;
		level = 1.f;
		analysis = 0.0;
		stretchOrigin = 0.0;
		stretchPrevOrigin = 0.0;
		stretchAge = 0;
		stretchHasPrev = 0;
		stretchDry = 1;
		stretchFrame = 1024;
		stretchHop = 512;
		stretchHopExact = 0;
		stretchPhase = 0;
		stretchWait = 0;
		stretchPeriod = 0.0;
		stretchPeriodHold = 0;
		resampleCursor = 0.0;
		resampleEmitted = 0.0;
		resampleFadeLeft = 0;
		resampleFadeLen = 0;
		resampleFadeJump = 0.0;
		resampleLane = 0;
		loopSeam = 0;
		loopFadeN = 0;
		loopLaw = 0;
		loopSlip = 0.f;
		seek = 0;
		grainTimer = 0;
		grainScanPos = 0.0;
		blurFill = 0;
		blurHop = 0;
		blurReady = 0;
		blurDryE = 0.f;
		blurWetE = 0.f;
		envStage = 0;
		env = 0.f;
		gateWas = 0;
		tailLeft = 0;
		tailL = 0.f;
		tailR = 0.f;
		lastL = 0.f;
		lastR = 0.f;
		played = 0.0;
		endTrig = 0;
		ratioNote = -999;
		ratioPitch = 0.f;
		ratioRoot = -999;
		cachedRatio = 1.f;
		noteVel = 10.f;
		if (rng == 0)
			rng = 1;
		for (int i = 0; i < kStretchFrame; i++) {
			stretchL[i] = 0.f;
			stretchR[i] = 0.f;
			prevL[i] = 0.f;
			prevR[i] = 0.f;
		}
		for (int i = 0; i < kSamplerGrains; i++) {
			grainPos[i] = 0.0;
			grainInc[i] = 1.f;
			grainAge[i] = 0;
			grainLen[i] = 0;
			grainPan[i] = 0.5f;
		}
		for (int i = 0; i < kBlurSize; i++) {
			blurL[i] = 0.f;
			blurR[i] = 0.f;
			blurMagL[i] = 0.f;
			blurMagR[i] = 0.f;
			blurMixL[i] = 0.f;
			blurMixR[i] = 0.f;
		}
	}
};

struct SamplerRender {
	int engine;
	float timeRate;
	float pitchRatio;
	float blur;
	float grainSize;
	float grainDensity;
	float grainPosition;
	float grainSpray;
	float grainScan;
	float grainShape;
	float grainDetune;
	float grainSpread;
	int holdPhase;
	int interp;
	int loopFade;
	float sampleRate;
	// RESAMPLE only. Null for the other engines. The two circular buffers are
	// scratch for one voice at a time; voices are rendered in series.
	resample_t* pitchShift;
	circular_buffer_t* shiftIn;
	circular_buffer_t* shiftOut;
	// Shared source period for every voice on this buffer. One voice measures it.
	double* periodCache;
	// Two stereo voices, lanes 0-1 and 2-3. Null keeps the scalar resampler.
	SamplerSimd4* simd4;
	SamplerRender()
		: engine(0), timeRate(1.f), pitchRatio(1.f), blur(0.f), grainSize(0.f), grainDensity(0.f),
		grainPosition(0.f), grainSpray(0.f), grainScan(1.f), grainShape(0.f), grainDetune(0.f),
		grainSpread(0.f), holdPhase(0), interp(0), loopFade(0), sampleRate(48000.f),
		pitchShift(NULL), shiftIn(NULL), shiftOut(NULL), periodCache(NULL), simd4(NULL) {}
};

// XFX Wave uses the pitch-input channel count, and 1 when that input is empty.
// XFX F-35 uses the widest connected input. Playback uses the wider of V/OCT
// and the PLAY gate, then the same floor of 1 and cap of 16.
inline int samplerVoiceCount(int pitchChannels, int gateChannels) {
	int n = pitchChannels > gateChannels ? pitchChannels : gateChannels;
	if (n < 1)
		n = 1;
	if (n > kSamplerVoices)
		n = kSamplerVoices;
	return n;
}

// XFX Wave: midi = 60 + 12 * pitch volts. 0 V is MIDI 60, the unity pitch.
inline int samplerNote(float volts) {
	// Truncating toward zero made -1 V land on 47 instead of 48.
	int note = (int)floorf(60.f + 12.f * volts + 0.5f);
	if (note < 0)
		note = 0;
	if (note > 127)
		note = 127;
	return note;
}

// First matching zone, or -1. A disabled zone list (count 0) is handled by the caller.
inline int samplerMatchZone(const SamplerZone* zones, int count, int note, float vel) {
	for (int i = 0; i < count; i++) {
		if (!zones[i].enabled)
			continue;
		if (note < zones[i].keyLo || note > zones[i].keyHi)
			continue;
		if (vel < zones[i].velLo || vel > zones[i].velHi)
			continue;
		return i;
	}
	return -1;
}

// Pitch ratio relative to the zone root. Tracking off holds the root.
inline float samplerPitchRatio(const SamplerZone& zone, int note) {
	float semis = zone.track ? (float)(note - zone.root) : 0.f;
	// 2^(n/12) without a per-sample std::pow: the caller uses this once per control tick.
	return powf(2.f, semis / 12.f);
}

inline float samplerZoneGain(const SamplerZone& zone, float vel) {
	if (zone.layerLo <= zone.layerHi && vel >= zone.layerLo && vel <= zone.layerHi)
		return zone.layerGain;
	return 1.f;
}

// Place every read head at the start of this play. Reverse starts on the last
// sample of the window so the first read is the end of the slice.
void samplerVoiceSeek(SamplerVoice& voice, int length, int reverse, int grainPhase);

// One voice. Engine 0 is tape, 1 is resample, 2 is stretch, 3 is grain.
// BLUR is applied after the engine and is a straight copy when the amount is 0.
void samplerVoiceRender(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR);

// Two RESAMPLE voices through one 4-lane filter when their ratios match.
// Falls back to two scalar renders when the SIMD resampler is absent or the
// ratios differ.
void samplerVoiceRenderPair(SamplerVoice& a, SamplerVoice& b, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& ra, const SamplerRender& rb, float& aL, float& aR, float& bL, float& bR);
