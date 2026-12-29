#include "sampler_voice.h"
#include "types.h"
#include "simd.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static const float kPi = 3.14159265358979323846f;

#ifdef SAMPLER_SELF_TEST
static int gAlignFullSearch = 0;
double gStretchSearchSec = 0.0;
double gStretchReadSec = 0.0;
double gStretchOlaSec = 0.0;
int gStretchHops = 0;
static double stretchNow() {
	struct timespec ts;
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
#endif

// Hann, overlap-add, and FFT twiddles. The twiddles are the same running
// product the radix loop used to form, stored once.
struct SamplerTrig {
	float hann[kBlurSize];
	float ola1024[1024];
	float ola2048[2048];
	float reNeg[9][256];
	float imNeg[9][256];
	float rePos[9][256];
	float imPos[9][256];
	SamplerTrig() {
		for (int i = 0; i < kBlurSize; i++)
			hann[i] = 0.5f - 0.5f * cosf(2.f * kPi * (float)i / (float)(kBlurSize - 1));
		for (int i = 0; i < 1024; i++)
			ola1024[i] = 0.5f - 0.5f * cosf(2.f * kPi * (float)i / 1024.f);
		for (int i = 0; i < 2048; i++)
			ola2048[i] = 0.5f - 0.5f * cosf(2.f * kPi * (float)i / 2048.f);
		for (int sign = -1; sign <= 1; sign += 2) {
			int stage = 0;
			for (int len = 2; len <= kBlurSize; len <<= 1, stage++) {
				float ang = (float)sign * 2.f * kPi / (float)len;
				float wRe = cosf(ang);
				float wIm = sinf(ang);
				float curRe = 1.f;
				float curIm = 0.f;
				int half = len >> 1;
				float* re = sign < 0 ? reNeg[stage] : rePos[stage];
				float* im = sign < 0 ? imNeg[stage] : imPos[stage];
				for (int k = 0; k < half; k++) {
					re[k] = curRe;
					im[k] = curIm;
					float nextRe = curRe * wRe - curIm * wIm;
					curIm = curRe * wIm + curIm * wRe;
					curRe = nextRe;
				}
			}
		}
	}
};

static const SamplerTrig kTrig;

static uint32_t xorshift32(uint32_t& state) {
	uint32_t x = state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	if (x == 0)
		x = 0xA341316Cu;
	state = x;
	return x;
}

static float unitRand(uint32_t& state) {
	return (xorshift32(state) & 0xffff) / 65535.f;
}

static inline void readAt(SamplerStore& store, int buffer, int origin, int length, int index, float& l, float& r) {
	while (index < 0)
		index += length;
	while (index >= length)
		index -= length;
	store.read(buffer, origin + index, l, r);
}

static inline void readWrapped(SamplerStore& store, int buffer, int origin, int length, double pos, int interp, float& l, float& r);

// One-shot has no audio past the window. Wrapping there replayed the start
// and turned the end of a pitched note into a second burst.
static void readStretch(SamplerStore& store, int buffer, int origin, int length, double pos, int interp, int looping, float& l, float& r) {
	if (!looping && (pos < 0.0 || pos > (double)(length - 1))) {
		l = 0.f;
		r = 0.f;
		return;
	}
	readWrapped(store, buffer, origin, length, pos, interp, l, r);
}

static double wrapDrift(double drift, int length, int looping) {
	if (!looping || length < 2)
		return drift;
	double len = (double)length;
	while (drift > len * 0.5)
		drift -= len;
	while (drift < -len * 0.5)
		drift += len;
	return drift;
}

static void readAbs(SamplerStore& store, int buffer, double frame, float& l, float& r) {
	int total = store.length(buffer);
	if (total < 1 || frame < -0.5 || frame >= (double)total - 0.5) {
		l = 0.f;
		r = 0.f;
		return;
	}
	int i0 = (int)frame;
	if (i0 < 0)
		i0 = 0;
	if (i0 >= total)
		i0 = total - 1;
	int i1 = i0 + 1;
	if (i1 >= total)
		i1 = total - 1;
	float frac = (float)(frame - (double)i0);
	if (frac < 0.f)
		frac = 0.f;
	if (frac > 1.f)
		frac = 1.f;
	float l0, r0, l1, r1;
	store.read(buffer, i0, l0, r0);
	store.read(buffer, i1, l1, r1);
	l = l0 + (l1 - l0) * frac;
	r = r0 + (r1 - r0) * frac;
}

static void mixLaw(float a, float b, float t, int law, float& o) {
	if (t < 0.f)
		t = 0.f;
	if (t > 1.f)
		t = 1.f;
	if (law == 0) {
		o = a * (1.f - t) + b * t;
		return;
	}
	float w0 = sqrtf(1.f - t);
	float w1 = sqrtf(t);
	o = a * w0 + b * w1;
	float cap = fabsf(a);
	float bb = fabsf(b);
	if (bb > cap)
		cap = bb;
	if (o > cap)
		o = cap;
	if (o < -cap)
		o = -cap;
}

// Whole-buffer loops have no audio outside the window. Slip the read
// position across the last n samples so the playhead arrives at the phase
// that continues into the loop start. The slip eases in and out (zero
// derivative at both ends), so value and slope match on the way in and on
// the way out. n is long enough that the momentary rate stays within about
// 8 percent of 1, which keeps the step under 1.1x and the level flat.
static void selectInLoopSeam(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, int wantN, float sampleRate) {
	(void)sampleRate;
	float nat = 1e-5f;
	int scan = length - 1;
	if (scan > 1024)
		scan = 1024;
	for (int i = 0; i < scan; i++) {
		float l0, r0, l1, r1;
		readAt(store, buffer, origin, length, i, l0, r0);
		readAt(store, buffer, origin, length, i + 1, l1, r1);
		float d = fabsf(l1 - l0);
		if (d > nat)
			nat = d;
	}
	float s0, r0, s1, r1;
	readAt(store, buffer, origin, length, 0, s0, r0);
	readAt(store, buffer, origin, length, 1, s1, r1);
	float pred = 2.f * s0 - s1;
	float slope = s1 - s0;
	// A whole-loop scan is about half a millisecond on a long take. The
	// seam only needs a match near the join, so the window stays fixed.
	int from = 1;
	if (length > 1025)
		from = length - 1024;
	float minErr = 1e9f;
	for (int i = from; i < length; i++) {
		float a, ar, b, br;
		readAt(store, buffer, origin, length, i - 1, a, ar);
		readAt(store, buffer, origin, length, i, b, br);
		float err = fabsf(b - pred) + fabsf((b - a) - slope);
		if (err < minErr)
			minErr = err;
	}
	// Only nearly-best phase matches. A looser gate lets a sample two
	// steps away win just because it is closer to the loop end.
	float limit = minErr + 0.5f * nat;
	int bestI = length - 1;
	int bestAbs = length;
	for (int i = from; i < length; i++) {
		float a, ar, b, br;
		readAt(store, buffer, origin, length, i - 1, a, ar);
		readAt(store, buffer, origin, length, i, b, br);
		float err = fabsf(b - pred) + fabsf((b - a) - slope);
		if (err > limit)
			continue;
		int slip = i - (length - 1);
		if (slip > length / 2)
			slip -= length;
		if (slip < -length / 2)
			slip += length;
		int ad = slip < 0 ? -slip : slip;
		if (ad < bestAbs) {
			bestAbs = ad;
			bestI = i;
		}
	}
	float bestP = (float)bestI;
	float bestE = 1e9f;
	for (int k = -16; k <= 16; k++) {
		float p = (float)bestI + (float)k / 16.f;
		double x = (double)p;
		double len = (double)length;
		while (x < 0.0)
			x += len;
		while (x >= len)
			x -= len;
		int i0 = (int)x;
		float frac = (float)(x - (double)i0);
		int i1 = i0 + 1;
		if (i1 >= length)
			i1 = 0;
		int im = i0 - 1;
		if (im < 0)
			im = length - 1;
		float a, ar, b, br, c, cr;
		readAt(store, buffer, origin, length, im, a, ar);
		readAt(store, buffer, origin, length, i0, b, br);
		readAt(store, buffer, origin, length, i1, c, cr);
		float y0 = a + (b - a) * frac;
		float y1 = b + (c - b) * frac;
		float err = fabsf(y1 - pred) + fabsf((y1 - y0) - slope);
		if (err < bestE) {
			bestE = err;
			bestP = (float)x;
		}
	}
	float slip = bestP - (float)(length - 1);
	if (slip > (float)(length / 2))
		slip -= (float)length;
	if (slip < (float)(-length / 2))
		slip += (float)length;
	float ad = fabsf(slip);
	int n = (int)(1.5f * ad / 0.08f + 8.5f);
	if (n < 16)
		n = 16;
	// Loop Fade sets the wrap window. The slip still needs enough samples
	// that the momentary rate stays near 1, so the knob can only lengthen it.
	if (wantN > n)
		n = wantN;
	int cap = length / 2;
	if (cap > 8192)
		cap = 8192;
	if (n > cap)
		n = cap;
	if (n > length - 2)
		n = length - 2;
	if (n < 2)
		n = 2;
	voice.loopFadeN = n;
	voice.loopSlip = slip;
	voice.loopLaw = 0;
	voice.loopSeam = 3;
}

// 1 pre-roll, 2 post-roll, 3 in-loop crossfade, 4 leave the join alone.
static void prepareLoopSeam(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, int wantN, float sampleRate, double playhead) {
	if (length < 4) {
		voice.loopSeam = 4;
		voice.loopFadeN = 0;
		voice.loopLen = length;
		return;
	}
	int half = length / 2;
	if (wantN > half)
		wantN = half;
	if (wantN < 2) {
		voice.loopSeam = 4;
		voice.loopFadeN = 0;
		voice.loopLen = length;
		return;
	}
	// Keep a prepared seam while the window still holds its fade. A slow
	// length sweep changes the window every sample; rescanning the join on
	// each of those samples is what made a short loop crackle and stall.
	if (voice.loopSeam != 0 && voice.loopLen > 0 && voice.loopFadeN <= half) {
		int delta = length - voice.loopLen;
		if (delta < 0)
			delta = -delta;
		// The slip is only valid for the length it was measured on. A fade-
		// length tolerance left a short loop wrapping on a stale slip.
		if (delta <= 4)
			return;
	}
	// A new slip applied while the playhead is already inside the fade jumps
	// the read. Keep the seam that is sounding until this cycle wraps.
	if (voice.loopSeam != 0 && voice.loopFadeN > 1 && length >= 4) {
		double phase = playhead;
		double span = (double)length;
		while (phase >= span)
			phase -= span;
		while (phase < 0.0)
			phase += span;
		int fade = voice.loopFadeN;
		if (fade > length / 2)
			fade = length / 2;
		if (fade > 1 && phase >= (double)(length - fade))
			return;
	}
	voice.loopSeam = 0;
	voice.loopFadeN = 0;
	float a, b, c, d, ar, br, cr, dr;
	readAt(store, buffer, origin, length, length - 2, a, ar);
	readAt(store, buffer, origin, length, length - 1, b, br);
	readAt(store, buffer, origin, length, 0, c, cr);
	readAt(store, buffer, origin, length, 1, d, dr);
	float jump = fabsf(c - b);
	float step = fabsf(b - a);
	float step2 = fabsf(d - c);
	if (step2 > step)
		step = step2;
	if (!(jump > step * 2.f + 1e-4f)) {
		voice.loopSeam = 4;
		voice.loopFadeN = 0;
		voice.loopLen = length;
		return;
	}
	// The wrap the listener hears is the tail of this window into its own
	// head. Audio before Start or after End is a different slice, so a
	// post-roll mix jumps at the boundary of a sliced loop.
	selectInLoopSeam(voice, store, buffer, origin, length, wantN, sampleRate);
	if (voice.loopFadeN > half)
		voice.loopFadeN = half;
	voice.loopLen = length;
}

static void readLoop(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double pos, int interp, int forward, float& l, float& r) {
	if (length < 1) {
		l = 0.f;
		r = 0.f;
		return;
	}
	double len = (double)length;
	double local = pos;
	while (local >= len)
		local -= len;
	while (local < 0.0)
		local += len;
	int mode = voice.loopSeam;
	int n = voice.loopFadeN;
	// A fade prepared for a longer window must not cover the whole short loop.
	if (n > length / 2)
		n = length / 2;
	if (n > 1 && (mode == 1 || mode == 2 || mode == 3)) {
		if (mode == 1 && forward && local >= len - (double)n) {
			double i = local - (len - (double)n);
			float t = (float)((i + 1.0) / (double)n);
			float tl, tr, pl, pr;
			readWrapped(store, buffer, origin, length, local, interp, tl, tr);
			// The start of this region, not the audio before the start marker.
			readWrapped(store, buffer, origin, length, i, interp, pl, pr);
			mixLaw(tl, pl, t, voice.loopLaw, l);
			mixLaw(tr, pr, t, voice.loopLaw, r);
			return;
		}
		if (mode == 2 && forward && local < (double)n) {
			float t = (float)((local + 1.0) / (double)n);
			float hl, hr, pl, pr;
			readWrapped(store, buffer, origin, length, local, interp, hl, hr);
			// The end of this region, not the audio after the end marker.
			readWrapped(store, buffer, origin, length, len - (double)n + local, interp, pl, pr);
			mixLaw(pl, hl, t, voice.loopLaw, l);
			mixLaw(pr, hr, t, voice.loopLaw, r);
			return;
		}
		if (mode == 3 && forward && local >= len - (double)n) {
			double i = local - (len - (double)n);
			double denom = (double)(n - 1);
			if (denom < 1.0)
				denom = 1.0;
			double u = i / denom;
			if (u < 0.0)
				u = 0.0;
			if (u > 1.0)
				u = 1.0;
			double s = u * u * (3.0 - 2.0 * u);
			double p = (len - (double)n) + denom * u + (double)voice.loopSlip * s;
			readWrapped(store, buffer, origin, length, p, interp, l, r);
			return;
		}
		// Reverse reaches the cycle end at the start of the window. Ease the
		// read onto the same slip the forward wrap uses, so the join matches.
		if (mode == 3 && !forward && local < (double)n) {
			double denom = (double)n;
			if (denom < 1.0)
				denom = 1.0;
			double u = ((double)n - local) / denom;
			if (u < 0.0)
				u = 0.0;
			if (u > 1.0)
				u = 1.0;
			double s = u * u * (3.0 - 2.0 * u);
			double p = (double)n - (double)n * u + (double)voice.loopSlip * s;
			readWrapped(store, buffer, origin, length, p, interp, l, r);
			return;
		}
	}
	readWrapped(store, buffer, origin, length, local, interp, l, r);
}

static inline void readWrapped(SamplerStore& store, int buffer, int origin, int length, double pos, int interp, float& l, float& r) {
	if (length < 1) {
		l = 0.f;
		r = 0.f;
		return;
	}
	while (pos >= (double)length)
		pos -= (double)length;
	while (pos < 0.0)
		pos += (double)length;
	int i0 = (int)pos;
	float frac = (float)(pos - (double)i0);
	if (interp == 0 || length < 4) {
		float l0, r0, l1, r1;
		readAt(store, buffer, origin, length, i0, l0, r0);
		readAt(store, buffer, origin, length, i0 + 1, l1, r1);
		l = l0 + (l1 - l0) * frac;
		r = r0 + (r1 - r0) * frac;
		return;
	}
	float lsm[4], rsm[4];
	for (int k = 0; k < 4; k++)
		readAt(store, buffer, origin, length, i0 - 1 + k, lsm[k], rsm[k]);
	float t = frac;
	float t2 = t * t;
	float t3 = t2 * t;
	float h0 = -0.5f * t3 + t2 - 0.5f * t;
	float h1 = 1.5f * t3 - 2.5f * t2 + 1.f;
	float h2 = -1.5f * t3 + 2.f * t2 + 0.5f * t;
	float h3 = 0.5f * t3 - 0.5f * t2;
	l = h0 * lsm[0] + h1 * lsm[1] + h2 * lsm[2] + h3 * lsm[3];
	r = h0 * rsm[0] + h1 * rsm[1] + h2 * rsm[2] + h3 * rsm[3];
}

void samplerVoiceSeek(SamplerVoice& voice, int length, int reverse, int grainPhase) {
	if (length < 1)
		length = 1;
	double start = reverse ? (double)(length - 1) : 0.0;
	voice.phase = start;
	voice.analysis = start;
	voice.stretchOrigin = start;
	voice.stretchPrevOrigin = start;
	voice.readPos = start;
	voice.readValid = 0;
	voice.stretchAge = 0;
	voice.stretchHasPrev = 0;
	voice.stretchDry = 1;
	voice.stretchFrame = 1024;
	voice.stretchHop = 0;
	voice.ringRead = 0.0;
	voice.ringComp = 0.0;
	voice.ringCompHold = 0;
	voice.stretchPeriod = 0;
	voice.stretchPeriodF = 0.f;
	voice.stretchBestD = 0;
	voice.stretchLocked = 0;
	voice.stretchSrc = start;
	voice.stretchScan = start;
	voice.stretchOnset = -1.0;
	voice.stretchEnergy = 0.f;
	voice.stretchSnap = 0;
	voice.ringWrote = 0;
	voice.ringFilled = 0;
	voice.ringGen++;
	voice.ringReady = 0;
	voice.rsLen = 0;
	for (int i = 0; i < kSamplerGrains; i++) {
		voice.rsStart[i] = 0.0;
		voice.rsAge[i] = 0;
	}
	(void)grainPhase;
	voice.loopSeam = 0;
	voice.loopFadeN = 0;
	voice.loopLaw = 0;
	voice.loopSlip = 0.f;
	voice.loopLen = 0;
	voice.grainTimer = 1000000;
	voice.grainScanPos = start;
	voice.blurDryE = 0.f;
	voice.blurWetE = 0.f;
	voice.played = 0.0;
	voice.alignOn = 0;
	voice.alignReady = 0;
	voice.blurFill = 0;
	voice.blurHop = 0;
	voice.blurReady = 0;
	voice.seek = 0;
	for (int i = 0; i < kStretchFrame; i++) {
		voice.stretchL[i] = 0.f;
		voice.stretchR[i] = 0.f;
		voice.prevL[i] = 0.f;
		voice.prevR[i] = 0.f;
	}
	for (int i = 0; i < kSamplerGrains; i++) {
		voice.grainPos[i] = start;
		voice.grainAge[i] = 0;
		voice.grainLen[i] = 0;
	}
	for (int i = 0; i < kBlurSize; i++) {
		voice.blurL[i] = 0.f;
		voice.blurR[i] = 0.f;
		voice.blurMagL[i] = 0.f;
		voice.blurMagR[i] = 0.f;
		voice.blurMixL[i] = 0.f;
		voice.blurMixR[i] = 0.f;
	}
}

static void renderTape(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float4x32 out = {0.f, 0.f, 0.f, 0.f};
	if (length < 2) {
		outL = 0.f;
		outR = 0.f;
		return;
	}
	float rate = render.timeRate * render.pitchRatio;
	if (!render.holdPhase && rate == 0.f) {
		outL = 0.f;
		outR = 0.f;
		return;
	}
	double len = (double)length;
	// One-shot holds the end. Wrapping here replays the sample from the start.
	if (render.looping) {
		while (voice.phase >= len)
			voice.phase -= len;
		while (voice.phase < 0.0)
			voice.phase += len;
	}
	else {
		if (voice.phase < 0.0)
			voice.phase = 0.0;
		if (voice.phase > len - 1e-4)
			voice.phase = len - 1e-4;
	}
	voice.readPos = voice.phase;
	voice.readValid = 1;
	float l, r;
	if (render.loopFade > 1)
		prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate, voice.phase);
	int forward = rate >= 0.f ? 1 : 0;
	readLoop(voice, store, buffer, origin, length, voice.phase, render.interp, forward, l, r);
	if (!render.holdPhase) {
		voice.phase += (double)rate;
		if (render.looping) {
			while (voice.phase >= len)
				voice.phase -= len;
			while (voice.phase < 0.0)
				voice.phase += len;
		}
		else {
			if (voice.phase < 0.0)
				voice.phase = 0.0;
			if (voice.phase > len - 1e-4)
				voice.phase = len - 1e-4;
		}
	}
	out[0] = l * voice.level;
	out[1] = r * voice.level;
	outL = out[0];
	outR = out[1];
}

