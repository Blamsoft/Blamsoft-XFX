#include "XFXChain.hpp"
#include "sampler_voice.h"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#if defined(__SSE__)
#include <xmmintrin.h>
#include <pmmintrin.h>
#endif

// Shared recorder plus up to 16 playback voices.
// Polyphony matches XFX Wave (src/XFXWaveModule.cpp: channel count from the
// pitch input, floor of 1, one voice struct per channel, midi = 60 + 12*V)
// and XFX F-35 (src/XFXFilterModule.cpp: NUM_CHANNELS 16, per-channel state
// allocated up front, per-channel getVoltage with a channel-0 fallback,
// stereo packed into float4x32). Neither module has a sum-to-mono menu;
// that switch is the sampler-only option Andrew asked for.

static const int kLoopFrames = 48000 * 10;

static void enableFlushToZero() {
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

static bool samplerFinite(float x) {
	union { float f; uint32_t u; } bits;
	bits.f = x;
	return (bits.u & 0x7f800000u) != 0x7f800000u;
}

static std::shared_ptr<window::Svg> loadResSvg(const std::string& filename) {
	return window::Svg::load(asset::plugin(pluginInstance, filename));
}

struct XFXSamplerModule : Module {
	enum ParamIds {
		LOOP_INPUT, LOOP_FEEDBACK, LOOP_FADE, LOOP_THRESHOLD, LOOP_MIX,
		LOOP_QUANTIZE, LOOP_BARS, LOOP_REC_MODE,
		PLAY_SPEED, PLAY_PITCH, PLAY_START, PLAY_LENGTH, PLAY_GLIDE,
		PLAY_ENGINE, PLAY_SLICES, PLAY_SLICE, PLAY_DIRECTION,
		GRAIN_SIZE, GRAIN_DENSITY, GRAIN_POSITION, GRAIN_SPRAY, GRAIN_SCAN,
		GRAIN_SHAPE, GRAIN_DETUNE, GRAIN_SPREAD, GRAIN_BLUR,
		FN_REC, FN_PLAY, FN_ODUB, FN_MULT, FN_INS, FN_REV, FN_UNDO, FN_SWAP,
		CV_ATTEN1, CV_ATTEN2, CV_ATTEN3, CV_ATTEN4,
		NUM_PARAMS
	};
	enum InputIds {
		IN_L_INPUT, IN_R_INPUT, REC_GATE_INPUT, PLAY_GATE_INPUT, SYNC_INPUT, VOCT_INPUT,
		CV1_INPUT, CV2_INPUT, CV3_INPUT, CV4_INPUT,
		NUM_INPUTS
	};
	enum OutputIds { OUT_L_OUTPUT, OUT_R_OUTPUT, TRIG_OUTPUT, NUM_OUTPUTS };

	int tab;
	int shownTab;
	int cvAssign[4];
	bool sumMono;
	int zoneCount;
	SamplerZone zones[kSamplerZones];
	SamplerVoice voices[kSamplerVoices];
	dsp::SchmittTrigger recGate;
	float* loopL;
	float* loopR;
	int loopLen;
	int recOn;
	int playOn;
	double loopClock;

	struct SamplerQuantity : ParamQuantity {
		enum Kind { LIN, POW50 } kind = LIN;
		float a = 0.f, b = 1.f;
		float getValue() override {
			if (!module)
				return 0.f;
			if (APP && APP->engine)
				return ParamQuantity::getValue();
			return module->params[paramId].getValue();
		}
		float getDisplayValue() override {
			float v = getValue();
			if (kind == POW50)
				return std::pow(50.f, v);
			return a + b * v;
		}
		void setDisplayValue(float displayValue) override {
			float stored = displayValue;
			if (kind == POW50) {
				if (displayValue <= 0.f)
					return;
				stored = std::log(displayValue) / std::log(50.f);
			}
			else if (b != 0.f) {
				stored = (displayValue - a) / b;
			}
			stored = clamp(stored, minValue, maxValue);
			if (!module)
				return;
			// The headless harness has no Engine. Inside Rack, setValue records history.
			if (APP && APP->engine)
				ParamQuantity::setValue(stored);
			else
				module->params[paramId].setValue(stored);
		}
	};

	XFXSamplerModule() {
		enableFlushToZero();
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, 0);
		configBypass(IN_L_INPUT, OUT_L_OUTPUT);
		configBypass(IN_R_INPUT, OUT_R_OUTPUT);

		auto lin = [&](int id, float def, const char* name, const char* unit, float a, float b) {
			configParam<SamplerQuantity>(id, 0.f, 1.f, def, name, unit);
			auto* q = (SamplerQuantity*)paramQuantities[id];
			q->kind = SamplerQuantity::LIN;
			q->a = a;
			q->b = b;
		};
		auto stepped = [&](int id, float minV, float maxV, float def, const char* name) {
			configParam(id, minV, maxV, def, name);
			paramQuantities[id]->snapEnabled = true;
		};

		lin(LOOP_INPUT, 0.8333f, "Loop - Input", " dB", -60.f, 72.f);
		lin(LOOP_FEEDBACK, 1.f, "Loop - Feedback", "%", 0.f, 100.f);
		configParam<SamplerQuantity>(LOOP_FADE, 0.f, 1.f, 0.5f, "Loop - Fade", " ms");
		((SamplerQuantity*)paramQuantities[LOOP_FADE])->kind = SamplerQuantity::POW50;
		lin(LOOP_THRESHOLD, 0.5f, "Loop - Threshold", " dBFS", -60.f, 60.f);
		lin(LOOP_MIX, 0.5f, "Loop - Mix", "%", 0.f, 100.f);
		stepped(LOOP_QUANTIZE, 0.f, 2.f, 0.f, "Loop - Quantize");
		stepped(LOOP_BARS, 0.f, 8.f, 0.f, "Loop - Bars");
		stepped(LOOP_REC_MODE, 0.f, 2.f, 0.f, "Loop - Record Mode");

		configParam(PLAY_SPEED, -2.f, 2.f, 1.f, "Play - Speed", "x");
		configParam(PLAY_PITCH, -24.f, 24.f, 0.f, "Play - Pitch", " semitones");
		lin(PLAY_START, 0.f, "Play - Start", "%", 0.f, 100.f);
		lin(PLAY_LENGTH, 1.f, "Play - Length", "%", 0.f, 100.f);
		lin(PLAY_GLIDE, 0.f, "Play - Glide", "", 0.f, 1.f);
		stepped(PLAY_ENGINE, 0.f, 2.f, 0.f, "Play - Engine");
		stepped(PLAY_SLICES, 0.f, 63.f, 0.f, "Play - Slices");
		stepped(PLAY_SLICE, 0.f, 63.f, 0.f, "Play - Slice");
		stepped(PLAY_DIRECTION, 0.f, 2.f, 0.f, "Play - Direction");

		lin(GRAIN_SIZE, 0.5f, "Grain - Size", "", 0.f, 1.f);
		lin(GRAIN_DENSITY, 0.5f, "Grain - Density", "", 0.f, 1.f);
		lin(GRAIN_POSITION, 0.f, "Grain - Position", "%", 0.f, 100.f);
		lin(GRAIN_SPRAY, 0.1f, "Grain - Spray", "", 0.f, 1.f);
		configParam(GRAIN_SCAN, -2.f, 2.f, 1.f, "Grain - Scan", "x");
		lin(GRAIN_SHAPE, 0.f, "Grain - Shape", "", 0.f, 1.f);
		lin(GRAIN_DETUNE, 0.f, "Grain - Detune", "", 0.f, 1.f);
		lin(GRAIN_SPREAD, 0.5f, "Grain - Spread", "%", 0.f, 100.f);
		lin(GRAIN_BLUR, 0.f, "Grain - Blur", "%", 0.f, 100.f);

		configSwitch(FN_REC, 0.f, 1.f, 0.f, "Record", {"Off", "On"});
		configSwitch(FN_PLAY, 0.f, 1.f, 0.f, "Play", {"Off", "On"});
		configSwitch(FN_ODUB, 0.f, 1.f, 0.f, "Overdub", {"Off", "On"});
		configSwitch(FN_MULT, 0.f, 1.f, 0.f, "Multiply", {"Off", "On"});
		configSwitch(FN_INS, 0.f, 1.f, 0.f, "Insert", {"Off", "On"});
		configSwitch(FN_REV, 0.f, 1.f, 0.f, "Reverse", {"Off", "On"});
		configButton(FN_UNDO, "Undo");
		configButton(FN_SWAP, "Swap");

		for (int i = 0; i < 4; i++)
			configParam(CV_ATTEN1 + i, -1.f, 1.f, 0.f, string::f("CV %d - Trim", i + 1), "%", 0.f, 100.f, 0.f);

		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right");
		configInput(REC_GATE_INPUT, "REC gate");
		configInput(PLAY_GATE_INPUT, "PLAY gate");
		configInput(SYNC_INPUT, "Sync clock");
		configInput(VOCT_INPUT, "V/OCT");
		for (int i = 0; i < 4; i++) {
			configInput(CV1_INPUT + i, string::f("CV %d", i + 1));
			inputInfos[CV1_INPUT + i]->description = "Unassigned";
		}
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");
		configOutput(TRIG_OUTPUT, "Trigger");

		tab = 0;
		shownTab = -1;
		sumMono = false;
		zoneCount = 0;
		clearZones();
		cvAssign[0] = PLAY_SPEED;
		cvAssign[1] = PLAY_START;
		cvAssign[2] = PLAY_LENGTH;
		cvAssign[3] = LOOP_MIX;
		loopL = new float[kLoopFrames];
		loopR = new float[kLoopFrames];
		std::memset(loopL, 0, sizeof(float) * kLoopFrames);
		std::memset(loopR, 0, sizeof(float) * kLoopFrames);
		loopLen = 0;
		recOn = 0;
		playOn = 0;
		loopClock = 0.0;
		for (int c = 0; c < kSamplerVoices; c++)
			voices[c].reset();
	}

	~XFXSamplerModule() override {
		delete[] loopL;
		delete[] loopR;
	}

	void clearZones() {
		for (int i = 0; i < kSamplerZones; i++) {
			zones[i].enabled = 0;
			zones[i].keyLo = 0;
			zones[i].keyHi = 127;
			zones[i].velLo = 0.f;
			zones[i].velHi = 10.f;
			zones[i].root = 60;
			zones[i].track = 1;
			zones[i].layerLo = 1.f;
			zones[i].layerHi = 0.f;
			zones[i].layerGain = 1.f;
		}
	}

	// F-35: if this channel exists on the cable, use it, otherwise channel 0.
	float channelVoltage(Input& in, int c) {
		if (c < in.channels)
			return in.getVoltage(c);
		return in.getVoltage();
	}

	void onReset(const ResetEvent& e) override {
		if (APP && APP->engine)
			Module::onReset(e);
		tab = 0;
		sumMono = false;
		zoneCount = 0;
		clearZones();
		cvAssign[0] = PLAY_SPEED;
		cvAssign[1] = PLAY_START;
		cvAssign[2] = PLAY_LENGTH;
		cvAssign[3] = LOOP_MIX;
		std::memset(loopL, 0, sizeof(float) * kLoopFrames);
		std::memset(loopR, 0, sizeof(float) * kLoopFrames);
		loopLen = 0;
		recOn = 0;
		playOn = 0;
		loopClock = 0.0;
		for (int c = 0; c < kSamplerVoices; c++)
			voices[c].reset();
		for (int i = 0; i < 8; i++)
			params[FN_REC + i].setValue(0.f);
	}

	json_t* dataToJson() override {
		json_t* root = json_object();
		json_object_set_new(root, "version", json_integer(1));
		json_object_set_new(root, "tab", json_integer(tab));
		json_object_set_new(root, "sumMono", json_boolean(sumMono));
		json_object_set_new(root, "zoneCount", json_integer(zoneCount));
		json_t* za = json_array();
		for (int i = 0; i < kSamplerZones; i++) {
			json_t* z = json_object();
			json_object_set_new(z, "on", json_integer(zones[i].enabled));
			json_object_set_new(z, "keyLo", json_integer(zones[i].keyLo));
			json_object_set_new(z, "keyHi", json_integer(zones[i].keyHi));
			json_object_set_new(z, "velLo", json_real(zones[i].velLo));
			json_object_set_new(z, "velHi", json_real(zones[i].velHi));
			json_object_set_new(z, "root", json_integer(zones[i].root));
			json_object_set_new(z, "track", json_integer(zones[i].track));
			json_object_set_new(z, "layerLo", json_real(zones[i].layerLo));
			json_object_set_new(z, "layerHi", json_real(zones[i].layerHi));
			json_object_set_new(z, "layerGain", json_real(zones[i].layerGain));
			json_array_append_new(za, z);
		}
		json_object_set_new(root, "zones", za);
		json_t* c = json_array();
		for (int i = 0; i < 4; i++)
			json_array_append_new(c, json_integer(cvAssign[i]));
		json_object_set_new(root, "cvAssign", c);
		return root;
	}

	void dataFromJson(json_t* root) override {
		json_t* t = json_object_get(root, "tab");
		if (t)
			tab = (int)json_integer_value(t);
		tab = clamp(tab, 0, 2);
		json_t* s = json_object_get(root, "sumMono");
		if (s)
			sumMono = json_is_true(s);
		clearZones();
		zoneCount = 0;
		json_t* zc = json_object_get(root, "zoneCount");
		json_t* za = json_object_get(root, "zones");
		if (zc)
			zoneCount = clamp((int)json_integer_value(zc), 0, kSamplerZones);
		if (za) {
			int n = (int)json_array_size(za);
			if (n > kSamplerZones)
				n = kSamplerZones;
			for (int i = 0; i < n; i++) {
				json_t* z = json_array_get(za, i);
				if (!z)
					continue;
				json_t* f;
				f = json_object_get(z, "on");
				if (f) zones[i].enabled = json_integer_value(f) ? 1 : 0;
				f = json_object_get(z, "keyLo");
				if (f) zones[i].keyLo = clamp((int)json_integer_value(f), 0, 127);
				f = json_object_get(z, "keyHi");
				if (f) zones[i].keyHi = clamp((int)json_integer_value(f), 0, 127);
				f = json_object_get(z, "velLo");
				if (f) zones[i].velLo = clamp((float)json_number_value(f), 0.f, 10.f);
				f = json_object_get(z, "velHi");
				if (f) zones[i].velHi = clamp((float)json_number_value(f), 0.f, 10.f);
				f = json_object_get(z, "root");
				if (f) zones[i].root = clamp((int)json_integer_value(f), 0, 127);
				f = json_object_get(z, "track");
				if (f) zones[i].track = json_integer_value(f) ? 1 : 0;
				f = json_object_get(z, "layerLo");
				if (f) zones[i].layerLo = (float)json_number_value(f);
				f = json_object_get(z, "layerHi");
				if (f) zones[i].layerHi = (float)json_number_value(f);
				f = json_object_get(z, "layerGain");
				if (f) zones[i].layerGain = clamp((float)json_number_value(f), 0.f, 1.f);
			}
		}
		json_t* cv = json_object_get(root, "cvAssign");
		if (cv) {
			for (int i = 0; i < 4; i++) {
				int v = (int)json_integer_value(json_array_get(cv, i));
				if (v < -1 || (v >= NUM_PARAMS && v != kTargetVelocity))
					v = -1;
				cvAssign[i] = v;
			}
		}
		for (int i = 0; i < 8; i++)
			params[FN_REC + i].setValue(0.f);
		recOn = 0;
		playOn = 0;
	}

	void refreshCvPorts() {
		for (int i = 0; i < 4; i++) {
			int id = CV1_INPUT + i;
			std::string name = string::f("CV %d", i + 1);
			std::string desc = "Unassigned";
			int a = cvAssign[i];
			if (a == kTargetVelocity) {
				desc = "Velocity";
			}
			else if (a >= 0 && a < CV_ATTEN1 && paramQuantities[a]) {
				desc = paramQuantities[a]->name;
			}
			inputInfos[id]->name = name;
			inputInfos[id]->description = desc;
		}
	}

	void process(const ProcessArgs& args) override {
		int pitchCh = inputs[VOCT_INPUT].channels;
		int gateCh = inputs[PLAY_GATE_INPUT].channels;
		int numChannels = samplerVoiceCount(pitchCh, gateCh);

		bool inL = inputs[IN_L_INPUT].isConnected();
		bool inR = inputs[IN_R_INPUT].isConnected();
		float L = inL ? inputs[IN_L_INPUT].getVoltageSum() : 0.f;
		float R = inR ? inputs[IN_R_INPUT].getVoltageSum() : 0.f;
		if (inL && !inR)
			R = L;
		if (inR && !inL)
			L = R;
		if (!samplerFinite(L))
			L = 0.f;
		if (!samplerFinite(R))
			R = 0.f;
		L *= 0.2f;
		R *= 0.2f;

		if (inputs[REC_GATE_INPUT].isConnected()) {
			if (recGate.process(inputs[REC_GATE_INPUT].getVoltage(), 0.1f, 2.f))
				params[FN_REC].setValue(params[FN_REC].getValue() > 0.5f ? 0.f : 1.f);
		}
		int rec = params[FN_REC].getValue() > 0.5f ? 1 : 0;
		if (rec && !recOn)
			loopLen = 0;
		recOn = rec;
		if (rec && loopLen < kLoopFrames) {
			loopL[loopLen] = L;
			loopR[loopLen] = R;
			loopLen++;
		}

		int play = params[FN_PLAY].getValue() > 0.5f ? 1 : 0;
		if (play && !playOn) {
			for (int c = 0; c < kSamplerVoices; c++)
				voices[c].phase = 0.0;
		}
		playOn = play;

		float speed = params[PLAY_SPEED].getValue();
		if (std::fabs(speed - 1.f) < 0.02f)
			speed = 1.f;
		if (params[FN_REV].getValue() > 0.5f)
			speed = -speed;
		float pitchKnob = params[PLAY_PITCH].getValue();

		float velCable[kSamplerVoices];
		int velChannels = 0;
		bool velAssigned = false;
		for (int i = 0; i < 4; i++) {
			if (cvAssign[i] == kTargetVelocity && inputs[CV1_INPUT + i].isConnected()) {
				velAssigned = true;
				velChannels = inputs[CV1_INPUT + i].channels;
				for (int c = 0; c < kSamplerVoices; c++) {
					float v = channelVoltage(inputs[CV1_INPUT + i], c);
					if (!samplerFinite(v))
						v = 0.f;
					if (v < 0.f)
						v = 0.f;
					if (v > 10.f)
						v = 10.f;
					velCable[c] = v;
				}
			}
		}

		float outL[kSamplerVoices];
		float outR[kSamplerVoices];
		float sumL = 0.f;
		float sumR = 0.f;
		for (int c = 0; c < numChannels; c++) {
			float volts = 0.f;
			if (inputs[VOCT_INPUT].isConnected())
				volts = channelVoltage(inputs[VOCT_INPUT], c);
			if (!samplerFinite(volts))
				volts = 0.f;
			int note = samplerNote(volts);
			float vel = 10.f;
			if (velAssigned)
				vel = (c < velChannels) ? velCable[c] : velCable[0];
			float ratio = std::pow(2.f, pitchKnob / 12.f) * std::pow(2.f, (float)(note - 60) / 12.f);
			voices[c].level = 1.f;
			voices[c].zone = -1;
			bool audible = true;
			if (zoneCount > 0) {
				int z = samplerMatchZone(zones, zoneCount, note, vel);
				voices[c].zone = z;
				if (z < 0) {
					audible = false;
				}
				else {
					ratio = std::pow(2.f, pitchKnob / 12.f) * samplerPitchRatio(zones[z], note);
					voices[c].level = samplerZoneGain(zones[z], vel);
				}
			}
			float sampleL = 0.f;
			float sampleR = 0.f;
			if (play && audible && loopLen >= 2)
				samplerVoiceTape(voices[c], loopL, loopR, loopLen, speed * ratio, sampleL, sampleR);
			if (!samplerFinite(sampleL))
				sampleL = 0.f;
			if (!samplerFinite(sampleR))
				sampleR = 0.f;
			outL[c] = sampleL * 5.f;
			outR[c] = sampleR * 5.f;
			if (outL[c] > 11.f) outL[c] = 11.f;
			if (outL[c] < -11.f) outL[c] = -11.f;
			if (outR[c] > 11.f) outR[c] = 11.f;
			if (outR[c] < -11.f) outR[c] = -11.f;
			sumL += outL[c];
			sumR += outR[c];
		}

		if (sumMono) {
			outputs[OUT_L_OUTPUT].setChannels(1);
			outputs[OUT_R_OUTPUT].setChannels(1);
			outputs[TRIG_OUTPUT].setChannels(1);
			outputs[OUT_L_OUTPUT].setVoltage(sumL, 0);
			outputs[OUT_R_OUTPUT].setVoltage(sumR, 0);
			outputs[TRIG_OUTPUT].setVoltage(0.f, 0);
		}
		else {
			outputs[OUT_L_OUTPUT].setChannels(numChannels);
			outputs[OUT_R_OUTPUT].setChannels(numChannels);
			outputs[TRIG_OUTPUT].setChannels(numChannels);
			for (int c = 0; c < numChannels; c++) {
				outputs[OUT_L_OUTPUT].setVoltage(outL[c], c);
				outputs[OUT_R_OUTPUT].setVoltage(outR[c], c);
				outputs[TRIG_OUTPUT].setVoltage(0.f, c);
			}
		}
		(void)args;
	}
};

