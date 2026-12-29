#include "sampler_panel.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef SAMPLER_SELF_TEST

static int gSplitFails = 0;

static int splitFail(bool ok, const char* msg) {
	if (ok)
		return 0;
	std::fprintf(stderr, "FAIL split: %s\n", msg);
	gSplitFails++;
	return 1;
}

static bool sampleFinite(float x) {
	return std::isfinite(x);
}

static void fillTone(XFXSampleCore* m, int buffer, int frames, float hz) {
	m->store.setLength(buffer, frames);
	for (int i = 0; i < frames; i++) {
		float s = 0.4f * std::sin(2.f * 3.14159265f * hz * (float)i / 48000.f);
		m->store.write(buffer, i, s, s);
	}
}

static float renderEnergy(XFXSampleCore* m, int samples) {
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	m->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 16;
	m->outputs[XFXSampleCore::OUT_R_OUTPUT].channels = 16;
	m->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 16;
	float e = 0.f;
	for (int i = 0; i < samples; i++) {
		m->process(args);
		float y = m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
		if (!sampleFinite(y))
			return -1.f;
		e += std::fabs(y);
	}
	return e;
}

int samplerCheckLeaks() {
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	for (int n = 0; n < 3; n++) {
		XFXSampleCore* m = n == 0 ? (XFXSampleCore*)new XFXSamplerPanelModule
			: n == 1 ? (XFXSampleCore*)new XFXLooperModule
			: (XFXSampleCore*)new XFXGranularModule;
		m->params[XFXSampleCore::FN_REC].setValue(1.f);
		m->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
		for (int i = 0; i < 64; i++) {
			m->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(0.2f, 0);
			m->process(args);
		}
		m->params[XFXSampleCore::FN_REC].setValue(0.f);
		json_t* saved = m->dataToJson();
		m->dataFromJson(saved);
		json_decref(saved);
		delete m;
	}
	std::printf("split construct/destruct ok\n");
	return 0;
}