// Periodic Hann over `frame` samples. With a hop of half that length,
// hann(i) + hann(i + hop) is exactly 1.
static float olaHann(int i, int frame) {
	if (frame == 1024 && (unsigned)i < 1024u)
		return kTrig.ola1024[i];
	if (frame == 2048 && (unsigned)i < 2048u)
		return kTrig.ola2048[i];
	return 0.5f - 0.5f * cosf(2.f * kPi * (float)i / (float)frame);
}

// Pitch ratios under 0.5 make the output period longer than a 1024-sample
// grain, so the overlap cannot see a whole cycle. Those notes use 2048.
static int stretchFrameFor(float pitch) {
	return pitch < 0.5f ? 2048 : 1024;
}

// Each grain is read at the musical pitch spacing. The next grain continues
// that read, so the overlap does not jump when pitch and speed differ. The
// speed playhead stays the timeline. When the read drifts past the timing
// window, the next grain resyncs to the playhead and the overlap crossfade
// covers the phase-matched splice. The first hop of a note has nothing to
// overlap, so it plays the slice start at full level.
static int floorToInt(double x) {
	int i = (int)x;
	if ((double)i > x)
		i--;
	return i;
}

static float4x32 splat4(float x) {
	float4x32 v = {x, x, x, x};
	return v;
}

static void lane4(float4x32 v, float* o) {
	o[0] = v[0];
	o[1] = v[1];
	o[2] = v[2];
	o[3] = v[3];
}

static void considerAlign(double ncc, int d, double& best, double& bestD) {
	bool closer = ncc >= best && fabs((double)d) < fabs(bestD);
	if (ncc > best || closer) {
		best = ncc;
		bestD = (double)d;
	}
}

static int alignRadiusOf(float pitch, float sampleRate) {
	float host = sampleRate > 1000.f ? sampleRate : 48000.f;
	int tenMs = (int)(0.010f * host + 0.5f);
	if (tenMs < 64)
		tenMs = 64;
	int radius = (int)((float)tenMs / pitch + 0.5f);
	if (radius < tenMs)
		radius = tenMs;
	if (radius > 4096)
		radius = 4096;
	return radius;
}

static double targetEnergy(const float* tgtL, const float* tgtR, int hop) {
	double e = 0.0;
	for (int k = 0; k < hop; k++)
		e += (double)tgtL[k] * tgtL[k] + (double)tgtR[k] * tgtR[k];
	return e;
}

#ifdef SAMPLER_SELF_TEST
// Original search, kept for the alignment self-test.
static void alignScalar(SamplerStore& store, int buffer, int origin, int length, const float* tgtL, const float* tgtR, double nominal, double step, int hop, int radius, int interp, double& best, double& bestD) {
#ifdef SAMPLER_SELF_TEST
	gAlignFullSearch++;
#endif
	best = -1e300;
	bestD = 0.0;
	int stride = radius > 512 ? 4 : 1;
	for (int pass = 0; pass < 2; pass++) {
		int d0 = pass == 0 ? -radius : (int)bestD - stride;
		int d1 = pass == 0 ? radius : (int)bestD + stride;
		int stepD = pass == 0 ? stride : 1;
		if (d0 < -radius)
			d0 = -radius;
		if (d1 > radius)
			d1 = radius;
		for (int d = d0; d <= d1; d += stepD) {
			double corr = 0.0;
			double eCand = 0.0;
			double eTgt = 0.0;
			double at = nominal + (double)d;
			for (int k = 0; k < hop; k++) {
				float sl, sr;
				readWrapped(store, buffer, origin, length, at + (double)k * step, interp, sl, sr);
				float tl = tgtL[k];
				float tr = tgtR[k];
				corr += (double)sl * tl + (double)sr * tr;
				eCand += (double)sl * sl + (double)sr * sr;
				eTgt += (double)tl * tl + (double)tr * tr;
			}
			double ncc = corr / sqrt(eCand * eTgt + 1e-20);
			considerAlign(ncc, d, best, bestD);
		}
	}
}
#endif