struct XFXSamplerKnob : SvgKnob {
	XFXSamplerKnob() {
		minAngle = -0.75 * M_PI;
		maxAngle = 0.75 * M_PI;
		box.size = Vec(25.78f, 25.78f);
		setSvg(loadResSvg("res/XFXSamplerKnob.svg"));
	}
};

struct XFXSamplerTrimKnob : SvgKnob {
	XFXSamplerTrimKnob() {
		minAngle = -0.75 * M_PI;
		maxAngle = 0.75 * M_PI;
		setSvg(loadResSvg("res/XFXSamplerTrimKnob.svg"));
	}
};

struct XFXSamplerPort : SvgPort {
	XFXSamplerPort() {
		setSvg(loadResSvg("res/XFXSamplerPort.svg"));
	}
};

static const char* kTabTips[] = {
	"Loop",
	"Play",
	"Grain"
};

struct SamplerTabButton : Widget {
	XFXSamplerModule* module = NULL;
	int index = 0;
	ui::Tooltip* tooltip = NULL;
	void destroyTooltip() {
		if (!tooltip)
			return;
		if (APP && APP->scene)
			APP->scene->removeChild(tooltip);
		delete tooltip;
		tooltip = NULL;
	}
	~SamplerTabButton() { destroyTooltip(); }
	void onEnter(const event::Enter& e) override {
		Widget::onEnter(e);
		if (!settings::tooltips || !APP || !APP->scene)
			return;
		destroyTooltip();
		tooltip = new ui::Tooltip;
		tooltip->text = kTabTips[index];
		APP->scene->addChild(tooltip);
	}
	void onLeave(const event::Leave& e) override {
		Widget::onLeave(e);
		destroyTooltip();
	}
	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && module) {
			module->tab = index;
			e.consume(this);
		}
	}
};

