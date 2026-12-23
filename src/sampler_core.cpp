#include "XFXChain.hpp"
#include "types.h"
#include "simd.h"
#include "sampler_voice.h"
#include "sampler_wav.h"
#include "sampler_core.h"
#include <osdialog.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <chrono>
#include <time.h>
#include <cstdlib>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>
#if defined(__SSE__)
#include <xmmintrin.h>
#include <pmmintrin.h>
#endif

static const char kSamplerB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::string samplerBase64(const uint8_t* data, size_t n) {
	std::string out;
	out.reserve(((n + 2) / 3) * 4);
	for (size_t i = 0; i < n; i += 3) {
		unsigned v = (unsigned)data[i] << 16;
		int have = 1;
		if (i + 1 < n) {
			v |= (unsigned)data[i + 1] << 8;
			have++;
		}
		if (i + 2 < n) {
			v |= (unsigned)data[i + 2];
			have++;
		}
		out.push_back(kSamplerB64[(v >> 18) & 63]);
		out.push_back(kSamplerB64[(v >> 12) & 63]);
		out.push_back(have > 1 ? kSamplerB64[(v >> 6) & 63] : '=');
		out.push_back(have > 2 ? kSamplerB64[v & 63] : '=');
	}
	return out;
}

static int samplerB64Val(char c) {
	if (c >= 'A' && c <= 'Z')
		return c - 'A';
	if (c >= 'a' && c <= 'z')
		return c - 'a' + 26;
	if (c >= '0' && c <= '9')
		return c - '0' + 52;
	if (c == '+')
		return 62;
	if (c == '/')
		return 63;
	return -1;
}

static bool samplerUnbase64(const char* text, std::vector<uint8_t>& out) {
	out.clear();
	if (!text)
		return false;
	unsigned acc = 0;
	int bits = 0;
	for (const char* p = text; *p; p++) {
		if (*p == '=' || *p == '\n' || *p == '\r' || *p == ' ')
			continue;
		int v = samplerB64Val(*p);
		if (v < 0)
			return false;
		acc = (acc << 6) | (unsigned)v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out.push_back((uint8_t)((acc >> bits) & 0xff));
		}
	}
	return true;
}

// 16-bit stereo with a peak, so a restored buffer matches the ear and a
// two-minute take stays about half the size of raw float32. Rack deletes
// the module storage directory on remove, so undo cannot read bufferA.wav.
json_t* samplerBufferToJson(SamplerStore& store, int buffer, int rate) {
	json_t* o = json_object();
	int frames = store.length(buffer);
	if (frames < 0)
		frames = 0;
	json_object_set_new(o, "frames", json_integer(frames));
	json_object_set_new(o, "rate", json_integer(rate > 0 ? rate : 48000));
	if (frames < 1)
		return o;
	float peak = 0.f;
	for (int i = 0; i < frames; i++) {
		float l = 0.f, r = 0.f;
		store.read(buffer, i, l, r);
		float a = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
		if (a > peak)
			peak = a;
	}
	if (!(peak > 0.f))
		peak = 1.f;
	std::vector<uint8_t> pcm((size_t)frames * 4);
	for (int i = 0; i < frames; i++) {
		float l = 0.f, r = 0.f;
		store.read(buffer, i, l, r);
		auto q = [&](float s) -> int {
			float x = s / peak * 32767.f;
			if (x > 32767.f)
				x = 32767.f;
			if (x < -32767.f)
				x = -32767.f;
			return (int)std::floor(x + (x >= 0.f ? 0.5f : -0.5f));
		};
		int sl = q(l);
		int sr = q(r);
		size_t at = (size_t)i * 4;
		pcm[at] = (uint8_t)(sl & 0xff);
		pcm[at + 1] = (uint8_t)((sl >> 8) & 0xff);
		pcm[at + 2] = (uint8_t)(sr & 0xff);
		pcm[at + 3] = (uint8_t)((sr >> 8) & 0xff);
	}
	json_object_set_new(o, "peak", json_real(peak));
	std::string b64 = samplerBase64(pcm.data(), pcm.size());
	json_object_set_new(o, "pcm", json_string(b64.c_str()));
	return o;
}