static int alignPrepare(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double nominal, double step, int hop, int radius, int interp) {
	if (hop < 1 || hop > kAlignHop || radius < 0 || length < 1)
		return 0;
	int linear = (interp == 0 || length < 4) ? 1 : 0;
	double kSpan = (double)(hop - 1) * step;
	double lo = nominal - (double)radius;
	double hi = nominal + (double)radius;
	if (kSpan >= 0.0)
		hi += kSpan;
	else
		lo += kSpan;
	int win0 = floorToInt(lo) - 2;
	int win1 = floorToInt(hi) + 3;
	int winN = win1 - win0 + 1;
	if (winN < 8 || winN > kAlignScratch)
		return 0;
	for (int n = 0; n < winN; n++)
		readAt(store, buffer, origin, length, win0 + n, voice.alignScratchL[n], voice.alignScratchR[n]);
	for (int k = 0; k < hop; k++) {
		double pos = nominal + (double)k * step;
		int u = floorToInt(pos);
		float t = (float)(pos - (double)u);
		voice.alignBase[k] = u;
		if (linear) {
			voice.alignW0[k] = 0.f;
			voice.alignW1[k] = 0.f;
			voice.alignW2[k] = t;
			voice.alignW3[k] = 0.f;
		}
		else {
			float t2 = t * t;
			float t3 = t2 * t;
			voice.alignW0[k] = -0.5f * t3 + t2 - 0.5f * t;
			voice.alignW1[k] = 1.5f * t3 - 2.5f * t2 + 1.f;
			voice.alignW2[k] = -1.5f * t3 + 2.f * t2 + 0.5f * t;
			voice.alignW3[k] = 0.5f * t3 - 0.5f * t2;
		}
	}
	int iMin = 0x7fffffff;
	int iMax = -0x7fffffff;
	int pad = linear ? 0 : 1;
	int extra = linear ? 1 : 2;
	for (int k = 0; k < hop; k++) {
		int i = voice.alignBase[k] - radius - win0 - pad;
		int j = voice.alignBase[k] + radius - win0 + extra;
		if (i < iMin)
			iMin = i;
		if (j > iMax)
			iMax = j;
	}
	if (iMin < 0 || iMax >= winN)
		return 0;
	voice.alignWin0 = win0;
	voice.alignWinN = winN;
	voice.alignLinear = linear;
	voice.alignHop = hop;
	return 1;
}

#if defined(__GNUC__)
__attribute__((optimize("O3"), noinline))
#endif
static void scoreOne(const SamplerVoice& voice, const float* tgtL, const float* tgtR, int d, double& best, double& bestD) {
	double corr = 0.0;
	double eCand = 0.0;
	int hop = voice.alignHop;
	int win0 = voice.alignWin0;
	const float* L = voice.alignScratchL;
	const float* R = voice.alignScratchR;
	if (voice.alignLinear) {
		for (int k = 0; k < hop; k++) {
			int i = voice.alignBase[k] + d - win0;
			float frac = voice.alignW2[k];
			float l0 = L[i];
			float l1 = L[i + 1];
			float r0 = R[i];
			float r1 = R[i + 1];
			float sl = l0 + (l1 - l0) * frac;
			float sr = r0 + (r1 - r0) * frac;
			float tl = tgtL[k];
			float tr = tgtR[k];
			corr += (double)sl * tl + (double)sr * tr;
			eCand += (double)sl * sl + (double)sr * sr;
		}
	}
	else {
		for (int k = 0; k < hop; k++) {
			int i = voice.alignBase[k] + d - win0;
			float h0 = voice.alignW0[k];
			float h1 = voice.alignW1[k];
			float h2 = voice.alignW2[k];
			float h3 = voice.alignW3[k];
			float sl = h0 * L[i - 1] + h1 * L[i] + h2 * L[i + 1] + h3 * L[i + 2];
			float sr = h0 * R[i - 1] + h1 * R[i] + h2 * R[i + 1] + h3 * R[i + 2];
			float tl = tgtL[k];
			float tr = tgtR[k];
			corr += (double)sl * tl + (double)sr * tr;
			eCand += (double)sl * sl + (double)sr * sr;
		}
	}
	double ncc = corr / sqrt(eCand * voice.alignETgt + 1e-20);
	considerAlign(ncc, d, best, bestD);
}

#if defined(__GNUC__)
__attribute__((optimize("O3"), noinline))
#endif
static void scoreFour(const SamplerVoice& voice, const float* tgtL, const float* tgtR, int d, int stepD, double& best, double& bestD) {
	double corr[4] = {0.0, 0.0, 0.0, 0.0};
	double eCand[4] = {0.0, 0.0, 0.0, 0.0};
	int hop = voice.alignHop;
	int win0 = voice.alignWin0;
	const float* L = voice.alignScratchL;
	const float* R = voice.alignScratchR;
	int sd = stepD;
	if (voice.alignLinear) {
		for (int k = 0; k < hop; k++) {
			int i = voice.alignBase[k] + d - win0;
			float frac = voice.alignW2[k];
			float4x32 l0 = {L[i], L[i + sd], L[i + 2 * sd], L[i + 3 * sd]};
			float4x32 l1 = {L[i + 1], L[i + sd + 1], L[i + 2 * sd + 1], L[i + 3 * sd + 1]};
			float4x32 r0 = {R[i], R[i + sd], R[i + 2 * sd], R[i + 3 * sd]};
			float4x32 r1 = {R[i + 1], R[i + sd + 1], R[i + 2 * sd + 1], R[i + 3 * sd + 1]};
			float4x32 fv = splat4(frac);
			float4x32 dl = l1 - l0;
			float4x32 dr = r1 - r0;
			float4x32 sl = l0 + dl * fv;
			float4x32 sr = r0 + dr * fv;
			float sln[4], srn[4];
			lane4(sl, sln);
			lane4(sr, srn);
			float tl = tgtL[k];
			float tr = tgtR[k];
			for (int lane = 0; lane < 4; lane++) {
				corr[lane] += (double)sln[lane] * tl + (double)srn[lane] * tr;
				eCand[lane] += (double)sln[lane] * sln[lane] + (double)srn[lane] * srn[lane];
			}
		}
	}
	else {
		for (int k = 0; k < hop; k++) {
			int i = voice.alignBase[k] + d - win0;
			float4x32 h0 = splat4(voice.alignW0[k]);
			float4x32 h1 = splat4(voice.alignW1[k]);
			float4x32 h2 = splat4(voice.alignW2[k]);
			float4x32 h3 = splat4(voice.alignW3[k]);
			float4x32 l0 = {L[i - 1], L[i - 1 + sd], L[i - 1 + 2 * sd], L[i - 1 + 3 * sd]};
			float4x32 l1 = {L[i], L[i + sd], L[i + 2 * sd], L[i + 3 * sd]};
			float4x32 l2 = {L[i + 1], L[i + 1 + sd], L[i + 1 + 2 * sd], L[i + 1 + 3 * sd]};
			float4x32 l3 = {L[i + 2], L[i + 2 + sd], L[i + 2 + 2 * sd], L[i + 2 + 3 * sd]};
			float4x32 r0 = {R[i - 1], R[i - 1 + sd], R[i - 1 + 2 * sd], R[i - 1 + 3 * sd]};
			float4x32 r1 = {R[i], R[i + sd], R[i + 2 * sd], R[i + 3 * sd]};
			float4x32 r2 = {R[i + 1], R[i + 1 + sd], R[i + 1 + 2 * sd], R[i + 1 + 3 * sd]};
			float4x32 r3 = {R[i + 2], R[i + 2 + sd], R[i + 2 + 2 * sd], R[i + 2 + 3 * sd]};
			float4x32 sl = h0 * l0 + h1 * l1 + h2 * l2 + h3 * l3;
			float4x32 sr = h0 * r0 + h1 * r1 + h2 * r2 + h3 * r3;
			float sln[4], srn[4];
			lane4(sl, sln);
			lane4(sr, srn);
			float tl = tgtL[k];
			float tr = tgtR[k];
			for (int lane = 0; lane < 4; lane++) {
				corr[lane] += (double)sln[lane] * tl + (double)srn[lane] * tr;
				eCand[lane] += (double)sln[lane] * sln[lane] + (double)srn[lane] * srn[lane];
			}
		}
	}
	for (int lane = 0; lane < 4; lane++) {
		double ncc = corr[lane] / sqrt(eCand[lane] * voice.alignETgt + 1e-20);
		considerAlign(ncc, d + lane * stepD, best, bestD);
	}
}

static void alignPassReset(SamplerVoice& voice, int pass) {
	int radius = voice.alignRadius;
	int stride = voice.alignStride;
	int d0 = pass == 0 ? -radius : (int)voice.alignBestD - stride;
	int d1 = pass == 0 ? radius : (int)voice.alignBestD + stride;
	int stepD = pass == 0 ? stride : 1;
	if (d0 < -radius)
		d0 = -radius;
	if (d1 > radius)
		d1 = radius;
	voice.alignPass = pass;
	voice.alignD0 = d0;
	voice.alignD1 = d1;
	voice.alignStepD = stepD;
	voice.alignCursor = d0;
}

static int alignRowsFit(int radius, int hop) {
	int nd = radius * 2 + 1;
	if (radius > 512 || nd > kAlignCorrN || hop < 1 || hop > kAlignHop)
		return 0;
	return 1;
}

#if defined(__GNUC__)
__attribute__((optimize("O3"), noinline))
#endif
static void alignScoreRows(SamplerVoice& voice, const float* tgtL, const float* tgtR, int k0, int k1) {
	int radius = voice.alignRadius;
	int nd = radius * 2 + 1;
	int win0 = voice.alignWin0;
	const float* L = voice.alignScratchL;
	const float* R = voice.alignScratchR;
	for (int k = k0; k < k1; k++) {
		int stride = voice.alignStride > 1 ? voice.alignStride : 1;
		// The coarse pass scores every fourth template sample. The fine pass
		// rescoring around the winner still uses the whole template.
		if (stride > 1 && (k & 3) != 0)
			continue;
		// Same stereo correlation and energy as the scalar search. A mono
		// mix can pick a different offset when the two channels disagree.
		float tl = tgtL[k];
		float tr = tgtR[k];
		int origin = voice.alignBase[k] - win0 - radius;
		if (voice.alignLinear) {
			float frac = voice.alignW2[k];
			for (int n = 0; n < nd; n += stride) {
				int i = origin + n;
				float l0 = L[i];
				float l1 = L[i + 1];
				float r0 = R[i];
				float r1 = R[i + 1];
				float sl = l0 + (l1 - l0) * frac;
				float sr = r0 + (r1 - r0) * frac;
				voice.alignCorr[n] += (double)sl * tl + (double)sr * tr;
				voice.alignEner[n] += (double)sl * sl + (double)sr * sr;
			}
		}
		else {
			float h0 = voice.alignW0[k];
			float h1 = voice.alignW1[k];
			float h2 = voice.alignW2[k];
			float h3 = voice.alignW3[k];
			for (int n = 0; n < nd; n += stride) {
				int i = origin + n;
				float sl = h0 * L[i - 1] + h1 * L[i] + h2 * L[i + 1] + h3 * L[i + 2];
				float sr = h0 * R[i - 1] + h1 * R[i] + h2 * R[i + 1] + h3 * R[i + 2];
				voice.alignCorr[n] += (double)sl * tl + (double)sr * tr;
				voice.alignEner[n] += (double)sl * sl + (double)sr * sr;
			}
		}
	}
}

static void alignFinishRows(SamplerVoice& voice) {
	int radius = voice.alignRadius;
	int nd = radius * 2 + 1;
	double best = -1e300;
	double bestD = 0.0;
	double eTgt = voice.alignETgt;
	int stride = voice.alignStride > 1 ? voice.alignStride : 1;
	for (int n = 0; n < nd; n += stride) {
		double ncc = voice.alignCorr[n] / sqrt(voice.alignEner[n] * eTgt + 1e-20);
		considerAlign(ncc, n - radius, best, bestD);
	}
	voice.alignBest = best;
	voice.alignBestD = bestD;
	voice.alignReady = 1;
	voice.alignOn = 0;
	voice.alignRows = 0;
}

static void alignConsumeRows(SamplerVoice& voice, const float* tgtL, const float* tgtR, int budget) {
	int hop = voice.alignHop;
	int k = voice.alignK;
	if (k < 0)
		k = 0;
	int k1 = k + budget;
	if (k1 > hop)
		k1 = hop;
	if (k1 > k)
		alignScoreRows(voice, tgtL, tgtR, k, k1);
	voice.alignK = k1;
	if (k1 >= hop) {
		alignFinishRows(voice);
		int stride = voice.alignStride;
		if (stride > 1) {
			int radius = voice.alignRadius;
			int center = (int)voice.alignBestD;
			double best = voice.alignBest;
			double bestD = voice.alignBestD;
			for (int d = center - stride; d <= center + stride; d++) {
				if (d < -radius || d > radius)
					continue;
				double corr = 0.0;
				double ener = 0.0;
				int n = d + radius;
				for (int k = 0; k < hop; k++) {
					float tl = tgtL[k];
					float tr = tgtR[k];
					int origin = voice.alignBase[k] - voice.alignWin0 - radius;
					int i = origin + n;
					float sl, sr;
					if (voice.alignLinear) {
						float frac = voice.alignW2[k];
						sl = voice.alignScratchL[i] + (voice.alignScratchL[i + 1] - voice.alignScratchL[i]) * frac;
						sr = voice.alignScratchR[i] + (voice.alignScratchR[i + 1] - voice.alignScratchR[i]) * frac;
					}
					else {
						sl = voice.alignW0[k] * voice.alignScratchL[i - 1] + voice.alignW1[k] * voice.alignScratchL[i] + voice.alignW2[k] * voice.alignScratchL[i + 1] + voice.alignW3[k] * voice.alignScratchL[i + 2];
						sr = voice.alignW0[k] * voice.alignScratchR[i - 1] + voice.alignW1[k] * voice.alignScratchR[i] + voice.alignW2[k] * voice.alignScratchR[i + 1] + voice.alignW3[k] * voice.alignScratchR[i + 2];
					}
					corr += (double)sl * tl + (double)sr * tr;
					ener += (double)sl * sl + (double)sr * sr;
				}
				double ncc = corr / sqrt(ener * voice.alignETgt + 1e-20);
				considerAlign(ncc, d, best, bestD);
			}
			voice.alignBest = best;
			voice.alignBestD = bestD;
		}
	}
}