static const char* kCellNames[] = {"REC", "PLAY", "ODUB", "MULT", "INS", "REV", "UNDO", "SWAP"};

struct LcdCell : ParamWidget {
	int index = 0;
	void draw(const DrawArgs& args) override {
		bool on = false;
		if (module && paramId >= 0)
			on = module->params[paramId].getValue() > 0.5f;
		NVGcolor col = on ? nvgRGB(0xff, 0xce, 0x3a) : nvgRGB(0xc6, 0xc6, 0xc6);
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, box.size.y * 0.25f);
		nvgStrokeColor(args.vg, col);
		nvgStrokeWidth(args.vg, 1.f);
		nvgStroke(args.vg);
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::plugin(pluginInstance, "res/Segment14.ttf"));
		nvgFontSize(args.vg, 9.f);
		if (font)
			nvgFontFaceId(args.vg, font->handle);
		nvgFillColor(args.vg, col);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgText(args.vg, box.size.x * 0.5f, box.size.y * 0.5f, kCellNames[index], NULL);
	}
	void onButton(const event::Button& e) override {
		if (!module)
			return;
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
			e.consume(this);
			ParamQuantity* q = getParamQuantity();
			if (!q)
				return;
			if (index >= 6)
				q->setValue(1.f);
			else
				q->setValue(q->getValue() > 0.5f ? 0.f : 1.f);
		}
	}
};