bool samplerBufferFromJson(json_t* o, std::vector<float>& left, std::vector<float>& right) {
	left.clear();
	right.clear();
	if (!o)
		return false;
	json_t* pcm = json_object_get(o, "pcm");
	if (!pcm || !json_is_string(pcm))
		return false;
	std::vector<uint8_t> raw;
	if (!samplerUnbase64(json_string_value(pcm), raw) || raw.size() < 4 || (raw.size() % 4) != 0)
		return false;
	float peak = 1.f;
	json_t* pk = json_object_get(o, "peak");
	if (pk)
		peak = (float)json_number_value(pk);
	if (!(peak > 0.f))
		peak = 1.f;
	int frames = (int)(raw.size() / 4);
	left.resize((size_t)frames);
	right.resize((size_t)frames);
	for (int i = 0; i < frames; i++) {
		size_t at = (size_t)i * 4;
		int sl = (int)raw[at] | ((int)raw[at + 1] << 8);
		int sr = (int)raw[at + 2] | ((int)raw[at + 3] << 8);
		if (sl & 0x8000)
			sl -= 65536;
		if (sr & 0x8000)
			sr -= 65536;
		left[(size_t)i] = (float)sl / 32767.f * peak;
		right[(size_t)i] = (float)sr / 32767.f * peak;
	}
	return true;
}

void samplerReleaseTake(SamplerTake* take) {
	if (!take)
		return;
	for (int i = 0; i < take->ownedCount; i++) {
		if (!take->owned[i])
			continue;
		delete[] take->owned[i]->left;
		delete[] take->owned[i]->right;
		delete take->owned[i];
		take->owned[i] = 0;
	}
	take->ownedCount = 0;
	delete take;
}

// Shared recorder plus up to 16 playback voices. Three panel modules drive this core.
// Polyphony matches XFX Wave (src/XFXWaveModule.cpp: channel count from the
// pitch input, floor of 1, one voice struct per channel, midi = 60 + 12*V)
// and XFX F-35 (src/XFXFilterModule.cpp: NUM_CHANNELS 16, per-channel state
// allocated up front, per-channel getVoltage with a channel-0 fallback,
// stereo packed into float4x32). Neither module has a sum-to-mono menu;
// that switch is the sampler-only option Andrew asked for.

const char* samplerNoteName(int note) {
	static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
	static char buf[8];
	if (note < 0)
		note = 0;
	if (note > 127)
		note = 127;
	int oct = note / 12 - 1;
	std::snprintf(buf, sizeof(buf), "%s%d", names[note % 12], oct);
	return buf;
}

void enableFlushToZero() {
#if defined(__SSE__)
	_MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
	_MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
#elif defined(__aarch64__) || defined(__arm64__)
	uint64_t fpcr;
	__asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
	fpcr |= (1ULL << 24);
	__asm__ __volatile__("msr fpcr, %0" :: "r"(fpcr));
#endif
}

bool samplerFinite(float x) {
	union { float f; uint32_t u; } bits;
	bits.f = x;
	return (bits.u & 0x7f800000u) != 0x7f800000u;
}

std::shared_ptr<window::Svg> loadResSvg(const std::string& filename) {
	return window::Svg::load(asset::plugin(pluginInstance, filename));
}

// 0 one-shot, 1 one-shot gated, 2 loop transport, 3 loop gated.
static const int kLcdCells = 7;
static const float kLcdBoxX = 14.f;
static const float kLcdBoxW = 332.f;
static const float kLcdPad = 2.f;
static const float kLcdGap = 3.f;
static const float kLcdY = 214.f;
static const float kLcdHitH = 26.f;

static float samplerLcdCellW() {
	return (kLcdBoxW - 2.f * kLcdPad - (float)(kLcdCells - 1) * kLcdGap) / (float)kLcdCells;
}

static float samplerLcdCellX(int i) {
	return kLcdBoxX + kLcdPad + (float)i * (samplerLcdCellW() + kLcdGap);
}

static int16_t samplerQuantize(float s, float peak) {
	float x = (peak > 0.f ? s / peak : s) * 32767.f;
	if (x > 32767.f)
		x = 32767.f;
	if (x < -32767.f)
		x = -32767.f;
	return (int16_t)std::floor(x + (x >= 0.f ? 0.5f : -0.5f));
}

// [frame0, frame1). The peak is local to this span.
void samplerEncodeSpan(SamplerStore& store, const SamplerTable& table, int origin, const SamplerInsert& map, int frame0, int frame1, SamplerPcm& out) {
	if (frame0 < 0)
		frame0 = 0;
	if (frame1 < frame0)
		frame1 = frame0;
	int frames = frame1 - frame0;
	if (frames > kRecordCapFrames)
		frames = kRecordCapFrames;
	out.frames = frames;
	out.lr.clear();
	if (frames < 1) {
		out.peak = 1.f;
		return;
	}
	std::vector<float> tmp((size_t)frames * 2);
	float peak = 0.f;
	for (int i = 0; i < frames; i++) {
		float l = 0.f, r = 0.f;
		store.readHeld(table, origin, map, frame0 + i, l, r);
		tmp[(size_t)i * 2] = l;
		tmp[(size_t)i * 2 + 1] = r;
		float a = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
		if (a > peak)
			peak = a;
	}
	if (!(peak > 0.f))
		peak = 1.f;
	out.peak = peak;
	out.lr.resize((size_t)frames * 2);
	for (int i = 0; i < frames; i++) {
		out.lr[(size_t)i * 2] = samplerQuantize(tmp[(size_t)i * 2], peak);
		out.lr[(size_t)i * 2 + 1] = samplerQuantize(tmp[(size_t)i * 2 + 1], peak);
	}
}

