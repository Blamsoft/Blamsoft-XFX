#include "sampler_simd4.h"

#if defined(__x86_64__) && !defined(_WIN32)

#include <math.h>
#include "blamsoft_resampler32x4.hpp"

struct SamplerSimd4 {
	blamsoft_resampler rs;
	circular_buffer in;
	circular_buffer out;
	SamplerSimd4() : rs(4) {}
};

SamplerSimd4* samplerSimd4Create() {
	return new SamplerSimd4();
}

void samplerSimd4Destroy(SamplerSimd4* s) {
	delete s;
}

void samplerSimd4Reset(SamplerSimd4* s) {
	if (!s)
		return;
	s->rs.resetIndex();
	s->in.clear();
	s->out.clear();
}

void samplerSimd4Push(SamplerSimd4* s, float aL, float aR, float bL, float bR, double rho) {
	if (!s)
		return;
	float32x4 frame = {aL, aR, bL, bR};
	s->in.pushSample(frame);
	s->rs.ccrma(&s->in, &s->out, rho, true);
}

bool samplerSimd4Pop(SamplerSimd4* s, float& aL, float& aR, float& bL, float& bR) {
	if (!s || s->out.offset() <= 0)
		return false;
	float32x4 frame = s->out.popSample();
	aL = frame[0];
	aR = frame[1];
	bL = frame[2];
	bR = frame[3];
	return true;
}

int samplerSimd4Count(SamplerSimd4* s) {
	if (!s)
		return 0;
	return s->out.offset();
}

#else

SamplerSimd4* samplerSimd4Create() {
	return 0;
}

void samplerSimd4Destroy(SamplerSimd4* s) {
	(void)s;
}

void samplerSimd4Reset(SamplerSimd4* s) {
	(void)s;
}

void samplerSimd4Push(SamplerSimd4* s, float aL, float aR, float bL, float bR, double rho) {
	(void)s;
	(void)aL;
	(void)aR;
	(void)bL;
	(void)bR;
	(void)rho;
}

bool samplerSimd4Pop(SamplerSimd4* s, float& aL, float& aR, float& bL, float& bR) {
	(void)s;
	(void)aL;
	(void)aR;
	(void)bL;
	(void)bR;
	return false;
}

int samplerSimd4Count(SamplerSimd4* s) {
	(void)s;
	return 0;
}

#endif
