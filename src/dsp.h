#pragma once
#include "types.h"
#include <math.h>

#define BATCH_SIZE 64
#define NUM_VOICES 1
#define KNOB_AT_ZERO 2e-3f
#ifndef PI
#define PI 3.14159265358979323846f
#endif
#define my_fabs(a) (((a) < 0) ? -(a) : (a))
#define my_floor(a) (((a) < 0) ? ((int)(a) - 1) : ((int)(a)))

// One-pole highpass, about 8 Hz at 48 kHz. Two floats of state, no allocation.
inline float dcBlock(float x, float& x1, float& y1, float sr) {
	if (!(sr > 1.f)) sr = 48000.f;
	float R = 1.f - (50.26548246f / sr);
	if (R < 0.f) R = 0.f;
	else if (R > 0.9999f) R = 0.9999f;
	float y = x - x1 + R * y1;
	x1 = x;
	y1 = y;
	return y;
}

// s = 1 leaves the pair alone. s = 0 is mono. Coefficients are constant-power
// (a^2 + b^2 = 1): an uncorrelated pair keeps its level, and a correlated pair
// (L = R) is unity at full width. gain is unused and kept so callers stay stable.
inline void stereoSpread(float s, float& l, float& r, float& gain) {
	(void)gain;
	if (s < 0.f) s = 0.f;
	else if (s > 1.f) s = 1.f;
	float theta = (1.f - s) * 0.78539816339f;
	float a = cosf(theta);
	float b = sinf(theta);
	float inL = l;
	float inR = r;
	l = a * inL + b * inR;
	r = a * inR + b * inL;
}

class my_rand_t {
private:
	int waveform;
public:
	my_rand_t(void) { waveform = 0; }
	inline void seed(int seed) { waveform = 1234567 * seed * seed * seed; }
	inline void reset(void) { waveform = 0; }
	inline TJBox_Float32 tick(void) {
		waveform += 12345;
		waveform *= 1103515245;
		return 0.5f + 0.5f * waveform / 2147483647.0f;
	}
};

// Filter mode ids referenced by vcf.cpp. Only the one-pole helpers are used by XFX Chain.
#define FILTER1_TYPE_BYPASS 0
#define FILTER1_TYPE_SALLEN_KEY_LOWPASS_12 1
#define FILTER1_TYPE_SALLEN_KEY_HIGHPASS_6 2
#define FILTER1_TYPE_STATE_VARIABLE_LOWPASS_12 3
#define FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24 4
#define FILTER1_TYPE_STATE_VARIABLE_BANDPASS_6 5
#define FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12 6
#define FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_12 7
#define FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_24 8
#define FILTER1_TYPE_LADDER_LOWPASS_6 9
#define FILTER1_TYPE_LADDER_LOWPASS_12 10
#define FILTER1_TYPE_LADDER_LOWPASS_18 11
#define FILTER1_TYPE_LADDER_LOWPASS_24 12
#define FILTER1_TYPE_LADDER_BANDPASS_6 13
#define FILTER1_TYPE_LADDER_BANDPASS_12 14
#define FILTER1_TYPE_LADDER_HIGHPASS_6 15
#define FILTER1_TYPE_LADDER_HIGHPASS_12 16
#define FILTER1_TYPE_LADDER_HIGHPASS_18 17
#define FILTER1_TYPE_LADDER_HIGHPASS_24 18
#define FILTER1_TYPE_LADDER_HIGHPASS_12_LOWPASS_6 19
#define FILTER1_TYPE_LADDER_HIGHPASS_18_LOWPASS_6 20
#define FILTER1_TYPE_LADDER_NOTCH 21
#define FILTER1_TYPE_LADDER_NOTCH_LOWPASS_6 22
#define FILTER1_TYPE_LADDER_PHASE 23
#define FILTER1_TYPE_LADDER_PHASE_LOWPASS_6 24
#define FILTER1_TYPE_DUAL_RESONATOR_1 25
#define FILTER1_TYPE_DUAL_RESONATOR_2 26
#define FILTER1_TYPE_DUAL_RESONATOR_3 27
#define FILTER1_TYPE_COMB_PLUS 28
#define FILTER1_TYPE_COMB_MINUS 29
#define FILTER1_TYPE_STATE_VARIABLE_PEAK_12 30
#define FILTER1_TYPE_STATE_VARIABLE_PEAK_24 31
#define FILTER1_TYPE_AM 32