struct WaveDisplay : Widget {
	XFXSamplerModule* module = NULL;
	void draw(const DrawArgs& args) override {
		nvgBeginPath(args.vg);
		nvgStrokeColor(args.vg, nvgRGB(0xa7, 0x8b, 0xfa));
		nvgStrokeWidth(args.vg, 1.2f);
		float mid = box.size.y * 0.6f;
		nvgMoveTo(args.vg, 4.f, mid);
		for (int i = 1; i <= 48; i++) {
			float x = 4.f + (box.size.x - 8.f) * (float)i / 48.f;
			float y = mid - 12.f * std::sin(i * 0.35f);
			nvgLineTo(args.vg, x, y);
		}
		nvgStroke(args.vg);
	}
};

struct KnobSpot { int param; int tab; float cx, cy; };
static const KnobSpot kSamplerKnobs[] = {
	{XFXSamplerModule::LOOP_INPUT, 0, 52.f, 131.06f},
	{XFXSamplerModule::LOOP_FEEDBACK, 0, 116.f, 131.06f},
	{XFXSamplerModule::LOOP_FADE, 0, 180.f, 131.06f},
	{XFXSamplerModule::LOOP_THRESHOLD, 0, 244.f, 131.06f},
	{XFXSamplerModule::LOOP_MIX, 0, 308.f, 131.06f},
	{XFXSamplerModule::LOOP_QUANTIZE, 0, 116.f, 175.26f},
	{XFXSamplerModule::LOOP_BARS, 0, 180.f, 175.26f},
	{XFXSamplerModule::LOOP_REC_MODE, 0, 244.f, 175.26f},
	{XFXSamplerModule::PLAY_SPEED, 1, 52.f, 131.06f},
	{XFXSamplerModule::PLAY_PITCH, 1, 116.f, 131.06f},
	{XFXSamplerModule::PLAY_START, 1, 180.f, 131.06f},
	{XFXSamplerModule::PLAY_LENGTH, 1, 244.f, 131.06f},
	{XFXSamplerModule::PLAY_GLIDE, 1, 308.f, 131.06f},
	{XFXSamplerModule::PLAY_ENGINE, 1, 84.f, 175.26f},
	{XFXSamplerModule::PLAY_SLICES, 1, 148.f, 175.26f},
	{XFXSamplerModule::PLAY_SLICE, 1, 212.f, 175.26f},
	{XFXSamplerModule::PLAY_DIRECTION, 1, 276.f, 175.26f},
	{XFXSamplerModule::GRAIN_SIZE, 2, 52.f, 131.06f},
	{XFXSamplerModule::GRAIN_DENSITY, 2, 116.f, 131.06f},
	{XFXSamplerModule::GRAIN_POSITION, 2, 180.f, 131.06f},
	{XFXSamplerModule::GRAIN_SPRAY, 2, 244.f, 131.06f},
	{XFXSamplerModule::GRAIN_SCAN, 2, 308.f, 131.06f},
	{XFXSamplerModule::GRAIN_SHAPE, 2, 84.f, 175.26f},
	{XFXSamplerModule::GRAIN_DETUNE, 2, 148.f, 175.26f},
	{XFXSamplerModule::GRAIN_SPREAD, 2, 212.f, 175.26f},
	{XFXSamplerModule::GRAIN_BLUR, 2, 276.f, 175.26f},
};