void samplerDecodePcm(const SamplerPcm& pcm, std::vector<float>& left, std::vector<float>& right) {
	left.assign((size_t)pcm.frames, 0.f);
	right.assign((size_t)pcm.frames, 0.f);
	float peak = pcm.peak > 0.f ? pcm.peak : 1.f;
	for (int i = 0; i < pcm.frames; i++) {
		int16_t sl = (i * 2 < (int)pcm.lr.size()) ? pcm.lr[(size_t)i * 2] : 0;
		int16_t sr = (i * 2 + 1 < (int)pcm.lr.size()) ? pcm.lr[(size_t)i * 2 + 1] : 0;
		left[(size_t)i] = (float)sl / 32767.f * peak;
		right[(size_t)i] = (float)sr / 32767.f * peak;
	}
}

void SamplerEditAction::strip() {
	restorable = 0;
	beforePcm.clear();
	afterPcm.clear();
	cropHead.clear();
	cropTail.clear();
	if (name.find("(not undoable)") == std::string::npos)
		name += " (not undoable)";
}

SamplerEditAction::~SamplerEditAction() {
	if (owner && owner->histAlive)
		owner->detachAction(this);
	owner = NULL;
}

static void samplerReadBuffer(XFXSampleCore* module, int buffer, std::vector<float>& left, std::vector<float>& right) {
	int n = module->store.length(buffer);
	if (n < 0)
		n = 0;
	left.assign((size_t)n, 0.f);
	right.assign((size_t)n, 0.f);
	for (int i = 0; i < n; i++)
		module->store.read(buffer, i, left[(size_t)i], right[(size_t)i]);
}

