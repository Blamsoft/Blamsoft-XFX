#pragma once

// 4-lane CCRMA for two stereo voices. Null on Windows and ARM64, which keep
// the scalar resample_t path. The x86-64 implementation is Blamsoft's
// blamsoft_resampler (MIT) from https://github.com/Blamsoft/Resample
struct SamplerSimd4;

SamplerSimd4* samplerSimd4Create();
void samplerSimd4Destroy(SamplerSimd4* s);
void samplerSimd4Reset(SamplerSimd4* s);
void samplerSimd4Push(SamplerSimd4* s, float aL, float aR, float bL, float bR, double rho);
bool samplerSimd4Pop(SamplerSimd4* s, float& aL, float& aR, float& bL, float& bR);
int samplerSimd4Count(SamplerSimd4* s);