struct XFXSamplerWidget : ModuleWidget {
	XFXSamplerModule* mod = NULL;
	Widget* knobs[32];
	int knobTab[32];
	int knobCount = 0;
	int shown = -1;
	std::shared_ptr<window::Svg> panels[3];

	explicit XFXSamplerWidget(XFXSamplerModule* module) {
		setModule(module);
		mod = module;
		for (int i = 0; i < 3; i++)
			panels[i] = loadResSvg(string::f("res/XFXSamplerPanel%d.svg", i));
		int initial = module ? module->tab : 0;
		setPanel(panels[initial]);
		shown = initial;
		box.size = Vec(360, 380);
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		static const float tabY[] = {52.f, 73.f, 94.f};
		for (int i = 0; i < 3; i++) {
			SamplerTabButton* b = new SamplerTabButton();
			b->module = module;
			b->index = i;
			b->box.pos = Vec(14.f, tabY[i]);
			b->box.size = Vec(42.18f, 17.f);
			addChild(b);
		}

		const int nKnobs = (int)(sizeof(kSamplerKnobs) / sizeof(kSamplerKnobs[0]));
		for (int i = 0; i < nKnobs; i++) {
			XFXSamplerKnob* k = createParamCentered<XFXSamplerKnob>(Vec(kSamplerKnobs[i].cx, kSamplerKnobs[i].cy), module, kSamplerKnobs[i].param);
			addParam(k);
			knobs[knobCount] = k;
			knobTab[knobCount] = kSamplerKnobs[i].tab;
			knobCount++;
		}
		for (int i = 0; i < knobCount; i++)
			knobs[i]->visible = knobTab[i] == initial;

		WaveDisplay* wave = new WaveDisplay();
		wave->module = module;
		wave->box.pos = Vec(70.18f, 52.f);
		wave->box.size = Vec(275.82f, 59.f);
		addChild(wave);

		static const float cellX[] = {16.f, 57.38f, 98.75f, 140.12f, 181.50f, 222.88f, 264.25f, 305.62f};
		for (int i = 0; i < 8; i++) {
			LcdCell* cell = new LcdCell();
			cell->index = i;
			cell->box.pos = Vec(cellX[i], 218.f);
			cell->box.size = Vec(38.38f, 18.f);
			cell->module = module;
			cell->paramId = XFXSamplerModule::FN_REC + i;
			cell->initParamQuantity();
			addParam(cell);
		}

		auto addIn = [&](float cx, float cy, int id) {
			addInput(createInputCentered<XFXSamplerPort>(Vec(cx, cy), module, id));
		};
		auto addOut = [&](float cx, float cy, int id) {
			addOutput(createOutputCentered<XFXSamplerPort>(Vec(cx, cy), module, id));
		};
		addIn(30.f, 279.3f, XFXSamplerModule::REC_GATE_INPUT);
		addIn(64.f, 279.3f, XFXSamplerModule::PLAY_GATE_INPUT);
		addIn(104.f, 279.3f, XFXSamplerModule::CV1_INPUT);
		addIn(168.f, 279.3f, XFXSamplerModule::CV2_INPUT);
		addIn(232.f, 279.3f, XFXSamplerModule::CV3_INPUT);
		addIn(296.f, 279.3f, XFXSamplerModule::CV4_INPUT);
		addParam(createParamCentered<XFXSamplerTrimKnob>(Vec(133.f, 279.3f), module, XFXSamplerModule::CV_ATTEN1));
		addParam(createParamCentered<XFXSamplerTrimKnob>(Vec(197.f, 279.3f), module, XFXSamplerModule::CV_ATTEN2));
		addParam(createParamCentered<XFXSamplerTrimKnob>(Vec(261.f, 279.3f), module, XFXSamplerModule::CV_ATTEN3));
		addParam(createParamCentered<XFXSamplerTrimKnob>(Vec(325.f, 279.3f), module, XFXSamplerModule::CV_ATTEN4));
		addIn(38.f, 324.7f, XFXSamplerModule::IN_L_INPUT);
		addIn(78.f, 324.7f, XFXSamplerModule::IN_R_INPUT);
		addIn(140.f, 324.7f, XFXSamplerModule::SYNC_INPUT);
		addIn(180.f, 324.7f, XFXSamplerModule::VOCT_INPUT);
		addOut(220.f, 324.7f, XFXSamplerModule::TRIG_OUTPUT);
		addOut(282.f, 324.7f, XFXSamplerModule::OUT_L_OUTPUT);
		addOut(322.f, 324.7f, XFXSamplerModule::OUT_R_OUTPUT);
	}