static void alignConsume(SamplerVoice& voice, const float* tgtL, const float* tgtR, int budget) {
	int left = budget;
	while (left > 0 && voice.alignOn && !voice.alignReady) {
		if (voice.alignCursor > voice.alignD1) {
			if (voice.alignPass == 0) {
				alignPassReset(voice, 1);
				continue;
			}
			voice.alignReady = 1;
			voice.alignOn = 0;
			return;
		}
		int stepD = voice.alignStepD;
		int d = voice.alignCursor;
		if (left >= 4 && d + 3 * stepD <= voice.alignD1) {
			scoreFour(voice, tgtL, tgtR, d, stepD, voice.alignBest, voice.alignBestD);
			voice.alignCursor = d + 4 * stepD;
			left -= 4;
		}
		else {
			scoreOne(voice, tgtL, tgtR, d, voice.alignBest, voice.alignBestD);
			voice.alignCursor = d + stepD;
			left -= 1;
		}
	}
}

static void alignZeroRows(SamplerVoice& voice, int radius) {
	int nd = radius * 2 + 1;
	for (int n = 0; n < nd; n++) {
		voice.alignCorr[n] = 0.0;
		voice.alignEner[n] = 0.0;
	}
	voice.alignRows = 1;
	voice.alignK = 0;
}

static int alignSync(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const float* tgtL, const float* tgtR, double nominal, double step, int hop, int radius, int interp, double& bestD) {
#ifdef SAMPLER_SELF_TEST
	// The audio fallback searches at most 64 offsets. Anything wider is the
	// unbounded search the timing test rejects.
	if (radius > 64)
		gAlignFullSearch++;
#endif
	if (!alignPrepare(voice, store, buffer, origin, length, nominal, step, hop, radius, interp))
		return 0;
	voice.alignRadius = radius;
	voice.alignStride = radius > 512 ? 4 : 1;
	voice.alignBest = -1e300;
	voice.alignBestD = 0.0;
	voice.alignETgt = targetEnergy(tgtL, tgtR, hop);
	voice.alignOn = 1;
	voice.alignReady = 0;
	if (alignRowsFit(radius, hop)) {
		alignZeroRows(voice, radius);
		alignConsumeRows(voice, tgtL, tgtR, hop);
	}
	else {
		voice.alignRows = 0;
		alignPassReset(voice, 0);
		alignConsume(voice, tgtL, tgtR, 1 << 30);
	}
	bestD = voice.alignBestD;
	voice.alignOn = 0;
	voice.alignReady = 0;
	voice.alignRows = 0;
	return 1;
}

static int alignMemoTake(SamplerAlignMemo* memo, SamplerStore& store, int buffer, int origin, int length, const float* tgtL, const float* tgtR, double nominal, double step, int hop, int radius, int interp, double& bestD) {
	if (!memo || !memo->valid || hop < 1 || hop > kAlignHop || buffer < 0 || buffer > 1)
		return 0;
	if (memo->nominal != nominal || memo->step != step || memo->hop != hop)
		return 0;
	if (memo->radius != radius || memo->interp != interp || memo->buffer != buffer)
		return 0;
	if (memo->origin != origin || memo->length != length)
		return 0;
	if (memo->gen != store.gen[buffer].load())
		return 0;
	if (memcmp(memo->tgtL, tgtL, sizeof(float) * (size_t)hop) != 0)
		return 0;
	if (memcmp(memo->tgtR, tgtR, sizeof(float) * (size_t)hop) != 0)
		return 0;
	bestD = memo->bestD;
	return 1;
}

static void alignMemoSave(SamplerAlignMemo* memo, SamplerStore& store, int buffer, int origin, int length, const float* tgtL, const float* tgtR, double nominal, double step, int hop, int radius, int interp, double bestD) {
	if (!memo || hop < 1 || hop > kAlignHop || buffer < 0 || buffer > 1)
		return;
	memo->valid = 1;
	memo->nominal = nominal;
	memo->step = step;
	memo->bestD = bestD;
	memo->hop = hop;
	memo->radius = radius;
	memo->interp = interp;
	memo->buffer = buffer;
	memo->origin = origin;
	memo->length = length;
	memo->gen = store.gen[buffer].load();
	memcpy(memo->tgtL, tgtL, sizeof(float) * (size_t)hop);
	memcpy(memo->tgtR, tgtR, sizeof(float) * (size_t)hop);
}

// Returns 1 when this voice should run the speculative search.
// A null memo means the voice is alone, so it always runs its own.
static int alignSpecClaim(SamplerAlignMemo* memo, double target, double step, int hop, int radius, int interp, int buffer, int origin, int length, unsigned gen) {
	if (!memo)
		return 1;
	if (memo->specOn && memo->specTarget == target && memo->specStep == step && memo->specHop == hop && memo->specRadius == radius && memo->specInterp == interp && memo->specBuffer == buffer && memo->specOrigin == origin && memo->specLength == length && memo->specGen == gen)
		return 0;
	memo->specOn = 1;
	memo->specTarget = target;
	memo->specStep = step;
	memo->specHop = hop;
	memo->specRadius = radius;
	memo->specInterp = interp;
	memo->specBuffer = buffer;
	memo->specOrigin = origin;
	memo->specLength = length;
	memo->specGen = gen;
	return 1;
}

static int alignTake(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double nominal, double step, int hop, int radius, int interp, double& bestD) {
	if (!voice.alignReady)
		return 0;
	if (buffer < 0 || buffer > 1)
		return 0;
	if (voice.alignTarget != nominal || voice.alignStep != step || voice.alignHop != hop)
		return 0;
	if (voice.alignRadius != radius || voice.alignInterp != interp || voice.alignBuffer != buffer)
		return 0;
	if (voice.alignOrigin != origin || voice.alignLength != length)
		return 0;
	if (voice.alignGen != store.gen[buffer].load())
		return 0;
	bestD = voice.alignBestD;
	voice.alignReady = 0;
	return 1;
}

static void alignBegin(SamplerVoice& voice, SamplerAlignMemo* memo, SamplerStore& store, int buffer, int origin, int length, double nominal, double step, int hop, int radius, int interp, double rate) {
	voice.alignOn = 0;
	voice.alignReady = 0;
	voice.alignRows = 0;
	if (hop < 1 || buffer < 0 || buffer > 1)
		return;
	// The caller already names the next search center. Adding another speed
	// hop here would miss a pitch-spaced continuation.
	double target = nominal;
	(void)rate;
	// The next grain wraps analysis into [0, length). The prediction has to
	// land on that same sample or the prepared search misses at the join.
	double len = (double)length;
	if (len > 0.0) {
		while (target >= len)
			target -= len;
		while (target < 0.0)
			target += len;
	}
	if (!alignSpecClaim(memo, target, step, hop, radius, interp, buffer, origin, length, store.gen[buffer].load()))
		return;
	const float* tgtL = voice.stretchL + hop;
	const float* tgtR = voice.stretchR + hop;
	if (!alignPrepare(voice, store, buffer, origin, length, target, step, hop, radius, interp)) {
		if (memo)
			memo->specOn = 0;
		return;
	}
	voice.alignTarget = target;
	voice.alignWalk = nominal;
	voice.alignRate = rate;
	voice.alignStep = step;
	voice.alignHop = hop;
	voice.alignRadius = radius;
	voice.alignInterp = interp;
	voice.alignBuffer = buffer;
	voice.alignOrigin = origin;
	voice.alignLength = length;
	voice.alignGen = store.gen[buffer].load();
	// Coarse pass every 8 samples, then the existing ±stride refine.
	// A stride of 1 cannot finish a full-radius search inside one hop, and
	// the miss falls back to a synchronous search on the rebuild sample.
	voice.alignStride = radius < 8 ? 1 : 8;
	voice.alignBest = -1e300;
	voice.alignBestD = 0.0;
	voice.alignETgt = targetEnergy(tgtL, tgtR, hop);
	voice.alignOn = 1;
	voice.alignReady = 0;
	if (alignRowsFit(radius, hop))
		alignZeroRows(voice, radius);
	else {
		voice.alignRows = 0;
		alignPassReset(voice, 0);
	}
}

static void alignAdvance(SamplerVoice& voice, SamplerAlignMemo* memo, double rate, int hold) {
	if (hold || rate != voice.alignRate) {
		if ((voice.alignOn || voice.alignReady) && memo)
			memo->specOn = 0;
		voice.alignOn = 0;
		voice.alignReady = 0;
		voice.alignRows = 0;
		return;
	}
	if (!voice.alignOn && !voice.alignReady)
		return;
	voice.alignWalk += rate;
	if (voice.alignOn && !voice.alignReady && voice.alignHop > 0) {
		// One module shares a small row budget across voices. A chord cannot
		// score every voice's offsets on the same sample.
		const float* tgtL = voice.stretchL + voice.alignHop;
		const float* tgtR = voice.stretchR + voice.alignHop;
		if (voice.alignRows) {
			// Finish the prepared search inside the hop. One template row per
			// sample left the result late, and the rebuild fell back to a
			// synchronous search.
			int budget = 16;
			if (memo && memo->polyVoices > 1)
				budget = 4;
			alignConsumeRows(voice, tgtL, tgtR, budget);
		}
		else
			alignConsume(voice, tgtL, tgtR, 2);
	}
}

static void wsolaProduceHop(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float pitch, float speed, double dir);
static void readRingSample(const SamplerVoice& voice, double pos, int interp, float& l, float& r);

static const int kSynthHop = 256;

static float grainHann(int i, int n) {
	if (n < 2)
		return 1.f;
	return 0.5f - 0.5f * cosf(2.f * kPi * (float)i / (float)(n - 1));
}

static int decoupledGrainLen(float pitch) {
	// Output length so the source span covers about two periods near 80 Hz.
	// The synthesis hop stays fixed. Length grows when pitch is low so a
	// slowed grain still contains a full cycle.
	float p = pitch > 0.05f ? pitch : 0.05f;
	int len = (int)(1400.f / p + 0.5f);
	if (len < kSynthHop * 2)
		len = kSynthHop * 2;
	if (len > kSynthHop * kSamplerGrains)
		len = kSynthHop * kSamplerGrains;
	return len;
}

static float estimatePeriodAt(SamplerStore& store, int buffer, int origin, int length, double pos) {
	float prev = 0.f;
	int first = -1;
	int last = -1;
	int crossings = 0;
	for (int i = 0; i < 2048; i++) {
		int at = (int)pos + i;
		if (at < 0 || at >= length)
			break;
		float l = 0.f, r = 0.f;
		readAt(store, buffer, origin, length, at, l, r);
		float s = 0.5f * (l + r);
		if (prev <= 0.f && s > 0.f) {
			if (first < 0)
				first = i;
			last = i;
			crossings++;
		}
		prev = s;
	}
	if (crossings < 3 || last <= first)
		return 0.f;
	return (float)(last - first) / (float)(crossings - 1);
}

static void readGrainAt(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, double pos, double dir, float& l, float& r) {
	if (!render.looping && (pos < 0.0 || pos > (double)(length - 1))) {
		l = 0.f;
		r = 0.f;
		return;
	}
	int forward = dir >= 0.0 ? 1 : 0;
	if (voice.loopSeam == 0)
		readWrapped(store, buffer, origin, length, pos, 1, l, r);
	else
		readLoop(voice, store, buffer, origin, length, pos, render.interp, forward, l, r);
}

