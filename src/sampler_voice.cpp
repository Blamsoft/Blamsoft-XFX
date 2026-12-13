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

static void readWrapped(SamplerStore& store, int buffer, int origin, int length, double pos, float& l, float& r) {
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
	int i1 = i0 + 1;
	if (i1 >= length)
		i1 = 0;
	float frac = (float)(pos - (double)i0);
	float l0, r0, l1, r1;
	store.read(buffer, origin + i0, l0, r0);
	store.read(buffer, origin + i1, l1, r1);
	l = l0 + (l1 - l0) * frac;
	r = r0 + (r1 - r0) * frac;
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
	float l, r;
	readWrapped(store, buffer, origin, length, voice.phase, l, r);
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
		for (int i = 0; i < kStretchFrame; i++) {
			float l, r;
			readWrapped(store, buffer, origin, length, voice.analysis + (double)i * (double)pitch, l, r);
			voice.stretchL[i] = l;
			voice.stretchR[i] = r;
		}
		double hop = (double)kStretchHop * (double)(render.timeRate < 0.f ? -render.timeRate : render.timeRate);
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
	int interval = 4 + (int)((1.f - density) * 48.f);
	voice.grainTimer++;
	if (voice.grainTimer >= interval) {
		voice.grainTimer = 0;
		for (int g = 0; g < kSamplerGrains; g++) {
			if (voice.grainAge[g] > 0 && voice.grainAge[g] < voice.grainLen[g])
				continue;
			float size = render.grainSize;
			if (size < 0.f)
				size = 0.f;
			if (size > 1.f)
				size = 1.f;
			int grainLen = 16 + (int)(size * 240.f);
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
	for (int g = 0; g < kSamplerGrains; g++) {
		if (voice.grainLen[g] < 2 || voice.grainAge[g] >= voice.grainLen[g])
			continue;
		float l, r;
		readWrapped(store, buffer, origin, length, voice.grainPos[g], l, r);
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
		voice.grainPos[g] += (double)voice.grainInc[g];
		voice.grainAge[g]++;
		active++;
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

static void applyBlur(SamplerVoice& voice, float blur, float inL, float inR, float& outL, float& outR) {
	if (!(blur > 0.f)) {
		outL = inL;
		outR = inR;
		return;
	}
	if (blur > 1.f)
		blur = 1.f;
	voice.blurL[voice.blurFill] = inL;
	voice.blurR[voice.blurFill] = inR;
	voice.blurFill++;
	if (voice.blurFill >= kBlurSize)
		voice.blurFill = 0;
	voice.blurHop++;
	if (voice.blurHop >= (kBlurSize / 2)) {
		float reL[kBlurSize], imL[kBlurSize], reR[kBlurSize], imR[kBlurSize];
		for (int i = 0; i < kBlurSize; i++) {
			int index = voice.blurFill + i;
			if (index >= kBlurSize)
				index -= kBlurSize;
			reL[i] = voice.blurL[index];
			imL[i] = 0.f;
			reR[i] = voice.blurR[index];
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
			voice.blurMixL[i] = reL[i] * norm;
			voice.blurMixR[i] = reR[i] * norm;
		}
		voice.blurHop = 0;
	}
	float wetL = voice.blurMixL[voice.blurFill];
	float wetR = voice.blurMixR[voice.blurFill];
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
