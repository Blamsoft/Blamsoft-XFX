#include "sampler_voice.h"
#include "types.h"
#include "simd.h"
#include <math.h>

// Linear read, stereo in a float4x32 the way XFX F-35 packs a channel
// (lane 0 left, lane 1 right). The voice phase is independent per channel.
void samplerVoiceTape(SamplerVoice& voice, const float* left, const float* right, int length, float rate, float& outL, float& outR) {
	float4x32 out = {0.f, 0.f, 0.f, 0.f};
	if (length < 2 || rate == 0.f) {
		outL = 0.f;
		outR = 0.f;
		return;
	}
	voice.phase += (double)rate;
	double len = (double)length;
	while (voice.phase >= len)
		voice.phase -= len;
	while (voice.phase < 0.0)
		voice.phase += len;
	int i0 = (int)voice.phase;
	int i1 = i0 + 1;
	if (i0 < 0)
		i0 = 0;
	if (i0 >= length)
		i0 = length - 1;
	if (i1 >= length)
		i1 = 0;
	float frac = (float)(voice.phase - (double)i0);
	out[0] = (left[i0] + (left[i1] - left[i0]) * frac) * voice.level;
	out[1] = (right[i0] + (right[i1] - right[i0]) * frac) * voice.level;
	outL = out[0];
	outR = out[1];
}