static void beginDecoupledGrain(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float pitch, double dir) {
	int glen = voice.rsLen > 0 ? voice.rsLen : decoupledGrainLen(pitch);
	voice.rsLen = glen;
	// srcStart comes from the speed playhead only. The first grain starts on
	// that playhead, with no hs*speed/pitch lookahead.
	double srcStart = voice.analysis;
	if (render.looping) {
		double len = (double)length;
		while (srcStart >= len)
			srcStart -= len;
		while (srcStart < 0.0)
			srcStart += len;
	}
	if (voice.stretchPeriodF < 2.f)
		voice.stretchPeriodF = estimatePeriodAt(store, buffer, origin, length, voice.analysis);
	// Causal search around the speed timeline. Offset never moves the grain
	// ahead of the playhead. The in-grain rate stays the pitch ratio.
	if (voice.stretchHasPrev) {
		// A causal offset can only move backward, so the search has to cover
		// a full period. Half a period cannot reach every phase from behind.
		int radius = 64;
		if (voice.stretchPeriodF > 2.f)
			radius = (int)(voice.stretchPeriodF + 0.5f);
		if (radius < 8)
			radius = 8;
		if (radius > 1024)
			radius = 1024;
		int stride = radius > 48 ? 4 : 1;
		int bestD = 0;
		double bestC = -1e300;
		double prevStart = voice.stretchSrc;
		int corrN = 48;
		for (int pass = 0; pass < 2; pass++) {
			int d0 = pass == 0 ? -radius : bestD - stride;
			int d1 = pass == 0 ? 0 : bestD + stride;
			int step = pass == 0 ? stride : 1;
			if (d0 < -radius)
				d0 = -radius;
			if (d1 > 0)
				d1 = 0;
			for (int d = d0; d <= d1; d += step) {
				double cand = srcStart + (double)d * dir;
				double dot = 0.0, e0 = 0.0, e1 = 0.0;
				for (int i = 0; i < corrN; i++) {
					float l = 0.f, r = 0.f, pl = 0.f, pr = 0.f;
					double pos = cand + (double)i * (double)pitch * dir;
					double pref = prevStart + (double)(kSynthHop + i) * (double)pitch * dir;
					readGrainAt(voice, store, buffer, origin, length, render, pos, dir, l, r);
					readGrainAt(voice, store, buffer, origin, length, render, pref, dir, pl, pr);
					dot += (double)l * pl + (double)r * pr;
					e0 += (double)l * l + (double)r * r;
					e1 += (double)pl * pl + (double)pr * pr;
				}
				double denom = sqrt(e0 * e1);
				double corr = denom > 1e-12 ? dot / denom : 0.0;
				if (corr > bestC) {
					bestC = corr;
					bestD = d;
				}
			}
		}
		srcStart += (double)bestD * dir;
		voice.stretchBestD = bestD;
	}
	double window = (double)(glen - 1) * (double)pitch;
	if (!render.looping && dir >= 0.0) {
		double scanTo = srcStart + window;
		if (voice.stretchScan < 0.0)
			voice.stretchScan = 0.0;
		while (voice.stretchOnset < 0.0 && voice.stretchScan + 32.0 < scanTo && voice.stretchScan + 32.0 < (double)length) {
			double e = 0.0;
			for (int k = 0; k < 32; k++) {
				float l = 0.f, r = 0.f;
				readAt(store, buffer, origin, length, (int)voice.stretchScan + k, l, r);
				e += (double)l * l + (double)r * r;
			}
			float now = (float)(e / 32.0);
			if (voice.stretchEnergy < 1e-5f && now > 1e-4f)
				voice.stretchOnset = voice.stretchScan;
			voice.stretchEnergy = now;
			voice.stretchScan += 32.0;
		}
		// Fire the reset when the onset falls anywhere inside this grain,
		// including ahead of the grain start but still inside the window.
		if (voice.stretchOnset >= 0.0 && voice.stretchOnset + 1.0 >= srcStart && voice.stretchOnset <= srcStart + window) {
			srcStart = voice.stretchOnset;
			voice.stretchOnset = -1.0;
			voice.stretchHasPrev = 0;
			for (int g = 0; g < kSamplerGrains; g++)
				voice.rsAge[g] = voice.rsLen;
		}
		double contentEnd = (double)(length - 1);
		if (srcStart + window > contentEnd)
			srcStart = contentEnd - window;
		if (srcStart < 0.0)
			srcStart = 0.0;
	}
	int slot = -1;
	for (int g = 0; g < kSamplerGrains; g++) {
		if (voice.rsAge[g] >= voice.rsLen) {
			slot = g;
			break;
		}
	}
	if (slot < 0)
		slot = 0;
	voice.rsStart[slot] = srcStart;
	voice.rsAge[slot] = 0;
	voice.stretchPrevOrigin = voice.stretchSrc;
	voice.stretchSrc = srcStart;
	voice.stretchHasPrev = 1;
	voice.stretchHop = kSynthHop;
	voice.stretchFrame = glen;
}

static void renderStretch(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	if (length < 2) {
		outL = 0.f;
		outR = 0.f;
		voice.alignOn = 0;
		voice.alignReady = 0;
		voice.alignRows = 0;
		return;
	}
	float pitchAbs = render.pitchRatio < 0.f ? -render.pitchRatio : render.pitchRatio;
	float speedAbs = render.timeRate < 0.f ? -render.timeRate : render.timeRate;
	// No time-stretch: the read is the same tape path as ENGINE OFF, so a
	// ratio of 1 is the recorded signal rather than a splice.
	if (pitchAbs > 0.001f && fabsf(pitchAbs - speedAbs) < 1e-3f) {
		voice.phase = voice.analysis;
		SamplerRender tape = render;
		float dir = render.timeRate < 0.f ? -1.f : 1.f;
		tape.timeRate = dir * pitchAbs;
		tape.pitchRatio = 1.f;
		tape.engine = 0;
		renderTape(voice, store, buffer, origin, length, tape, outL, outR);
		voice.analysis = voice.phase;
		voice.stretchAge = 0;
		voice.stretchHasPrev = 0;
		voice.alignOn = 0;
		voice.alignReady = 0;
		voice.alignRows = 0;
		return;
	}
	float pitch = pitchAbs;
	float speed = speedAbs;
	double dir = render.timeRate < 0.f ? -1.0 : 1.0;
	(void)speed;
	if (!voice.ringReady) {
		voice.stretchSrc = voice.analysis;
		voice.stretchPrevOrigin = voice.analysis;
		voice.stretchScan = voice.analysis;
		voice.stretchOnset = -1.0;
		voice.stretchEnergy = 0.f;
		voice.stretchSnap = 0;
		voice.stretchPeriodF = 0.f;
		voice.stretchAge = kSynthHop;
		voice.ringReady = 1;
		voice.stretchHasPrev = 0;
		voice.stretchHop = kSynthHop;
		voice.rsLen = decoupledGrainLen(pitch);
		voice.ringWrote = 0;
		voice.ringRead = 0.0;
		voice.ringGen++;
		for (int g = 0; g < kSamplerGrains; g++)
			voice.rsAge[g] = voice.rsLen;
	}
	if (voice.stretchAge >= kSynthHop) {
		beginDecoupledGrain(voice, store, buffer, origin, length, render, pitch, dir);
		voice.stretchAge = 0;
	}
	float l = 0.f;
	float r = 0.f;
	float wsum = 0.f;
	int glen = voice.rsLen;
	for (int g = 0; g < kSamplerGrains; g++) {
		if (voice.rsAge[g] < 0 || voice.rsAge[g] >= glen)
			continue;
		int age = voice.rsAge[g];
		float w = grainHann(age, glen);
		float gl = 0.f, gr = 0.f;
		// rate is the pitch ratio. Grain age advances by one output sample.
		double pos = voice.rsStart[g] + (double)age * (double)pitch * dir;
		readGrainAt(voice, store, buffer, origin, length, render, pos, dir, gl, gr);
		l += gl * w;
		r += gr * w;
		wsum += w;
		voice.rsAge[g] = age + 1;
	}
	if (wsum > 1e-6f) {
		l /= wsum;
		r /= wsum;
	}
	// The ring stores the overlap-add sample. Playback does not resample it,
	// so the ring cannot change pitch.
	int n = voice.ringN > 1 ? voice.ringN : 8192;
	int slot = voice.ringWrote % n;
	voice.ringL[slot] = l;
	voice.ringR[slot] = r;
	voice.ringW[slot] = 1.f;
	voice.ringWrote++;
	voice.stretchAge++;
	voice.readPos = voice.analysis;
	voice.readValid = 1;
	outL = l * voice.level;
	outR = r * voice.level;
}

static int ringSlotReady(const SamplerVoice& voice, int idx, int n) {
	if (voice.ringFilled > n)
		return 1;
	return idx >= 0 && idx < voice.ringFilled;
}

static void readRingSample(const SamplerVoice& voice, double pos, int interp, float& l, float& r) {
	int n = voice.ringN > 1 ? voice.ringN : 8192;
	while (pos >= (double)n)
		pos -= (double)n;
	while (pos < 0.0)
		pos += (double)n;
	int i0 = (int)pos;
	float frac = (float)(pos - (double)i0);
	int i1 = i0 + 1;
	if (i1 >= n)
		i1 = 0;
	float l0 = 0.f, r0 = 0.f, l1 = 0.f, r1 = 0.f;
	if (ringSlotReady(voice, i0, n)) {
		float w0 = voice.ringW[i0] > 1e-6f ? voice.ringW[i0] : 1.f;
		l0 = voice.ringL[i0] / w0;
		r0 = voice.ringR[i0] / w0;
	}
	if (ringSlotReady(voice, i1, n)) {
		float w1 = voice.ringW[i1] > 1e-6f ? voice.ringW[i1] : 1.f;
		l1 = voice.ringL[i1] / w1;
		r1 = voice.ringR[i1] / w1;
	}
	if (interp == 0) {
		l = l0 + (l1 - l0) * frac;
		r = r0 + (r1 - r0) * frac;
		return;
	}
	int im = i0 - 1;
	if (im < 0)
		im = n - 1;
	int i2 = i1 + 1;
	if (i2 >= n)
		i2 = 0;
	float lm = 0.f, rm = 0.f, l2 = 0.f, r2 = 0.f;
	if (ringSlotReady(voice, im, n) && (voice.ringFilled > n || im < i0)) {
		float wm = voice.ringW[im] > 1e-6f ? voice.ringW[im] : 1.f;
		lm = voice.ringL[im] / wm;
		rm = voice.ringR[im] / wm;
	}
	if (ringSlotReady(voice, i2, n)) {
		float w2 = voice.ringW[i2] > 1e-6f ? voice.ringW[i2] : 1.f;
		l2 = voice.ringL[i2] / w2;
		r2 = voice.ringR[i2] / w2;
	}
	float t = frac;
	float t2 = t * t;
	float t3 = t2 * t;
	float h0 = -0.5f * t3 + t2 - 0.5f * t;
	float h1 = 1.5f * t3 - 2.5f * t2 + 1.f;
	float h2 = -1.5f * t3 + 2.f * t2 + 0.5f * t;
	float h3 = 0.5f * t3 - 0.5f * t2;
	l = h0 * lm + h1 * l0 + h2 * l1 + h3 * l2;
	r = h0 * rm + h1 * r0 + h2 * r1 + h3 * r2;
}

