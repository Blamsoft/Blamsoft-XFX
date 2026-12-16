#include "sampler_voice.h"
#include "types.h"
#include "simd.h"
#include "resample.h"
#include "circular.h"
#include "sampler_simd4.h"
#include <math.h>
#include <string.h>

static const float kPi = 3.14159265358979323846f;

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

static void readAt(SamplerStore& store, int buffer, int origin, int length, int index, float& l, float& r) {
	while (index < 0)
		index += length;
	while (index >= length)
		index -= length;
	store.read(buffer, origin + index, l, r);
}

static void readWrapped(SamplerStore& store, int buffer, int origin, int length, double pos, int interp, float& l, float& r);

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
	(void)wantN;
	(void)sampleRate;
	float nat = 1e-5f;
	int scan = length - 1;
	if (scan > 4096)
		scan = 4096;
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
	float minErr = 1e9f;
	for (int i = 1; i < length; i++) {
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
	for (int i = 1; i < length; i++) {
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
static void prepareLoopSeam(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, int wantN, float sampleRate) {
	if (voice.loopSeam != 0 || length < 4)
		return;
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
		return;
	}
	int total = store.length(buffer);
	int pre = origin;
	if (pre < 0)
		pre = 0;
	int post = total - (origin + length);
	if (post < 0)
		post = 0;
	int n = wantN;
	if (n > length / 2)
		n = length / 2;
	if (pre > 0) {
		if (n > pre)
			n = pre;
		if (n >= 2) {
			voice.loopFadeN = n;
			voice.loopSeam = 1;
		}
	}
	if (voice.loopSeam == 0 && post > 0) {
		n = wantN;
		if (n > length / 2)
			n = length / 2;
		if (n > post)
			n = post;
		if (n >= 2) {
			voice.loopFadeN = n;
			voice.loopSeam = 2;
		}
	}
	if (voice.loopSeam == 0) {
		selectInLoopSeam(voice, store, buffer, origin, length, wantN, sampleRate);
		return;
	}
	n = voice.loopFadeN;
	double dot = 0.0;
	double ea = 0.0;
	double eb = 0.0;
	int stride = n > 64 ? n / 64 : 1;
	if (stride < 1)
		stride = 1;
	for (int i = 0; i < n; i += stride) {
		float al, ar2, bl, br2;
		if (voice.loopSeam == 1) {
			store.read(buffer, origin + length - n + i, al, ar2);
			store.read(buffer, origin - n + i, bl, br2);
		}
		else {
			store.read(buffer, origin + i, al, ar2);
			store.read(buffer, origin + length + i, bl, br2);
		}
		dot += (double)al * bl + (double)ar2 * br2;
		ea += (double)al * al + (double)ar2 * ar2;
		eb += (double)bl * bl + (double)br2 * br2;
	}
	float corr = (float)(dot / sqrt(ea * eb + 1e-20));
	voice.loopLaw = corr > 0.25f ? 0 : 1;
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
	if (n > 1 && (mode == 1 || mode == 2 || mode == 3)) {
		if (mode == 1 && forward && local >= len - (double)n) {
			double i = local - (len - (double)n);
			float t = (float)((i + 1.0) / (double)n);
			float tl, tr, pl, pr;
			readWrapped(store, buffer, origin, length, local, interp, tl, tr);
			readAbs(store, buffer, (double)(origin - n) + i, pl, pr);
			mixLaw(tl, pl, t, voice.loopLaw, l);
			mixLaw(tr, pr, t, voice.loopLaw, r);
			return;
		}
		if (mode == 2 && forward && local < (double)n) {
			float t = (float)((local + 1.0) / (double)n);
			float hl, hr, pl, pr;
			readWrapped(store, buffer, origin, length, local, interp, hl, hr);
			readAbs(store, buffer, (double)(origin + length) + local, pl, pr);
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
	}
	readWrapped(store, buffer, origin, length, local, interp, l, r);
}

static void readWrapped(SamplerStore& store, int buffer, int origin, int length, double pos, int interp, float& l, float& r) {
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
	// 0 until a real period is measured. A preset 512 is not a cycle, and a
	// loop that jumps by it cracks and shifts the pitch.
	voice.stretchHop = 0;
	voice.stretchHopExact = 0;
	voice.stretchPhase = grainPhase < 0 ? 0 : grainPhase;
	voice.stretchWait = 0;
	voice.stretchPeriod = 0.0;
	voice.stretchPeriodHold = 0;
	voice.resampleFadeLeft = 0;
	voice.resampleFadeLen = 0;
	voice.resampleFadeJump = 0.0;
	voice.loopSeam = 0;
	voice.loopFadeN = 0;
	voice.loopLaw = 0;
	voice.loopSlip = 0.f;
	voice.grainTimer = 1000000;
	voice.grainScanPos = start;
	voice.blurDryE = 0.f;
	voice.blurWetE = 0.f;
	voice.played = 0.0;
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
	while (voice.phase >= len)
		voice.phase -= len;
	while (voice.phase < 0.0)
		voice.phase += len;
	voice.readPos = voice.phase;
	voice.readValid = 1;
	float l, r;
	if (render.loopFade > 1)
		prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate);
	int forward = rate >= 0.f ? 1 : 0;
	readLoop(voice, store, buffer, origin, length, voice.phase, render.interp, forward, l, r);
	if (!render.holdPhase) {
		voice.phase += (double)rate;
		while (voice.phase >= len)
			voice.phase -= len;
		while (voice.phase < 0.0)
			voice.phase += len;
	}
	out[0] = l * voice.level;
	out[1] = r * voice.level;
	outL = out[0];
	outR = out[1];
}

// Periodic Hann over `frame` samples. With a hop of half that length,
// hann(i) + hann(i + hop) is exactly 1.
static float olaHann(int i, int frame) {
	return 0.5f - 0.5f * cosf(2.f * kPi * (float)i / (float)frame);
}

// Pitch ratios under 0.5 make the output period longer than a 1024-sample
// grain, so the overlap cannot see a whole cycle. Those notes use 2048.
static int stretchFrameFor(float pitch) {
	return pitch < 0.5f ? 2048 : 1024;
}

// Each grain is read at the musical pitch spacing. SPEED only advances the
// nominal hop, which sets the length. The next grain is placed where a
// normalized correlation says its first half continues the previous grain
// at that same spacing. When pitch and speed match, that place is exactly
// the nominal hop, and the overlap-add is the signal a tape read would
// produce. The first hop of a note has nothing to overlap, so it plays the
// slice start at full level.
static void renderStretch(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	if (length < 2) {
		outL = 0.f;
		outR = 0.f;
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
		return;
	}
	int playHop = voice.stretchHop > 1 ? voice.stretchHop : 512;
	if (voice.stretchAge <= 0 || voice.stretchAge >= playHop) {
		float pitch = render.pitchRatio;
		if (pitch < 0.f)
			pitch = -pitch;
		if (pitch < 0.001f)
			pitch = 0.001f;
		double dir = render.timeRate < 0.f ? -1.0 : 1.0;
		double speed = render.timeRate < 0.f ? -(double)render.timeRate : (double)render.timeRate;
		double len = (double)length;
		while (voice.analysis >= len)
			voice.analysis -= len;
		while (voice.analysis < 0.0)
			voice.analysis += len;
		double nominal = voice.analysis;
		double step = (double)pitch * dir;
		int frame = stretchFrameFor(pitch);
		int hop = frame / 2;
		int prevHop = voice.stretchHop;
		int prevFrame = voice.stretchFrame;
		double frameStart = nominal;
		bool continuous = fabs((double)pitch - speed) < 1e-4;
		bool canOverlap = voice.stretchHasPrev && prevHop == hop && prevFrame == frame;
		if (canOverlap) {
			memcpy(voice.prevL, voice.stretchL, sizeof(float) * (size_t)prevFrame);
			memcpy(voice.prevR, voice.stretchR, sizeof(float) * (size_t)prevFrame);
			voice.stretchPrevOrigin = voice.stretchOrigin;
		}
		if (canOverlap && continuous) {
			frameStart = nominal;
			voice.stretchDry = 0;
		}
		else if (canOverlap) {
			float host = render.sampleRate > 1000.f ? render.sampleRate : 48000.f;
			int tenMs = (int)(0.010f * host + 0.5f);
			if (tenMs < 64)
				tenMs = 64;
			int radius = (int)((float)tenMs / pitch + 0.5f);
			if (radius < tenMs)
				radius = tenMs;
			if (radius > 4096)
				radius = 4096;
			int stride = radius > 512 ? 4 : 1;
			double best = -1e300;
			double bestD = 0.0;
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
						// Candidate and target are both the pitch-ratio read.
						// The target is the previous grain's second half, which
						// is where this grain's first half will be mixed in.
						readWrapped(store, buffer, origin, length, at + (double)k * step, render.interp, sl, sr);
						float tl = voice.prevL[hop + k];
						float tr = voice.prevR[hop + k];
						corr += (double)sl * tl + (double)sr * tr;
						eCand += (double)sl * sl + (double)sr * sr;
						eTgt += (double)tl * tl + (double)tr * tr;
					}
					double ncc = corr / sqrt(eCand * eTgt + 1e-20);
					bool closer = ncc >= best && fabs((double)d) < fabs(bestD);
					if (ncc > best || closer) {
						best = ncc;
						bestD = (double)d;
					}
				}
			}
			frameStart = nominal + bestD;
			voice.stretchDry = 0;
		}
		else {
			voice.stretchDry = 1;
		}
		if (render.loopFade > 1)
			prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate);
		int forward = step >= 0.0 ? 1 : 0;
		double cursor = frameStart;
		for (int i = 0; i < frame; i++) {
			float l, r;
			readLoop(voice, store, buffer, origin, length, cursor, render.interp, forward, l, r);
			voice.stretchL[i] = l;
			voice.stretchR[i] = r;
			cursor += step;
		}
		voice.stretchOrigin = frameStart;
		voice.stretchFrame = frame;
		voice.stretchHop = hop;
		voice.analysis = nominal + (double)hop * speed * dir;
		voice.stretchHasPrev = 1;
		voice.stretchAge = 0;
		playHop = hop;
	}
	int age = voice.stretchAge;
	int hop = voice.stretchHop > 1 ? voice.stretchHop : playHop;
	int frame = voice.stretchFrame > 1 ? voice.stretchFrame : hop * 2;
	double dirNow = render.timeRate < 0.f ? -1.0 : 1.0;
	float pitchNow = render.pitchRatio;
	if (pitchNow < 0.f)
		pitchNow = -pitchNow;
	if (pitchNow < 0.001f)
		pitchNow = 0.001f;
	double stepNow = (double)pitchNow * dirNow;
	float l, r;
	if (voice.stretchDry) {
		l = voice.stretchL[age];
		r = voice.stretchR[age];
		voice.readPos = voice.stretchOrigin + (double)age * stepNow;
	}
	else {
		int tail = hop + age;
		if (tail >= frame)
			tail = frame - 1;
		float rise = olaHann(age, frame);
		float fall = olaHann(tail, frame);
		float sum = rise + fall;
		if (sum < 1e-5f)
			sum = 1.f;
		l = (voice.prevL[tail] * fall + voice.stretchL[age] * rise) / sum;
		r = (voice.prevR[tail] * fall + voice.stretchR[age] * rise) / sum;
		if (fall >= rise)
			voice.readPos = voice.stretchPrevOrigin + (double)tail * stepNow;
		else
			voice.readPos = voice.stretchOrigin + (double)age * stepNow;
	}
	voice.readValid = 1;
	voice.stretchAge++;
	outL = l * voice.level;
	outR = r * voice.level;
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
			float scan = render.grainScan;
			if (scan > -0.02f && scan < 0.02f)
				scan = 1.f;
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
			voice.grainPos[g] = start;
			voice.grainInc[g] = render.pitchRatio * scan * (1.f + detune) * dir;
			voice.grainAge[g] = 0;
			voice.grainLen[g] = grainLen;
			voice.grainPan[g] = render.grainSpread * unitRand(voice.rng) + (1.f - render.grainSpread) * 0.5f;
			break;
		}
	}
	{
		float scanRate = render.grainScan;
		if (scanRate > -0.02f && scanRate < 0.02f)
			scanRate = 1.f;
		float dir = render.timeRate < 0.f ? -1.f : 1.f;
		if (render.loopFade > 1)
			prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate);
		double scanStep = (double)render.pitchRatio * (double)scanRate * (double)dir;
		voice.grainScanPos += scanStep;
		double len = (double)length;
		while (voice.grainScanPos >= len)
			voice.grainScanPos -= len;
		while (voice.grainScanPos < 0.0)
			voice.grainScanPos += len;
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
		// Center pan is unity on both channels, matching OFF and STRETCH.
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
	for (int len = 2; len <= n; len <<= 1) {
		float ang = (float)sign * 2.f * kPi / (float)len;
		float wRe = cosf(ang);
		float wIm = sinf(ang);
		for (int i = 0; i < n; i += len) {
			float curRe = 1.f;
			float curIm = 0.f;
			int half = len >> 1;
			for (int k = 0; k < half; k++) {
				int a = i + k;
				int b = a + half;
				float vr = re[b] * curRe - im[b] * curIm;
				float vi = re[b] * curIm + im[b] * curRe;
				re[b] = re[a] - vr;
				im[b] = im[a] - vi;
				re[a] += vr;
				im[a] += vi;
				float nextRe = curRe * wRe - curIm * wIm;
				curIm = curRe * wIm + curIm * wRe;
				curRe = nextRe;
			}
		}
	}
}

