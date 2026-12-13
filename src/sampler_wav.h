#pragma once
#include "sampler_pages.h"

// WAV load, save, and sample-rate conversion. These run off the audio thread.
bool samplerWavWriteFile(const float* interleaved, int frames, int channels, int sampleRate, const char* path);
bool samplerWavReadFile(const char* path, float* interleaved, int maxFrames, int* frames, int* channels, int* sampleRate);
bool samplerStoreSaveWav(SamplerStore& store, int buffer, int sampleRate, const char* path);
bool samplerStoreLoadWav(SamplerStore& store, int buffer, const char* path, int hostRate);
void samplerResample(SamplerStore& store, int buffer, int fromRate, int toRate);