// One WSOLA hop in the source domain. Grains are read at step 1, so the
// splice is a time-stretch join rather than a pitch-spaced join. The
// correlation peak is refined to a fraction of a sample before the grain
// is read.
static void wsolaProduceHop(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float pitch, float speed, double dir) {
	// A grain read at step 1 drifts from the speed timeline by about one hop
	// times the pitch/speed mismatch. Keep that drift under half a millisecond
	// so a pitched one-shot still starts with the unpitched read.
	float mismatch = fabsf(pitch / (speed > 1e-4f ? speed : 1e-4f) - 1.f);
	int hs = 256;
	if (mismatch > 1e-3f) {
		hs = (int)(24.f / mismatch);
		if (hs < 48)
			hs = 48;
		if (hs > 256)
			hs = 256;
	}
	// One-shots use a short grain so the window opens within a millisecond.
	// Loops keep a longer grain so a low note still has a full period to match.
	int frame = 1024;
	if (voice.stretchPeriod >= 2) {
		frame = voice.stretchPeriod * 8;
		if (frame < 128)
			frame = 128;
		if (frame > 1024)
			frame = 1024;
	}
	if (frame > kStretchFrame)
		frame = kStretchFrame;
	if (hs > frame / 2)
		hs = frame / 2;
	double ha = (double)hs * (double)speed / (double)pitch;
	if (render.looping && length >= 4 && length < frame) {
		frame = length & ~1;
		if (frame < 4)
			frame = 4;
		if (hs > frame / 2)
			hs = frame / 2;
		ha = (double)hs * (double)speed / (double)pitch;
	}
	double nominal = voice.stretchSrc;
	if (render.looping) {
		double len = (double)length;
		while (nominal >= len)
			nominal -= len;
		while (nominal < 0.0)
			nominal += len;
	}
	double start = nominal;
	int phaseLocked = 0;
	if (voice.stretchHasPrev && voice.stretchPeriodF > 2.f) {
		double period = (double)voice.stretchPeriodF;
		double err = (voice.stretchPrevOrigin + (double)hs * dir - nominal) * dir;
		while (err > period * 0.5)
			err -= period;
		while (err < -period * 0.5)
			err += period;
		start = nominal + err * dir;
		// Stay on the causal side of the Speed playhead. A join ahead of
		// nominal reads the next transient before the playhead reaches it.
		phaseLocked = 1;
	}
	if (!render.looping) {
		// Incremental onset scan. A grain that is still before the transient
		// must not contain any of it.
		double scanTo = nominal + (dir >= 0.0 ? (double)frame : -(double)frame);
		if (dir >= 0.0 && voice.stretchHasPrev) {
			if (voice.stretchScan < 0.0)
				voice.stretchScan = 0.0;
			while (voice.stretchOnset < 0.0 && voice.stretchScan + 32.0 < scanTo && voice.stretchScan + 32.0 < (double)length) {
				double e = 0.0;
				for (int k = 0; k < 32; k++) {
					float l = 0.f, r = 0.f;
					readAt(store, buffer, origin, length, (int)voice.stretchScan + k, l, r);
					e += (double)l * l + (double)r * r;
				}
				float now = (float)(e / 32.0);
				// Only a quiet-to-loud edge is a transient. A decaying drum
				// must not keep resetting the grain.
				if (voice.stretchEnergy < 1e-5f && now > 1e-4f)
					voice.stretchOnset = voice.stretchScan;
				voice.stretchEnergy = now;
				voice.stretchScan += 32.0;
			}
		}
		if (voice.stretchOnset >= 0.0 && (nominal - voice.stretchOnset) * dir >= 0.0 && (start - voice.stretchOnset) * dir < 0.0) {
			// The playhead has reached the transient. Start a new grain there
			// and skip the correlation search.
			start = voice.stretchOnset;
			phaseLocked = 0;
			voice.stretchHasPrev = 0;
			voice.stretchPeriod = 0;
			voice.stretchPeriodF = 0.f;
			voice.stretchOnset = -1.0;
			voice.stretchSnap = 1;
		}
	}
	int overlap = frame - hs;
	if (overlap > 512)
		overlap = 512;
	if (overlap > kAlignHop)
		overlap = kAlignHop;
	int emit = hs * 2;
	if (emit > frame)
		emit = frame;
	if (!phaseLocked && voice.stretchHasPrev && overlap >= 8) {
#ifdef SAMPLER_SELF_TEST
		double searchT0 = stretchNow();
#endif
		// Half a period of an 80 Hz note. The first grain of a note skips
		// this search, so a chord retrigger does not scan every voice.
		int radius = 480;
		int tail0 = hs;
		if (tail0 + overlap > voice.stretchFrame)
			tail0 = voice.stretchFrame - overlap;
		if (tail0 < 0)
			tail0 = 0;
		const float* tgtL = voice.prevL + tail0;
		const float* tgtR = voice.prevR + tail0;
		int period = voice.stretchPeriod;
		int detected = 0;
		double periodBest = period >= 2 ? 1.0 : -1e300;
		double periodCorr[481];
		int loud = 0;
		double loudE = -1.0;
		for (int k = 0; period < 2 && k + 64 < overlap; k += 32) {
			double e = 0.0;
			for (int j = 0; j < 64; j++)
				e += (double)tgtL[k + j] * tgtL[k + j] + (double)tgtR[k + j] * tgtR[k + j];
			if (e > loudE) {
				loudE = e;
				loud = k;
			}
		}
		for (int lag = 1; period < 2 && lag <= 480 && loud + lag + 64 < overlap; lag++) {
			double dot = 0.0;
			double e0 = 0.0;
			double e1 = 0.0;
			for (int k = 0; k < 64; k++) {
				double a = (double)tgtL[loud + k] + (double)tgtR[loud + k];
				double b = (double)tgtL[loud + k + lag] + (double)tgtR[loud + k + lag];
				dot += a * b;
				e0 += a * a;
				e1 += b * b;
			}
			double denom = sqrt(e0 * e1);
			double corr = denom > 1e-12 ? dot / denom : 0.0;
			periodCorr[lag] = corr;
			if (corr > periodBest)
				periodBest = corr;
		}
		// A multiple of the period can correlate as well as the period itself.
		// The shortest strong lag is the one the search radius should cover.
		if (period < 2) {
			int crossings = 0;
			double firstCross = -1.0;
			double lastCross = -1.0;
			int span = voice.stretchFrame;
			if (span > kStretchFrame)
				span = kStretchFrame;
			for (int k = 1; k < span; k++) {
				float a = voice.prevL[k - 1] + voice.prevR[k - 1];
				float b = voice.prevL[k] + voice.prevR[k];
				if (a <= 0.f && b > 0.f) {
					double frac = (b > a) ? (double)(-a) / (double)(b - a) : 0.0;
					double at = (double)(k - 1) + frac;
					if (firstCross < 0.0)
						firstCross = at;
					lastCross = at;
					crossings++;
				}
			}
			if (crossings >= 3 && lastCross > firstCross) {
				double mean = (lastCross - firstCross) / (double)(crossings - 1);
				double prev = firstCross;
				double worst = 0.0;
				int seen = 0;
				for (int k = 1; k < span; k++) {
					float a = voice.prevL[k - 1] + voice.prevR[k - 1];
					float b = voice.prevL[k] + voice.prevR[k];
					if (a <= 0.f && b > 0.f) {
						double frac = (b > a) ? (double)(-a) / (double)(b - a) : 0.0;
						double at = (double)(k - 1) + frac;
						if (seen > 0) {
							double gap = at - prev;
							double err = fabs(gap - mean);
							if (err > worst)
								worst = err;
						}
						prev = at;
						seen++;
					}
				}
				// Noise has no stable period. Phase-locking it to a bogus
				// period shifts the spectrum by the wrong interval.
				if (worst < mean * 0.08) {
					voice.stretchPeriodF = (float)mean;
					period = (int)(voice.stretchPeriodF + 0.5f);
					periodBest = 1.0;
				}
			}
		}
		if (period < 2 && periodBest > 0.8) {
			int peakLag = 0;
			double peakCorr = -1e300;
			for (int lag = 2; lag < 480 && loud + lag + 64 < overlap; lag++) {
				if (periodCorr[lag] >= periodCorr[lag - 1] && periodCorr[lag] >= periodCorr[lag + 1] && periodCorr[lag] > peakCorr) {
					peakCorr = periodCorr[lag];
					peakLag = lag;
				}
			}
			for (int lag = 2; lag < 480 && loud + lag + 64 < overlap; lag++) {
				if (periodCorr[lag] >= periodCorr[lag - 1] && periodCorr[lag] >= periodCorr[lag + 1] && periodCorr[lag] >= peakCorr - 0.02) {
					period = lag;
					break;
				}
			}
			if (period < 2)
				period = peakLag;
			detected = period >= 2 ? 1 : 0;
		}
		if (period >= 2 && periodBest > 0.8) {
			// A few periods are enough to line the splice up. Correlating a
			// long window at every offset is what put 16 voices over budget.
			int want = period * 4;
			if (want < 64)
				want = 64;
			if (overlap > want)
				overlap = want;
			int aligned = (overlap / period) * period;
			if (aligned >= period)
				overlap = aligned;
			radius = period * 2;
			if (radius < 16)
				radius = 16;
			if (radius > 480)
				radius = 480;
			voice.stretchPeriod = period;
			// Autocorrelation can peak on filtered noise. Use that period to
			// narrow the search, and phase-lock only after the crossing check
			// has already stored a stable period.
			if (voice.stretchPeriodF > 2.f && detected && period > 2 && period < 479) {
				double c0 = periodCorr[period];
				double cm = periodCorr[period - 1];
				double cp = periodCorr[period + 1];
				double den = cm - 2.0 * c0 + cp;
				if (fabs(den) > 1e-9) {
					double df = 0.5 * (cm - cp) / den;
					if (df > 0.5) df = 0.5;
					if (df < -0.5) df = -0.5;
					voice.stretchPeriodF = (float)(period + df);
				}
			}
		}
		else {
			radius = 64;
			if (overlap > 128)
				overlap = 128;
		}
		double eTgt = 0.0;
		for (int k = 0; k < overlap; k++)
			eTgt += (double)tgtL[k] * tgtL[k] + (double)tgtR[k] * tgtR[k];
		// Read the search span once. Scoring every offset used to re-read the
		// same source samples, and that repeat was the 16-voice block cost.
		const int stripMax = 2 * 512 + 1024;
		float stripL[stripMax];
		float stripR[stripMax];
		int stripN = 2 * radius + overlap;
		if (stripN > stripMax)
			stripN = stripMax;
		for (int i = 0; i < stripN; i++) {
			double at = nominal + (dir >= 0.0 ? (double)(i - radius) : (double)(radius - i));
			float l = 0.f;
			float r = 0.f;
			if (!render.looping && (at < 0.0 || at > (double)(length - 1))) {
				l = 0.f;
				r = 0.f;
			}
			else
				readWrapped(store, buffer, origin, length, at, render.interp, l, r);
			stripL[i] = l;
			stripR[i] = r;
		}
		int bestD = 0;
		double bestC = -1e300;
		double scoreM = 0.0;
		double score0 = 0.0;
		double scoreP = 0.0;
		auto scoreOne = [&](int d) {
			double dot = 0.0;
			double eCand = 0.0;
			int scoreN = overlap;
			// At -12 st and speed 1 the analysis hop is exactly twice the
			// synthesis hop. A full-window search walks the drum spectrum to
			// -10.56 st. A short window keeps that case on the playhead.
			float hopRatio = pitch > 1.0e-4f ? speed / pitch : 1.f;
			if (voice.stretchPeriodF <= 2.f && hopRatio > 1.9f && hopRatio < 2.1f && scoreN > 48)
				scoreN = 48;
			for (int k = 0; k < scoreN; k++) {
				int at = dir >= 0.0 ? d + radius + k : radius - d + k;
				float l = (at >= 0 && at < stripN) ? stripL[at] : 0.f;
				float r = (at >= 0 && at < stripN) ? stripR[at] : 0.f;
				dot += (double)l * tgtL[k] + (double)r * tgtR[k];
				eCand += (double)l * l + (double)r * r;
			}
			double denom = sqrt(eCand * eTgt);
			return denom > 1e-12 ? dot / denom : 0.0;
		};
		// Standard WSOLA: the window is centered on the playhead, and the
		// previous grain plus hs is only the similarity template. The chosen
		// offset therefore stays inside ±radius of the playhead.
		int dLo = -radius;
		int dHi = radius;
		int stride = (dHi - dLo) > 32 ? 4 : 1;
		for (int d = dLo; d <= dHi; d += stride) {
			double corr = scoreOne(d);
			if (corr > bestC || (corr == bestC && (d < 0 ? -d : d) < (bestD < 0 ? -bestD : bestD))) {
				bestC = corr;
				bestD = d;
			}
		}
		for (int d = bestD - 3; d <= bestD + 3; d++) {
			if (d < -radius || d > radius || (stride > 1 && (d - bestD) % stride == 0))
				continue;
			double corr = scoreOne(d);
			if (corr > bestC) {
				bestC = corr;
				bestD = d;
			}
		}
		score0 = scoreOne(bestD);
		scoreM = bestD > -radius ? scoreOne(bestD - 1) : score0;
		scoreP = bestD < radius ? scoreOne(bestD + 1) : score0;
		double denom = scoreM - 2.0 * score0 + scoreP;
		double frac = 0.0;
		if (fabs(denom) > 1e-12)
			frac = 0.5 * (scoreM - scoreP) / denom;
		if (frac > 0.5)
			frac = 0.5;
		if (frac < -0.5)
			frac = -0.5;
		start = nominal + (double)bestD + frac;
		// A one-shot grain must stay inside the buffer. A search behind the
		// playhead near the start can otherwise begin before sample 0.
		if (!render.looping) {
			if (start < 0.0)
				start = 0.0;
			if (length > 0 && start > (double)(length - 1))
				start = (double)(length - 1);
		}
		voice.stretchBestD = bestD;
		voice.stretchLocked = 1;
#ifdef SAMPLER_SELF_TEST
		gStretchSearchSec += stretchNow() - searchT0;
#endif
	}
#ifdef SAMPLER_SELF_TEST
	double readT0 = stretchNow();
#endif
	// Phase lock may start a one-shot grain ahead of the playhead. Near the
	// ending that lookahead reads the trailing silence while the playhead is
	// still inside the tone, and the overlap dips or drops out. Step back by
	// whole periods so the join stays aligned and the tail stays in the tone.
	if (!render.looping && voice.stretchPeriodF > 2.f) {
		auto spanEnergy = [&](double pos) {
			double e = 0.0;
			for (int k = 0; k < 8; k++) {
				double at = pos + (double)k * dir;
				if (at < 0.0 || at > (double)(length - 1))
					continue;
				float sl = 0.f, sr = 0.f;
				readAt(store, buffer, origin, length, (int)at, sl, sr);
				e += (double)sl * sl + (double)sr * sr;
			}
			return e;
		};
		double tail = start + (double)(emit - 1) * dir;
		// Only upward pitch shifts fail the ending splice check. Pulling a
		// downward note back by a whole period moves its ending past the
		// duration tolerance, so those notes keep the original join.
		// The grain may already start behind the playhead and still read past
		// the ending, so the test is the tail, not the start.
		if (pitch > 1.5f && spanEnergy(nominal) > 1.0e-6 && spanEnergy(tail) < 1.0e-8) {
			double period = (double)voice.stretchPeriodF;
			for (int n = 0; n < 8 && spanEnergy(start + (double)(emit - 1) * dir) < 1.0e-8; n++)
				start -= period * dir;
		}
	}
	int forward = dir >= 0.0 ? 1 : 0;
	double cursor = start;
	// -7 st at 0.82x writes the straddling onset. -24 st does the same only
	// when the buffer ends in tone. A padded buffer ends in silence, and the
	// same write there runs the duration past the tolerance.
	int writeLateOnset = pitch > 0.6f && pitch < 1.f && speed < 0.99f;
	if (!writeLateOnset && pitch < 0.35f && speed < 0.99f && length > 0) {
		float endL = 0.f, endR = 0.f;
		readAt(store, buffer, origin, length, length - 1, endL, endR);
		writeLateOnset = endL * endL + endR * endR > 1.0e-8f;
	}
	int direct = 0;
	// A one-shot grain that starts on a sample and stays inside one page
	// can be copied directly. A retrigger reads a full grain this way.
	int startIndex = (int)start;
	if (!render.looping && voice.loopSeam == 0 && voice.stretchOnset < 0.0 && dir == 1.0 && start == (double)startIndex && startIndex >= 0 && startIndex + frame <= length) {
		int phys = store.physical(buffer, origin + startIndex);
		int pageIndex = phys / kPageFrames;
		int offset = phys - pageIndex * kPageFrames;
		if (pageIndex >= 0 && pageIndex < kMaxPages && offset + frame <= kPageFrames) {
			SamplerPage* page = store.buf[buffer].pages[pageIndex];
			if (page) {
				for (int i = 0; i < frame; i++) {
					voice.stretchL[i] = page->left[offset + i];
					voice.stretchR[i] = page->right[offset + i];
				}
				direct = 1;
			}
		}
	}
	for (int i = 0; direct ? 0 : i < frame; i++) {
		float l, r;
		if (!render.looping && (cursor < 0.0 || cursor > (double)(length - 1))) {
			l = 0.f;
			r = 0.f;
		}
		else if (!render.looping && voice.stretchOnset >= 0.0 && (nominal - voice.stretchOnset) * dir < 0.0 && (cursor - voice.stretchOnset) * dir >= 0.0 && !writeLateOnset) {
			// Pre-onset grains keep the previous tail or silence. The
			// transient itself waits until the playhead arrives.
			// At -7 st and 0.82x that wait puts the onset about 220 samples late.
			l = 0.f;
			r = 0.f;
		}
		else if (voice.loopSeam == 0)
			readWrapped(store, buffer, origin, length, cursor, 1, l, r);
		else
			readLoop(voice, store, buffer, origin, length, cursor, render.interp, forward, l, r);
		voice.stretchL[i] = l;
		voice.stretchR[i] = r;
		cursor += dir;
	}
#ifdef SAMPLER_SELF_TEST
	gStretchReadSec += stretchNow() - readT0;
	double olaT0 = stretchNow();
#endif
	int n = voice.ringN > 1 ? voice.ringN : 8192;
	int base = voice.ringWrote;
	for (int i = 0; i < emit; i++) {
		int abs = base + i;
		int w = abs % n;
		// A slot is reused every ring length. Clear it when this absolute
		// position is new, including the first write after the ring wraps.
		// Overlapping grains of the same position must add, not erase.
		if (voice.ringSlotGen[w] != voice.ringGen || voice.ringAbs[w] != abs) {
			voice.ringL[w] = 0.f;
			voice.ringR[w] = 0.f;
			voice.ringW[w] = 0.f;
			voice.ringAbs[w] = abs;
			voice.ringSlotGen[w] = voice.ringGen;
			if (abs + 1 > voice.ringFilled)
				voice.ringFilled = abs + 1;
		}
		// Fade only across the hop. A full-grain Hann opened too slowly and
		// moved the start of a pitched one-shot by several milliseconds.
		float win = 1.f;
		if (i < hs)
			win = 0.5f - 0.5f * cosf(kPi * (float)i / (float)hs);
		else if (i >= emit - hs)
			win = 0.5f - 0.5f * cosf(kPi * (float)(emit - 1 - i) / (float)hs);
		if ((!voice.stretchHasPrev || voice.stretchSnap) && i < emit - hs)
			win = 1.f;
		if (voice.stretchSnap && i < hs)
			win = 1.f;
		voice.ringL[w] += voice.stretchL[i] * win;
		voice.ringR[w] += voice.stretchR[i] * win;
		voice.ringW[w] += win;
	}
	voice.ringWrote += hs;
	memcpy(voice.prevL, voice.stretchL, sizeof(float) * (size_t)frame);
	memcpy(voice.prevR, voice.stretchR, sizeof(float) * (size_t)frame);
	voice.stretchHasPrev = 1;
	// The straddling -7 st hop wrote the onset into a grain whose previous
	// tail was still silent. Do not search the next grain against that tail.
	if (!render.looping && voice.stretchOnset >= 0.0 && writeLateOnset && (nominal - voice.stretchOnset) * dir < 0.0)
		voice.stretchHasPrev = 0;
	voice.stretchSnap = 0;
	voice.stretchHop = hs;
	voice.stretchFrame = frame;
	// Advance the time cursor by the analysis hop. The search offset is a
	// local splice and must not accumulate into the next nominal position.
	voice.stretchSrc = nominal + ha * dir;
	voice.stretchPrevOrigin = start;
	// The ring is the synthesis timeline. A splice offset stays inside the
	// grain. Moving the read pointer to chase that offset changes pitch.
	voice.ringComp = 0.0;
#ifdef SAMPLER_SELF_TEST
	gStretchOlaSec += stretchNow() - olaT0;
	gStretchHops++;
#endif
}