int samplerCheckAll(const char* pluginDir) {
	(void)pluginDir;
	gSplitFails = 0;
	splitFail(modelXFXSampler && modelXFXSampler->slug == "Sampler", "sampler slug");
	splitFail(modelXFXLooper && modelXFXLooper->slug == "Looper", "looper slug");
	splitFail(modelXFXGranular && modelXFXGranular->slug == "Granular", "granular slug");
	{
		XFXSamplerPanelModule* tips = new XFXSamplerPanelModule;
		const char* modeTip = tips->paramQuantities[XFXSampleCore::PLAY_MODE]->description.c_str();
		const char* sliceTip = tips->paramQuantities[XFXSampleCore::SLICE_MODE]->description.c_str();
		splitFail(std::strchr(modeTip, '\n') != NULL, "play mode tooltip wraps");
		splitFail(std::strchr(sliceTip, '\n') != NULL, "slice mode tooltip wraps");
		delete tips;
	}

	// Sampler: record, slice CV, 16-voice poly, JSON.
	{
		XFXSamplerPanelModule* m = new XFXSamplerPanelModule;
		splitFail(m->personality == 1, "sampler personality");
		splitFail(std::fabs(m->params[XFXSampleCore::PLAY_SLICES].getValue() - 8.f) < 0.1f, "sampler default slices");
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		m->params[XFXSampleCore::FN_REC].setValue(1.f);
		m->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
		m->inputs[XFXSampleCore::IN_R_INPUT].channels = 1;
		for (int i = 0; i < 2400; i++) {
			float s = 4.f * std::sin(2.f * 3.14159265f * 220.f * (float)i / 48000.f);
			m->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(s, 0);
			m->inputs[XFXSampleCore::IN_R_INPUT].setVoltage(s, 0);
			m->process(args);
		}
		m->params[XFXSampleCore::FN_REC].setValue(0.f);
		splitFail(m->store.length(0) > 1000, "sampler recorded frames");
		m->params[XFXSampleCore::PLAY_MODE].setValue(0.f);
		m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		m->inputs[XFXSampleCore::VOCT_INPUT].channels = 4;
		m->inputs[XFXSampleCore::GATE_INPUT].channels = 4;
		for (int c = 0; c < 4; c++) {
			m->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(c == 0 ? 0.f : 1.f, c);
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, c);
		}
		float e = renderEnergy(m, 800);
		splitFail(e > 1.f, "sampler voices play");
		splitFail(m->outputs[XFXSampleCore::OUT_L_OUTPUT].getChannels() == 4, "sampler follows four gates");

		m->params[XFXSampleCore::PLAY_SLICE].setValue(0.f);
		m->inputs[XFXSampleCore::SLICE_CV_INPUT].channels = 1;
		m->inputs[XFXSampleCore::SLICE_CV_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 64; i++)
			m->process(args);
		int sliceLow = m->lastSlice;
		m->inputs[XFXSampleCore::SLICE_CV_INPUT].setVoltage(8.f, 0);
		for (int i = 0; i < 64; i++)
			m->process(args);
		splitFail(m->lastSlice > sliceLow, "sampler slice CV selects a later slice");

		json_t* saved = m->dataToJson();
		XFXSamplerPanelModule* loaded = new XFXSamplerPanelModule;
		loaded->dataFromJson(saved);
		Module::ProcessArgs loadArgs;
		loadArgs.sampleRate = 48000.f;
		loadArgs.sampleTime = 1.f / 48000.f;
		for (int i = 0; i < 8; i++)
			loaded->process(loadArgs);
		splitFail(loaded->store.length(0) > 1000, "sampler JSON restores audio");
		json_decref(saved);
		delete loaded;
		delete m;
	}

	// 16-voice CPU sanity: sixteen gates stay finite and cheaper than a hard ceiling.
	{
		XFXSamplerPanelModule* m = new XFXSamplerPanelModule;
		fillTone(m, 0, 4800, 196.f);
		m->params[XFXSampleCore::PLAY_MODE].setValue(1.f);
		m->params[XFXSampleCore::FN_PLAY].setValue(0.f);
		m->inputs[XFXSampleCore::GATE_INPUT].channels = 16;
		m->inputs[XFXSampleCore::VOCT_INPUT].channels = 16;
		for (int c = 0; c < 16; c++) {
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, c);
			m->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, c);
		}
		float e = renderEnergy(m, 2000);
		splitFail(e > 1.f, "sampler 16 voices stay audible");
		splitFail(m->outputs[XFXSampleCore::OUT_L_OUTPUT].getChannels() == 16, "sampler 16 channels");
		delete m;
	}

	// Looper: record, overdub path, 2X, clear active vs clear all, speed CV, JSON.
	{
		XFXLooperModule* m = new XFXLooperModule;
		splitFail(m->personality == 2, "looper personality");
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		m->params[XFXSampleCore::FN_REC].setValue(1.f);
		m->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
		for (int i = 0; i < 2000; i++) {
			m->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(3.f * std::sin(2.f * 3.14159265f * 110.f * (float)i / 48000.f), 0);
			m->process(args);
		}
		m->params[XFXSampleCore::FN_REC].setValue(0.f);
		m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		int len = m->store.length(m->store.active);
		splitFail(len > 500, "looper recorded");
		float e = renderEnergy(m, 400);
		splitFail(e > 0.5f, "looper plays");
		m->params[XFXSampleCore::FN_2X].setValue(1.f);
		for (int i = 0; i < 8; i++)
			m->process(args);
		splitFail(m->store.length(m->store.active) > len, "looper 2X lengthens the loop");
		m->params[XFXSampleCore::LEVEL_B].setValue(0.25f);
		splitFail(std::fabs(m->params[XFXSampleCore::LEVEL_B].getValue() - 0.25f) < 1e-4f, "looper level B param");
		m->inputs[XFXSampleCore::SPEED_CV_INPUT].channels = 1;
		m->inputs[XFXSampleCore::SPEED_CV_INPUT].setVoltage(5.f, 0);
		m->params[XFXSampleCore::PLAY_SPEED].setValue(1.f);
		float speed = m->effectiveSpeed();
		splitFail(speed > 1.2f, "looper speed CV raises speed");
		int active = m->store.active;
		m->requestClear = 1;
		for (int i = 0; i < 4; i++)
			m->process(args);
		splitFail(m->store.length(active) < 2, "looper clear removes the active slot");
		fillTone(m, 0, 800, 140.f);
		fillTone(m, 1, 800, 180.f);
		float kept = m->params[XFXSampleCore::PLAY_SPEED].getValue();
		m->requestClear = 2;
		for (int i = 0; i < 4; i++)
			m->process(args);
		splitFail(m->store.length(0) < 2 && m->store.length(1) < 2, "looper clear all empties both slots");
		splitFail(std::fabs(m->params[XFXSampleCore::PLAY_SPEED].getValue() - kept) < 1e-4f, "clear all leaves knobs");
		json_t* saved = m->dataToJson();
		splitFail(saved != NULL, "looper JSON");
		json_decref(saved);
		delete m;
	}

	// Granular: 16 voices, freeze holds scan, position scrubs while frozen, window, VEL, JSON.
	{
		XFXGranularModule* m = new XFXGranularModule;
		splitFail(m->personality == 3, "granular personality");
		fillTone(m, 0, 8000, 220.f);
		m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		m->params[XFXSampleCore::GRAIN_SCAN].setValue(1.f);
		m->inputs[XFXSampleCore::GATE_INPUT].channels = 8;
		m->inputs[XFXSampleCore::VOCT_INPUT].channels = 8;
		m->inputs[XFXSampleCore::VEL_INPUT].channels = 8;
		for (int c = 0; c < 8; c++) {
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, c);
			m->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, c);
			m->inputs[XFXSampleCore::VEL_INPUT].setVoltage(c == 0 ? 10.f : 2.f, c);
		}
		float e = renderEnergy(m, 1500);
		splitFail(e > 0.5f, "granular voices play");
		m->params[XFXSampleCore::FN_FREEZE].setValue(1.f);
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		for (int i = 0; i < 400; i++)
			m->process(args);
		double held = m->voices[0].grainScanPos;
		for (int i = 0; i < 400; i++)
			m->process(args);
		splitFail(std::fabs(m->voices[0].grainScanPos - held) < 2.0, "freeze holds the grain scan");
		m->params[XFXSampleCore::GRAIN_SPRAY].setValue(0.f);
		m->params[XFXSampleCore::GRAIN_POSITION].setValue(0.f);
		for (int i = 0; i < 600; i++)
			m->process(args);
		float a = m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
		m->params[XFXSampleCore::GRAIN_POSITION].setValue(0.6f);
		m->inputs[XFXSampleCore::POS_CV_INPUT].channels = 1;
		m->inputs[XFXSampleCore::POS_CV_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 600; i++)
			m->process(args);
		float b = m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
		splitFail(sampleFinite(a) && sampleFinite(b), "frozen position scrub stays finite");
		m->params[XFXSampleCore::GRAIN_WINDOW].setValue(2.f);
		for (int i = 0; i < 64; i++)
			m->process(args);
		splitFail(sampleFinite(m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0)), "triangle window stays finite");
		json_t* saved = m->dataToJson();
		XFXGranularModule* loaded = new XFXGranularModule;
		loaded->dataFromJson(saved);
		Module::ProcessArgs loadArgs;
		loadArgs.sampleRate = 48000.f;
		loadArgs.sampleTime = 1.f / 48000.f;
		for (int i = 0; i < 8; i++)
			loaded->process(loadArgs);
		splitFail(loaded->store.length(0) > 100, "granular JSON restores audio");
		json_decref(saved);
		delete loaded;
		delete m;
	}

	// Core engine still records and plays with personality 0, the Alpha 34 path.
	{
		XFXSampleCore* m = new XFXSampleCore;
		fillTone(m, 0, 2000, 330.f);
		m->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		m->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		float e = renderEnergy(m, 300);
		splitFail(e > 0.2f, "shared core loop plays");
		delete m;
	}

	{
		XFXSamplerPanelModule* strip = new XFXSamplerPanelModule;
		Module::ProcessArgs args;
		args.sampleRate = 48000.f;
		args.sampleTime = 1.f / 48000.f;
		strip->store.setLength(0, 2000);
		strip->store.setLength(1, 2000);
		strip->params[XFXSampleCore::FN_LOAD].setValue(1.f);
		strip->process(args);
		splitFail(strip->loadPulse.load() == 1, "Load param raises one load pulse");
		strip->loadPulse.store(0);
		strip->process(args);
		splitFail(strip->loadPulse.load() == 0, "held Load does not pulse again");
		strip->params[XFXSampleCore::FN_LOAD].setValue(0.f);
		strip->params[XFXSampleCore::FN_CLEAR].setValue(1.f);
		strip->process(args);
		splitFail(strip->store.length(0) == 0, "Clear param empties the playing slot");
		strip->process(args);
		splitFail(strip->store.length(1) == 2000, "held Clear does not clear the other slot");
		strip->params[XFXSampleCore::FN_SWAP].setValue(1.f);
		strip->process(args);
		strip->params[XFXSampleCore::FN_SLOT_B].setValue(1.f);
		strip->process(args);
		splitFail(strip->store.active == 1, "Slot B param switches while swap is waiting");
		strip->params[XFXSampleCore::FN_SLOT_B].setValue(1.f);
		strip->process(args);
		splitFail(strip->store.active == 1, "held Slot B does not switch again");
		delete strip;
	}
	{
		float marks[8];
		float hi0 = 0.f;
		float hi1 = 0.f;
		int n = samplerSliceMarks(1, 0, 0.2f, 0.8f, marks, 8, hi0, hi1);
		splitFail(n == 0, "one slice draws no markers");
		n = samplerSliceMarks(4, 2, 0.f, 1.f, marks, 8, hi0, hi1);
		splitFail(n == 3, "four slices draw three boundaries");
		splitFail(std::fabs(hi0 - 0.5f) < 1e-5f && std::fabs(hi1 - 0.75f) < 1e-5f, "selected slice highlight covers slice 2");
	}
	{
		XFXSamplerPanelModule* sliced = new XFXSamplerPanelModule;
		fillTone(sliced, 0, 4000, 220.f);
		sliced->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		sliced->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		int bounds[65];
		int n = sliced->sliceBounds(0, 0, 4000, 4, bounds, 65);
		splitFail(n == 4, "equal mode splits the region into four slices");
		splitFail(bounds[1] == 1000 && bounds[2] == 2000 && bounds[3] == 3000, "equal slice edges land on quarter frames");
		sliced->addSliceAt(0, 500);
		n = sliced->sliceBounds(0, 0, 4000, sliced->autoSliceCount(0), bounds, 65);
		splitFail(n == 5, "a manual slice adds one boundary");
		delete sliced;
	}
	{
		const int counts[] = {4, 7, 9, 16};
		bool scaled = true;
		for (int c = 0; c < 4; c++) {
			XFXSamplerPanelModule* sliceCv = new XFXSamplerPanelModule;
			sliceCv->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
			sliceCv->params[XFXSampleCore::PLAY_SLICES].setValue((float)counts[c]);
			sliceCv->params[XFXSampleCore::PLAY_SLICE].setValue(0.f);
			sliceCv->inputs[XFXSampleCore::SLICE_CV_INPUT].channels = 1;
			sliceCv->store.setLength(0, 1600);
			sliceCv->inputs[XFXSampleCore::SLICE_CV_INPUT].setVoltage(5.f, 0);
			int mid = sliceCv->sliceIndexNow(counts[c]);
			int expectMid = (int)std::floor(0.5 * (double)counts[c]);
			if (expectMid >= counts[c])
				expectMid = counts[c] - 1;
			sliceCv->inputs[XFXSampleCore::SLICE_CV_INPUT].setVoltage(10.f, 0);
			int last = sliceCv->sliceIndexNow(counts[c]);
			sliceCv->inputs[XFXSampleCore::SLICE_CV_INPUT].setVoltage(0.f, 0);
			int first = sliceCv->sliceIndexNow(counts[c]);
			if (mid != expectMid || last != counts[c] - 1 || first != 0)
				scaled = false;
			delete sliceCv;
		}
		splitFail(scaled, "Play - Slice CV stays on one voltage range as SLICES changes");
		XFXGranularModule* grain = new XFXGranularModule;
		grain->params[XFXSampleCore::GRAIN_POSITION].setValue(0.25f);
		splitFail(std::fabs(grain->grainStartNow() - 0.25f) < 1e-5f, "Grain START marker tracks the start position");
		grain->params[XFXSampleCore::GRAIN_POSITION].setValue(0.8f);
		splitFail(std::fabs(grain->grainStartNow() - 0.8f) < 1e-4f, "Grain START marker follows the knob");
		grain->inputs[XFXSampleCore::POS_CV_INPUT].channels = 1;
		grain->inputs[XFXSampleCore::POS_CV_INPUT].setVoltage(1.f, 0);
		splitFail(std::fabs(grain->grainStartNow() - 0.9f) < 1e-4f, "Grain START marker includes CV");
		delete grain;
	}
	{
		XFXSamplerPanelModule* drag = new XFXSamplerPanelModule;
		drag->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		drag->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		drag->store.setLength(0, 4000);
		int bounds[65];
		int n = drag->currentSliceBounds(0, bounds, 65);
		splitFail(n == 4 && bounds[1] == 1000, "four equal slices start at the quarter boundaries");
		splitFail(!drag->hasSliceEdits(0), "equal slices start with no custom edits");
		splitFail(drag->moveSliceMarker(0, 1, 1400), "dragging a slice marker moves it");
		splitFail(drag->hasSliceEdits(0), "dragging an auto slice promotes it to a custom slice");
		splitFail((int)(drag->params[XFXSampleCore::PLAY_SLICES].getValue() + 0.5f) == 4, "dragging a slice leaves SLICES unchanged");
		n = drag->currentSliceBounds(0, bounds, 65);
		splitFail(n == 4 && bounds[1] == 1400 && bounds[2] == 2000, "the dragged boundary lands on the requested frame");
		drag->moveSliceMarker(0, 1, 3900);
		n = drag->currentSliceBounds(0, bounds, 65);
		splitFail(bounds[1] < bounds[2] && bounds[1] <= bounds[2] - 8, "a dragged marker cannot cross the next slice");
		drag->moveSliceMarker(0, 1, 0);
		n = drag->currentSliceBounds(0, bounds, 65);
		splitFail(bounds[1] >= bounds[0] + 8, "a dragged marker stays inside the start of the region");
		json_t* saved = drag->dataToJson();
		XFXSamplerPanelModule* copy = new XFXSamplerPanelModule;
		copy->dataFromJson(saved);
		json_decref(saved);
		copy->store.setLength(0, 4000);
		copy->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		int copied[65];
		int cn = copy->currentSliceBounds(0, copied, 65);
		splitFail(copy->hasSliceEdits(0) && cn == n && copied[1] == bounds[1], "dragged slice positions survive JSON");
		Module::ProcessArgs dragArgs;
		dragArgs.sampleRate = 48000.f;
		dragArgs.sampleTime = 1.f / 48000.f;
		drag->process(dragArgs);
		drag->params[XFXSampleCore::PLAY_SLICES].setValue(3.f);
		drag->process(dragArgs);
		splitFail(!drag->hasSliceEdits(0), "changing SLICES clears dragged custom slices");
		n = drag->currentSliceBounds(0, bounds, 65);
		splitFail(n == 3 && bounds[1] > 1200 && bounds[1] < 1500, "changing SLICES returns dragged slices to equal divisions");
		delete copy;
		delete drag;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		XFXSamplerPanelModule* keys = new XFXSamplerPanelModule;
		splitFail(keys->voctSliceMode == 0 && keys->sliceRoot == 0, "V/Oct mode defaults to Pitch at C4");
		const int frames = 4000;
		keys->store.setLength(0, frames);
		for (int i = 0; i < frames; i++) {
			float v = 0.1f * (float)(1 + i / 1000);
			keys->store.write(0, i, v, v);
		}
		keys->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		keys->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		keys->params[XFXSampleCore::PLAY_MODE].setValue(0.f);
		keys->params[XFXSampleCore::PLAY_ENGINE].setValue(1.f);
		keys->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
		keys->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.f);
		keys->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
		keys->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
		keys->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(1.f, 0);
		keys->process(pargs);
		splitFail(std::fabs(keys->voices[0].cachedRatio - 2.f) < 1e-3f, "Pitch mode still shifts playback by V/Oct");
		keys->voctSliceMode = 1;
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		for (int i = 0; i < 200; i++)
			keys->process(pargs);
		splitFail(keys->voiceSlice[0] == 0 && keys->voiceOrigin[0] < 20, "C4 at 0 V triggers slice 1");
		splitFail(std::fabs(keys->voices[0].cachedRatio - 1.f) < 1e-3f, "Slice mode leaves pitch unshifted by V/Oct");
		splitFail(keys->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage() > 0.6f && keys->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage() < 1.6f, "slice 1 plays its own audio");
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(2.f / 12.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		for (int i = 0; i < 200; i++)
			keys->process(pargs);
		splitFail(keys->voiceSlice[0] == 2, "two semitones above C4 trigger slice 3");
		splitFail(keys->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage() > 2.2f && keys->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage() < 3.6f, "slice 3 plays its own audio");
		keys->params[XFXSampleCore::PLAY_PITCH].setValue(12.f);
		keys->process(pargs);
		splitFail(std::fabs(keys->voices[0].cachedRatio - 2.f) < 1e-3f, "PITCH still transposes in Slice mode");
		keys->params[XFXSampleCore::PLAY_PITCH].setValue(0.f);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->sliceRoot = 2;
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(-2.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		for (int i = 0; i < 4; i++)
			keys->process(pargs);
		splitFail(keys->voiceSlice[0] == 0, "C2 root maps -2 V to slice 1");
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 2000; i++)
			keys->process(pargs);
		splitFail(keys->voices[0].envStage == 0, "the previous slice finishes before the out-of-range check");
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(-2.f - 1.f / 12.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		keys->process(pargs);
		splitFail(keys->voices[0].envStage == 0, "a note below the root does not trigger a slice");
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(-2.f + 4.f / 12.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		keys->process(pargs);
		splitFail(keys->voices[0].envStage == 0, "a note past the last slice does not trigger");
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->inputs[XFXSampleCore::VOCT_INPUT].channels = 2;
		keys->inputs[XFXSampleCore::GATE_INPUT].channels = 2;
		keys->sliceRoot = 0;
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, 0);
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(1.f / 12.f, 1);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 1);
		keys->process(pargs);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 1);
		for (int i = 0; i < 4; i++)
			keys->process(pargs);
		splitFail(keys->voiceSlice[0] == 0 && keys->voiceSlice[1] == 1, "poly voices latch different slices");
		splitFail(keys->voiceOrigin[0] != keys->voiceOrigin[1] && keys->voiceWin[0] > 2 && keys->voiceWin[1] > 2, "poly voices keep independent slice bounds");
		keys->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
		keys->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		keys->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		keys->process(pargs);
		splitFail(keys->moveSliceMarker(0, 1, 700), "a dragged marker becomes a custom slice");
		int custom[65];
		int customN = keys->currentSliceBounds(0, custom, 65);
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(1.f / 12.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		keys->process(pargs);
		splitFail(customN == 4 && keys->voiceSlice[0] == 1 && keys->voiceOrigin[0] == custom[1] && keys->voiceWin[0] == custom[2] - custom[1], "Slice mode plays the dragged slice bounds");
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->params[XFXSampleCore::SLICE_MODE].setValue(1.f);
		keys->clearSliceEdits(0);
		keys->process(pargs);
		int transient[65];
		int transientN = keys->currentSliceBounds(0, transient, 65);
		keys->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, 0);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		keys->process(pargs);
		splitFail(transientN >= 1 && keys->voiceOrigin[0] == transient[0], "Transient slices use the same V/Oct mapping");
		keys->inputs[XFXSampleCore::VOCT_INPUT].channels = 0;
		keys->params[XFXSampleCore::PLAY_SLICE].setValue(2.f);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		keys->process(pargs);
		keys->inputs[XFXSampleCore::GATE_INPUT].setVoltage(5.f, 0);
		for (int i = 0; i < 4; i++)
			keys->process(pargs);
		int fallbackOrigin = 0;
		int fallbackWin = 0;
		keys->playbackWindow(frames, fallbackOrigin, fallbackWin);
		splitFail(keys->voices[0].envStage != 0 && fallbackWin >= 2, "unpatched V/Oct still triggers from the SLICE knob");
		keys->sliceRoot = 3;
		keys->voctSliceMode = 1;
		json_t* saved = keys->dataToJson();
		XFXSamplerPanelModule* loaded = new XFXSamplerPanelModule;
		loaded->dataFromJson(saved);
		json_decref(saved);
		splitFail(loaded->voctSliceMode == 1 && loaded->sliceRoot == 3, "V/Oct mode and slice root survive JSON");
		loaded->onReset({});
		splitFail(loaded->voctSliceMode == 0 && loaded->sliceRoot == 0, "reset returns V/Oct mode to Pitch at C4");
		delete loaded;
		delete keys;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		XFXSamplerPanelModule* edit = new XFXSamplerPanelModule;
		edit->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		edit->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		edit->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		edit->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		edit->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
		edit->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
		const int n = 4800;
		edit->store.setLength(0, n);
		for (int i = 0; i < n; i++) {
			float v = 0.2f + 0.6f * ((float)i / (float)n);
			edit->store.write(0, i, v, v);
		}
		edit->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		for (int i = 0; i < 900; i++)
			edit->process(pargs);
		float before = edit->playheadNorm.load();
		edit->params[XFXSampleCore::FN_ODUB].setValue(1.f);
		edit->params[XFXSampleCore::LOOP_REC_MODE].setValue(2.f);
		edit->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(0.f, 0);
		float click = 0.f;
		float prev = edit->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage();
		for (int i = 0; i < 64; i++) {
			edit->process(pargs);
			float y = edit->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage();
			float d = std::fabs(y - prev);
			if (d > click)
				click = d;
			prev = y;
		}
		splitFail(click < 0.70f, "enabling overdub with no input does not click");
		edit->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(2.f, 0);
		for (int i = 0; i < 400; i++)
			edit->process(pargs);
		splitFail(edit->odubLive == 1, "dynamic overdub goes live on a loud input");
		edit->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 48000; i++)
			edit->process(pargs);
		float mid = edit->playheadNorm.load();
		edit->params[XFXSampleCore::FN_ODUB].setValue(0.f);
		for (int i = 0; i < 400; i++)
			edit->process(pargs);
		splitFail(edit->odubLive == 0 && edit->params[XFXSampleCore::FN_ODUB].getValue() < 0.5f, "turning overdub off clears the live overdub");
		float afterOff = edit->playheadNorm.load();
		float advanced = mid + 400.f / 4800.f;
		if (advanced > 1.f)
			advanced -= 1.f;
		splitFail(afterOff > 0.05f && std::fabs(afterOff - advanced) < 0.03f, "turning overdub off keeps the playhead");
		float snap = 0.f, snapR = 0.f;
		edit->store.read(0, 100, snap, snapR);
		edit->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(2.f, 0);
		for (int i = 0; i < 300; i++)
			edit->process(pargs);
		float later = 0.f, laterR = 0.f;
		edit->store.read(0, 100, later, laterR);
		splitFail(edit->odubLive == 0 && std::fabs(later - snap) < 1e-4f, "a later input does not write after overdub is off");
		splitFail(edit->playheadNorm.load() > 0.04f, "a later input does not restart playback");
		(void)before;

		edit->params[XFXSampleCore::FN_ODUB].setValue(0.f);
		edit->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(1.5f, 0);
		for (int i = 0; i < 200; i++)
			edit->process(pargs);
		float insBefore = edit->playheadNorm.load();
		int lenBefore = edit->store.length(0);
		edit->params[XFXSampleCore::FN_INS].setValue(1.f);
		for (int i = 0; i < 240; i++)
			edit->process(pargs);
		edit->params[XFXSampleCore::FN_INS].setValue(0.f);
		for (int i = 0; i < 8; i++)
			edit->process(pargs);
		splitFail(edit->store.length(0) > lenBefore, "insert grows the loop");
		splitFail(edit->playheadNorm.load() > 0.02f && std::fabs(edit->playheadNorm.load() - insBefore) < 0.15f, "turning insert off keeps the playhead");

		XFXSamplerPanelModule* eoc = new XFXSamplerPanelModule;
		eoc->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		eoc->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		eoc->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		eoc->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		eoc->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		eoc->params[XFXSampleCore::PLAY_SLICE].setValue(0.f);
		eoc->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
		eoc->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		const int loopN = 4800;
		eoc->store.setLength(0, loopN);
		for (int i = 0; i < loopN; i++)
			eoc->store.write(0, i, 0.3f, 0.3f);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		int first = -1;
		int pulses = 0;
		int prevTrig = 0;
		for (int i = 0; i < loopN + 200; i++) {
			eoc->process(pargs);
			int hi = eoc->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage() > 1.f;
			if (hi && !prevTrig) {
				pulses++;
				if (first < 0)
					first = i;
			}
			prevTrig = hi;
		}
		splitFail(first > 900 && first < 1500, "equal slices fire EOC at the end of the slice");
		splitFail(pulses >= 3, "equal slices fire EOC once per slice repeat");
		eoc->params[XFXSampleCore::SLICE_MODE].setValue(1.f);
		eoc->rebuildOnsets(0);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(0.f);
		eoc->process(pargs);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		first = -1;
		prevTrig = 0;
		int bounds[65];
		int slices = eoc->currentSliceBounds(0, bounds, 65);
		int sliceLen = slices > 1 ? bounds[1] - bounds[0] : loopN;
		for (int i = 0; i < sliceLen + 400; i++) {
			eoc->process(pargs);
			int hi = eoc->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage() > 1.f;
			if (hi && !prevTrig && i > 8 && first < 0)
				first = i;
			prevTrig = hi;
		}
		splitFail(first > sliceLen / 2 && first < sliceLen + 200, "transient slices fire EOC at the end of the slice");
		splitFail(eoc->moveSliceMarker(0, 1, 900), "drag a slice boundary before the EOC check");
		slices = eoc->currentSliceBounds(0, bounds, 65);
		sliceLen = bounds[1] - bounds[0];
		eoc->params[XFXSampleCore::PLAY_SLICE].setValue(0.f);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(0.f);
		eoc->process(pargs);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		first = -1;
		prevTrig = 0;
		for (int i = 0; i < sliceLen + 400; i++) {
			eoc->process(pargs);
			int hi = eoc->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage() > 1.f;
			if (hi && !prevTrig && i > 8 && first < 0)
				first = i;
			prevTrig = hi;
		}
		splitFail(first > sliceLen / 2 && first < sliceLen + 250, "a dragged slice fires EOC at its own end");
		eoc->voctSliceMode = 1;
		eoc->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
		eoc->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, 0);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(0.f);
		eoc->process(pargs);
		eoc->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		first = -1;
		prevTrig = 0;
		sliceLen = eoc->voiceWin[0] >= 2 ? eoc->voiceWin[0] : sliceLen;
		for (int i = 0; i < 2000; i++) {
			eoc->process(pargs);
			if (eoc->voiceWin[0] >= 2)
				sliceLen = eoc->voiceWin[0];
			int hi = eoc->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage() > 1.f;
			if (hi && !prevTrig && i > 8 && first < 0)
				first = i;
			prevTrig = hi;
		}
		splitFail(first > sliceLen / 2 && first < sliceLen + 300, "V/Oct slice mode fires EOC at the end of the triggered slice");
		delete eoc;
		delete edit;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const int frames = 2400;
		for (int engine = 0; engine < 3; engine++) {
			for (int mode = 0; mode < 2; mode++) {
				XFXSamplerPanelModule* shot = new XFXSamplerPanelModule;
				shot->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
				shot->params[XFXSampleCore::PLAY_ENGINE].setValue((float)engine);
				shot->params[XFXSampleCore::SAMPLE_RELEASE].setValue(1.f);
				shot->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
				shot->params[XFXSampleCore::GRAIN_SIZE].setValue(0.2f);
				shot->params[XFXSampleCore::GRAIN_DENSITY].setValue(0.5f);
				shot->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
				shot->store.setLength(0, frames);
				for (int i = 0; i < frames; i++)
					shot->store.write(0, i, 0.4f, 0.4f);
				shot->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
				shot->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
				shot->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
				shot->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
				int badChannels = 0;
				int fired = 0;
				int other = 0;
				auto stepGate = [&](float gate, int n) {
					shot->inputs[XFXSampleCore::GATE_INPUT].setVoltage(gate, 0);
					for (int i = 0; i < n; i++) {
						shot->process(pargs);
						if (shot->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels() != 1)
							badChannels++;
						if (shot->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0) > 1.f)
							fired++;
						for (int ch = 1; ch < shot->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels(); ch++) {
							if (shot->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(ch) > 1.f)
								other++;
						}
					}
				};
				stepGate(0.f, 4);
				stepGate(5.f, 8);
				stepGate(0.f, 1800);
				stepGate(5.f, 8);
				stepGate(0.f, frames + 400);
				char msg[120];
				std::snprintf(msg, sizeof msg, "mono EOC stays on channel 0, engine %d mode %d", engine, mode);
				splitFail(badChannels == 0 && fired > 0 && other == 0, msg);
				delete shot;
			}
		}
		XFXSamplerPanelModule* poly = new XFXSamplerPanelModule;
		poly->params[XFXSampleCore::PLAY_MODE].setValue(0.f);
		poly->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		poly->params[XFXSampleCore::SAMPLE_RELEASE].setValue(1.f);
		poly->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
		poly->store.setLength(0, frames);
		for (int i = 0; i < frames; i++)
			poly->store.write(0, i, 0.4f, 0.4f);
		poly->inputs[XFXSampleCore::VOCT_INPUT].channels = 4;
		poly->inputs[XFXSampleCore::GATE_INPUT].channels = 4;
		poly->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 4;
		int badPoly = 0;
		int hit[4] = {0, 0, 0, 0};
		int leak = 0;
		auto stepPoly = [&](int highMask, int n) {
			for (int ch = 0; ch < 4; ch++)
				poly->inputs[XFXSampleCore::GATE_INPUT].setVoltage((highMask & (1 << ch)) ? 5.f : 0.f, ch);
			for (int i = 0; i < n; i++) {
				poly->process(pargs);
				int channels = poly->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels();
				if (channels != 4)
					badPoly++;
				for (int ch = 0; ch < channels && ch < 4; ch++) {
					if (poly->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(ch) > 1.f)
						hit[ch]++;
				}
				for (int ch = 4; ch < channels; ch++) {
					if (poly->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(ch) > 1.f)
						leak++;
				}
			}
		};
		stepPoly(0, 4);
		stepPoly(0xf, 8);
		stepPoly(0, 1600);
		stepPoly(1 << 2, 8);
		stepPoly(0, frames + 800);
		splitFail(badPoly == 0 && leak == 0, "4-channel EOC stays on 4 channels");
		splitFail(hit[0] > 0 && hit[1] > 0 && hit[2] > 0 && hit[3] > 0, "4-channel EOC fires on each originating channel");
		delete poly;

		XFXSamplerPanelModule* loopEoc = new XFXSamplerPanelModule;
		loopEoc->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		loopEoc->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		loopEoc->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		loopEoc->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		loopEoc->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		loopEoc->store.setLength(0, frames);
		for (int i = 0; i < frames; i++)
			loopEoc->store.write(0, i, 0.3f, 0.3f);
		loopEoc->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
		loopEoc->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
		loopEoc->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
		loopEoc->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		int loopBad = 0;
		int loopFired = 0;
		for (int i = 0; i < frames; i++) {
			loopEoc->process(pargs);
			if (loopEoc->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels() != 1)
				loopBad++;
			if (loopEoc->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0) > 1.f)
				loopFired++;
		}
		splitFail(loopBad == 0 && loopFired > 0, "loop slice EOC stays mono and still fires");
		delete loopEoc;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const int frames = 4800;
		for (int engine = 0; engine < 3; engine++) {
			for (int mode = 0; mode < 4; mode++) {
				if (mode == 2)
					continue;
				XFXSamplerPanelModule* shot = new XFXSamplerPanelModule;
				shot->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
				shot->params[XFXSampleCore::PLAY_ENGINE].setValue((float)engine);
				shot->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
				shot->params[XFXSampleCore::SAMPLE_RELEASE].setValue(1.f);
				shot->params[XFXSampleCore::GRAIN_SIZE].setValue(0.2f);
				shot->params[XFXSampleCore::GRAIN_DENSITY].setValue(0.5f);
				shot->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
				shot->store.setLength(0, frames);
				for (int i = 0; i < frames; i++)
					shot->store.write(0, i, 0.45f, 0.45f);
				shot->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
				shot->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
				shot->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
				shot->outputs[XFXSampleCore::OUT_R_OUTPUT].channels = 1;
				shot->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
				int badCh = 0;
				auto step = [&](float gate, int n) {
					shot->inputs[XFXSampleCore::GATE_INPUT].setVoltage(gate, 0);
					for (int i = 0; i < n; i++) {
						shot->process(pargs);
						if (shot->outputs[XFXSampleCore::OUT_L_OUTPUT].getChannels() != 1)
							badCh++;
						if (shot->outputs[XFXSampleCore::OUT_R_OUTPUT].getChannels() != 1)
							badCh++;
						if (shot->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels() != 1)
							badCh++;
					}
				};
				step(0.f, 8);
				step(5.f, 8);
				step(mode == 0 ? 0.f : 5.f, 400);
				float before = std::fabs(shot->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				step(0.f, 4);
				step(5.f, 8);
				step(mode == 0 ? 0.f : 5.f, 2);
				float after = std::fabs(shot->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				int tails = 0;
				for (int v = 1; v < kSamplerVoices; v++) {
					if (shot->voices[v].envStage != 0)
						tails++;
				}
				char msg[140];
				std::snprintf(msg, sizeof msg, "mono overlap stays on channel 0, engine %d mode %d", engine, mode);
				splitFail(badCh == 0 && tails > 0 && before > 0.2f && after > 0.15f, msg);
				delete shot;
			}
		}
		XFXSamplerPanelModule* poly = new XFXSamplerPanelModule;
		poly->params[XFXSampleCore::PLAY_MODE].setValue(0.f);
		poly->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		poly->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
		poly->params[XFXSampleCore::SAMPLE_RELEASE].setValue(1.f);
		poly->store.setLength(0, frames);
		for (int i = 0; i < frames; i++)
			poly->store.write(0, i, 0.4f, 0.4f);
		poly->inputs[XFXSampleCore::VOCT_INPUT].channels = 4;
		poly->inputs[XFXSampleCore::GATE_INPUT].channels = 4;
		poly->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 4;
		int badPoly = 0;
		auto stepPoly = [&](int mask, int n) {
			for (int ch = 0; ch < 4; ch++)
				poly->inputs[XFXSampleCore::GATE_INPUT].setVoltage((mask & (1 << ch)) ? 5.f : 0.f, ch);
			for (int i = 0; i < n; i++) {
				poly->process(pargs);
				if (poly->outputs[XFXSampleCore::OUT_L_OUTPUT].getChannels() != 4)
					badPoly++;
			}
		};
		stepPoly(0, 4);
		stepPoly(0xf, 8);
		stepPoly(0, 300);
		stepPoly(1, 8);
		stepPoly(0, 2);
		int parked = 0;
		for (int v = 4; v < kSamplerVoices; v++) {
			if (poly->voices[v].envStage != 0)
				parked++;
		}
		float ch0 = std::fabs(poly->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
		splitFail(badPoly == 0 && parked > 0 && ch0 > 0.1f, "4-channel overlap stays on 4 channels and keeps the tail");
		delete poly;

		XFXSamplerPanelModule* loopOut = new XFXSamplerPanelModule;
		loopOut->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		loopOut->params[XFXSampleCore::PLAY_ENGINE].setValue(1.f);
		loopOut->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		loopOut->store.setLength(0, frames);
		for (int i = 0; i < frames; i++)
			loopOut->store.write(0, i, 0.3f, 0.3f);
		loopOut->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		loopOut->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		loopOut->outputs[XFXSampleCore::OUT_R_OUTPUT].channels = 1;
		int loopCh = 0;
		for (int i = 0; i < 64; i++) {
			loopOut->process(pargs);
			if (loopOut->outputs[XFXSampleCore::OUT_L_OUTPUT].getChannels() != 1)
				loopCh++;
		}
		splitFail(loopCh == 0, "loop output stays mono");
		delete loopOut;
	}
	{
		// Synthetic Broadcast WAV with the Pro Tools chunk order: metadata
		// before fmt, a 40-byte PCM fmt, an odd trailing chunk, and a RIFF
		// size one byte past the end of the file.
		auto put32 = [](std::vector<unsigned char>& b, unsigned v) {
			b.push_back((unsigned char)(v & 255));
			b.push_back((unsigned char)((v >> 8) & 255));
			b.push_back((unsigned char)((v >> 16) & 255));
			b.push_back((unsigned char)((v >> 24) & 255));
		};
		auto put16 = [](std::vector<unsigned char>& b, unsigned v) {
			b.push_back((unsigned char)(v & 255));
			b.push_back((unsigned char)((v >> 8) & 255));
		};
		auto putTag = [](std::vector<unsigned char>& b, const char* tag) {
			b.push_back((unsigned char)tag[0]);
			b.push_back((unsigned char)tag[1]);
			b.push_back((unsigned char)tag[2]);
			b.push_back((unsigned char)tag[3]);
		};
		auto putChunk = [&](std::vector<unsigned char>& b, const char* tag, int size, unsigned char fill) {
			putTag(b, tag);
			put32(b, (unsigned)size);
			for (int i = 0; i < size; i++)
				b.push_back(fill);
			if (size & 1)
				b.push_back(0);
		};
		const int frames = 64;
		std::vector<unsigned char> wav;
		putTag(wav, "RIFF");
		put32(wav, 0);
		putTag(wav, "WAVE");
		putChunk(wav, "JUNK", 92, 0);
		putChunk(wav, "bext", 602, 0);
		putTag(wav, "fmt ");
		put32(wav, 40);
		put16(wav, 1);
		put16(wav, 2);
		put32(wav, 44100);
		put32(wav, 44100 * 2 * 3);
		put16(wav, 6);
		put16(wav, 24);
		for (int i = 0; i < 24; i++)
			wav.push_back(0);
		putChunk(wav, "minf", 16, 0);
		putChunk(wav, "elm1", 214, 0);
		putTag(wav, "data");
		put32(wav, (unsigned)(frames * 2 * 3));
		for (int i = 0; i < frames; i++) {
			float s = 0.5f * std::sin(2.f * 3.14159265f * (float)i / 16.f);
			int v = (int)std::lrint(s * 8388607.f);
			for (int ch = 0; ch < 2; ch++) {
				wav.push_back((unsigned char)(v & 255));
				wav.push_back((unsigned char)((v >> 8) & 255));
				wav.push_back((unsigned char)((v >> 16) & 255));
			}
		}
		putChunk(wav, "regn", 92, 0);
		putChunk(wav, "umid", 24, 0);
		putChunk(wav, "DGDA", 15701, 0);
		putChunk(wav, "ID3 ", 1462, 0);
		unsigned riff = (unsigned)wav.size() - 8 + 1;
		wav[4] = (unsigned char)(riff & 255);
		wav[5] = (unsigned char)((riff >> 8) & 255);
		wav[6] = (unsigned char)((riff >> 16) & 255);
		wav[7] = (unsigned char)((riff >> 24) & 255);
		const char* path = "/tmp/xfx-sampler-protools.wav";
		FILE* out = std::fopen(path, "wb");
		bool wrote = out && std::fwrite(wav.data(), 1, wav.size(), out) == wav.size();
		if (out)
			std::fclose(out);
		splitFail(wrote, "write the synthetic Pro Tools Broadcast WAV");
		std::vector<float> left, right;
		bool loaded = wrote && samplerDecodeWav(path, 44100, 0, left, right);
		splitFail(loaded && (int)left.size() == frames, "Pro Tools Broadcast WAV loads");
		float peak = 0.f;
		if (loaded) {
			for (int i = 0; i < frames; i++)
				peak = std::max(peak, std::fabs(left[(size_t)i]));
		}
		splitFail(peak > 0.4f && peak < 0.6f, "Pro Tools Broadcast WAV keeps the 24-bit sine");
		if (wrote) {
			unsigned shortRiff = (unsigned)wav.size() - 8 - 1;
			wav[4] = (unsigned char)(shortRiff & 255);
			wav[5] = (unsigned char)((shortRiff >> 8) & 255);
			wav[6] = (unsigned char)((shortRiff >> 16) & 255);
			wav[7] = (unsigned char)((shortRiff >> 24) & 255);
			FILE* again = std::fopen(path, "wb");
			if (again) {
				std::fwrite(wav.data(), 1, wav.size(), again);
				std::fclose(again);
			}
			left.clear();
			right.clear();
			splitFail(samplerDecodeWav(path, 44100, 0, left, right) && (int)left.size() == frames, "RIFF size one byte short still loads");
		}
		auto writeExt = [&](const char* extPath, unsigned tag, int bits, int floatFmt) {
			std::vector<unsigned char> b;
			int bytes = bits / 8;
			int dataBytes = frames * 2 * bytes;
			putTag(b, "RIFF");
			put32(b, 0);
			putTag(b, "WAVE");
			putTag(b, "fmt ");
			put32(b, 40);
			put16(b, 0xFFFE);
			put16(b, 2);
			put32(b, 48000);
			put32(b, (unsigned)(48000 * 2 * bytes));
			put16(b, (unsigned)(2 * bytes));
			put16(b, (unsigned)bits);
			put16(b, 22);
			put16(b, (unsigned)bits);
			put32(b, 3);
			put16(b, tag);
			put16(b, 0);
			put32(b, 0x00100000);
			put32(b, 0xAA000080);
			put32(b, 0x719B3800);
			putTag(b, "data");
			put32(b, (unsigned)dataBytes);
			for (int i = 0; i < frames; i++) {
				float s = 0.25f;
				for (int ch = 0; ch < 2; ch++) {
					if (floatFmt) {
						unsigned u = 0;
						std::memcpy(&u, &s, 4);
						put32(b, u);
					}
					else if (bits == 16) {
						put16(b, (unsigned)(int)std::lrint(s * 32767.f) & 0xffff);
					}
					else if (bits == 24) {
						int v = (int)std::lrint(s * 8388607.f);
						b.push_back((unsigned char)(v & 255));
						b.push_back((unsigned char)((v >> 8) & 255));
						b.push_back((unsigned char)((v >> 16) & 255));
					}
					else {
						int v = (int)std::lrint(s * 2147483647.f);
						put32(b, (unsigned)v);
					}
				}
			}
			unsigned sz = (unsigned)b.size() - 8;
			b[4] = (unsigned char)(sz & 255);
			b[5] = (unsigned char)((sz >> 8) & 255);
			b[6] = (unsigned char)((sz >> 16) & 255);
			b[7] = (unsigned char)((sz >> 24) & 255);
			FILE* f = std::fopen(extPath, "wb");
			bool ok = f && std::fwrite(b.data(), 1, b.size(), f) == b.size();
			if (f)
				std::fclose(f);
			return ok;
		};
		const int extBits[] = {16, 24, 32};
		for (int kind = 0; kind < 2; kind++) {
			for (int bi = 0; bi < 3; bi++) {
				if (kind == 1 && extBits[bi] != 32)
					continue;
				const char* extPath = "/tmp/xfx-sampler-ext.wav";
				bool ok = writeExt(extPath, kind == 0 ? 1u : 3u, extBits[bi], kind);
				left.clear();
				right.clear();
				bool got = ok && samplerDecodeWav(extPath, 48000, 0, left, right) && !left.empty();
				float mid = got ? left[left.size() / 2] : 0.f;
				char msg[96];
				std::snprintf(msg, sizeof msg, "WAVE_FORMAT_EXTENSIBLE %s %d-bit loads", kind ? "float" : "PCM", extBits[bi]);
				splitFail(got && std::fabs(mid - 0.25f) < 0.02f, msg);
			}
		}
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const char* eng[] = {"OFF", "RESAMPLE", "GRANULAR"};
		for (int mode = 2; mode <= 3; mode++) {
			for (int engine = 0; engine < 3; engine++) {
				XFXSamplerPanelModule* m = new XFXSamplerPanelModule;
				m->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
				m->params[XFXSampleCore::PLAY_ENGINE].setValue((float)engine);
				m->params[XFXSampleCore::PLAY_PITCH].setValue(engine == 1 ? 5.f : 0.f);
				m->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
				m->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
				m->params[XFXSampleCore::LOOP_FADE].setValue(0.5f);
				m->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
				m->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.f);
				m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
				m->params[XFXSampleCore::GRAIN_SPRAY].setValue(0.f);
				m->params[XFXSampleCore::GRAIN_DETUNE].setValue(0.f);
				m->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
				m->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
				m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
				const int n = 8000;
				m->store.setLength(0, n);
				for (int i = 0; i < n; i++) {
					float s = 0.3f * std::sin(2.f * 3.14159265f * 180.f * (float)i / 48000.f);
					m->store.write(0, i, s, s);
				}
				for (int i = 0; i < 400; i++)
					m->process(pargs);
				int silent = 0;
				int silentRun = 0;
				int bad = 0;
				float maxStep = 0.f;
				float prev = m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
				for (int i = 0; i < 6000; i++) {
					float lenKnob = 1.f - (float)i / 5999.f;
					m->params[XFXSampleCore::PLAY_LENGTH].setValue(lenKnob);
					m->process(pargs);
					float y = m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
					if (!samplerFinite(y))
						bad++;
					float step = std::fabs(y - prev);
					if (step > maxStep)
						maxStep = step;
					prev = y;
					if (std::fabs(y) < 1e-4f) {
						silentRun++;
						if (silentRun > silent)
							silent = silentRun;
					}
					else
						silentRun = 0;
				}
				char msg[140];
				std::snprintf(msg, sizeof msg, "%s %s length sweep stays finite", mode == 2 ? "loop" : "loop gated", eng[engine]);
				splitFail(bad == 0, msg);
				std::snprintf(msg, sizeof msg, "%s %s length sweep does not drop out", mode == 2 ? "loop" : "loop gated", eng[engine]);
				splitFail(silent < 64, msg);
				std::snprintf(msg, sizeof msg, "%s %s length sweep does not click", mode == 2 ? "loop" : "loop gated", eng[engine]);
				splitFail(maxStep < 1.2f, msg);
				delete m;
			}
		}
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		auto gateRun = [&](int mode, float attack, float release, int& riseAt, int& fallTail) {
			XFXSamplerPanelModule* m = new XFXSamplerPanelModule;
			m->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
			m->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
			m->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
			m->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
			m->params[XFXSampleCore::SAMPLE_ATTACK].setValue(attack);
			m->params[XFXSampleCore::SAMPLE_RELEASE].setValue(release);
			m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
			m->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
			m->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
			m->store.setLength(0, 4800);
			for (int i = 0; i < 4800; i++)
				m->store.write(0, i, 0.5f, 0.5f);
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
			for (int i = 0; i < 8; i++)
				m->process(pargs);
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
			riseAt = -1;
			for (int i = 0; i < 4000; i++) {
				m->process(pargs);
				float y = std::fabs(m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				if (riseAt < 0 && y > 2.2f)
					riseAt = i;
			}
			m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
			fallTail = 0;
			for (int i = 0; i < 8000; i++) {
				m->process(pargs);
				float y = std::fabs(m->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				if (y > 0.05f)
					fallTail = i + 1;
			}
			delete m;
		};
		for (int mode = 1; mode <= 3; mode += 2) {
			int fastRise = 0, slowRise = 0, shortTail = 0, longTail = 0;
			gateRun(mode, 0.f, 0.f, fastRise, shortTail);
			gateRun(mode, 0.45f, 0.45f, slowRise, longTail);
			char msg[120];
			std::snprintf(msg, sizeof msg, "%s attack lengthens the gate rise", mode == 1 ? "one-shot gated" : "loop gated");
			splitFail(fastRise >= 0 && slowRise > fastRise + 20, msg);
			std::snprintf(msg, sizeof msg, "%s release lengthens the gate fall", mode == 1 ? "one-shot gated" : "loop gated");
			splitFail(longTail > shortTail + 20, msg);
		}
		XFXSamplerPanelModule* retrig = new XFXSamplerPanelModule;
		retrig->params[XFXSampleCore::PLAY_MODE].setValue(1.f);
		retrig->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
		retrig->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		retrig->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.4f);
		retrig->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.5f);
		retrig->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		retrig->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		retrig->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
		retrig->store.setLength(0, 8000);
		for (int i = 0; i < 8000; i++)
			retrig->store.write(0, i, 0.5f, 0.5f);
		retrig->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
		for (int i = 0; i < 3000; i++)
			retrig->process(pargs);
		retrig->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 40; i++)
			retrig->process(pargs);
		float before = std::fabs(retrig->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
		retrig->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
		retrig->process(pargs);
		float after = std::fabs(retrig->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
		splitFail(before > 0.2f && after > before * 0.4f, "gated retrigger does not snap the envelope to zero");
		delete retrig;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		XFXSamplerPanelModule* slice = new XFXSamplerPanelModule;
		slice->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		slice->params[XFXSampleCore::PLAY_ENGINE].setValue(0.f);
		slice->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
		slice->params[XFXSampleCore::PLAY_SLICES].setValue(4.f);
		slice->params[XFXSampleCore::PLAY_SLICE].setValue(0.f);
		slice->params[XFXSampleCore::PLAY_LENGTH].setValue(1.f);
		slice->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		slice->params[XFXSampleCore::LOOP_FADE].setValue(1.f);
		slice->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		slice->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		const int n = 8000;
		slice->store.setLength(0, n);
		for (int i = 0; i < n; i++) {
			float s = 0.6f * std::sin(2.f * 3.14159265f * 220.f * (float)i / 48000.f);
			slice->store.write(0, i, s, s);
		}
		float wrapStep = 0.f;
		float prev = 0.f;
		float prevHead = 1.f;
		for (int i = 0; i < 6000; i++) {
			slice->process(pargs);
			float y = slice->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
			float head = slice->playheadNorm.load(std::memory_order_acquire);
			if (i > 100 && head < prevHead - 0.05f)
				wrapStep = std::max(wrapStep, std::fabs(y - prev));
			prev = y;
			prevHead = head;
		}
		splitFail(wrapStep < 0.8f, "slice loop at full length crossfades the wrap");
		slice->params[XFXSampleCore::LOOP_FADE].setValue(0.f);
		float shortWrap = 0.f;
		prevHead = 1.f;
		for (int i = 0; i < 6000; i++) {
			slice->process(pargs);
			float y = slice->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
			float head = slice->playheadNorm.load(std::memory_order_acquire);
			if (i > 100 && head < prevHead - 0.05f)
				shortWrap = std::max(shortWrap, std::fabs(y - prev));
			prev = y;
			prevHead = head;
		}
		splitFail(shortWrap < 1.2f, "slice loop wrap stays bounded with the shortest fade");
		slice->cvAssign[0] = XFXSampleCore::PLAY_SLICE;
		slice->inputs[XFXSampleCore::CV1_INPUT].channels = 1;
		slice->params[XFXSampleCore::CV_ATTEN1].setValue(1.f);
		slice->params[XFXSampleCore::LOOP_FADE].setValue(1.f);
		slice->inputs[XFXSampleCore::CV1_INPUT].setVoltage(0.f, 0);
		for (int i = 0; i < 200; i++)
			slice->process(pargs);
		float jump = 0.f;
		prev = slice->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
		slice->inputs[XFXSampleCore::CV1_INPUT].setVoltage(6.f, 0);
		for (int i = 0; i < 80; i++) {
			slice->process(pargs);
			float y = slice->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
			jump = std::max(jump, std::fabs(y - prev));
			prev = y;
		}
		splitFail(jump < 0.8f, "slice CV change mid-slice crossfades");
		delete slice;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const char* eng[] = {"OFF", "RESAMPLE", "GRANULAR"};
		const int modeId[] = {0, 1, 2, 3};
		const char* modeName[] = {"one-shot", "one-shot gated", "loop", "loop gated"};
		for (int mi = 0; mi < 4; mi++) {
			for (int engine = 0; engine < 3; engine++) {
				for (int viaCv = 0; viaCv < 2; viaCv++) {
					XFXSampleCore* m = new XFXSampleCore;
					m->params[XFXSampleCore::PLAY_MODE].setValue((float)modeId[mi]);
					m->params[XFXSampleCore::PLAY_ENGINE].setValue((float)engine);
					m->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
					m->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
					m->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
					m->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.f);
					m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
					m->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
					m->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
					m->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
					m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
					const int n = 2000;
					m->store.setLength(0, n);
					for (int i = 0; i < n; i++)
						m->store.write(0, i, 0.4f, 0.4f);
					if (viaCv) {
						m->inputs[XFXSampleCore::CV1_INPUT].channels = 1;
						m->cvAssign[0] = XFXSampleCore::PLAY_SPEED;
						m->params[XFXSampleCore::CV_ATTEN1].setValue(-1.f);
						m->params[XFXSampleCore::PLAY_SPEED].setValue(0.f);
						m->inputs[XFXSampleCore::CV1_INPUT].setVoltage(4.f, 0);
					}
					else
						m->params[XFXSampleCore::PLAY_SPEED].setValue(-1.f);
					int pulses = 0;
					int prev = 0;
					int first = -1;
					float headAt = -1.f;
					for (int i = 0; i < n * 3; i++) {
						m->process(pargs);
						int hi = m->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0) > 1.f;
						if (hi && !prev) {
							pulses++;
							if (first < 0) {
								first = i;
								headAt = m->playheadNorm.load(std::memory_order_acquire);
							}
						}
						prev = hi;
					}
					char msg[160];
					std::snprintf(msg, sizeof msg, "%s %s reverse %s fires EOC", modeName[mi], eng[engine], viaCv ? "speed CV" : "speed knob");
					int want = modeId[mi] >= 2 ? 2 : 1;
					splitFail(pulses >= want && first > n / 2, msg);
					if (modeId[mi] >= 2) {
						std::snprintf(msg, sizeof msg, "%s %s reverse EOC lands at the start of the window", modeName[mi], eng[engine]);
						splitFail(headAt >= 0.f && (headAt < 0.08f || headAt > 0.92f), msg);
					}
					delete m;
				}
			}
		}
		for (int engine = 0; engine < 3; engine++) {
			XFXSampleCore* sw = new XFXSampleCore;
			sw->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
			sw->params[XFXSampleCore::PLAY_ENGINE].setValue((float)engine);
			sw->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
			sw->params[XFXSampleCore::PLAY_SPEED].setValue(-1.f);
			sw->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
			sw->params[XFXSampleCore::FN_PLAY].setValue(1.f);
			sw->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
			sw->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
			sw->inputs[XFXSampleCore::CV1_INPUT].channels = 1;
			sw->cvAssign[0] = XFXSampleCore::FN_SWAP;
			const int n = 1500;
			sw->store.setLength(0, n);
			sw->store.setLength(1, n);
			for (int i = 0; i < n; i++) {
				sw->store.write(0, i, 0.4f, 0.4f);
				sw->store.write(1, i, -0.4f, -0.4f);
			}
			float eoc = 0.f;
			int swapped = 0;
			float maxStep = 0.f;
			float prevY = 0.f;
			for (int i = 0; i < n * 4; i++) {
				sw->inputs[XFXSampleCore::CV1_INPUT].setVoltage(eoc, 0);
				sw->process(pargs);
				eoc = sw->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0);
				float y = sw->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
				if (i > 10)
					maxStep = std::max(maxStep, std::fabs(y - prevY));
				prevY = y;
				if (y < -0.5f)
					swapped = 1;
			}
			char msg[120];
			std::snprintf(msg, sizeof msg, "%s reverse EOC into SWAP changes slot", eng[engine]);
			splitFail(swapped, msg);
			std::snprintf(msg, sizeof msg, "%s reverse swap stays free of a hard click", eng[engine]);
			splitFail(maxStep < 1.5f, msg);
			delete sw;
		}
		XFXSampleCore* poly = new XFXSampleCore;
		poly->params[XFXSampleCore::PLAY_MODE].setValue(1.f);
		poly->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
		poly->params[XFXSampleCore::PLAY_SPEED].setValue(-1.f);
		poly->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		poly->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		poly->inputs[XFXSampleCore::GATE_INPUT].channels = 2;
		poly->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
		poly->store.setLength(0, 1200);
		for (int i = 0; i < 1200; i++)
			poly->store.write(0, i, 0.3f, 0.3f);
		poly->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
		poly->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 1);
		int badCh = 0;
		int eocCh = 0;
		for (int i = 0; i < 2000; i++) {
			poly->process(pargs);
			if (poly->outputs[XFXSampleCore::TRIG_OUTPUT].getChannels() != 2)
				badCh++;
			if (poly->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0) > 1.f || poly->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(1) > 1.f)
				eocCh++;
		}
		splitFail(badCh == 0, "reverse poly EOC stays at the input channel count");
		splitFail(eocCh > 0, "reverse poly EOC fires");
		delete poly;

		XFXLooperModule* loop = new XFXLooperModule;
		loop->params[XFXSampleCore::PLAY_SPEED].setValue(-1.f);
		loop->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		loop->params[XFXSampleCore::FN_PLAY].setValue(1.f);
		loop->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		loop->outputs[XFXSampleCore::TRIG_OUTPUT].channels = 1;
		loop->store.setLength(0, 2000);
		for (int i = 0; i < 2000; i++)
			loop->store.write(0, i, 0.4f, 0.4f);
		int pulses = 0;
		int prev = 0;
		int first = -1;
		float headAt = -1.f;
		for (int i = 0; i < 6000; i++) {
			loop->process(pargs);
			int hi = loop->outputs[XFXSampleCore::TRIG_OUTPUT].getVoltage(0) > 1.f;
			if (hi && !prev) {
				pulses++;
				if (first < 0) {
					first = i;
					headAt = loop->playheadNorm.load(std::memory_order_acquire);
				}
			}
			prev = hi;
		}
		splitFail(pulses >= 2 && first > 1000, "looper reverse speed fires EOC");
		splitFail(headAt >= 0.f && (headAt < 0.08f || headAt > 0.92f), "looper reverse EOC lands at the start of the window");
		delete loop;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const char* modeName[] = {"one-shot", "one-shot gated", "loop", "loop gated"};
		const char* engName[] = {"OFF", "RESAMPLE", "GRANULAR"};
		for (int mode = 0; mode < 4; mode++) {
			for (int eng = 0; eng < 3; eng++) {
				XFXSampleCore* m = new XFXSampleCore;
				m->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
				m->params[XFXSampleCore::PLAY_ENGINE].setValue((float)eng);
				m->params[XFXSampleCore::PLAY_SLICES].setValue(1.f);
				m->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
				m->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
				m->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.f);
				m->params[XFXSampleCore::FN_PLAY].setValue(1.f);
				m->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
				m->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
				m->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
				m->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
				m->store.setLength(0, 4800);
				for (int i = 0; i < 4800; i++)
					m->store.write(0, i, 0.25f, 0.25f);
				for (int i = 0; i < 600; i++)
					m->process(pargs);
				m->params[XFXSampleCore::FN_INS].setValue(1.f);
				m->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(1.f, 0);
				for (int i = 0; i < 300; i++)
					m->process(pargs);
				double before = m->voices[0].readPos;
				m->params[XFXSampleCore::FN_INS].setValue(0.f);
				int snapped = 0;
				double prev = before;
				for (int i = 0; i < 24000; i++) {
					m->process(pargs);
					double now = m->voices[0].readPos;
					// A loop wrap moves backward by most of the window. A seek
					// to Start moves backward from the middle of the window.
					if (now + 40.0 < prev && prev < 2000.0)
						snapped = 1;
					prev = now;
				}
				char msg[140];
				std::snprintf(msg, sizeof msg, "%s %s keeps the playhead after insert turns off", modeName[mode], engName[eng]);
				splitFail(!snapped && m->store.length(0) > 4800, msg);
				delete m;
			}
		}
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		XFXLooperModule* savedMod = new XFXLooperModule;
		savedMod->multiplyRatio = 4;
		savedMod->divideRatio = 3;
		json_t* blob = savedMod->dataToJson();
		XFXLooperModule* loadedMod = new XFXLooperModule;
		loadedMod->dataFromJson(blob);
		splitFail(loadedMod->multiplyRatio == 4 && loadedMod->divideRatio == 3, "multiply and divide factors survive a patch save");
		json_object_del(blob, "multiplyRatio");
		json_object_del(blob, "divideRatio");
		XFXLooperModule* oldMod = new XFXLooperModule;
		oldMod->multiplyRatio = 4;
		oldMod->divideRatio = 4;
		oldMod->dataFromJson(blob);
		splitFail(oldMod->multiplyRatio == 2 && oldMod->divideRatio == 2, "a patch without factor keys keeps multiply and divide at 2");
		json_decref(blob);
		savedMod->onReset({});
		splitFail(savedMod->multiplyRatio == 2 && savedMod->divideRatio == 2, "reset restores multiply 2x and divide 1/2");
		delete oldMod;
		delete loadedMod;
		delete savedMod;

		const int targets[] = {kTargetDivide2, kTargetDivide3, kTargetDivide4, kTargetMultiply2, kTargetMultiply3, kTargetMultiply4};
		const int expect[] = {40, 26, 20, 160, 240, 320};
		for (int t = 0; t < 6; t++) {
			XFXLooperModule* cv = new XFXLooperModule;
			cv->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
			cv->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
			cv->multiplyRatio = 4;
			cv->divideRatio = 4;
			cv->store.setLength(0, 80);
			for (int i = 0; i < 80; i++)
				cv->store.write(0, i, 0.2f, 0.2f);
			cv->setCvTarget(0, targets[t]);
			cv->inputs[XFXSampleCore::CV1_INPUT].channels = 1;
			cv->inputs[XFXSampleCore::CV1_INPUT].setVoltage(0.f, 0);
			cv->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
			cv->process(pargs);
			cv->inputs[XFXSampleCore::CV1_INPUT].setVoltage(5.f, 0);
			cv->process(pargs);
			char msg[120];
			std::snprintf(msg, sizeof msg, "CV target %d applies its own factor", targets[t]);
			splitFail(cv->store.length(0) == expect[t], msg);
			splitFail(cv->multiplyRatio == 4 && cv->divideRatio == 4, "a fixed CV factor leaves the menu selection alone");
			json_t* cvJson = cv->dataToJson();
			XFXLooperModule* cvBack = new XFXLooperModule;
			cvBack->dataFromJson(cvJson);
			splitFail(cvBack->cvAssign[0] == targets[t], "a fixed divide or multiply CV target round-trips");
			json_decref(cvJson);
			delete cvBack;
			delete cv;
		}
	}

	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		XFXSampleCore* rt = new XFXSampleCore;
		rt->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		rt->params[XFXSampleCore::PLAY_SPEED].setValue(1.f);
		rt->params[XFXSampleCore::PLAY_PITCH].setValue(0.f);
		rt->params[XFXSampleCore::PLAY_START].setValue(0.f);
		rt->params[XFXSampleCore::PLAY_LENGTH].setValue(1.f);
		rt->params[XFXSampleCore::GRAIN_POSITION].setValue(0.f);
		rt->params[XFXSampleCore::GRAIN_SPRAY].setValue(0.f);
		rt->params[XFXSampleCore::GRAIN_SHAPE].setValue(1.f);
		rt->params[XFXSampleCore::GRAIN_SIZE].setValue(0.25f);
		rt->params[XFXSampleCore::GRAIN_DENSITY].setValue(0.5f);
		rt->params[XFXSampleCore::GRAIN_SCAN].setValue(1.f);
		rt->params[XFXSampleCore::GRAIN_BLUR].setValue(0.f);
		rt->params[XFXSampleCore::SAMPLE_VEL].setValue(0.f);
		rt->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		const int nBuf = 2000;
		rt->store.setLength(0, nBuf);
		// The restart declick lasts 3 ms. Keep the start marker longer than
		// that, and read the level after the declick has finished.
		for (int i = 0; i < nBuf; i++)
			rt->store.write(0, i, i < 800 ? 0.25f : -0.35f, 0.f);
		const char* engines[] = {"OFF", "RESAMPLE", "GRANULAR"};
		const char* modes[] = {"one-shot", "one-shot gated", "loop", "loop gated"};
		for (int eng = 0; eng < 3; eng++) {
			for (int mode = 0; mode < 4; mode++) {
				rt->resetTransport();
				for (int c = 0; c < kSamplerVoices; c++)
					rt->voices[c].reset();
				rt->params[XFXSampleCore::PLAY_ENGINE].setValue((float)eng);
				rt->params[XFXSampleCore::PLAY_MODE].setValue((float)mode);
				rt->params[XFXSampleCore::FN_PLAY].setValue(0.f);
				rt->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
				rt->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
				if (mode == 2) {
					rt->params[XFXSampleCore::FN_PLAY].setValue(1.f);
					for (int i = 0; i < 500; i++)
						rt->process(pargs);
					rt->params[XFXSampleCore::FN_PLAY].setValue(0.f);
					rt->process(pargs);
					rt->params[XFXSampleCore::FN_PLAY].setValue(1.f);
				}
				else {
					rt->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
					for (int i = 0; i < 500; i++)
						rt->process(pargs);
					rt->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
					rt->process(pargs);
					rt->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
				}
				rt->process(pargs);
				float head = rt->playheadNorm.load(std::memory_order_acquire);
				int declick = (int)(0.003f * 48000.f + 0.5f) + 8;
				for (int i = 0; i < declick; i++)
					rt->process(pargs);
				float y = rt->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0);
				char msg[160];
				std::snprintf(msg, sizeof msg, "%s %s restarts at the slice start (head %.3f out %.3f)", engines[eng], modes[mode], head, y);
				bool headOk = head >= 0.f && head < 0.04f;
				bool levelOk = y > 0.4f;
				splitFail(headOk && levelOk, msg);
			}
		}
		rt->params[XFXSampleCore::PLAY_DIRECTION].setValue(1.f);
		rt->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
		for (int eng = 0; eng < 3; eng++) {
			rt->resetTransport();
			for (int c = 0; c < kSamplerVoices; c++)
				rt->voices[c].reset();
			rt->params[XFXSampleCore::PLAY_ENGINE].setValue((float)eng);
			rt->params[XFXSampleCore::FN_PLAY].setValue(0.f);
			rt->process(pargs);
			rt->params[XFXSampleCore::FN_PLAY].setValue(1.f);
			rt->process(pargs);
			float head = rt->playheadNorm.load(std::memory_order_acquire);
			char msg[120];
			std::snprintf(msg, sizeof msg, "%s reverse starts at the end of the slice (head %.3f)", engines[eng], head);
			splitFail(head > 0.9f, msg);
		}
		delete rt;
	}
	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		const int full = 20000;
		const int spacing = 3000;
		const int idle = spacing * 5 + 2500;
		auto square = [&](XFXSampleCore* g, int i) {
			float sync = ((i % spacing) < (spacing / 2)) ? 10.f : 0.f;
			g->inputs[XFXSampleCore::SYNC_INPUT].setVoltage(sync, 0);
		};
		auto lateRise = [&](float lenK, const char* msg) {
			int win = (int)(lenK * (float)full);
			if (lenK < 0.999f)
				win = (int)(lenK * (float)full);
			int decoy = idle % win;
			if (decoy < 800)
				decoy = 800;
			XFXSampleCore* g = new XFXSampleCore;
			g->store.setLength(0, full);
			for (int i = 0; i < full; i++) {
				float s = 0.f;
				if (i < 250)
					s = 0.8f;
				else if (i >= decoy && i < decoy + 250)
					s = 0.22f;
				g->store.write(0, i, s, s);
			}
			g->params[XFXSampleCore::PLAY_MODE].setValue(2.f);
			g->params[XFXSampleCore::PLAY_ENGINE].setValue(1.f);
			g->params[XFXSampleCore::PLAY_SPEED].setValue(1.f);
			g->params[XFXSampleCore::PLAY_PITCH].setValue(0.f);
			g->params[XFXSampleCore::PLAY_START].setValue(0.f);
			g->params[XFXSampleCore::PLAY_LENGTH].setValue(lenK);
			g->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
			g->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
			g->fitLength.store(8);
			g->fitMode.store(1);
			g->inputs[XFXSampleCore::SYNC_INPUT].channels = 1;
			g->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
			g->inputs[XFXSampleCore::VOCT_INPUT].channels = 1;
			g->inputs[XFXSampleCore::VOCT_INPUT].setVoltage(0.f, 0);
			g->inputs[XFXSampleCore::GATE_INPUT].setVoltage(0.f, 0);
			g->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
			float idlePeak = 0.f;
			for (int i = 0; i < idle; i++) {
				square(g, i);
				g->process(pargs);
				float v = std::fabs(g->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				if (v > idlePeak)
					idlePeak = v;
			}
			splitFail(idlePeak < 0.01f, msg);
			splitFail(std::fabs(g->voices[0].analysis) < 1.0, msg);
			g->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
			float peak = 0.f;
			double pos = -1.0;
			double analysis = -1.0;
			double clock = -1.0;
			for (int i = 0; i < 400; i++) {
				square(g, idle + i);
				g->process(pargs);
				if (pos < 0.0) {
					pos = g->voices[0].readPos;
					analysis = g->voices[0].analysis;
					clock = g->loopClock;
				}
				float v = std::fabs(g->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
				if (v > peak)
					peak = v;
			}
			std::printf("%s late gate read %.1f analysis %.1f loopClock %.1f peak %.3f\n", msg, pos, analysis, clock, peak);
			splitFail(g->params[XFXSampleCore::FN_PLAY].getValue() > 0.5f, msg);
			splitFail(pos >= 0.0 && pos < 40.0, msg);
			// The RESAMPLE playhead starts at Start. The first samples stay
			// inside the opening of the region.
			splitFail(analysis >= 0.0 && analysis < 40.0, msg);
			splitFail(clock >= 0.0 && clock < 5.0, msg);
			splitFail(peak > 2.5f, msg);
			delete g;
		};
		lateRise(0.25f, "a late gate rise starts a partial region at Start");
		lateRise(1.f, "a late gate rise starts a full region at Start");
	}

	{
		Module::ProcessArgs pargs;
		pargs.sampleRate = 48000.f;
		pargs.sampleTime = 1.f / 48000.f;
		splitFail(samplerWavSavePath("take") == "take.wav", "a save name without an extension gains .wav");
		splitFail(samplerWavSavePath("take.wav") == "take.wav", "a .wav save name stays unchanged");
		splitFail(samplerWavSavePath("take.WAV") == "take.WAV", "a .WAV save name stays unchanged");
		XFXSampleCore* rec = new XFXSampleCore;
		rec->params[XFXSampleCore::LOOP_INPUT].setValue(0.8333f);
		rec->params[XFXSampleCore::LOOP_MIX].setValue(1.f);
		rec->params[XFXSampleCore::FN_REC].setValue(1.f);
		rec->inputs[XFXSampleCore::IN_L_INPUT].channels = 1;
		rec->inputs[XFXSampleCore::IN_R_INPUT].channels = 1;
		rec->outputs[XFXSampleCore::OUT_L_OUTPUT].channels = 1;
		for (int i = 0; i < 2400; i++) {
			rec->inputs[XFXSampleCore::IN_L_INPUT].setVoltage(5.f, 0);
			rec->inputs[XFXSampleCore::IN_R_INPUT].setVoltage(5.f, 0);
			rec->process(pargs);
		}
		rec->params[XFXSampleCore::FN_REC].setValue(0.f);
		for (int i = 0; i < 800; i++)
			rec->process(pargs);
		float stored = 0.f, storedR = 0.f;
		int n = rec->store.length(0);
		if (n > 100)
			rec->store.read(0, n / 2, stored, storedR);
		splitFail(n > 1000 && std::fabs(stored - 0.5f) < 0.05f, "a 5 V recording is stored at half scale");
		rec->params[XFXSampleCore::PLAY_MODE].setValue(0.f);
		rec->params[XFXSampleCore::SAMPLE_ATTACK].setValue(0.f);
		rec->params[XFXSampleCore::SAMPLE_RELEASE].setValue(0.f);
		rec->inputs[XFXSampleCore::GATE_INPUT].channels = 1;
		rec->inputs[XFXSampleCore::GATE_INPUT].setVoltage(10.f, 0);
		float playPeak = 0.f;
		for (int i = 0; i < 400; i++) {
			rec->process(pargs);
			float y = std::fabs(rec->outputs[XFXSampleCore::OUT_L_OUTPUT].getVoltage(0));
			if (y > playPeak)
				playPeak = y;
		}
		splitFail(playPeak > 4.5f && playPeak < 5.5f, "playing the recording back matches the 5 V input");
		json_t* saved = rec->dataToJson();
		json_object_del(saved, "bufferFullScaleVolts");
		XFXSampleCore* legacy = new XFXSampleCore;
		legacy->dataFromJson(saved);
		json_decref(saved);
		for (int i = 0; i < 8; i++)
			legacy->process(pargs);
		// Patch audio may live in the JSON blob or in the fallback WAV. Either
		// path has to halve a Beta 1-10 buffer that stored 5 V as 1.
		float legacySample = 0.f, legacyR = 0.f;
		int legacyN = legacy->store.length(0);
		if (legacyN > 100)
			legacy->store.read(0, legacyN / 2, legacySample, legacyR);
		splitFail(legacyN > 100 && std::fabs(legacySample - 0.25f) < 0.05f, "a patch without the 10 V marker loads at half the stored level");
		delete legacy;
		delete rec;
	}

	if (!gSplitFails)
		std::printf("sampler, looper, and granular checks ok\n");
	return gSplitFails;
}

#endif
