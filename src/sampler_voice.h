#pragma once
#include <math.h>
// Playback voices for XFX Sampler.
// Channel count and per-channel state follow Blamsoft-XFXWave (pitch channels,
// NUM_CHANNELS 16, one oscillator per channel) and Blamsoft-XFXF35 (one filter
// per channel, per-channel CV with a channel-0 fallback). The looper is shared.
// Key zones are sampler-only: each zone is a key range, a velocity range, a
// root note, and a pitch-tracking flag.

static const int kSamplerVoices = 16;
static const int kSamplerZones = 16;
static const int kTargetVelocity = 67;

struct SamplerZone {
	int enabled;
	int keyLo;
	int keyHi;
	float velLo;
	float velHi;
	int root;
	int track;
	// Optional second velocity layer. Disabled when layerLo > layerHi.
	float layerLo;
	float layerHi;
	float layerGain;
};

struct SamplerVoice {
	double phase;
	int zone;
	float level;
	SamplerVoice() : phase(0.0), zone(-1), level(1.f) {}
	void reset() {
		phase = 0.0;
		zone = -1;
		level = 1.f;
	}
};

// XFX Wave uses the pitch-input channel count, and 1 when that input is empty.
// XFX F-35 uses the widest connected input. Playback uses the wider of V/OCT
// and the PLAY gate, then the same floor of 1 and cap of 16.
inline int samplerVoiceCount(int pitchChannels, int gateChannels) {
	int n = pitchChannels > gateChannels ? pitchChannels : gateChannels;
	if (n < 1)
		n = 1;
	if (n > kSamplerVoices)
		n = kSamplerVoices;
	return n;
}

// XFX Wave: midi = 60 + 12 * pitch volts. 0 V is MIDI 60, the unity pitch.
inline int samplerNote(float volts) {
	int note = (int)(60.f + 12.f * volts + (volts >= 0.f ? 0.5f : -0.5f));
	if (note < 0)
		note = 0;
	if (note > 127)
		note = 127;
	return note;
}

// First matching zone, or -1. A disabled zone list (count 0) is handled by the caller.
inline int samplerMatchZone(const SamplerZone* zones, int count, int note, float vel) {
	for (int i = 0; i < count; i++) {
		if (!zones[i].enabled)
			continue;
		if (note < zones[i].keyLo || note > zones[i].keyHi)
			continue;
		if (vel < zones[i].velLo || vel > zones[i].velHi)
			continue;
		return i;
	}
	return -1;
}

// Pitch ratio relative to the zone root. Tracking off holds the root.
inline float samplerPitchRatio(const SamplerZone& zone, int note) {
	float semis = zone.track ? (float)(note - zone.root) : 0.f;
	// 2^(n/12) without a per-sample std::pow: the caller uses this once per control tick.
	return powf(2.f, semis / 12.f);
}

inline float samplerZoneGain(const SamplerZone& zone, float vel) {
	if (zone.layerLo <= zone.layerHi && vel >= zone.layerLo && vel <= zone.layerHi)
		return zone.layerGain;
	return 1.f;
}

// Linear tape read. Stereo is packed the way XFX F-35 packs one channel
// (lane 0 left, lane 1 right) and then written out as two floats.
void samplerVoiceTape(SamplerVoice& voice, const float* left, const float* right, int length, float rate, float& outL, float& outR);