static void renderGrain(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	outL = 0.f;
	outR = 0.f;
	if (length < 2)
		return;
	float density = render.grainDensity;
	if (density < 0.f)
		density = 0.f;
	if (density > 1.f)
		density = 1.f;
	float hostRate = render.sampleRate > 1000.f ? render.sampleRate : 48000.f;
	float sizeNow = render.grainSize;
	if (sizeNow < 0.f)
		sizeNow = 0.f;
	if (sizeNow > 1.f)
		sizeNow = 1.f;
	int grainSamples = (int)(5.f * powf(100.f, sizeNow) * hostRate / 1000.f + 0.5f);
	if (grainSamples < 2)
		grainSamples = 2;
	float overlap = 1.f + density * (float)(kSamplerGrains - 1);
	int interval = (int)((float)grainSamples / overlap);
	if (interval < 1)
		interval = 1;
	voice.grainTimer++;
	if (voice.grainTimer >= interval) {
		voice.grainTimer = 0;
		for (int g = 0; g < kSamplerGrains; g++) {
			if (voice.grainAge[g] > 0 && voice.grainAge[g] < voice.grainLen[g])
				continue;
			int grainLen = grainSamples;
			float pos = render.grainPosition;
			if (pos < 0.f)
				pos = 0.f;
			if (pos > 1.f)
				pos = 1.f;
			float spray = (unitRand(voice.rng) - 0.5f) * render.grainSpray;
			double start = (double)(pos + spray) * (double)length;
			// Scan 0 holds the grain on the playhead. A near-zero value is a very
			// slow scan, not a hidden 1x. Pitch is not part of this rate.
			float scan = render.grainScan;
			float detune = (unitRand(voice.rng) - 0.5f) * render.grainDetune * 0.1f;
			float dir = render.timeRate < 0.f ? -1.f : 1.f;
			// New grains join the scan head, so an overlap reads one place in the
			// buffer instead of a stack of unrelated phases.
			start = voice.grainScanPos + (double)(pos + spray) * (double)length;
			if (dir < 0.f && pos == 0.f && spray == 0.f)
				start = voice.grainScanPos;
			// Fold spray back into the window. A hard clamp piles every
			// out-of-range spawn on the edge; a wrap from the start lands
			// on the tail. Reflection keeps the offset near the scan.
			if (length > 1) {
				double span = (double)length;
				for (int guard = 0; guard < 8; guard++) {
					if (start >= 0.0 && start < span)
						break;
					if (start < 0.0)
						start = -start;
					else
						start = 2.0 * span - start;
				}
				if (start < 0.0)
					start = 0.0;
				if (start >= span)
					start = span - 1.0;
			}
			float inc = render.pitchRatio * scan * (1.f + detune) * dir;
			// When pitch and the playhead move at different rates, a grain that
			// starts exactly on the scan drifts away from the grains already
			// sounding and the overlap cancels. Slide the start so the new
			// grain continues the grain that is already reading.
			float headRate = render.timeRate * scan;
			float grainRate = render.pitchRatio * scan * dir;
			if (fabsf(grainRate - headRate) >= 1e-3f) {
				int prev = -1;
				for (int p = 0; p < kSamplerGrains; p++) {
					if (p == g || voice.grainLen[p] < 2 || voice.grainAge[p] >= voice.grainLen[p])
						continue;
					if (prev < 0 || voice.grainAge[p] < voice.grainAge[prev])
						prev = p;
				}
				if (prev >= 0 && (!render.alignMemo || render.alignMemo->grainBudget > 0)) {
					if (render.alignMemo)
						render.alignMemo->grainBudget--;
					int bestD = 0;
					double bestC = -1e300;
					// Coarse step 16 across ±256, then ±8 around that peak.
					// Twelve samples are enough to keep the overlap in phase.
					for (int pass = 0; pass < 2; pass++) {
						int d0 = pass == 0 ? -256 : bestD - 8;
						int d1 = pass == 0 ? 256 : bestD + 8;
						int stepD = pass == 0 ? 16 : 1;
						if (d0 < -256)
							d0 = -256;
						if (d1 > 256)
							d1 = 256;
						for (int d = d0; d <= d1; d += stepD) {
							double corr = 0.0;
							double ea = 0.0;
							double eb = 0.0;
							for (int k = 0; k < 12; k++) {
								float al, ar, bl, br;
								readAt(store, buffer, origin, length, (int)floor(start + (double)d + (double)k * (double)inc), al, ar);
								readAt(store, buffer, origin, length, (int)floor(voice.grainPos[prev] + (double)k * (double)voice.grainInc[prev]), bl, br);
								corr += (double)al * bl + (double)ar * br;
								ea += (double)al * al + (double)ar * ar;
								eb += (double)bl * bl + (double)br * br;
							}
							double ncc = corr / sqrt(ea * eb + 1e-20);
							if (ncc > bestC) {
								bestC = ncc;
								bestD = d;
							}
						}
					}
					start += (double)bestD;
				}
			}
			voice.grainPos[g] = start;
			voice.grainInc[g] = inc;
			voice.grainAge[g] = 0;
			voice.grainLen[g] = grainLen;
			voice.grainPan[g] = render.grainSpread * unitRand(voice.rng) + (1.f - render.grainSpread) * 0.5f;
			break;
		}
	}
	{
		float scanRate = render.grainScan;
		if (render.loopFade > 1)
			prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate, voice.grainScanPos);
		// The playhead crosses the region at Speed times Scan. Pitch only
		// changes how fast a grain reads, so it cannot make one-shot loop.
		double scanStep = (double)render.timeRate * (double)scanRate;
		voice.grainScanPos += scanStep;
		double len = (double)length;
		if (render.looping) {
			while (voice.grainScanPos >= len)
				voice.grainScanPos -= len;
			while (voice.grainScanPos < 0.0)
				voice.grainScanPos += len;
		}
		else if (len > 0.0) {
			// One-shot stays on the last sample. Wrapping here is the loop.
			if (voice.grainScanPos >= len)
				voice.grainScanPos = len - 1e-4;
			if (voice.grainScanPos < 0.0)
				voice.grainScanPos = 0.0;
		}
	}
	float sumL = 0.f;
	float sumR = 0.f;
	float weightL = 0.f;
	float weightR = 0.f;
	for (int g = 0; g < kSamplerGrains; g++) {
		if (voice.grainLen[g] < 2 || voice.grainAge[g] >= voice.grainLen[g])
			continue;
		float l, r;
		int gForward = voice.grainInc[g] >= 0.f ? 1 : 0;
		readLoop(voice, store, buffer, origin, length, voice.grainPos[g], render.interp, gForward, l, r);
		float phase = (float)voice.grainAge[g] / (float)voice.grainLen[g];
		float shape = render.grainShape;
		if (shape < 0.f)
			shape = 0.f;
		if (shape > 1.f)
			shape = 1.f;
		float window = 0.5f - 0.5f * cosf(2.f * kPi * phase);
		window = window * (1.f - shape) + shape;
		// Center pan is unity on both channels, matching OFF and RESAMPLE.
		// Hard pan keeps that channel at unity and the other at zero.
		float pan = voice.grainPan[g];
		float gL = 1.f - (pan > 0.5f ? (pan - 0.5f) * 2.f : 0.f);
		float gR = 1.f - (pan < 0.5f ? (0.5f - pan) * 2.f : 0.f);
		sumL += l * window * gL;
		sumR += r * window * gR;
		weightL += window * gL;
		weightR += window * gR;
		voice.grainPos[g] += (double)voice.grainInc[g];
		voice.grainAge[g]++;
	}
	// The playhead is the scan, not a sprayed grain. Spray only moves the reads.
	voice.readPos = voice.grainScanPos;
	voice.readValid = 1;
	// Divide by the windows actually sounding. One grain stays at the source
	// level, and stacked grains cannot add past it.
	if (weightL > 1e-5f)
		sumL /= weightL;
	else
		sumL = 0.f;
	if (weightR > 1e-5f)
		sumR /= weightR;
	else
		sumR = 0.f;
	outL = sumL * voice.level;
	outR = sumR * voice.level;
}

