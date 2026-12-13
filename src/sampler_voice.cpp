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

static void renderTape(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float4x32 out = {0.f, 0.f, 0.f, 0.f};
	if (length < 2) {
		outL = 0.f;
		outR = 0.f;
		return;
	}
	float rate = render.timeRate * render.pitchRatio;
	if (!render.holdPhase) {
		if (rate == 0.f) {
			outL = 0.f;
			outR = 0.f;
			return;
		}
		voice.phase += (double)rate;
	}
	double len = (double)length;
	while (voice.phase >= len)
		voice.phase -= len;
	while (voice.phase < 0.0)
		voice.phase += len;
	voice.readPos = voice.phase;
	voice.readValid = 1;
	float l, r;
	readWrapped(store, buffer, origin, length, voice.phase, render.interp, l, r);
	out[0] = l * voice.level;
	out[1] = r * voice.level;
	outL = out[0];
	outR = out[1];
}

static void renderStretch(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	if (length < 2) {
		outL = 0.f;
		outR = 0.f;
		return;
	}
	if (voice.stretchAge <= 0 || voice.stretchAge >= kStretchHop) {
		memcpy(voice.prevL, voice.stretchL, sizeof(float) * kStretchFrame);
		memcpy(voice.prevR, voice.stretchR, sizeof(float) * kStretchFrame);
		float pitch = render.pitchRatio;
		if (pitch < 0.f)
			pitch = -pitch;
		if (pitch < 0.001f)
			pitch = 0.001f;
		double frameStart = voice.analysis;
		for (int i = 0; i < kStretchFrame; i++) {
			float l, r;
			readWrapped(store, buffer, origin, length, frameStart + (double)i * (double)pitch, render.interp, l, r);
			voice.stretchL[i] = l;
			voice.stretchR[i] = r;
		}
		double hop = (double)kStretchHop * (double)(render.timeRate < 0.f ? -render.timeRate : render.timeRate);
		voice.stretchOrigin = frameStart;
		voice.analysis += hop;
		double len = (double)length;
		while (voice.analysis >= len)
			voice.analysis -= len;
		while (voice.analysis < 0.0)
			voice.analysis += len;
		voice.stretchAge = 0;
	}
	int age = voice.stretchAge;
	float fade = (float)age / (float)kStretchHop;
	if (fade < 0.f)
		fade = 0.f;
	if (fade > 1.f)
		fade = 1.f;
	int prevIndex = age + kStretchHop;
	if (prevIndex >= kStretchFrame)
		prevIndex = kStretchFrame - 1;
	float l = voice.prevL[prevIndex] * (1.f - fade) + voice.stretchL[age] * fade;
	float r = voice.prevR[prevIndex] * (1.f - fade) + voice.stretchR[age] * fade;
	voice.readPos = voice.stretchOrigin + (double)age * (double)(render.pitchRatio < 0.f ? -render.pitchRatio : render.pitchRatio);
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
			voice.grainPos[g] = start;
			voice.grainInc[g] = render.pitchRatio * scan * (1.f + detune);
			voice.grainAge[g] = 0;
			voice.grainLen[g] = grainLen;
			voice.grainPan[g] = render.grainSpread * unitRand(voice.rng) + (1.f - render.grainSpread) * 0.5f;
			break;
		}
	}
	float sumL = 0.f;
	float sumR = 0.f;
	int active = 0;
	double scanPos = -1.0;
	float scanWeight = -1.f;
	for (int g = 0; g < kSamplerGrains; g++) {
		if (voice.grainLen[g] < 2 || voice.grainAge[g] >= voice.grainLen[g])
			continue;
		float l, r;
		readWrapped(store, buffer, origin, length, voice.grainPos[g], render.interp, l, r);
		float phase = (float)voice.grainAge[g] / (float)voice.grainLen[g];
		float shape = render.grainShape;
		if (shape < 0.f)
			shape = 0.f;
		if (shape > 1.f)
			shape = 1.f;
		float window = 0.5f - 0.5f * cosf(2.f * kPi * phase);
		window = window * (1.f - shape) + shape;
		float pan = voice.grainPan[g];
		sumL += l * window * (1.f - pan);
		sumR += r * window * pan;
		if (window >= scanWeight) {
			scanWeight = window;
			scanPos = voice.grainPos[g];
		}
		voice.grainPos[g] += (double)voice.grainInc[g];
		voice.grainAge[g]++;
		active++;
	}
	if (scanPos >= 0.0) {
		voice.readPos = scanPos;
		voice.readValid = 1;
	}
	if (active > 1) {
		float scale = 1.f / (float)active;
		sumL *= scale;
		sumR *= scale;
	}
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
		for (int i = 0; i < kBlurSize; i++) {
			float magL = sqrtf(reL[i] * reL[i] + imL[i] * imL[i]);
			float magR = sqrtf(reR[i] * reR[i] + imR[i] * imR[i]);
			float keep = voice.blurMagL[i] == 0.f && voice.blurMagR[i] == 0.f ? 0.f : blur;
			float smL = voice.blurMagL[i] * keep + magL * (1.f - keep);
			float smR = voice.blurMagR[i] * keep + magR * (1.f - keep);
			voice.blurMagL[i] = smL;
			voice.blurMagR[i] = smR;
			float scaleL = magL > 1e-12f ? smL / magL : 0.f;
			float scaleR = magR > 1e-12f ? smR / magR : 0.f;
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
			float window = hann512(i);
			voice.blurMixL[index] += reL[i] * norm * window;
			voice.blurMixR[index] += reR[i] * norm * window;
		}
		voice.blurHop = 0;
	}
	outL = inL * (1.f - blur) + wetL * blur;
	outR = inR * (1.f - blur) + wetR * blur;
}

void samplerVoiceRender(SamplerVoice& voice, SamplerStore& store, int buffer, int origin, int length, const SamplerRender& render, float& outL, float& outR) {
	float dryL = 0.f;
	float dryR = 0.f;
	if (render.engine == 1)
		renderStretch(voice, store, buffer, origin, length, render, dryL, dryR);
	else if (render.engine == 2)
		renderGrain(voice, store, buffer, origin, length, render, dryL, dryR);
	else
		renderTape(voice, store, buffer, origin, length, render, dryL, dryR);
	applyBlur(voice, render.blur, dryL, dryR, outL, outR);
}