static float hann512(int i) {
	return 0.5f - 0.5f * cosf(2.f * kPi * (float)i / (float)(kBlurSize - 1));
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

// Source period, in buffer samples. 0 when the slice is not periodic enough
// to treat a shift of one period as the same waveform.
// Mean source period from positive-going zero crossings. A steady tone or
// saw gives one crossing per cycle, so folding by this period keeps the
// phase. A noisy or multi-crossing wave returns 0 and is not folded.
static void readClamp(SamplerStore& store, int buffer, int origin, int length, double pos, float& l, float& r);

static double sourcePeriodAt(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double pos, int forward, int clampEnds) {
	const int n = 4096;
	double prev = -1.0;
	double sum = 0.0;
	double sumSq = 0.0;
	int cycles = 0;
	float y0 = 0.f;
	int dir = forward ? 1 : -1;
	for (int i = 0; i < n; i++) {
		float l, r;
		double at = pos + (double)(i * dir);
		if (clampEnds)
			readClamp(store, buffer, origin, length, at, l, r);
		else
			readLoop(voice, store, buffer, origin, length, at, 0, forward, l, r);
		float y = 0.5f * (l + r);
		if (i > 0 && y0 <= 0.f && y > 0.f) {
			float den = y - y0;
			double t = (double)(i - 1);
			if (den != 0.f)
				t += (double)(-y0 / den);
			if (prev >= 0.0) {
				double dt = t - prev;
				sum += dt;
				sumSq += dt * dt;
				cycles++;
			}
			prev = t;
		}
		y0 = y;
	}
	// A handful of cycles at the edge of a one-shot burst is not a stable
	// period, and a clean tone in this window has many more than eight.
	if (cycles < 8)
		return 0.0;
	double mean = sum / (double)cycles;
	double var = sumSq / (double)cycles - mean * mean;
	if (var > 0.25)
		return 0.0;
	return mean;
}

// A non-integer period is not a period of the sampled waveform, so jumping by
// it puts a step into the resampler. An integer sample count that lands on a
// whole number of those cycles is a true repeat and is silent.
static int integerCycleSkip(double period) {
	if (!(period >= 2.0))
		return 0;
	double x = period;
	long p0 = 0;
	long q0 = 1;
	long p1 = 1;
	long q1 = 0;
	int bestK = 0;
	double bestErr = 0.002;
	for (int iter = 0; iter < 24; iter++) {
		double aReal = floor(x);
		if (aReal < 1.0)
			break;
		long aFull = (long)aReal;
		long aStop = aFull > 48 ? 48 : aFull;
		for (long a = 1; a <= aStop; a++) {
			long p = a * p1 + p0;
			long q = a * q1 + q0;
			if (p > 8192 || q > 8192)
				break;
			if (p >= 2 && q >= 1) {
				double err = fabs((double)p - (double)q * period);
				if (err < bestErr) {
					bestErr = err;
					bestK = (int)p;
				}
			}
		}
		if (aFull > aStop) {
			long p = aFull * p1 + p0;
			long q = aFull * q1 + q0;
			if (p <= 8192 && q <= 8192 && p >= 2 && q >= 1) {
				double err = fabs((double)p - (double)q * period);
				if (err < bestErr) {
					bestErr = err;
					bestK = (int)p;
				}
			}
		}
		if (bestErr < 1e-6)
			break;
		double frac = x - aReal;
		if (frac < 1e-12)
			break;
		x = 1.0 / frac;
		long np = aFull * p1 + p0;
		long nq = aFull * q1 + q0;
		p0 = p1;
		q0 = q1;
		p1 = np;
		q1 = nq;
	}
	return bestK;
}

// A failed measurement must not wipe a hop that already matched the tone.
// Catch-up keeps using that hop. Noise never grows one, and falls back later.
static void adoptMeasuredPeriod(SamplerVoice& voice, double measured, int acceptHop) {
	// A burst edge biases the crossings. Keep the period measured in the body.
	if (voice.stretchPeriod >= 2.0 && !acceptHop)
		return;
	if (voice.stretchPeriod >= 2.0 && measured >= 2.0) {
		double rel = fabs(measured - voice.stretchPeriod) / voice.stretchPeriod;
		if (rel > 0.02)
			return;
	}
	if (!(measured >= 2.0) && voice.stretchPeriod >= 2.0)
		return;
	int hop = integerCycleSkip(measured);
	voice.stretchPeriod = measured;
	if (hop >= 2) {
		voice.stretchHop = hop;
		voice.stretchHopExact = 1;
	}
}

static int catchHop(const SamplerVoice& voice) {
	if (voice.stretchHopExact && voice.stretchHop >= 2)
		return voice.stretchHop;
	return 0;
}

// One-shot has no loop to borrow from. A read before the start or after the
// end is silence; wrapping it replays the burst.
static void readClamp(SamplerStore& store, int buffer, int origin, int length, double pos, float& l, float& r) {
	if (length < 1 || pos < 0.0 || pos >= (double)length) {
		l = 0.f;
		r = 0.f;
		return;
	}
	int i0 = (int)pos;
	float t = (float)(pos - (double)i0);
	float t2 = t * t;
	float t3 = t2 * t;
	float h0 = -0.5f * t3 + t2 - 0.5f * t;
	float h1 = 1.5f * t3 - 2.5f * t2 + 1.f;
	float h2 = -1.5f * t3 + 2.f * t2 + 0.5f * t;
	float h3 = 0.5f * t3 - 0.5f * t2;
	float smL[4], smR[4];
	for (int k = 0; k < 4; k++) {
		int idx = i0 - 1 + k;
		if (idx >= 0 && idx < length)
			store.read(buffer, origin + idx, smL[k], smR[k]);
		else {
			smL[k] = 0.f;
			smR[k] = 0.f;
		}
	}
	l = h0 * smL[0] + h1 * smL[1] + h2 * smL[2] + h3 * smL[3];
	r = h0 * smR[0] + h1 * smR[1] + h2 * smR[2] + h3 * smR[3];
}

// Energy of the next few reads. Exact silence is 0; a tone zero-crossing is not.
static float clampEnergy(SamplerStore& store, int buffer, int origin, int length, double pos, double dir) {
	float e = 0.f;
	for (int k = 0; k < 8; k++) {
		float l, r;
		readClamp(store, buffer, origin, length, pos + (double)k * dir, l, r);
		e += l * l + r * r;
	}
	return e;
}

// Raised-cosine mix back by one measured period. An integer cycle is used when
// one exists; otherwise the fractional period still lands on the same phase,
// and the fade hides the leftover sample error. A hard jump of a non-period
// (the old 512 fallback) is what made the click train.
static void pullOntoSound(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double dir, int lookahead) {
	if (voice.resampleFadeLeft > 0)
		return;
	double period = voice.stretchPeriod;
	if (!(period >= 2.0) || dir == 0.0)
		return;
	float at = 0.f;
	for (int k = -4; k <= 3; k++) {
		float l, r;
		readClamp(store, buffer, origin, length, voice.analysis + (double)k * dir, l, r);
		at += l * l + r * r;
	}
	if (at < 1e-8f)
		return;
	bool ahead = dir > 0.0 ? voice.resampleCursor > voice.analysis : voice.resampleCursor < voice.analysis;
	if (!ahead)
		return;
	int look = lookahead;
	if (look < 8)
		look = 8;
	if (look > 64)
		look = 64;
	int room = 0;
	int roomMax = look + 8;
	while (room < roomMax && clampEnergy(store, buffer, origin, length, voice.resampleCursor + (double)room * dir, dir) >= 1e-8f)
		room++;
	if (room > look)
		return;
	double jump = period;
	if (voice.stretchHopExact && (double)voice.stretchHop >= 2.0)
		jump = (double)voice.stretchHop;
	double landed = voice.resampleCursor - jump * dir;
	if (clampEnergy(store, buffer, origin, length, landed, dir) < 1e-8f)
		return;
	int fade = room > 0 ? room : 1;
	if (fade > 32)
		fade = 32;
	if (room > 0 && fade > room)
		fade = room;
	if (fade < 1)
		fade = 1;
	voice.resampleFadeLen = fade;
	voice.resampleFadeLeft = fade;
	voice.resampleFadeJump = jump;
	voice.resampleEmitted -= jump * dir;
}

// One step of the catch-up fade. Returns 1 when this push was the mix.
static int readFading(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double dir, float& l, float& r) {
	if (voice.resampleFadeLeft <= 0)
		return 0;
	double oldPos = voice.resampleCursor;
	double newPos = oldPos - voice.resampleFadeJump * dir;
	float ol, orr, nl, nr;
	readClamp(store, buffer, origin, length, oldPos, ol, orr);
	readClamp(store, buffer, origin, length, newPos, nl, nr);
	int denom = voice.resampleFadeLen > 1 ? voice.resampleFadeLen - 1 : 1;
	float u = (float)(voice.resampleFadeLen - voice.resampleFadeLeft) / (float)denom;
	if (u < 0.f)
		u = 0.f;
	if (u > 1.f)
		u = 1.f;
	float w = 0.5f - 0.5f * cosf(kPi * u);
	l = ol * (1.f - w) + nl * w;
	r = orr * (1.f - w) + nr * w;
	voice.resampleCursor += dir;
	voice.resampleFadeLeft--;
	if (voice.resampleFadeLeft == 0)
		voice.resampleCursor -= voice.resampleFadeJump * dir;
	return 1;
}

// Pitch comes from a continuous CCRMA read. Duration stays with SPEED by
// repeating cycles of the source. An integer cycle count is a true sample
// repeat. When that count does not exist, the one-shot catch-up repeats the
// measured period through a raised-cosine fade instead of reading the
// silence after the tone. The filter is not restarted on each hop.
static void renderResample(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	if (length < 2 || !render.pitchShift || !render.shiftIn || !render.shiftOut) {
		renderStretch(voice, store, buffer, origin, length, render, outL, outR);
		return;
	}
	if (voice.resampleLane != 0) {
		voice.stretchHasPrev = 0;
		voice.resampleLane = 0;
	}
	float pitchAbs = render.pitchRatio < 0.f ? -render.pitchRatio : render.pitchRatio;
	float speedAbs = render.timeRate < 0.f ? -render.timeRate : render.timeRate;
	// The resampler read cursor advances at the pitch ratio. Until a real
	// period locks there is no catch-up, so a higher Pitch or V/Oct shortens
	// the sound like a tape while the playhead still follows Speed. STRETCH
	// moves through the buffer at that Speed position and shifts pitch on top.
	// The playhead stays on the Speed clock, not the grain cursor.
	if (!(pitchAbs > 0.001f && fabsf(pitchAbs - speedAbs) < 1e-3f)) {
		double timePos = voice.analysis;
		renderStretch(voice, store, buffer, origin, length, render, outL, outR);
		double dir = render.timeRate < 0.f ? -1.0 : 1.0;
		timePos += (double)speedAbs * dir;
		voice.analysis = timePos;
		voice.phase = timePos;
		voice.readPos = timePos;
		voice.readValid = 1;
		return;
	}
	if (pitchAbs > 0.001f && fabsf(pitchAbs - speedAbs) < 1e-3f) {
		voice.phase = voice.analysis;
		SamplerRender tape = render;
		float dir = render.timeRate < 0.f ? -1.f : 1.f;
		// The rates already agree, so the tape clock is SPEED. Using the
		// pitch ratio here would let a tiny pitch change move the playhead.
		tape.timeRate = dir * speedAbs;
		tape.pitchRatio = 1.f;
		tape.engine = 0;
		renderTape(voice, store, buffer, origin, length, tape, outL, outR);
		voice.analysis = voice.phase;
		voice.stretchAge = 0;
		voice.stretchHasPrev = 0;
		return;
	}
	// Spread the first fill so a chord does not prime every voice at once.
	double dir = render.timeRate < 0.f ? -1.0 : 1.0;
	if (!voice.stretchHasPrev && voice.stretchWait < voice.stretchPhase) {
		// The wait only spreads the resampler prime across a chord.
		// The Speed clock still moves, or a pitched voice would start late.
		voice.stretchWait++;
		voice.analysis += speedAbs * dir;
		voice.phase = voice.analysis;
		voice.readPos = voice.analysis;
		voice.readValid = 1;
		outL = 0.f;
		outR = 0.f;
		return;
	}
	float pitch = pitchAbs < 0.001f ? 0.001f : pitchAbs;
	double rho = 1.0 / (double)pitch;
	int kMax = rho < 1.0 ? (int)ceil((double)NUMBER_OF_ZERO_CROSSINGS / rho) : NUMBER_OF_ZERO_CROSSINGS;
	if (kMax > 4096)
		kMax = 4096;
	int forward = dir > 0.0 ? 1 : 0;
	auto pushOne = [&]() {
		float sl, sr;
		if (render.loopFade <= 1 && readFading(voice, store, buffer, origin, length, dir, sl, sr)) {
			float4x32 s;
			s[0] = sl;
			s[1] = sr;
			s[2] = 0.f;
			s[3] = 0.f;
			render.shiftIn->pushSample(s);
			return;
		}
		double pos = voice.resampleCursor;
		double ip = floor(pos);
		if (render.loopFade <= 1)
			readClamp(store, buffer, origin, length, pos, sl, sr);
		else if (voice.loopFadeN <= 1 && fabs(pos - ip) < 1e-9)
			readAt(store, buffer, origin, length, (int)ip, sl, sr);
		else
			readLoop(voice, store, buffer, origin, length, pos, 0, forward, sl, sr);
		float4x32 s;
		s[0] = sl;
		s[1] = sr;
		s[2] = 0.f;
		s[3] = 0.f;
		render.shiftIn->pushSample(s);
		voice.resampleCursor += dir;
	};
	auto produce = [&]() {
		render.pitchShift->ccrma(render.shiftIn, render.shiftOut, rho);
	};
	if (!voice.stretchHasPrev) {
		if (render.loopFade > 1)
			prepareLoopSeam(voice, store, buffer, origin, length, render.loopFade, render.sampleRate);
		render.pitchShift->reset();
		int history = kMax * 2 + 8;
		render.shiftIn->rewind(history);
		render.shiftOut->rewind(8);
		voice.resampleCursor = voice.analysis - (double)kMax * dir;
		voice.resampleEmitted = voice.analysis;
		int skip = (int)ceil(2.0 * (double)kMax * rho) + 4;
		int need = skip + 1;
		int guardMax = kMax + (int)((double)(skip + 4) * (double)pitch) + 32;
		if (guardMax > 4000)
			guardMax = 4000;
		int guard = 0;
		while (render.shiftOut->offset() < need && guard < guardMax) {
			int chunk = 32;
			if (guard + chunk > guardMax)
				chunk = guardMax - guard;
			for (int n = 0; n < chunk && render.shiftOut->offset() < need; n++) {
				pushOne();
				guard++;
			}
			produce();
		}
		for (int i = 0; i < skip && render.shiftOut->offset() > 0; i++)
			render.shiftOut->popSample();
		voice.stretchHasPrev = 1;
		voice.stretchPeriod = 0.0;
		voice.stretchPeriodHold = 0;
		voice.stretchHop = 0;
		voice.stretchHopExact = 0;
		voice.resampleFadeLeft = 0;
	}
	if (render.shiftOut->offset() == 0) {
		int clampEnds = render.loopFade <= 1 ? 1 : 0;
		double measureAt = voice.analysis;
		if (clampEnds)
			measureAt = floor(measureAt + 0.5);
		if (render.periodCache) {
			if (voice.stretchPhase == 0 && voice.stretchPeriodHold <= 0) {
				*render.periodCache = sourcePeriodAt(voice, store, buffer, origin, length, measureAt, forward, clampEnds);
				double measured = *render.periodCache;
				voice.stretchPeriodHold = (clampEnds && measured < 2.0) ? 32 : 8192;
			}
			else if (voice.stretchPhase == 0)
				voice.stretchPeriodHold--;
			if (voice.stretchPeriod != *render.periodCache) {
				int clipped = clampEnds && clampEnergy(store, buffer, origin, length, measureAt, dir) >= 1e-8f
					&& clampEnergy(store, buffer, origin, length, measureAt + 4096.0 * dir, dir) < 1e-8f;
				adoptMeasuredPeriod(voice, *render.periodCache, clipped ? 0 : 1);
			}
		}
		else if (voice.stretchPeriodHold <= 0) {
			double measured = sourcePeriodAt(voice, store, buffer, origin, length, measureAt, forward, clampEnds);
			int clipped = clampEnds && clampEnergy(store, buffer, origin, length, measureAt, dir) >= 1e-8f
				&& clampEnergy(store, buffer, origin, length, measureAt + 4096.0 * dir, dir) < 1e-8f;
			adoptMeasuredPeriod(voice, measured, clipped ? 0 : 1);
			voice.stretchPeriodHold = (clampEnds && measured < 2.0) ? 32 : 8192;
		}
		else
			voice.stretchPeriodHold--;
		int cycle = voice.stretchHop;
		if (clampEnds && !voice.stretchHopExact)
			cycle = 0;
		double drift = voice.resampleEmitted - voice.analysis;
		float ahead = 0.f;
		if (clampEnds) {
			for (int k = 0; k < 8; k++) {
				float sl, sr;
				readClamp(store, buffer, origin, length, voice.analysis + (double)k * dir, sl, sr);
				ahead += sl * sl + sr * sr;
			}
		}
		bool hereSilent = clampEnds && ahead < 1e-8f;
		if (hereSilent) {
			// Opening or trailing silence. Hold the read on the Speed position
			// so it does not walk into the tone at the pitch rate. An audible
			// source with no period still has to move at pitchRatio; pinning
			// it here is what made one-shot Pitch do nothing on real buffers.
			voice.resampleFadeLeft = 0;
			voice.resampleCursor = floor(voice.analysis + 0.5);
			voice.resampleEmitted = voice.analysis;
		}
		else if (voice.resampleFadeLeft == 0 && cycle >= 2 && (drift >= (double)cycle || drift <= -(double)cycle)) {
			double n = drift / (double)cycle;
			n = n >= 0.0 ? floor(n) : ceil(n);
			voice.resampleCursor -= n * (double)cycle * dir;
			voice.resampleEmitted -= n * (double)cycle;
		}
		// One-shot: the Speed position is still inside the window, but the
		// pitch read has reached the end. Repeat an exact cycle instead of
		// the silence past the end, and do not wrap.
		if (clampEnds && dir > 0.0) {
			int hop = catchHop(voice);
			int guard = 0;
			while (voice.resampleCursor >= (double)length && voice.analysis < (double)length && guard < 8) {
				voice.resampleCursor -= (double)hop;
				voice.resampleEmitted -= (double)hop;
				guard++;
			}
		}
		else if (clampEnds && dir < 0.0) {
			int hop = catchHop(voice);
			int guard = 0;
			while (voice.resampleCursor < 0.0 && voice.analysis >= 0.0 && guard < 8) {
				voice.resampleCursor += (double)hop;
				voice.resampleEmitted += (double)hop;
				guard++;
			}
		}
		if (clampEnds)
			pullOntoSound(voice, store, buffer, origin, length, dir, kMax);
		int guardMax = 8 + (int)pitch;
		if (guardMax > 64)
			guardMax = 64;
		int guard = 0;
		while (render.shiftOut->offset() == 0 && guard < guardMax) {
			pushOne();
			produce();
			guard++;
		}
	}
	float l = 0.f;
	float r = 0.f;
	if (render.shiftOut->offset() > 0) {
		float4x32 s = render.shiftOut->popSample();
		l = s[0];
		r = s[1];
	}
	voice.resampleEmitted += (double)pitch;
	voice.analysis += speedAbs * dir;
	voice.readPos = voice.analysis;
	voice.readValid = 1;
	outL = l * voice.level;
	outR = r * voice.level;
}

static void readResampleAt(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, double pos, int forward, int clampEnds, float& l, float& r) {
	double ip = floor(pos);
	if (clampEnds)
		readClamp(store, buffer, origin, length, pos, l, r);
	else if (voice.loopFadeN <= 1 && fabs(pos - ip) < 1e-9)
		readAt(store, buffer, origin, length, (int)ip, l, r);
	else
		readLoop(voice, store, buffer, origin, length, pos, 0, forward, l, r);
}

static void refreshPeriod(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, int forward) {
	int clampEnds = render.loopFade <= 1 ? 1 : 0;
	double measureAt = voice.analysis;
	if (clampEnds)
		measureAt = floor(measureAt + 0.5);
	if (render.periodCache) {
		if (voice.stretchPhase == 0 && voice.stretchPeriodHold <= 0) {
			*render.periodCache = sourcePeriodAt(voice, store, buffer, origin, length, measureAt, forward, clampEnds);
			double measured = *render.periodCache;
			voice.stretchPeriodHold = (clampEnds && measured < 2.0) ? 32 : 8192;
		}
		else if (voice.stretchPhase == 0)
			voice.stretchPeriodHold--;
		if (voice.stretchPeriod != *render.periodCache) {
			double dir = forward ? 1.0 : -1.0;
			int clipped = clampEnds && clampEnergy(store, buffer, origin, length, measureAt, dir) >= 1e-8f
				&& clampEnergy(store, buffer, origin, length, measureAt + 4096.0 * dir, dir) < 1e-8f;
			adoptMeasuredPeriod(voice, *render.periodCache, clipped ? 0 : 1);
		}
		return;
	}
	if (voice.stretchPeriodHold <= 0) {
		double measured = sourcePeriodAt(voice, store, buffer, origin, length, measureAt, forward, clampEnds);
		double dir = forward ? 1.0 : -1.0;
		int clipped = clampEnds && clampEnergy(store, buffer, origin, length, measureAt, dir) >= 1e-8f
			&& clampEnergy(store, buffer, origin, length, measureAt + 4096.0 * dir, dir) < 1e-8f;
		adoptMeasuredPeriod(voice, measured, clipped ? 0 : 1);
		voice.stretchPeriodHold = (clampEnds && measured < 2.0) ? 32 : 8192;
	}
	else
		voice.stretchPeriodHold--;
}

static void foldCursor(SamplerVoice& voice, double dir) {
	if (!voice.stretchHopExact)
		return;
	int cycle = voice.stretchHop;
	double drift = voice.resampleEmitted - voice.analysis;
	if (cycle >= 2 && (drift >= (double)cycle || drift <= -(double)cycle)) {
		double n = drift / (double)cycle;
		n = n >= 0.0 ? floor(n) : ceil(n);
		voice.resampleCursor -= n * (double)cycle * dir;
		voice.resampleEmitted -= n * (double)cycle;
	}
}

void samplerVoiceRenderPair(SamplerVoice& a, SamplerVoice& b, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& ra, const SamplerRender& rb, float& aL, float& aR, float& bL, float& bR) {
	float pa = ra.pitchRatio < 0.f ? -ra.pitchRatio : ra.pitchRatio;
	float pb = rb.pitchRatio < 0.f ? -rb.pitchRatio : rb.pitchRatio;
	float sa = ra.timeRate < 0.f ? -ra.timeRate : ra.timeRate;
	float sb = rb.timeRate < 0.f ? -rb.timeRate : rb.timeRate;
	bool same = fabsf(pa - pb) < 1e-4f && fabsf(sa - sb) < 1e-4f && ((ra.timeRate < 0.f) == (rb.timeRate < 0.f));
	bool bypass = (pa > 0.001f && fabsf(pa - sa) < 1e-3f) || (pb > 0.001f && fabsf(pb - sb) < 1e-3f);
	// Two voices at the same non-unity pitch still need the stretch
	// compensation. The shared resampler would shorten both like a tape.
	bool needsStretch = fabsf(pa - sa) >= 1e-3f || fabsf(pb - sb) >= 1e-3f;
	if (!ra.simd4 || !same || bypass || needsStretch || length < 2) {
		if (a.resampleLane != 0)
			a.stretchHasPrev = 0;
		if (b.resampleLane != 0)
			b.stretchHasPrev = 0;
		a.resampleLane = 0;
		b.resampleLane = 0;
		samplerVoiceRender(a, store, buffer, origin, length, ra, aL, aR);
		samplerVoiceRender(b, store, buffer, origin, length, rb, bL, bR);
		return;
	}
	if (a.resampleLane != 1)
		a.stretchHasPrev = 0;
	if (b.resampleLane != 1)
		b.stretchHasPrev = 0;
	a.resampleLane = 1;
	b.resampleLane = 1;
	float pitch = pa < 0.001f ? 0.001f : pa;
	double dir = ra.timeRate < 0.f ? -1.0 : 1.0;
	double rho = 1.0 / (double)pitch;
	int kMax = rho < 1.0 ? (int)ceil((double)NUMBER_OF_ZERO_CROSSINGS / rho) : NUMBER_OF_ZERO_CROSSINGS;
	if (kMax > 4096)
		kMax = 4096;
	int forward = dir > 0.0 ? 1 : 0;
	if (!a.stretchHasPrev && a.stretchWait < a.stretchPhase) {
		a.stretchWait++;
		a.analysis += (double)sa * dir;
		b.analysis += (double)sb * dir;
		a.phase = a.analysis;
		b.phase = b.analysis;
		a.readPos = a.analysis;
		b.readPos = b.analysis;
		a.readValid = 1;
		b.readValid = 1;
		aL = aR = bL = bR = 0.f;
		return;
	}
	auto pushBoth = [&]() {
		float al, ar, bl, br;
		int clampEnds = ra.loopFade <= 1 ? 1 : 0;
		int aFade = clampEnds && readFading(a, store, buffer, origin, length, dir, al, ar);
		int bFade = clampEnds && readFading(b, store, buffer, origin, length, dir, bl, br);
		if (!aFade)
			readResampleAt(a, store, buffer, origin, length, a.resampleCursor, forward, clampEnds, al, ar);
		if (!bFade)
			readResampleAt(b, store, buffer, origin, length, b.resampleCursor, forward, clampEnds, bl, br);
		samplerSimd4Push(ra.simd4, al, ar, bl, br, rho);
		if (!aFade)
			a.resampleCursor += dir;
		if (!bFade)
			b.resampleCursor += dir;
	};
	if (!a.stretchHasPrev || !b.stretchHasPrev) {
		if (ra.loopFade > 1)
			prepareLoopSeam(a, store, buffer, origin, length, ra.loopFade, ra.sampleRate);
		if (rb.loopFade > 1)
			prepareLoopSeam(b, store, buffer, origin, length, rb.loopFade, rb.sampleRate);
		samplerSimd4Reset(ra.simd4);
		a.resampleCursor = a.analysis - (double)kMax * dir;
		b.resampleCursor = b.analysis - (double)kMax * dir;
		a.resampleEmitted = a.analysis;
		b.resampleEmitted = b.analysis;
		int skip = (int)ceil(2.0 * (double)kMax * rho) + 4;
		int need = skip + 1;
		int guardMax = kMax + (int)((double)(skip + 4) * (double)pitch) + 32;
		if (guardMax > 4000)
			guardMax = 4000;
		int guard = 0;
		while (samplerSimd4Count(ra.simd4) < need && guard < guardMax) {
			int chunk = 32;
			if (guard + chunk > guardMax)
				chunk = guardMax - guard;
			for (int n = 0; n < chunk && samplerSimd4Count(ra.simd4) < need; n++) {
				pushBoth();
				guard++;
			}
		}
		for (int i = 0; i < skip; i++) {
			float dl, dr, el, er;
			if (!samplerSimd4Pop(ra.simd4, dl, dr, el, er))
				break;
		}
		a.stretchHasPrev = 1;
		b.stretchHasPrev = 1;
		a.stretchPeriod = 0.0;
		b.stretchPeriod = 0.0;
		a.stretchPeriodHold = 0;
		b.stretchPeriodHold = 0;
		a.stretchHop = 0;
		b.stretchHop = 0;
		a.stretchHopExact = 0;
		b.stretchHopExact = 0;
		a.resampleFadeLeft = 0;
		b.resampleFadeLeft = 0;
	}
	if (samplerSimd4Count(ra.simd4) == 0) {
		refreshPeriod(a, store, buffer, origin, length, ra, forward);
		b.stretchPeriod = a.stretchPeriod;
		b.stretchHop = a.stretchHop;
		b.stretchHopExact = a.stretchHopExact;
		float aheadA = 0.f;
		if (ra.loopFade <= 1) {
			for (int k = 0; k < 8; k++) {
				float sl, sr;
				readClamp(store, buffer, origin, length, a.analysis + (double)k * dir, sl, sr);
				aheadA += sl * sl + sr * sr;
			}
		}
		bool silentA = ra.loopFade <= 1 && aheadA < 1e-8f;
		if (silentA) {
			a.resampleFadeLeft = 0;
			b.resampleFadeLeft = 0;
			a.resampleCursor = floor(a.analysis + 0.5);
			a.resampleEmitted = a.analysis;
			b.resampleCursor = floor(b.analysis + 0.5);
			b.resampleEmitted = b.analysis;
		}
		else {
			if (a.resampleFadeLeft == 0)
				foldCursor(a, dir);
			if (b.resampleFadeLeft == 0)
				foldCursor(b, dir);
		}
		if (ra.loopFade <= 1 && dir > 0.0) {
			int hopA = catchHop(a);
			int hopB = catchHop(b);
			int guard = 0;
			while (a.resampleCursor >= (double)length && a.analysis < (double)length && guard < 8) {
				a.resampleCursor -= (double)hopA;
				a.resampleEmitted -= (double)hopA;
				guard++;
			}
			guard = 0;
			while (b.resampleCursor >= (double)length && b.analysis < (double)length && guard < 8) {
				b.resampleCursor -= (double)hopB;
				b.resampleEmitted -= (double)hopB;
				guard++;
			}
		}
		if (ra.loopFade <= 1) {
			pullOntoSound(a, store, buffer, origin, length, dir, kMax);
			pullOntoSound(b, store, buffer, origin, length, dir, kMax);
		}
		int guardMax = 8 + (int)pitch;
		if (guardMax > 64)
			guardMax = 64;
		int guard = 0;
		while (samplerSimd4Count(ra.simd4) == 0 && guard < guardMax) {
			pushBoth();
			guard++;
		}
	}
	float al = 0.f, ar = 0.f, bl = 0.f, br = 0.f;
	samplerSimd4Pop(ra.simd4, al, ar, bl, br);
	a.resampleEmitted += (double)pitch;
	b.resampleEmitted += (double)pitch;
	double speed = (double)sa;
	a.analysis += speed * dir;
	b.analysis += speed * dir;
	a.readPos = a.analysis;
	b.readPos = b.analysis;
	a.readValid = 1;
	b.readValid = 1;
	float dryAL = al * a.level;
	float dryAR = ar * a.level;
	float dryBL = bl * b.level;
	float dryBR = br * b.level;
	applyBlur(a, ra.blur, dryAL, dryAR, aL, aR);
	applyBlur(b, rb.blur, dryBL, dryBR, bL, bR);
}

void samplerVoiceRender(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float dryL = 0.f;
	float dryR = 0.f;
	if (render.engine == 1)
		renderResample(voice, store, buffer, origin, length, render, dryL, dryR);
	else if (render.engine == 2)
		renderStretch(voice, store, buffer, origin, length, render, dryL, dryR);
	else if (render.engine == 3)
		renderGrain(voice, store, buffer, origin, length, render, dryL, dryR);
	else
		renderTape(voice, store, buffer, origin, length, render, dryL, dryR);
	applyBlur(voice, render.blur, dryL, dryR, outL, outR);
}
