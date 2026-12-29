// Headless EOC sweep for the mac-arm64 runner. Not part of the plugin.
#include "XFXSamplerModule.cpp"
#include "sampler_wav.h"
#include <cmath>
#include <cstdio>
#include <vector>

Plugin* pluginInstance = nullptr;

static bool loadSlot(XFXSamplerModule* m, int slot, const char* path, int rate) {
	std::vector<float> left, right;
	if (!samplerDecodeWav(path, rate, rate * 120, left, right))
		return false;
	SamplerTake* take = samplerTakeFromFrames(slot, left, right);
	if (!take)
		return false;
	m->store.installTake(take);
	return true;
}

// Returns 1 when a one-shot ends, or holds at the end, without an EOC pulse.
static int runCase(const char* wav, int rate, float speed, float semis, int stepEvery, int wantCycles) {
	XFXSamplerModule* m = new XFXSamplerModule;
	m->params[XFXSamplerModule::PLAY_MODE].setValue(0.f);
	m->params[XFXSamplerModule::PLAY_ENGINE].setValue(0.f);
	m->params[XFXSamplerModule::PLAY_SPEED].setValue(speed);
	m->params[XFXSamplerModule::PLAY_START].setValue(0.f);
	m->params[XFXSamplerModule::PLAY_LENGTH].setValue(1.f);
	m->params[XFXSamplerModule::SAMPLE_ATTACK].setValue(0.f);
	m->params[XFXSamplerModule::SAMPLE_RELEASE].setValue(0.f);
	m->params[XFXSamplerModule::LOOP_MIX].setValue(1.f);
	m->interp = 0;
	if (!loadSlot(m, 1, wav, rate)) {
		std::printf("MISS load failed\n");
		delete m;
		return 1;
	}
	m->store.active = 1;
	Module::ProcessArgs args;
	args.sampleRate = (float)rate;
	args.sampleTime = 1.f / (float)rate;
	m->inputs[XFXSamplerModule::VOCT_INPUT].channels = 1;
	m->inputs[XFXSamplerModule::GATE_INPUT].channels = 1;
	m->outputs[XFXSamplerModule::OUT_L_OUTPUT].channels = 1;
	m->outputs[XFXSamplerModule::OUT_R_OUTPUT].channels = 1;
	m->outputs[XFXSamplerModule::TRIG_OUTPUT].channels = 1;
	m->inputs[XFXSamplerModule::VOCT_INPUT].setVoltage(semis / 12.f, 0);
	m->inputs[XFXSamplerModule::GATE_INPUT].setVoltage(0.f, 0);
	m->process(args);
	m->inputs[XFXSamplerModule::GATE_INPUT].setVoltage(10.f, 0);
	m->process(args);
	m->inputs[XFXSamplerModule::GATE_INPUT].setVoltage(0.f, 0);

	int len = m->store.length(1);
	float slow = std::fabs(speed) * std::pow(2.f, -10.f / 12.f);
	if (slow < 0.05f)
		slow = 0.05f;
	int expect = (int)((float)len / slow) + rate;
	int cycles = 0;
	int since = 0;
	int prev = 0;
	int hold = 0;
	int holdNeed = rate / 10;
	float volts = semis / 12.f;
	int miss = 0;
	for (int sample = 0; sample < expect * (wantCycles + 2); sample++) {
		if (stepEvery > 0 && sample > 0 && (sample % stepEvery) == 0) {
			int pick = (sample / stepEvery) % 3;
			float next = pick == 0 ? -2.f : (pick == 1 ? -6.f : -10.f);
			volts = next / 12.f;
		}
		if (stepEvery < 0 && m->voices[0].readPos > (double)len - 0.030 * (double)rate)
			volts = -10.f / 12.f;
		m->inputs[XFXSamplerModule::VOCT_INPUT].setVoltage(volts, 0);
		float eoc = m->outputs[XFXSamplerModule::TRIG_OUTPUT].getVoltage(0);
		m->inputs[XFXSamplerModule::GATE_INPUT].setVoltage(eoc > 1.f ? 10.f : 0.f, 0);
		m->process(args);
		eoc = m->outputs[XFXSamplerModule::TRIG_OUTPUT].getVoltage(0);
		int high = eoc > 5.f ? 1 : 0;
		if (high && !prev) {
			cycles++;
			since = 0;
			hold = 0;
			if (cycles >= wantCycles)
				break;
		}
		else
			since++;
		prev = high;
		if (m->voices[0].envStage != 0 && m->voices[0].readPos > (double)len - 1.5 && eoc < 5.f)
			hold++;
		else
			hold = 0;
		if (hold > holdNeed || since > expect * 2) {
			std::printf("MISS rate %d speed %.3f semis %.2f step %d cycles %d played %.2f read %.2f env %d len %d\n",
				rate, speed, semis, stepEvery, cycles, m->voices[0].played, m->voices[0].readPos, m->voices[0].envStage, len);
			miss = 1;
			break;
		}
	}
	if (!miss && cycles < wantCycles) {
		std::printf("MISS rate %d speed %.3f semis %.2f step %d cycles %d/%d\n", rate, speed, semis, stepEvery, cycles, wantCycles);
		miss = 1;
	}
	if (!miss)
		std::printf("OK rate %d speed %.3f semis %.2f step %d cycles %d len %d\n", rate, speed, semis, stepEvery, cycles, len);
	delete m;
	return miss;
}

int main(int argc, char** argv) {
	if (argc < 2) {
		std::printf("usage: eoc_mac_sweep loop05.wav\n");
		return 2;
	}
	Context* ctx = new Context;
	ctx->event = new widget::EventState;
	contextSet(ctx);
	const char* wav = argv[1];
	int misses = 0;
	int rates[] = {44100, 48000, 96000};
	float pitches[] = {-2.f, -6.f, -10.f};
	for (int r = 0; r < 3; r++) {
		for (int p = 0; p < 3; p++)
			misses += runCase(wav, rates[r], 0.89f, pitches[p], 0, 3);
		misses += runCase(wav, rates[r], 0.89f, -2.f, rates[r] / 4, 4);
		misses += runCase(wav, rates[r], 0.89f, -2.f, rates[r] / 8, 3);
		misses += runCase(wav, rates[r], 0.89f, -2.f, -1, 3);
	}
	std::printf("sweep misses %d\n", misses);
	return misses ? 1 : 0;
}