void SamplerEditAction::applyTo(XFXSampleCore* module, bool oldState) {
	if (!module || !restorable)
		return;
	if (kind == kHistSwap) {
		module->store.active = oldState ? activeBefore : activeAfter;
		return;
	}
	if (kind == kHistClear) {
		if (oldState) {
			std::vector<float> left, right;
			samplerDecodePcm(beforePcm, left, right);
			module->queueQuietSamples(0, left, right);
			samplerDecodePcm(afterPcm, left, right);
			module->queueQuietSamples(1, left, right);
		}
		else {
			std::vector<float> empty;
			module->queueQuietSamples(0, empty, empty);
			module->queueQuietSamples(1, empty, empty);
		}
		return;
	}
	int b = buffer;
	if (b < 0 || b > 1)
		return;
	if (kind == kHistCrop || kind == kHistDivide) {
		if (!oldState) {
		std::vector<float> curL, curR, left, right;
		samplerReadBuffer(module, b, curL, curR);
		int start = cropStart;
		int keep = cropKeep;
		if (start < 0)
			start = 0;
		if (start > (int)curL.size())
			start = (int)curL.size();
		if (keep < 0)
			keep = 0;
		if (start + keep > (int)curL.size())
			keep = (int)curL.size() - start;
		left.assign(curL.begin() + start, curL.begin() + start + keep);
		right.assign(curR.begin() + start, curR.begin() + start + keep);
		int fadeN = cropFade;
		if (fadeN > keep / 2)
			fadeN = keep / 2;
		for (int i = 0; i < fadeN; i++) {
			float g = (float)(i + 1) / (float)(fadeN > 0 ? fadeN : 1);
			left[(size_t)i] *= g;
			right[(size_t)i] *= g;
			left[(size_t)(keep - 1 - i)] *= g;
			right[(size_t)(keep - 1 - i)] *= g;
		}
		module->queueQuietSamples(b, left, right);
		module->setLatch(XFXSampleCore::PLAY_START, 0.f);
		module->setLatch(XFXSampleCore::PLAY_LENGTH, 1.f);
		return;
		}
		std::vector<float> curL, curR, headL, headR, tailL, tailR;
		samplerReadBuffer(module, b, curL, curR);
		samplerDecodePcm(cropHead, headL, headR);
		samplerDecodePcm(cropTail, tailL, tailR);
		int tailStart = cropStart + cropKeep - cropFade;
		if (tailStart < (int)headL.size())
			tailStart = (int)headL.size();
		int oldN = tailStart + (int)tailL.size();
		if (oldN < (int)headL.size())
			oldN = (int)headL.size();
		std::vector<float> left((size_t)oldN, 0.f);
		std::vector<float> right((size_t)oldN, 0.f);
		for (int i = 0; i < (int)headL.size() && i < oldN; i++) {
			left[(size_t)i] = headL[(size_t)i];
			right[(size_t)i] = headR[(size_t)i];
		}
		for (int i = (int)headL.size(); i < tailStart && i < oldN; i++) {
			int at = i - cropStart;
			if (at >= 0 && at < (int)curL.size()) {
				left[(size_t)i] = curL[(size_t)at];
				right[(size_t)i] = curR[(size_t)at];
			}
		}
		for (int i = 0; i < (int)tailL.size(); i++) {
			int at = tailStart + i;
			if (at >= 0 && at < oldN) {
				left[(size_t)at] = tailL[(size_t)i];
				right[(size_t)at] = tailR[(size_t)i];
			}
		}
		module->queueQuietSamples(b, left, right);
		module->setLatch(XFXSampleCore::PLAY_START, playStart);
		module->setLatch(XFXSampleCore::PLAY_LENGTH, playLength);
		return;
	}
	if (kind == kHistInsert) {
		std::vector<float> curL, curR, addL, addR, left, right;
		samplerReadBuffer(module, b, curL, curR);
		samplerDecodePcm(afterPcm, addL, addR);
		int at = rangeLo;
		if (at < 0)
			at = 0;
		if (oldState) {
			int cut1 = at + (int)addL.size();
			if (at > (int)curL.size())
				at = (int)curL.size();
			if (cut1 > (int)curL.size())
				cut1 = (int)curL.size();
			left.insert(left.end(), curL.begin(), curL.begin() + at);
			left.insert(left.end(), curL.begin() + cut1, curL.end());
			right.insert(right.end(), curR.begin(), curR.begin() + at);
			right.insert(right.end(), curR.begin() + cut1, curR.end());
		}
		else {
			if (at > (int)curL.size())
				at = (int)curL.size();
			left.insert(left.end(), curL.begin(), curL.begin() + at);
			left.insert(left.end(), addL.begin(), addL.end());
			left.insert(left.end(), curL.begin() + at, curL.end());
			right.insert(right.end(), curR.begin(), curR.begin() + at);
			right.insert(right.end(), addR.begin(), addR.end());
			right.insert(right.end(), curR.begin() + at, curR.end());
		}
		module->queueQuietSamples(b, left, right);
		return;
	}
	if (kind == kHistMultiply) {
		std::vector<float> curL, curR, addL, addR;
		samplerReadBuffer(module, b, curL, curR);
		samplerDecodePcm(afterPcm, addL, addR);
		if (oldState) {
			if ((int)curL.size() > oldLen) {
				curL.resize((size_t)oldLen);
				curR.resize((size_t)oldLen);
			}
		}
		else {
			if ((int)curL.size() < oldLen) {
				curL.resize((size_t)oldLen, 0.f);
				curR.resize((size_t)oldLen, 0.f);
			}
			else {
				curL.resize((size_t)oldLen);
				curR.resize((size_t)oldLen);
			}
			curL.insert(curL.end(), addL.begin(), addL.end());
			curR.insert(curR.end(), addR.begin(), addR.end());
		}
		module->queueQuietSamples(b, curL, curR);
		return;
	}
	const SamplerPcm& pcm = oldState ? beforePcm : afterPcm;
	if (cleared || kind == kHistLoad) {
		std::vector<float> left, right;
		samplerDecodePcm(pcm, left, right);
		if (kind == kHistLoad && oldState)
			module->setPathChars(b, "");
		else if (kind == kHistLoad && !loadPath.empty())
			module->setPathChars(b, loadPath);
		module->queueQuietSamples(b, left, right);
		return;
	}
	std::vector<float> left, right, patchL, patchR;
	samplerReadBuffer(module, b, left, right);
	int n = oldState ? oldLen : newLen;
	if (n < 0)
		n = 0;
	if ((int)left.size() != n) {
		left.resize((size_t)n, 0.f);
		right.resize((size_t)n, 0.f);
	}
	samplerDecodePcm(pcm, patchL, patchR);
	for (int i = 0; i < (int)patchL.size(); i++) {
		int at = rangeLo + i;
		if (at >= 0 && at < n) {
			left[(size_t)at] = patchL[(size_t)i];
			right[(size_t)at] = patchR[(size_t)i];
		}
	}
	module->queueQuietSamples(b, left, right);
}

void SamplerEditAction::undo() {
	if (!restorable)
		return;
	XFXSampleCore* module = NULL;
	if (APP && APP->engine)
		module = dynamic_cast<XFXSampleCore*>(APP->engine->getModule(moduleId));
	applyTo(module, true);
}

void SamplerEditAction::redo() {
	if (!restorable)
		return;
	XFXSampleCore* module = NULL;
	if (APP && APP->engine)
		module = dynamic_cast<XFXSampleCore*>(APP->engine->getModule(moduleId));
	applyTo(module, false);
}