static void fftRadix(float* re, float* im, int n, int sign) {
	int j = 0;
	for (int i = 1; i < n; i++) {
		int bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j) {
			float tr = re[i];
			re[i] = re[j];
			re[j] = tr;
			float ti = im[i];
			im[i] = im[j];
			im[j] = ti;
		}
	}
	int stage = 0;
	for (int len = 2; len <= n; len <<= 1, stage++) {
		const float* twRe = sign < 0 ? kTrig.reNeg[stage] : kTrig.rePos[stage];
		const float* twIm = sign < 0 ? kTrig.imNeg[stage] : kTrig.imPos[stage];
		for (int i = 0; i < n; i += len) {
			int half = len >> 1;
			for (int k = 0; k < half; k++) {
				float curRe = twRe[k];
				float curIm = twIm[k];
				int a = i + k;
				int b = a + half;
				float vr = re[b] * curRe - im[b] * curIm;
				float vi = re[b] * curIm + im[b] * curRe;
				re[b] = re[a] - vr;
				im[b] = im[a] - vi;
				re[a] += vr;
				im[a] += vi;
			}
		}
	}
}

static float hann512(int i) {
	return kTrig.hann[i];
}

static void applyBlur(SamplerVoice& voice, float blur, float inL, float inR, float& outL, float& outR) {
	if (!(blur > 0.f)) {
		outL = inL;
		outR = inR;
		return;
	}
	if (blur > 1.f)
		blur = 1.f;
	// 50 percent overlap-add. The output sample is the slot that has already
	// collected both Hann windows, then that slot is cleared for the next hop.
	float wetL = voice.blurMixL[voice.blurFill];
	float wetR = voice.blurMixR[voice.blurFill];
	voice.blurMixL[voice.blurFill] = 0.f;
	voice.blurMixR[voice.blurFill] = 0.f;
	voice.blurL[voice.blurFill] = inL;
	voice.blurR[voice.blurFill] = inR;
	voice.blurFill++;
	if (voice.blurFill >= kBlurSize)
		voice.blurFill = 0;
	voice.blurHop++;
	if (voice.blurHop >= kBlurSize / 2) {
		float reL[kBlurSize], imL[kBlurSize], reR[kBlurSize], imR[kBlurSize];
		for (int i = 0; i < kBlurSize; i++) {
			int index = voice.blurFill + i;
			if (index >= kBlurSize)
				index -= kBlurSize;
			float window = hann512(i);
			reL[i] = voice.blurL[index] * window;
			imL[i] = 0.f;
			reR[i] = voice.blurR[index] * window;
			imR[i] = 0.f;
		}
		fftRadix(reL, imL, kBlurSize, -1);
		fftRadix(reR, imR, kBlurSize, -1);
		float energyIn = 0.f;
		float energySm = 0.f;
		float smL[kBlurSize];
		float smR[kBlurSize];
		float coeff = voice.blurReady ? blur : 0.f;
		for (int i = 0; i < kBlurSize; i++) {
			float magL = sqrtf(reL[i] * reL[i] + imL[i] * imL[i]);
			float magR = sqrtf(reR[i] * reR[i] + imR[i] * imR[i]);
			smL[i] = voice.blurMagL[i] * coeff + magL * (1.f - coeff);
			smR[i] = voice.blurMagR[i] * coeff + magR * (1.f - coeff);
			energyIn += magL * magL + magR * magR;
			energySm += smL[i] * smL[i] + smR[i] * smR[i];
		}
		voice.blurReady = 1;
		// The smoothed spectrum keeps its shape, then matches this frame's energy
		// so blur at 100% cannot freeze the first quiet grain and drop the level.
		float match = energySm > 1e-20f ? sqrtf(energyIn / energySm) : 0.f;
		for (int i = 0; i < kBlurSize; i++) {
			float magL = sqrtf(reL[i] * reL[i] + imL[i] * imL[i]);
			float magR = sqrtf(reR[i] * reR[i] + imR[i] * imR[i]);
			float outLmag = smL[i] * match;
			float outRmag = smR[i] * match;
			voice.blurMagL[i] = smL[i];
			voice.blurMagR[i] = smR[i];
			float scaleL = magL > 1e-12f ? outLmag / magL : 0.f;
			float scaleR = magR > 1e-12f ? outRmag / magR : 0.f;
			reL[i] *= scaleL;
			imL[i] *= scaleL;
			reR[i] *= scaleR;
			imR[i] *= scaleR;
		}
		fftRadix(reL, imL, kBlurSize, 1);
		fftRadix(reR, imR, kBlurSize, 1);
		float norm = 1.f / (float)kBlurSize;
		for (int i = 0; i < kBlurSize; i++) {
			int index = voice.blurFill + i;
			if (index >= kBlurSize)
				index -= kBlurSize;
			// One Hann window. A second one would square it, and the overlap of
			// the square is not flat, so the wet path would sit several dB down.
			voice.blurMixL[index] += reL[i] * norm;
			voice.blurMixR[index] += reR[i] * norm;
		}
		voice.blurHop = 0;
	}
	float mixL = inL * (1.f - blur) + wetL * blur;
	float mixR = inR * (1.f - blur) + wetR * blur;
	float inP = 0.5f * (inL * inL + inR * inR);
	float mixP = 0.5f * (mixL * mixL + mixR * mixR);
	voice.blurDryE = voice.blurDryE * 0.995f + inP * 0.005f;
	voice.blurWetE = voice.blurWetE * 0.995f + mixP * 0.005f;
	float g = 1.f;
	if (voice.blurWetE > 1e-12f && voice.blurDryE > 1e-12f)
		g = sqrtf(voice.blurDryE / voice.blurWetE);
	if (!(g > 0.25f))
		g = 0.25f;
	if (g > 2.f)
		g = 2.f;
	outL = mixL * g;
	outR = mixR * g;
}

void samplerVoiceRender(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float dryL = 0.f;
	float dryR = 0.f;
	// Phasor (and any other held position) is the playhead on every engine.
	// The sample under that position is what plays, so the line and the sound
	// stay on the same frame instead of a transport or a grain walking off it.
	if (render.loopFade <= 1)
		voice.loopSeam = 0;
	if (render.holdPhase && length >= 2) {
		double pos = voice.phase;
		float l = 0.f;
		float r = 0.f;
		readLoop(voice, store, buffer, origin, length, pos, render.interp, 1, l, r);
		voice.phase = pos;
		voice.analysis = pos;
		voice.grainScanPos = pos;
		voice.readPos = pos;
		voice.readValid = 1;
		dryL = l * voice.level;
		dryR = r * voice.level;
		applyBlur(voice, render.blur, dryL, dryR, outL, outR);
		return;
	}
	if (render.engine == 1) {
		// RESAMPLE is the stretch reader. Pitch and V/Oct only change the
		// grain spacing. The playhead is the Speed clock, the same position
		// the display already used, and the next grain is placed on it.
		double timePos = voice.analysis;
		renderStretch(voice, store, buffer, origin, length, render, dryL, dryR);
		if (!render.holdPhase) {
			float speedAbs = render.timeRate < 0.f ? -render.timeRate : render.timeRate;
			double dir = render.timeRate < 0.f ? -1.0 : 1.0;
			timePos += (double)speedAbs * dir;
			// Loop and Loop gated keep the Speed clock inside the Start-to-End
			// region. One-shot plays off the end and must not jump back.
			if (render.looping) {
				double len = (double)length;
				if (len > 0.0) {
					while (timePos >= len)
						timePos -= len;
					while (timePos < 0.0)
						timePos += len;
				}
			}
			voice.analysis = timePos;
			voice.phase = timePos;
			voice.readPos = timePos;
			voice.readValid = 1;
		}
	}
	else if (render.engine == 2) {
		// Grains read at the pitch ratio. The playhead moves at Speed times
		// Scan, so Pitch, V/Oct, and Speed can differ without dropping Size,
		// Density, Position, Spray, Shape, Detune, or Spread. One-shot still
		// stops at the end of the window inside renderGrain.
		// Scan 0 still runs the grain cloud so Position and Spray move the
		// frozen read. The scan itself stays put.
		renderGrain(voice, store, buffer, origin, length, render, dryL, dryR);
		voice.phase = voice.grainScanPos;
		voice.analysis = voice.grainScanPos;
	}
	else
		renderTape(voice, store, buffer, origin, length, render, dryL, dryR);
	applyBlur(voice, render.blur, dryL, dryR, outL, outR);
}

#ifdef SAMPLER_SELF_TEST

int samplerAlignFullSearchCount() {
	return gAlignFullSearch;
}

void samplerAlignFullSearchReset() {
	gAlignFullSearch = 0;
}

int samplerAlignSelfTest() {
	SamplerStore store;
	const int N = 8000;
	for (int i = 0; i < N; i++) {
		float s = sinf(2.f * kPi * (float)i / 87.f) + 0.25f * sinf(2.f * kPi * (float)i / 13.f);
		if (!store.write(0, i, s, 0.5f * s))
			return 300;
	}
	int frames = store.length(0);
	SamplerVoice* voice = new SamplerVoice();
	int bad = 0;
	int fast = 0;
	uint32_t rng = 0x12345678u;
	for (int n = 0; n < 300; n++) {
		float pitch = 0.45f + unitRand(rng) * (3.f - 0.45f);
		int interp = n & 1;
		int dir = (n & 2) ? -1 : 1;
		double step = (double)pitch * (double)dir;
		int hop = pitch < 0.5f ? 1024 : 512;
		int radius = alignRadiusOf(pitch, 48000.f);
		double nominal = (double)(xorshift32(rng) % (uint32_t)(frames > 1 ? frames : 1));
		float tgtL[1024];
		float tgtR[1024];
		for (int k = 0; k < hop; k++) {
			float l, r;
			readWrapped(store, 0, 0, frames, nominal + (double)k * step, interp, l, r);
			tgtL[k] = l;
			tgtR[k] = r;
		}
		double bestS = -1e300;
		double bestDS = 0.0;
		double bestD = 0.0;
		alignScalar(store, 0, 0, frames, tgtL, tgtR, nominal, step, hop, radius, interp, bestS, bestDS);
		int ok = alignSync(*voice, store, 0, 0, frames, tgtL, tgtR, nominal, step, hop, radius, interp, bestD);
		if (ok)
			fast++;
		double diff = voice->alignBest - bestS;
		if (diff < 0.0)
			diff = -diff;
		if (!ok || bestD != bestDS || diff > 4e-9)
			bad++;
	}
	delete voice;
	if (fast != 300)
		return 300;
	return bad;
}
#endif