	void applyTab(int tab) {
		if (tab == shown)
			return;
		shown = tab;
		if (mod)
			mod->shownTab = tab;
		if (panels[tab])
			setPanel(panels[tab]);
		for (int i = 0; i < knobCount; i++)
			knobs[i]->visible = knobTab[i] == tab;
	}

	void step() override {
		ModuleWidget::step();
		if (mod)
			mod->refreshCvPorts();
		applyTab(mod ? mod->tab : 0);
	}

	void appendContextMenu(Menu* menu) override {
		XFXSamplerModule* m = dynamic_cast<XFXSamplerModule*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Sum outputs to mono", "", &m->sumMono));
		menu->addChild(createSubmenuItem("Key zones", string::f("%d", m->zoneCount), [=](Menu* sub) {
			sub->addChild(createMenuItem("Add zone", "", [=]() {
				if (m->zoneCount < kSamplerZones) {
					int i = m->zoneCount++;
					m->zones[i].enabled = 1;
					m->zones[i].keyLo = 0;
					m->zones[i].keyHi = 127;
					m->zones[i].velLo = 0.f;
					m->zones[i].velHi = 10.f;
					m->zones[i].root = 60;
					m->zones[i].track = 1;
				}
			}));
			sub->addChild(createMenuItem("Clear zones", "", [=]() {
				m->zoneCount = 0;
				m->clearZones();
			}));
			for (int i = 0; i < m->zoneCount; i++) {
				sub->addChild(createSubmenuItem(string::f("Zone %d", i + 1), "", [=](Menu* z) {
					z->addChild(createMenuItem("Key low -", "", [=]() { if (m->zones[i].keyLo > 0) m->zones[i].keyLo--; }));
					z->addChild(createMenuItem("Key low +", "", [=]() { if (m->zones[i].keyLo < 127) m->zones[i].keyLo++; }));
					z->addChild(createMenuItem("Key high -", "", [=]() { if (m->zones[i].keyHi > 0) m->zones[i].keyHi--; }));
					z->addChild(createMenuItem("Key high +", "", [=]() { if (m->zones[i].keyHi < 127) m->zones[i].keyHi++; }));
					z->addChild(createMenuItem("Root -", "", [=]() { if (m->zones[i].root > 0) m->zones[i].root--; }));
					z->addChild(createMenuItem("Root +", "", [=]() { if (m->zones[i].root < 127) m->zones[i].root++; }));
					z->addChild(createMenuItem("Velocity low -", "", [=]() { if (m->zones[i].velLo > 0.f) m->zones[i].velLo -= 1.f; }));
					z->addChild(createMenuItem("Velocity low +", "", [=]() { if (m->zones[i].velLo < 10.f) m->zones[i].velLo += 1.f; }));
					z->addChild(createMenuItem("Velocity high -", "", [=]() { if (m->zones[i].velHi > 0.f) m->zones[i].velHi -= 1.f; }));
					z->addChild(createMenuItem("Velocity high +", "", [=]() { if (m->zones[i].velHi < 10.f) m->zones[i].velHi += 1.f; }));
					z->addChild(createMenuItem(m->zones[i].track ? "Pitch tracking on" : "Pitch tracking off", "", [=]() {
						m->zones[i].track = m->zones[i].track ? 0 : 1;
					}));
				}));
			}
		}));
		menu->addChild(createSubmenuItem("CV 1 target", "", [=](Menu* sub) {
			sub->addChild(createMenuItem("Unassigned", m->cvAssign[0] < 0 ? "✓" : "", [=]() { m->cvAssign[0] = -1; m->refreshCvPorts(); }));
			sub->addChild(createMenuItem("Velocity", m->cvAssign[0] == kTargetVelocity ? "✓" : "", [=]() { m->cvAssign[0] = kTargetVelocity; m->refreshCvPorts(); }));
		}));
	}
};

