#include "sampler_voice.h"
#include "types.h"
#include "simd.h"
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

// Whole-buffer loops have no samples outside the window. Blend the last n
// samples with the first n, both read inside the loop, so the period stays
// the window length. n is a length whose join step stays near the source
// and whose 2 ms level stays within 3 dB. The law is linear when the two
// sides correlate and equal-power otherwise.
static void selectInLoopSeam(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, int wantN, float sampleRate) {
	float nat = 1e-5f;
	int scan = length - 1;
	if (scan > 2048)
		scan = 2048;
	for (int i = 0; i < scan; i++) {
		float l0, r0, l1, r1;
		readAt(store, buffer, origin, length, i, l0, r0);
		readAt(store, buffer, origin, length, i + 1, l1, r1);
		float d = fabsf(l1 - l0);
		if (d > nat)
			nat = d;
	}
	int nMax = wantN;
	if (nMax > length / 2)
		nMax = length / 2;
	if (nMax > 1024)
		nMax = 1024;
	if (nMax < 8)
		nMax = 8;
	if (nMax > length / 2)
		nMax = length / 2;
	int win = (int)(0.002f * sampleRate + 0.5f);
	if (win < 16)
		win = 16;
	if (win > 256)
		win = 256;
	const int kCap = 24;
	int cand[kCap];
	float candBnd[kCap];
	int candCount = 0;
	for (int n = 8; n <= nMax; n++) {
		float a, b, ar, br;
		readAt(store, buffer, origin, length, n - 1, a, ar);
		readAt(store, buffer, origin, length, 0, b, br);
		float bnd = fabsf(a - b);
		if (bnd > 2.f * nat)
			continue;
		if (candCount < kCap) {
			cand[candCount] = n;
			candBnd[candCount] = bnd;
			candCount++;
		}
		else {
			int worst = 0;
			for (int c = 1; c < kCap; c++) {
				if (candBnd[c] > candBnd[worst])
					worst = c;
			}
			if (bnd < candBnd[worst]) {
				cand[worst] = n;
				candBnd[worst] = bnd;
			}
		}
	}
	if (candCount < 1) {
		cand[0] = nMax >= 2 ? nMax : 2;
		candCount = 1;
	}
	int bestN = cand[0];
	int bestLaw = 0;
	float bestScore = -1e9f;
	float ring[256];
	for (int c = 0; c < candCount; c++) {
		int n = cand[c];
		double dot = 0.0;
		double ea = 0.0;
		double eb = 0.0;
		int stride = n > 64 ? n / 64 : 1;
		if (stride < 1)
			stride = 1;
		for (int i = 0; i < n; i += stride) {
			float al, ar, bl, br;
			readAt(store, buffer, origin, length, length - n + i, al, ar);
			readAt(store, buffer, origin, length, i, bl, br);
			dot += (double)al * bl;
			ea += (double)al * al;
			eb += (double)bl * bl;
		}
		float corr = (float)(dot / sqrt(ea * eb + 1e-20));
		int prefer = corr > 0.25f ? 0 : 1;
		for (int which = 0; which < 2; which++) {
			int law = which == 0 ? prefer : 1 - prefer;
			double acc = 0.0;
			int pre = length - n - win;
			for (int j = 0; j < win; j++) {
				float s, sr;
				readAt(store, buffer, origin, length, pre + j, s, sr);
				ring[j] = s * s;
				acc += (double)ring[j];
			}
			float prev, pr;
			readAt(store, buffer, origin, length, length - n - 1, prev, pr);
			float maxStep = 0.f;
			float minR = 1e9f;
			for (int i = 0; i < n; i++) {
				float t = (float)(i + 1) / (float)n;
				float al, ar, bl, br;
				readAt(store, buffer, origin, length, length - n + i, al, ar);
				readAt(store, buffer, origin, length, i, bl, br);
				float o;
				mixLaw(al, bl, t, law, o);
				float st = fabsf(o - prev);
				if (st > maxStep)
					maxStep = st;
				prev = o;
				int slot = i % win;
				acc -= (double)ring[slot];
				ring[slot] = o * o;
				acc += (double)ring[slot];
				float r = sqrtf((float)(acc / (double)win));
				if (r < minR)
					minR = r;
			}
			for (int j = 0; j < win; j++) {
				float o, orr;
				readAt(store, buffer, origin, length, j, o, orr);
				float st = fabsf(o - prev);
				if (st > maxStep)
					maxStep = st;
				prev = o;
				int slot = (n + j) % win;
				acc -= (double)ring[slot];
				ring[slot] = o * o;
				acc += (double)ring[slot];
				float r = sqrtf((float)(acc / (double)win));
				if (r < minR)
					minR = r;
			}
			int b0 = length / 4;
			int bn = win * 2;
			if (bn < 16)
				bn = 16;
			if (b0 + bn > length) {
				b0 = 0;
				bn = length / 2 > 0 ? length / 2 : length;
			}
			double be = 0.0;
			for (int i = 0; i < bn; i++) {
				float s, sr;
				readAt(store, buffer, origin, length, b0 + i, s, sr);
				be += (double)s * s;
			}
			float body = sqrtf((float)(be / (double)bn));
			float db = body > 1e-6f ? 20.f * log10f((minR + 1e-8f) / body) : 0.f;
			bool ok = maxStep <= 2.f * nat + 1e-5f;
			float score = db + (ok ? 100.f : 0.f) + (law == prefer ? 0.05f : 0.f);
			if (score > bestScore) {
				bestScore = score;
				bestN = n;
				bestLaw = law;
			}
		}
	}
	voice.loopFadeN = bestN;
	voice.loopLaw = bestLaw;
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
			float t = (float)((i + 1.0) / (double)n);
			float tl, tr, hl, hr;
			readWrapped(store, buffer, origin, length, local, interp, tl, tr);
			readWrapped(store, buffer, origin, length, i, interp, hl, hr);
			mixLaw(tl, hl, t, voice.loopLaw, l);
			mixLaw(tr, hr, t, voice.loopLaw, r);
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

void samplerVoiceSeek(SamplerVoice& voice, int length, int reverse) {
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
	voice.stretchHop = 512;
	voice.loopSeam = 0;
	voice.loopFadeN = 0;
	voice.loopLaw = 0;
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
			// Spray is a small offset around the scan. Wrapping a negative
			// offset at the start of a note jumps to the far end of the
			// buffer, so a new note can open on a hit the first note never
			// played. Keep the spawn inside the window; playback still wraps.
			if (start < 0.0)
				start = 0.0;
			if (start > (double)(length - 1))
				start = (double)(length - 1);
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

void samplerVoiceRender(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float dryL = 0.f;
	float dryR = 0.f;
	if (render.engine == 1 || render.engine == 2)
		renderStretch(voice, store, buffer, origin, length, render, dryL, dryR);
	else if (render.engine == 3)
		renderGrain(voice, store, buffer, origin, length, render, dryL, dryR);
	else
		renderTape(voice, store, buffer, origin, length, render, dryL, dryR);
	applyBlur(voice, render.blur, dryL, dryR, outL, outR);
}