// Host sample rate, capped by the module (the Expanse reverb buffers are
// sized for rates up to 48 kHz). Defined in sample_rate.cpp.
extern int INTERNAL_SAMPLE_RATE;

inline TJBox_Float32 clip(TJBox_Float32 num) {
	if (num < 0.f) return 0.f;
	if (num > 1.f) return 1.f;
	return num;
}

inline TJBox_Float32 clip_bi(TJBox_Float32 num) {
	if (num < -1.f) return -1.f;
	if (num > 1.f) return 1.f;
	return num;
}

// code.google.com/p/fastapprox — same approximation the Expanse sources use.
static inline float fastpow2(float p) {
	float offset = (p < 0) ? 1.0f : 0.0f;
	float clipp = (p < -126) ? -126.0f : p;
	int w = (int)clipp;
	float z = clipp - w + offset;
	union { unsigned int i; float f; } v = { (unsigned int)((1 << 23) * (clipp + 121.2740575f + 27.7280233f / (4.84252568f - z) - 1.49012907f * z)) };
	return v.f;
}

// Highest bilinear cutoff, as a fraction of the sample rate. pi*0.46 is about
// 1.445 rad, 0.126 rad under pi/2, so tan stays finite and positive in the
// one-pole, biquad, and tan-table paths. Past pi/2 the table (which continues
// to 2 rad) goes negative and the recursion diverges.
static const float kMaxCutoffRatio = 0.46f;

// A failed comparison also rejects NaN, so this does not need a bit test.
inline float xfxCutoffHz(float freq, float sampleRate) {
	if (!(sampleRate > 1.f)) sampleRate = 48000.f;
	if (!(freq > 1.f)) freq = 1.f;
	float limit = kMaxCutoffRatio * sampleRate;
	if (freq > limit) freq = limit;
	return freq;
}

// One-pole mix coefficient. samplesAt44100 is the time constant in samples
// at 44.1 kHz, so the same control still moves in seconds at any rate.
inline float xfxSmooth(float samplesAt44100, float sampleRate) {
	if (!(sampleRate > 1.f)) sampleRate = 48000.f;
	if (!(samplesAt44100 > 1.f)) samplesAt44100 = 1.f;
	float tau = samplesAt44100 * sampleRate / 44100.f;
	if (!(tau > 1.f)) tau = 1.f;
	float a = 1.f - expf(-1.f / tau);
	if (!(a > 0.f)) a = 0.f;
	else if (a > 1.f) a = 1.f;
	return a;
}

// Wrap a phase accumulator. A zero rate or sample rate cannot poison it.
inline float xfxAdvancePhase(float phase, float freq, float sampleRate) {
	if (!(sampleRate > 1.f)) sampleRate = 1.f;
	if (!(freq > -1.0e8f) || !(freq < 1.0e8f)) freq = 0.f;
	phase += freq / sampleRate;
	phase -= floorf(phase);
	if (!(phase >= 0.f) || !(phase < 1.f)) return 0.f;
	return phase;
}

// Expanse delay_time(). `tempo` is BPM. The return value is seconds.
inline TJBox_Float32 delay_time(TJBox_Float32 tempo, int setting) {
	if (!(tempo > 1e-3f)) tempo = 1e-3f;
	TJBox_Float32 freq = tempo / 60.f / 4.f;
	switch (setting) {
		case 0: freq /= 4.0f / 4; break;
		case 1: freq /= 3.0f / 4; break;
		case 2: freq /= 1.0f / 2; break;
		case 3: freq /= 3.0f / 8; break;
		case 4: freq /= 1.0f / 4; break;
		case 5: freq /= 3.0f / 16; break;
		case 6: freq /= 1.0f / 6; break;
		case 7: freq /= 1.0f / 8; break;
		case 8: freq /= 3.0f / 32; break;
		case 9: freq /= 1.0f / 12; break;
		case 10: freq /= 1.0f / 16; break;
		case 11: freq /= 1.0f / 24; break;
		case 12: freq /= 1.0f / 32; break;
		case 13: freq /= 1.0f / 64; break;
		case 14: freq /= 1.0f / 128; break;
		case 15: freq = 1.0f / 0.0121f; break;
		case 16: freq = 1.0f / 0.0080f; break;
		case 17: freq = 1.0f / 0.0064f; break;
		default: break;
	}
	if (!(freq > 1e-6f)) freq = 1e-6f;
	return 1.0f / freq;
}