Model* modelXFXSampler = createModel<XFXSamplerModule, XFXSamplerWidget>("XFXSampler");

#ifdef SAMPLER_SELF_TEST

static int samplerFail(bool ok, const char* msg) {
	if (ok)
		return 0;
	std::fprintf(stderr, "FAIL sampler: %s\n", msg);
	return 1;
}

int samplerCheckAll(const char* pluginDir) {
	int fails = 0;
	Context* previous = contextGet();
	Context ctx;
	contextSet(&ctx);
	Plugin* plugin = new Plugin;
	plugin->path = pluginDir ? pluginDir : "";
	pluginInstance = plugin;

	XFXSamplerModule* m = new XFXSamplerModule;
	fails += samplerFail(XFXSamplerModule::NUM_PARAMS == 38, "param count");
	auto* mix = m->paramQuantities[XFXSamplerModule::LOOP_MIX];
	mix->setDisplayValue(25.f);
	fails += samplerFail(XFXSamplerModule::NUM_INPUTS == 10, "input id count");
	fails += samplerFail(XFXSamplerModule::NUM_OUTPUTS == 3, "output id count");
	fails += samplerFail(std::fabs(m->params[XFXSamplerModule::PLAY_SPEED].getValue() - 1.f) < 1e-6f, "speed default");
	fails += samplerFail(std::fabs(mix->getDisplayValue() - 25.f) < 1e-3f, "mix display round trip");

	// Record a short loop, then play it on two pitch channels, the Wave way.
	Module::ProcessArgs args;
	args.sampleRate = 48000.f;
	args.sampleTime = 1.f / 48000.f;
	m->params[XFXSamplerModule::FN_REC].setValue(1.f);
	m->inputs[XFXSamplerModule::IN_L_INPUT].channels = 1;
	for (int i = 0; i < 2000; i++) {
		float s = 5.f * std::sin(2.f * 3.14159265f * 220.f * i / 48000.f);
		m->inputs[XFXSamplerModule::IN_L_INPUT].setVoltage(s, 0);
		m->process(args);
	}
	m->params[XFXSamplerModule::FN_REC].setValue(0.f);
	m->params[XFXSamplerModule::FN_PLAY].setValue(1.f);
	// A disconnected output stays at 0 channels; pretend cables are attached.
	m->outputs[XFXSamplerModule::OUT_L_OUTPUT].channels = 16;
	m->outputs[XFXSamplerModule::OUT_R_OUTPUT].channels = 16;
	m->outputs[XFXSamplerModule::TRIG_OUTPUT].channels = 16;
	m->inputs[XFXSamplerModule::VOCT_INPUT].channels = 4;
	for (int c = 0; c < 4; c++)
		m->inputs[XFXSamplerModule::VOCT_INPUT].setVoltage(0.f, c);
	m->inputs[XFXSamplerModule::VOCT_INPUT].setVoltage(1.f, 1);
	m->process(args);
	fails += samplerFail(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getChannels() == 4, "four pitch channels");
	fails += samplerFail(samplerFinite(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(0)), "channel 0 finite");
	fails += samplerFail(samplerFinite(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(1)), "channel 1 finite");

	float e0 = 0.f, e1 = 0.f;
	for (int i = 0; i < 400; i++) {
		m->process(args);
		e0 += std::fabs(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(0));
		e1 += std::fabs(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(1));
	}
	fails += samplerFail(e0 > 1.f && e1 > 1.f, "both voices play");

	m->zoneCount = 1;
	m->zones[0].enabled = 1;
	m->zones[0].keyLo = 60;
	m->zones[0].keyHi = 71;
	m->zones[0].velLo = 0.f;
	m->zones[0].velHi = 10.f;
	m->zones[0].root = 60;
	m->zones[0].track = 1;
	float z0 = 0.f, z1 = 0.f;
	for (int i = 0; i < 200; i++) {
		m->process(args);
		z0 += std::fabs(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(0));
		z1 += std::fabs(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getVoltage(1));
	}
	fails += samplerFail(z0 > 1.f, "zone keeps the root note");
	fails += samplerFail(z1 < 1e-3f, "zone silences a note outside the key range");

	m->sumMono = true;
	m->process(args);
	fails += samplerFail(m->outputs[XFXSamplerModule::OUT_L_OUTPUT].getChannels() == 1, "sum to mono");

	json_t* saved = m->dataToJson();
	XFXSamplerModule* m2 = new XFXSamplerModule;
	m2->dataFromJson(saved);
	json_decref(saved);
	fails += samplerFail(m2->zoneCount == 1, "zone count reloads");
	fails += samplerFail(m2->zones[0].keyLo == 60 && m2->zones[0].keyHi == 71, "zone keys reload");
	fails += samplerFail(m2->params[XFXSamplerModule::FN_PLAY].getValue() == 0.f, "transport loads stopped");
	fails += samplerFail(samplerVoiceCount(0, 0) == 1, "empty pitch and gate is one voice");
	fails += samplerFail(samplerVoiceCount(7, 3) == 7, "voice count follows the wider input");
	fails += samplerFail(samplerVoiceCount(20, 1) == 16, "voice count caps at 16");
	fails += samplerFail(samplerNote(0.f) == 60, "0 V is MIDI 60");
	fails += samplerFail(samplerNote(1.f) == 72, "1 V is MIDI 72");

	XFXSamplerWidget* live = new XFXSamplerWidget(m);
	fails += samplerFail(live->getOutputs().size() == 3, "live outputs");
	for (PortWidget* p : live->getOutputs())
		fails += samplerFail(p->type == engine::Port::OUTPUT, "output type");
	XFXSamplerWidget* preview = new XFXSamplerWidget(nullptr);
	fails += samplerFail(preview->getModule() == nullptr, "preview has no module");
	fails += samplerFail(std::fabs(preview->box.size.x - 360.f) < 0.5f, "24 HP width");
	fails += samplerFail(preview->getOutputs().size() == 3, "three outputs");
	fails += samplerFail(preview->getInputs().size() == (size_t)XFXSamplerModule::NUM_INPUTS, "input count");

	(void)m2;
	(void)live;
	(void)preview;
	(void)m;
	(void)plugin;
	contextSet(previous);
	if (!fails)
		std::printf("sampler poly and zones ok\n");
	return fails;
}

#endif
