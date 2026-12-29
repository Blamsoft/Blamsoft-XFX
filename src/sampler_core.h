#pragma once
#include "XFXChain.hpp"
#include "sampler_voice.h"
#include "sampler_wav.h"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

const char* samplerNoteName(int note);
void enableFlushToZero();
bool samplerFinite(float x);
std::shared_ptr<window::Svg> loadResSvg(const std::string& filename);

// Windows save dialogs keep the name the user typed. Add .wav unless the
// path already ends with that extension, in any capitalization.
static std::string samplerWavSavePath(const std::string& path) {
	if (path.size() >= 4) {
		char a = path[path.size() - 4];
		char b = path[path.size() - 3];
		char c = path[path.size() - 2];
		char d = path[path.size() - 1];
		if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
		if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
		if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
		if (d >= 'A' && d <= 'Z') d = (char)(d - 'A' + 'a');
		if (a == '.' && b == 'w' && c == 'a' && d == 'v')
			return path;
	}
	return path + ".wav";
}

static const int kModeOneShot = 0;
static const int kModeOneShotGate = 1;
static const int kModeLoop = 2;
static const int kModeLoopGate = 3;
static const int kSamplerHistSlots = 8;
static const int kHistRecord = 1;
static const int kHistOverdub = 2;
static const int kHistLoad = 3;
static const int kHistCrop = 4;
static const int kHistSwap = 5;
static const int kHistMultiply = 6;
static const int kHistInsert = 7;
static const int kHistDivide = 8;
static const int kHistClear = 9;
static const size_t kSamplerHistCap = 256u * 1024u * 1024u;

struct SamplerPcm {
	int frames;
	float peak;
	std::vector<int16_t> lr;
	SamplerPcm() : frames(0), peak(1.f) {}
	int bytes() const { return (int)lr.size() * (int)sizeof(int16_t); }
	void clear() {
		frames = 0;
		peak = 1.f;
		lr.clear();
		lr.shrink_to_fit();
	}
};

struct XFXSampleCore;

struct SamplerEditAction : history::ModuleAction {
	int kind;
	int restorable;
	int buffer;
	int activeBefore;
	int activeAfter;
	int oldLen;
	int newLen;
	int rangeLo;
	int rangeHi;
	int cleared;
	int cropStart;
	int cropKeep;
	int cropFade;
	float playStart;
	float playLength;
	SamplerPcm beforePcm;
	SamplerPcm afterPcm;
	SamplerPcm cropHead;
	SamplerPcm cropTail;
	std::string loadPath;
	XFXSampleCore* owner;
	size_t charged;
	SamplerEditAction()
		: kind(0), restorable(1), buffer(0), activeBefore(0), activeAfter(0), oldLen(0), newLen(0), rangeLo(-1), rangeHi(-1), cleared(0), cropStart(0), cropKeep(0), cropFade(0), playStart(0.f), playLength(1.f), owner(NULL), charged(0) {}
	~SamplerEditAction() override;
	int pcmBytes() const {
		return beforePcm.bytes() + afterPcm.bytes() + cropHead.bytes() + cropTail.bytes();
	}
	void strip();
	void undo() override;
	void redo() override;
	void applyTo(XFXSampleCore* module, bool oldState);
};

void samplerEncodeSpan(SamplerStore& store, const SamplerTable& table, int origin, const SamplerInsert& map, int frame0, int frame1, SamplerPcm& out);
void samplerDecodePcm(const SamplerPcm& pcm, std::vector<float>& left, std::vector<float>& right);

// Slice marks sit on the start/length region. Slices of 1 draws nothing.
inline int samplerSliceMarks(int slices, int sliceIndex, float region0, float region1, float* marks, int cap, float& hi0, float& hi1) {
	hi0 = region0;
	hi1 = region1;
	if (slices <= 1 || !marks || cap < 1)
		return 0;
	if (slices > 64)
		slices = 64;
	if (sliceIndex < 0)
		sliceIndex = 0;
	if (sliceIndex >= slices)
		sliceIndex = slices - 1;
	float span = region1 - region0;
	if (span < 0.f)
		span = 0.f;
	int n = 0;
	for (int i = 1; i < slices && n < cap; i++)
		marks[n++] = region0 + span * (float)i / (float)slices;
	hi0 = region0 + span * (float)sliceIndex / (float)slices;
	hi1 = region0 + span * (float)(sliceIndex + 1) / (float)slices;
	return n;
}
void samplerReleaseTake(SamplerTake* take);
json_t* samplerBufferToJson(SamplerStore& store, int buffer, int rate);
bool samplerBufferFromJson(json_t* o, std::vector<float>& left, std::vector<float>& right);

struct XFXSampleCore : Module {
	enum ParamIds {
		LOOP_INPUT, LOOP_FEEDBACK, LOOP_FADE, LOOP_THRESHOLD, LOOP_MIX,
		LOOP_QUANTIZE, LOOP_BARS, LOOP_REC_MODE,
		PLAY_SPEED, PLAY_PITCH, PLAY_START, PLAY_LENGTH, PLAY_GLIDE,
		PLAY_ENGINE, PLAY_SLICES, PLAY_SLICE, PLAY_DIRECTION,
		GRAIN_SIZE, GRAIN_DENSITY, GRAIN_POSITION, GRAIN_SPRAY, GRAIN_SCAN,
		GRAIN_SHAPE, GRAIN_DETUNE, GRAIN_SPREAD, GRAIN_BLUR,
		FN_REC, FN_PLAY, FN_ODUB, FN_MULT, FN_INS, FN_REV, FN_UNDO, FN_SWAP,
		CV_ATTEN1, CV_ATTEN2, CV_ATTEN3,
		PLAY_MODE, PLAY_ROOT, SAMPLE_ATTACK, SAMPLE_RELEASE, SAMPLE_VEL,
		FN_LOAD, FN_CROP,
		MONITOR_PARAM,
		LEVEL_A, LEVEL_B, FN_FREEZE, FN_CLEAR, FN_CLRALL, FN_2X, FN_HALF, FN_SYNC, GRAIN_WINDOW,
		FN_SLOT_A, FN_SLOT_B, SLICE_MODE,
		NUM_PARAMS
	};
	// Ids follow the jacks, left to right. Upper row, then the audio row.
	// The alpha does not load older cable maps.
	enum InputIds {
		VOCT_INPUT, GATE_INPUT, VEL_INPUT,
		CV1_INPUT, CV2_INPUT, CV3_INPUT,
		IN_L_INPUT, IN_R_INPUT, SYNC_INPUT, REC_GATE_INPUT,
		START_CV_INPUT, LEN_CV_INPUT, SLICE_CV_INPUT, REV_GATE_INPUT, CLEAR_GATE_INPUT,
		PLAY_GATE_INPUT, DUB_GATE_INPUT, SWAP_GATE_INPUT, MULT_GATE_INPUT, DIV_GATE_INPUT,
		CLRALL_GATE_INPUT, SPEED_CV_INPUT,
		POS_CV_INPUT, SCAN_CV_INPUT, SIZE_CV_INPUT, DENS_CV_INPUT, SPRAY_CV_INPUT, FREEZE_GATE_INPUT,
		NUM_INPUTS
	};
	static const int kCvCount = 3;
	enum OutputIds { OUT_L_OUTPUT, OUT_R_OUTPUT, TRIG_OUTPUT, NUM_OUTPUTS };

	// 0 keeps the Alpha 34 all-in-one engine. 1 sampler, 2 looper, 3 granular.
	int personality;
	int tab;
	int shownTab;
	dsp::SchmittTrigger clearGate;
	dsp::SchmittTrigger clrAllGate;
	dsp::SchmittTrigger swapGate;
	dsp::SchmittTrigger revGate;
	dsp::SchmittTrigger freezeGate;
	dsp::SchmittTrigger dubGate;
	dsp::SchmittTrigger playJackGate;
	dsp::SchmittTrigger multGate;
	dsp::SchmittTrigger divGate;
	int freezeOn;
	float scanHeld;
	// Written from the UI thread, read every sample. Atomic so an assignment
	// cannot stay invisible to the audio thread or tear on the way in.
	std::atomic<int> cvAssign[3];
	bool sumMono;
	int zoneCount;
	SamplerZone zones[kSamplerZones];
	SamplerVoice voices[kSamplerVoices];
	SamplerAlignMemo alignMemo;
	SamplerStore store;
	dsp::SchmittTrigger recGate;
	dsp::SchmittTrigger playGate;
	int recOn;
	int playOn;
	int recBuffer;
	int recAway;
	int recArm;
	int odubArm;
	int odubLive;
	int loopBeat;
	int interp;
	int pongSign;
	int transportSign;
	int punchIn;
	int punchOutLeft;
	// 3 ms record and overdub ramps. recGain is the splice gain, 0 to 1.
	float recGain;
	int recFadeOut;
	int recStepped;
	float odubGain;
	int odubFadeOut;
	int seamLeft;
	int seamTotal;
	int seamLen;
	int seamBuffer;
	int lastWinOrigin;
	int lastWinLen;
	int loopDeclick[kSamplerVoices];
	int loopDeclickN[kSamplerVoices];
	float loopDeclickL[kSamplerVoices];
	float loopDeclickR[kSamplerVoices];
	int loopHeard[kSamplerVoices];
	int lastSlice;
	int voctSliceMode;
	int sliceRoot;
	int shownSlice;
	int voiceOrigin[kSamplerVoices];
	int voiceWin[kSamplerVoices];
	int voiceSlice[kSamplerVoices];
	double seamPhase[kSamplerVoices];
	float seamHoldL[kSamplerVoices];
	float seamHoldR[kSamplerVoices];
	float glideRate[kSamplerVoices];
	float glidePitch[kSamplerVoices];
	int lastEngine;
	int lastPlayMode;
	unsigned heardGen;
	unsigned heardFlatten;
	int armSeek;
	std::atomic<int> statusCode;
	std::string patchDir;
	// Bit 0/1: that buffer was restored from JSON, so onAdd must not replace it
	// with a patch-storage WAV Rack is about to delete.
	int jsonAudio;
	std::string loadedPath[2];
	// Fixed path bytes written on the UI thread. The audio thread never reads them.
	char pathChars[2][512];
	std::atomic<int> pathClearBits;
	// Bit 0/1: the next take on that buffer is a file/menu load and should push history.
	std::atomic<int> userLoadBits;
	// Bit 0/1: the next take is a JSON or history restore and must not push history.
	std::atomic<int> quietLoadBits;
	std::thread loadThread;
	std::thread saveThread;
	std::atomic<int> ioStop;
	std::atomic<int> loadBusy;
	std::atomic<int> saveArmed;
	std::mutex ioMu;
	char armedSaveChars[512];
	int armedSaveBuffer;
	int armedSaveFileScale;
	// Beta 1-10 patches stored 5 V as 1. Missing bufferFullScaleVolts means that scale.
	int legacyBufferScale;
	int odubOn;
	int odubHold;
	int multOn;
	int insOn;
	int swapOn;
	int swapArmed;
	// Set when the sounding playhead wraps. SWAP waits for this, not the
	// 1x transport clock, so a slower Speed is not cut off early.
	int heardWrap;
	int swapPrevValid;
	double swapPrevPos;
	// UI thread posts 1 for buffer A or 2 for buffer B. Audio consumes it.
	std::atomic<int> bankPick;
	// Audio thread sets this on a Load rising edge. The widget opens the dialog.
	std::atomic<int> loadPulse;
	int loadOn;
	int cropOn;
	int clearOn;
	int slotOn[2];
	std::thread onsetThread;
	struct OnsetSnap {
		std::atomic<unsigned> seq;
		unsigned gen;
		int count;
		int frame[63];
		float strength[63];
		OnsetSnap() : seq(0), gen(0), count(0) {
			for (int i = 0; i < 63; i++) {
				frame[i] = 0;
				strength[i] = 0.f;
			}
		}
	};
	OnsetSnap onsetSnap[2];
	std::atomic<int> onsetDirty[2];
	struct SliceEditSnap {
		std::atomic<unsigned> seq;
		int addN;
		int remN;
		int add[63];
		int rem[63];
		SliceEditSnap() : seq(0), addN(0), remN(0) {
			for (int i = 0; i < 63; i++) {
				add[i] = 0;
				rem[i] = 0;
			}
		}
	};
	SliceEditSnap sliceEdit[2];
	int lastSliceParam;
	int sliceParamGuard;
	int sliceBase[2];
	std::atomic<float> playheadNorm;
	std::atomic<int> playheadBuffer;
	// One normalized playhead per voice. Written on the audio thread, read
	// by the display. -1 means that voice is silent.
	std::atomic<float> playheadCh[kSamplerVoices];
	// Samples the one-shot reader has sat on the last frame without EOC.
	int endHold[kSamplerVoices];
	int swapLeft;
	int swapTotal;
	int swapBuffer;
	int swapLen;
	int swapEngine;
	double swapPhase[kSamplerVoices];
	float swapHoldL[kSamplerVoices];
	float swapHoldR[kSamplerVoices];
	double loopClock;
	int baseLen;
	int multPos;
	int insertAt;
	int insertBase;
	int insertAdded;
	int trigLeft;
	int requestDivide;
	int requestMultiply;
	// 2, 3, or 4. The Multiply menu and a Multiply CV edge both use it.
	int multiplyRatio;
	int divideRatio;
	// What a normal take does when REC ends. 0 stop, 1 play, 2 overdub.
	// Background recording onto the other slot does not use this.
	int afterRecord;
	// 0 opposite slot, manual swap. 1 opposite slot, swap when the take ends.
	// 2 same slot, even while the loop is playing.
	int bgRecord;
	// Dynamic gate stays open this many milliseconds after the input drops.
	int dynReleaseMs;
	int requestClear;
	int autoSwapQuant;
	// Instant divide or multiply rewrites this buffer itself. The generation
	// bump must not restart the playhead; the loop clock stays where it was.
	int bufferEdit;
	int requestCrop;
	struct HistSlot {
		std::atomic<int> state;
		int kind;
		int buffer;
		int touch;
		int activeBefore;
		int activeAfter;
		int oldFrames;
		int newFrames;
		int cleared;
		int rangeLo;
		int rangeHi;
		int cropStart;
		int cropKeep;
		int cropFade;
		float playStart;
		float playLength;
		SamplerTable before[2];
		SamplerTable after[2];
		int originBefore[2];
		int originAfter[2];
		SamplerInsert mapBefore[2];
		SamplerInsert mapAfter[2];
		char label[64];
		HistSlot() : state(0), kind(0), buffer(0), touch(0), activeBefore(0), activeAfter(0), oldFrames(0), newFrames(0), cleared(0), rangeLo(-1), rangeHi(-1), cropStart(0), cropKeep(0), cropFade(0), playStart(0.f), playLength(1.f) {
			label[0] = 0;
		}
	};
	HistSlot hist[kSamplerHistSlots];
	int recHist;
	int odubHist;
	int multHist;
	int insHist;
	std::atomic<int> histSuppress;
	int histAlive;
	size_t histBytes;
	std::vector<SamplerEditAction*> liveHist;
	std::vector<SamplerEditAction*> parked;
	bool gateStopsAtEnd;
	int dynamicLive;
	int silenceRun;
	float lastSync;
	int clockTimer;
	int clockPeriod;
	int beatCount;
	// Tempo fit. Fit length 0 is Off, -1 is Auto, and a positive value is a
	// beat count. Fit mode 0 is varispeed, 1 keeps pitch through RESAMPLE.
	// beatLen is the recorded length of that buffer, in beats. Zero means the
	// buffer was loaded or recorded with SYNC unpatched, so Fit length applies.
	std::atomic<int> fitLength;
	std::atomic<int> fitMode;
	std::atomic<int> beatLen[2];
	int clockAvg[4];
	int clockAvgN;
	int clockAvgPos;
	double tempoSpb;
	int tempoLive;
	// Set when a saved clock period is restored. The first edge after load is
	// only a phase reset; the interval since process() started is not a beat.
	int syncPrime;
	int syncBeat;
	double syncFrac;
	double fitMul;
	double fitAvgSeen;
	int fitSlewLeft;
	int recBeatEdges;
	int recBeatSync;
	int recTrackBeats;
	double fitCorrect[kSamplerVoices];
	int fitCorrectLeft[kSamplerVoices];
	int fitCorrectSpan[kSamplerVoices];
	int recClosing;
	int recLatched;
	int sampleRateHeld;
	float inGain;
	float inGainKnob;
	int inGainValid;
	float envAtkP;
	float envRelP;
	int envRate;
	int envAtkN;
	int envRelN;
	float fadeKnob;
	int fadeRate;
	int fadeFramesHeld;
	int winCacheLen;
	int winCacheBuf;
	int winCacheOrigin;
	int winCacheWin;
	int winCacheEdit;
	unsigned winCacheGen;
	float winCacheStart;
	float winCacheLength;
	float winCacheSlice;
	float winCacheSlices;
	float winCacheMode;
	float winCacheCv;
	float preL[960];
	float preR[960];
	int prePos;
	int cvHigh[3];
	int cropFlash;
	float cropThresholdDb;
	// 0 hides the input, 1 mixes it in. Moves over 15 ms so the switch does not click.
	float monitorMix;

	struct SamplerQuantity : ParamQuantity {
		enum Kind { LIN, POW50, ATTACK, RELEASE, NOTE, GRAIN_MS, GRAIN_DENS, GRAIN_CENTS } kind = LIN;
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
			if (kind == ATTACK)
				return std::pow(2000.f, v);
			if (kind == RELEASE)
				return 2.f * std::pow(2500.f, v);
			if (kind == NOTE)
				return v;
			if (kind == GRAIN_MS)
				return 5.f * std::pow(100.f, v);
			if (kind == GRAIN_DENS) {
				float size = module->params[GRAIN_SIZE].getValue();
				if (size < 0.f)
					size = 0.f;
				if (size > 1.f)
					size = 1.f;
				float overlap = 1.f + v * 15.f;
				return 200.f * overlap / std::pow(100.f, size);
			}
			if (kind == GRAIN_CENTS)
				return 1200.f * std::log2(1.f + 0.05f * v);
			return a + b * v;
		}
		void setDisplayValue(float displayValue) override {
			float stored = displayValue;
			if (kind == POW50) {
				if (displayValue <= 0.f)
					return;
				stored = std::log(displayValue) / std::log(50.f);
			}
			else if (kind == ATTACK) {
				if (displayValue < 1.f)
					displayValue = 1.f;
				stored = std::log(displayValue) / std::log(2000.f);
			}
			else if (kind == RELEASE) {
				if (displayValue < 2.f)
					displayValue = 2.f;
				stored = std::log(displayValue / 2.f) / std::log(2500.f);
			}
			else if (kind == NOTE) {
				stored = displayValue;
			}
			else if (kind == GRAIN_MS) {
				if (displayValue < 5.f)
					displayValue = 5.f;
				stored = std::log(displayValue / 5.f) / std::log(100.f);
			}
			else if (kind == GRAIN_DENS) {
				float size = module->params[GRAIN_SIZE].getValue();
				if (size < 0.f)
					size = 0.f;
				if (size > 1.f)
					size = 1.f;
				float overlap = displayValue * std::pow(100.f, size) / 200.f;
				stored = (overlap - 1.f) / 15.f;
			}
			else if (kind == GRAIN_CENTS) {
				if (displayValue < 0.f)
					displayValue = 0.f;
				float ratio = std::pow(2.f, displayValue / 1200.f);
				stored = (ratio - 1.f) / 0.05f;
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
		std::string getDisplayValueString() override {
			if (kind == NOTE) {
				int note = (int)(getValue() + 0.5f);
				return samplerNoteName(note);
			}
			return ParamQuantity::getDisplayValueString();
		}
		std::string getDescription() override {
			// Grain knobs do nothing until the engine is Granular. Say so in the
			// hover text. The parameter name and the stored value stay put, so
			// automation and MIDI mapping are unchanged.
			if (module && paramId >= XFXSampleCore::GRAIN_SIZE && paramId <= XFXSampleCore::GRAIN_BLUR) {
				int engine = (int)(module->params[XFXSampleCore::PLAY_ENGINE].getValue() + 0.5f);
				if (engine != 2)
					return "Change engine to Granular";
			}
			return ParamQuantity::getDescription();
		}
	};

	XFXSampleCore() {
		ioStop.store(0);
		onsetDirty[0].store(0);
		onsetDirty[1].store(0);
		lastSliceParam = -1;
		voctSliceMode = 0;
		sliceRoot = 0;
		shownSlice = -1;
		for (int c = 0; c < kSamplerVoices; c++) {
			voiceOrigin[c] = 0;
			voiceWin[c] = 0;
			voiceSlice[c] = -1;
		}
		sliceParamGuard = 0;
		sliceBase[0] = 1;
		sliceBase[1] = 1;
		loadBusy.store(0);
		saveArmed.store(0);
		histSuppress.store(0);
		pathClearBits.store(0);
		userLoadBits.store(0);
		quietLoadBits.store(0);
		pathChars[0][0] = 0;
		pathChars[1][0] = 0;
		histAlive = 1;
		histBytes = 0;
		recHist = -1;
		odubHist = -1;
		multHist = -1;
		insHist = -1;
		statusCode.store(0);
		armedSaveBuffer = 0;
		armedSaveFileScale = 0;
		legacyBufferScale = 0;
		armedSaveChars[0] = 0;
		interp = 0;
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
		configSwitch(LOOP_QUANTIZE, 0.f, 2.f, 0.f, "Loop - Quantize", {"Off", "Beat", "Bar"});
		configSwitch(LOOP_BARS, 0.f, 8.f, 0.f, "Loop - Bars", {"Off (1 bar)", "1 bar", "2 bars", "3 bars", "4 bars", "5 bars", "6 bars", "7 bars", "8 bars"});
		paramQuantities[LOOP_BARS]->description = "How many bars a quantized recording waits. 0 waits one bar, the same as 1.";
		configSwitch(LOOP_REC_MODE, 0.f, 2.f, 0.f, "Loop - Record Mode", {"New take", "Punch-in", "Dynamic"});
		paramQuantities[LOOP_REC_MODE]->description = "New take clears the buffer and records.\nPunch-in writes into the loop you are hearing.\nDynamic records while the input is above the threshold.";

		configParam(PLAY_SPEED, -2.f, 2.f, 1.f, "Play - Speed", "x");
		paramQuantities[PLAY_SPEED]->description = "In OFF, Speed is varispeed: pitch and time change together. In RESAMPLE, Speed sets time only.";
		configParam(PLAY_PITCH, -24.f, 24.f, 0.f, "Play - Pitch", " semitones");
		paramQuantities[PLAY_PITCH]->description = "In RESAMPLE and GRANULAR, Pitch and V/Oct change pitch only.\nSpeed sets the timing. One-shot still crosses the region once.";
		lin(PLAY_START, 0.f, "Play - Start", "%", 0.f, 100.f);
		lin(PLAY_LENGTH, 1.f, "Play - Length", "%", 0.f, 100.f);
		lin(PLAY_GLIDE, 0.f, "Play - Glide", "", 0.f, 1.f);
		configSwitch(PLAY_ENGINE, 0.f, 2.f, 0.f, "Engine", {"OFF", "RESAMPLE", "GRANULAR"});
		paramQuantities[PLAY_ENGINE]->description = "OFF is varispeed: Speed changes pitch and time together.\nRESAMPLE changes pitch without changing length, and Speed and tempo-fit set the timing.\nGRANULAR plays grains.";
		stepped(PLAY_SLICES, 0.f, 63.f, 0.f, "Play - Slices");
		stepped(PLAY_SLICE, 0.f, 63.f, 0.f, "Play - Slice");
		stepped(PLAY_DIRECTION, 0.f, 2.f, 0.f, "Play - Direction");
		configSwitch(PLAY_MODE, 0.f, 3.f, 0.f, "Play - Mode", {"One-shot", "One-shot gated", "Loop", "Loop gated"});
		paramQuantities[PLAY_MODE]->description = "One-shot plays once and ignores gate low.\nOne-shot gated releases when the gate goes low.\nLoop keeps cycling until the next trigger, stop, or a mode change.\nA gate that is already high when Loop starts raises Play.\nWith several gate channels, each voice releases when its gate goes low.\nLoop gated cycles while the gate is high.";
		configParam<SamplerQuantity>(PLAY_ROOT, 0.f, 127.f, 60.f, "Play - Root");
		((SamplerQuantity*)paramQuantities[PLAY_ROOT])->kind = SamplerQuantity::NOTE;
		paramQuantities[PLAY_ROOT]->snapEnabled = true;
		configParam<SamplerQuantity>(SAMPLE_ATTACK, 0.f, 1.f, 0.f, "Play - Attack", " ms");
		((SamplerQuantity*)paramQuantities[SAMPLE_ATTACK])->kind = SamplerQuantity::ATTACK;
		configParam<SamplerQuantity>(SAMPLE_RELEASE, 0.f, 1.f, 0.f, "Play - Release", " ms");
		((SamplerQuantity*)paramQuantities[SAMPLE_RELEASE])->kind = SamplerQuantity::RELEASE;
		lin(SAMPLE_VEL, 1.f, "VEL", "%", 0.f, 100.f);

		configParam<SamplerQuantity>(GRAIN_SIZE, 0.f, 1.f, 0.5f, "Grain size", "ms");
		((SamplerQuantity*)paramQuantities[GRAIN_SIZE])->kind = SamplerQuantity::GRAIN_MS;
		paramQuantities[GRAIN_SIZE]->description = "Length of one grain, from 5 ms to 500 ms.";
		configParam<SamplerQuantity>(GRAIN_DENSITY, 0.f, 1.f, 0.5f, "Grain density", "grains/s");
		((SamplerQuantity*)paramQuantities[GRAIN_DENSITY])->kind = SamplerQuantity::GRAIN_DENS;
		paramQuantities[GRAIN_DENSITY]->description = "How often a new grain starts. The rate also follows the grain size.";
		lin(GRAIN_POSITION, 0.f, "Start position", "%", 0.f, 100.f);
		paramQuantities[GRAIN_POSITION]->description = "Where in the buffer a new grain begins, before spray.";
		lin(GRAIN_SPRAY, 0.1f, "Position spray", "%", 0.f, 50.f);
		paramQuantities[GRAIN_SPRAY]->description = "Random start offset, up to this many percent of the buffer on either side of the start position.";
		configParam<SamplerQuantity>(GRAIN_SCAN, -2.f, 2.f, 1.f, "Scan speed", "x");
		paramQuantities[GRAIN_SCAN]->description = "How fast the playhead moves through the region, on top of Speed.\n0 holds it still so a Phasor can scrub. Negative plays backwards.\nPitch does not change this rate.";
		lin(GRAIN_SHAPE, 0.f, "Grain window shape", "%", 0.f, 100.f);
		paramQuantities[GRAIN_SHAPE]->description = "0 percent is a smooth Hann window. 100 percent is a sharp rectangle.";
		configParam<SamplerQuantity>(GRAIN_DETUNE, 0.f, 1.f, 0.f, "Random detune", "cents");
		((SamplerQuantity*)paramQuantities[GRAIN_DETUNE])->kind = SamplerQuantity::GRAIN_CENTS;
		paramQuantities[GRAIN_DETUNE]->description = "Random pitch of each grain, up to this many cents sharp or flat.";
		lin(GRAIN_SPREAD, 0.5f, "Stereo spread", "%", 0.f, 100.f);
		paramQuantities[GRAIN_SPREAD]->description = "0 percent keeps every grain in the center. 100 percent pans each grain at random.";
		lin(GRAIN_BLUR, 0.f, "Blur", "%", 0.f, 100.f);
		paramQuantities[GRAIN_BLUR]->description = "Mix of the dry engine and a 512-point spectral smear. 0 percent is a straight copy.";

		configSwitch(FN_REC, 0.f, 1.f, 0.f, "Record", {"Off", "On"});
		configSwitch(FN_PLAY, 0.f, 1.f, 0.f, "Play", {"Off", "On"});
		configSwitch(FN_ODUB, 0.f, 1.f, 0.f, "Overdub", {"Off", "On"});
		paramQuantities[FN_ODUB]->description = "Mixes the input onto the loop you are hearing.\nFeedback is how much of the existing loop is kept.\n100 percent stacks. 0 percent replaces.\nRecord while a loop is playing captures a new take on the other slot instead.";
		configSwitch(FN_MULT, 0.f, 1.f, 0.f, "Append", {"Off", "On"});
		paramQuantities[FN_MULT]->description = "While this is on, each pass appends another copy of the loop mixed with the input.\nTurn Append off to stop. The audio already added stays.\nMultiply in the Playback menu repeats the buffer in place.";
		configSwitch(FN_INS, 0.f, 1.f, 0.f, "Insert", {"Off", "On"});
		configSwitch(FN_REV, 0.f, 1.f, 0.f, "Reverse", {"Off", "On"});
		// Kept so later param ids do not move. The cell and the behavior are gone.
		configButton(FN_UNDO, "Undo");
		paramQuantities[FN_UNDO]->description = "Removed. Buffer edits are in Rack's Edit menu.";
		configButton(FN_SWAP, "Swap");
		paramQuantities[FN_SWAP]->description = "Arms a switch to the other slot when the sounding loop wraps.\nPress SWAP again to cancel. The A and B tabs do the same.\nThe cell stays lit while the switch is waiting.";
		configButton(FN_LOAD, "Load");
		paramQuantities[FN_LOAD]->description = "Opens a WAV for the slot that is playing.\nA rising edge from CV-Map or MIDI-Map does the same. The button is momentary.";
		configButton(FN_CROP, "Crop");
		paramQuantities[FN_CROP]->description = "Crops the playing slot to the start and length region.\nA rising edge fires once, including when CV-Map holds the button.";
		configSwitch(MONITOR_PARAM, 0.f, 1.f, 0.f, "Listen", {"Off", "On"});
		lin(LEVEL_A, 1.f, "Level A", "%", 0.f, 100.f);
		lin(LEVEL_B, 1.f, "Level B", "%", 0.f, 100.f);
		configSwitch(FN_FREEZE, 0.f, 1.f, 0.f, "Freeze", {"Off", "On"});
		configButton(FN_CLEAR, "Clear");
		paramQuantities[FN_CLEAR]->description = "Clears the slot that is playing. A rising edge fires once.";
		configButton(FN_SLOT_A, "Slot A");
		paramQuantities[FN_SLOT_A]->description = "Selects slot A. While SWAP is waiting, this switches to A immediately. A rising edge fires once.";
		configButton(FN_SLOT_B, "Slot B");
		paramQuantities[FN_SLOT_B]->description = "Selects slot B. While SWAP is waiting, this switches to B immediately. A rising edge fires once.";
		configButton(FN_CLRALL, "Clear all");
		configButton(FN_2X, "2X");
		configButton(FN_HALF, "/2");
		configSwitch(FN_SYNC, 0.f, 1.f, 0.f, "Sync", {"Off", "On"});
		configSwitch(GRAIN_WINDOW, 0.f, 3.f, 0.f, "Window", {"Hann", "Gauss", "Tri", "Rect"});
		configSwitch(SLICE_MODE, 0.f, 1.f, 1.f, "Slice mode", {"Equal", "Transient"});
		paramQuantities[SLICE_MODE]->description = "Transient is the default.\nIt places slice boundaries on the strongest hits inside the start and length region,\nand raising Slices adds the next strongest hit.\nA steady tone with no hits falls back to equal slices.\nEqual always divides the region evenly.";
		paramQuantities[MONITOR_PARAM]->description = "Passes the input through to the output in all modes.";

		for (int i = 0; i < kCvCount; i++) {
			configParam(CV_ATTEN1 + i, -1.f, 1.f, 0.f, string::f("CV %d - Trim", i + 1), "%", 0.f, 100.f, 0.f);
			paramQuantities[CV_ATTEN1 + i]->description = "Scales a parameter target.\nPhasor, Velocity, Divide, and Multiply read the 0 to 10 V cable directly,\nso this knob does not change them.";
		}

		configInput(IN_L_INPUT, "Left");
		configInput(IN_R_INPUT, "Right");
		configInput(REC_GATE_INPUT, "REC gate");
		configInput(GATE_INPUT, "GATE");
		configInput(VEL_INPUT, "VEL");
		configInput(SYNC_INPUT, "Sync clock");
		configInput(VOCT_INPUT, "V/OCT");
		configInput(START_CV_INPUT, "START");
		configInput(LEN_CV_INPUT, "LEN");
		configInput(SLICE_CV_INPUT, "SLICE");
		configInput(REV_GATE_INPUT, "REV");
		configInput(CLEAR_GATE_INPUT, "CLEAR");
		configInput(PLAY_GATE_INPUT, "PLAY");
		configInput(DUB_GATE_INPUT, "DUB");
		configInput(SWAP_GATE_INPUT, "SWAP");
		configInput(MULT_GATE_INPUT, "2X");
		configInput(DIV_GATE_INPUT, "/2");
		configInput(CLRALL_GATE_INPUT, "CLR ALL");
		configInput(SPEED_CV_INPUT, "SPEED");
		configInput(POS_CV_INPUT, "POS");
		configInput(SCAN_CV_INPUT, "SCAN");
		configInput(SIZE_CV_INPUT, "SIZE");
		configInput(DENS_CV_INPUT, "DENS");
		configInput(SPRAY_CV_INPUT, "SPRAY");
		configInput(FREEZE_GATE_INPUT, "FREEZE");
		for (int i = 0; i < kCvCount; i++) {
			configInput(CV1_INPUT + i, string::f("CV %d", i + 1));
			inputInfos[CV1_INPUT + i]->description = "Unassigned";
		}
		configOutput(OUT_L_OUTPUT, "Left");
		configOutput(OUT_R_OUTPUT, "Right");
		configOutput(TRIG_OUTPUT, "End of cycle (loop wrap / one-shot end)");

		personality = 0;
		freezeOn = 0;
		scanHeld = 1.f;
		tab = 0;
		shownTab = -1;
		sumMono = false;
		zoneCount = 0;
		gateStopsAtEnd = false;
		multiplyRatio = 2;
		divideRatio = 2;
		afterRecord = 0;
		bgRecord = 0;
		dynReleaseMs = 400;
		requestClear = 0;
		autoSwapQuant = 0;
		requestCrop = 0;
		clearZones();
		cvAssign[0] = PLAY_SPEED;
		cvAssign[1] = PLAY_START;
		cvAssign[2] = PLAY_LENGTH;
		cropFlash = 0;
		cropThresholdDb = -60.f;
		monitorMix = 0.f;
		fitLength.store(0);
		fitMode.store(0);
		beatLen[0].store(0);
		beatLen[1].store(0);
		jsonAudio = 0;
		loadedPath[0].clear();
		loadedPath[1].clear();
		bankPick.store(0);
		loadPulse.store(0);
		loadOn = 0;
		cropOn = 0;
		clearOn = 0;
		slotOn[0] = 0;
		slotOn[1] = 0;
		playheadNorm.store(-1.f);
		playheadBuffer.store(0);
		for (int c = 0; c < kSamplerVoices; c++)
			playheadCh[c].store(-1.f);
		resetTransport();
		for (int c = 0; c < kSamplerVoices; c++) {
			voices[c].reset();
			voices[c].rng = 0xA341316Cu ^ (uint32_t)(c * 0x9E3779B9u);
			if (voices[c].rng == 0)
				voices[c].rng = 1;
		}
		onsetThread = std::thread([this]() { onsetMain(); });
	}

	void resetTransport() {
		recOn = 0;
		playOn = 0;
		recBuffer = 0;
		recAway = 0;
		recArm = 0;
		odubArm = 0;
		odubLive = 0;
		loopBeat = 0;
		pongSign = 1;
		transportSign = 1;
		punchIn = 0;
		punchOutLeft = 0;
		recGain = 0.f;
		recFadeOut = 0;
		recStepped = 0;
		odubGain = 0.f;
		odubFadeOut = 0;
		seamLeft = 0;
		seamTotal = 32;
		seamLen = 0;
		seamBuffer = 0;
		lastWinOrigin = -1;
		lastWinLen = -1;
		for (int c = 0; c < kSamplerVoices; c++) {
			loopDeclick[c] = 0;
			loopDeclickN[c] = 0;
			loopDeclickL[c] = 0.f;
			loopDeclickR[c] = 0.f;
			loopHeard[c] = 0;
		}
		lastSlice = -1;
		voctSliceMode = 0;
		sliceRoot = 0;
		shownSlice = -1;
		lastEngine = -1;
		lastPlayMode = -1;
		armSeek = 0;
		odubOn = 0;
		odubHold = 0;
		multOn = 0;
		insOn = 0;
		swapOn = 0;
		swapArmed = 0;
		heardWrap = 0;
		swapPrevValid = 0;
		swapPrevPos = 0.0;
		swapLeft = 0;
		swapTotal = 0;
		swapBuffer = 0;
		swapLen = 0;
		swapEngine = 0;
		loopClock = 0.0;
		baseLen = 0;
		multPos = 0;
		insertAt = 0;
		insertBase = 0;
		insertAdded = 0;
		trigLeft = 0;
		requestDivide = 0;
		requestMultiply = 0;
		bufferEdit = 0;
		dynamicLive = 0;
		silenceRun = 0;
		lastSync = 0.f;
		clockTimer = 0;
		clockPeriod = 0;
		beatCount = 0;
		for (int i = 0; i < 4; i++)
			clockAvg[i] = 0;
		clockAvgN = 0;
		clockAvgPos = 0;
		tempoSpb = 0.0;
		tempoLive = 0;
		syncPrime = 0;
		syncBeat = 0;
		syncFrac = 0.0;
		fitMul = 1.0;
		fitAvgSeen = -1.0;
		fitSlewLeft = 0;
		recBeatEdges = 0;
		recBeatSync = 0;
		recTrackBeats = 0;
		for (int c = 0; c < kSamplerVoices; c++) {
			fitCorrect[c] = 0.0;
			fitCorrectLeft[c] = 0;
			fitCorrectSpan[c] = 0;
		}
		recClosing = 0;
		recLatched = 0;
		sampleRateHeld = 48000;
		inGain = 1.f;
		inGainKnob = 0.f;
		inGainValid = 0;
		envAtkP = -1.f;
		envRelP = -1.f;
		envRate = 0;
		envAtkN = 1;
		envRelN = 1;
		fadeKnob = -1.f;
		fadeRate = 0;
		fadeFramesHeld = 1;
		winCacheLen = -1;
		winCacheBuf = -1;
		winCacheOrigin = 0;
		winCacheWin = 0;
		winCacheEdit = -1;
		winCacheGen = 0;
		winCacheStart = -1.f;
		winCacheLength = -1.f;
		winCacheSlice = -1.f;
		winCacheSlices = -1.f;
		winCacheMode = -1.f;
		winCacheCv = -1.f;
		store.active = 0;
		prePos = 0;
		for (int c = 0; c < kSamplerVoices; c++) {
			swapPhase[c] = 0.0;
			seamPhase[c] = 0.0;
			glideRate[c] = 1.f;
			glidePitch[c] = 1.f;
			endHold[c] = 0;
		}
		lastEngine = -1;
		lastPlayMode = -1;
		heardGen = 0;
		heardFlatten = 0;
		armSeek = 0;
		statusCode.store(0);
		for (int i = 0; i < kCvCount; i++)
			cvHigh[i] = 0;
		for (int i = 0; i < 960; i++) {
			preL[i] = 0.f;
			preR[i] = 0.f;
		}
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

	void setPathChars(int buffer, const std::string& src) {
		if (buffer < 0 || buffer > 1)
			return;
		size_t n = src.size();
		if (n > 511)
			n = 511;
		if (n)
			std::memcpy(pathChars[buffer], src.data(), n);
		pathChars[buffer][n] = 0;
		loadedPath[buffer] = src;
	}

	void applyPathClears() {
		int bits = pathClearBits.exchange(0);
		for (int b = 0; b < 2; b++) {
			if (!(bits & (1 << b)))
				continue;
			loadedPath[b].clear();
			pathChars[b][0] = 0;
		}
	}

	void dropHistSlot(HistSlot& slot) {
		for (int b = 0; b < 2; b++) {
			store.dropHeld(slot.before[b]);
			store.dropHeld(slot.after[b]);
		}
	}

	// Claims a slot and retains the buffers the edit is about to change.
	// Atomic refcounts only. No allocation and no lock.
	int historyOpen(int buffer, int kind, const char* label) {
		if (histSuppress.load())
			return -1;
		int slot = -1;
		for (int i = 0; i < kSamplerHistSlots; i++) {
			int expected = 0;
			if (hist[i].state.compare_exchange_strong(expected, 1)) {
				slot = i;
				break;
			}
		}
		if (slot < 0) {
			for (int i = 0; i < kSamplerHistSlots; i++) {
				int expected = 2;
				if (!hist[i].state.compare_exchange_strong(expected, 4))
					continue;
				dropHistSlot(hist[i]);
				hist[i].state.store(0);
				int again = 0;
				if (hist[i].state.compare_exchange_strong(again, 1)) {
					slot = i;
					break;
				}
			}
		}
		if (slot < 0)
			return -1;
		HistSlot& s = hist[slot];
		s.kind = kind;
		s.buffer = buffer;
		s.cleared = 0;
		s.rangeLo = -1;
		s.rangeHi = -1;
		s.oldFrames = 0;
		s.newFrames = 0;
		s.cropStart = 0;
		s.cropKeep = 0;
		s.cropFade = 0;
		if (kind == kHistClear) {
			s.buffer = -1;
			s.touch = 3;
		}
		else if (buffer < 0)
			s.touch = 0;
		else
			s.touch = 1 << buffer;
		s.activeBefore = store.active;
		s.activeAfter = store.active;
		std::snprintf(s.label, sizeof s.label, "%s", label ? label : "XFX Sampler edit");
		for (int b = 0; b < 2; b++) {
			s.before[b] = SamplerTable();
			s.after[b] = SamplerTable();
			if (s.touch & (1 << b)) {
				store.holdBuffer(s.before[b], s.originBefore[b], s.mapBefore[b], b);
				s.oldFrames = s.before[b].frames;
			}
		}
		if (kind == kHistClear) {
			s.oldFrames = s.before[0].frames;
			s.newFrames = s.before[1].frames;
		}
		return slot;
	}

	void noteEditFrame(int slot, int frame) {
		if (slot < 0 || slot >= kSamplerHistSlots || frame < 0)
			return;
		if (hist[slot].state.load() != 1)
			return;
		HistSlot& s = hist[slot];
		if (s.rangeLo < 0 || frame < s.rangeLo)
			s.rangeLo = frame;
		if (frame > s.rangeHi)
			s.rangeHi = frame;
	}

	void historyClose(int slot) {
		if (slot < 0 || slot >= kSamplerHistSlots)
			return;
		if (hist[slot].state.load() != 1)
			return;
		HistSlot& s = hist[slot];
		s.activeAfter = store.active;
		if (s.kind != kHistClear && s.buffer >= 0 && s.buffer <= 1)
			s.newFrames = store.length(s.buffer);
		for (int b = 0; b < 2; b++) {
			if (s.touch & (1 << b))
				store.holdBuffer(s.after[b], s.originAfter[b], s.mapAfter[b], b);
		}
		s.state.store(2);
	}

	void historyAbort(int slot) {
		if (slot < 0 || slot >= kSamplerHistSlots)
			return;
		if (hist[slot].state.load() != 1)
			return;
		dropHistSlot(hist[slot]);
		hist[slot].state.store(0);
	}

	void abortOpenEdits() {
		historyAbort(recHist);
		historyAbort(odubHist);
		historyAbort(multHist);
		historyAbort(insHist);
		recHist = odubHist = multHist = insHist = -1;
	}

	void detachAction(SamplerEditAction* action) {
		if (!action)
			return;
		for (size_t i = 0; i < liveHist.size(); i++) {
			if (liveHist[i] != action)
				continue;
			if (histBytes >= action->charged)
				histBytes -= action->charged;
			else
				histBytes = 0;
			action->charged = 0;
			liveHist.erase(liveHist.begin() + (long)i);
			break;
		}
		action->owner = NULL;
	}

	void accountAction(SamplerEditAction* action) {
		if (!action)
			return;
		action->owner = this;
		action->charged = (size_t)action->pcmBytes();
		liveHist.push_back(action);
		histBytes += action->charged;
		while (histBytes > kSamplerHistCap) {
			SamplerEditAction* old = NULL;
			for (size_t i = 0; i < liveHist.size(); i++) {
				if (liveHist[i] != action && liveHist[i]->restorable && liveHist[i]->pcmBytes() > 0) {
					old = liveHist[i];
					break;
				}
			}
			if (!old)
				break;
			size_t n = old->charged;
			old->strip();
			if (histBytes >= n)
				histBytes -= n;
			else
				histBytes = 0;
			old->charged = 0;
		}
	}

	void publishAction(SamplerEditAction* action) {
		if (!action)
			return;
		accountAction(action);
		if (APP && APP->history && id >= 0)
			APP->history->push(action);
		else
			parked.push_back(action);
	}

	// UI thread. Copies only the span the edit changed, then pushes a Rack action.
	void drainHistory() {
		applyPathClears();
		for (int i = 0; i < kSamplerHistSlots; i++) {
			int expected = 2;
			if (!hist[i].state.compare_exchange_strong(expected, 3))
				continue;
			HistSlot& s = hist[i];
			int b = s.buffer;
			SamplerEditAction* action = new SamplerEditAction;
			action->name = s.label;
			action->moduleId = id;
			action->kind = s.kind;
			action->buffer = b;
			action->activeBefore = s.activeBefore;
			action->activeAfter = s.activeAfter;
			action->oldLen = s.oldFrames;
			action->newLen = s.newFrames;
			action->rangeLo = s.rangeLo;
			action->rangeHi = s.rangeHi;
			action->cleared = s.cleared;
			action->cropStart = s.cropStart;
			action->cropKeep = s.cropKeep;
			action->cropFade = s.cropFade;
			action->playStart = s.playStart;
			action->playLength = s.playLength;
			bool keep = true;
			if (s.kind == kHistClear) {
				samplerEncodeSpan(store, s.before[0], s.originBefore[0], s.mapBefore[0], 0, s.oldFrames, action->beforePcm);
				samplerEncodeSpan(store, s.before[1], s.originBefore[1], s.mapBefore[1], 0, s.newFrames, action->afterPcm);
				keep = s.oldFrames > 0 || s.newFrames > 0;
			}
			else if (s.kind == kHistSwap)
				keep = s.activeBefore != s.activeAfter;
			else if (b >= 0 && b <= 1 && (s.touch & (1 << b))) {
				if (s.kind == kHistCrop || s.kind == kHistDivide) {
					int headEnd = s.cropStart + s.cropFade;
					int tailStart = s.cropStart + s.cropKeep - s.cropFade;
					if (headEnd < 0)
						headEnd = 0;
					if (tailStart < headEnd)
						tailStart = headEnd;
					samplerEncodeSpan(store, s.before[b], s.originBefore[b], s.mapBefore[b], 0, headEnd, action->cropHead);
					samplerEncodeSpan(store, s.before[b], s.originBefore[b], s.mapBefore[b], tailStart, s.oldFrames, action->cropTail);
					keep = action->cropHead.frames + action->cropTail.frames > 0;
				}
				else if (s.kind == kHistLoad) {
					samplerEncodeSpan(store, s.before[b], s.originBefore[b], s.mapBefore[b], 0, s.oldFrames, action->beforePcm);
					samplerEncodeSpan(store, s.after[b], s.originAfter[b], s.mapAfter[b], 0, s.newFrames, action->afterPcm);
					action->loadPath = pathChars[b];
					keep = true;
				}
				else if (s.kind == kHistMultiply) {
					samplerEncodeSpan(store, s.after[b], s.originAfter[b], s.mapAfter[b], s.oldFrames, s.newFrames, action->afterPcm);
					keep = s.newFrames > s.oldFrames;
				}
				else if (s.kind == kHistInsert) {
					int added = s.newFrames - s.oldFrames;
					if (added < 0)
						added = 0;
					samplerEncodeSpan(store, s.after[b], s.originAfter[b], s.mapAfter[b], s.rangeLo, s.rangeLo + added, action->afterPcm);
					keep = added > 0;
				}
				else if (s.cleared) {
					samplerEncodeSpan(store, s.before[b], s.originBefore[b], s.mapBefore[b], 0, s.oldFrames, action->beforePcm);
					samplerEncodeSpan(store, s.after[b], s.originAfter[b], s.mapAfter[b], 0, s.newFrames, action->afterPcm);
					keep = s.oldFrames != s.newFrames || action->beforePcm.lr != action->afterPcm.lr;
				}
				else if (s.rangeLo >= 0 && s.rangeHi >= s.rangeLo) {
					int end = s.rangeHi + 1;
					samplerEncodeSpan(store, s.before[b], s.originBefore[b], s.mapBefore[b], s.rangeLo, end, action->beforePcm);
					samplerEncodeSpan(store, s.after[b], s.originAfter[b], s.mapAfter[b], s.rangeLo, end, action->afterPcm);
					keep = action->beforePcm.lr != action->afterPcm.lr || s.oldFrames != s.newFrames;
				}
				else
					keep = false;
			}
			else
				keep = false;
			dropHistSlot(s);
			s.state.store(0);
			if (!keep) {
				delete action;
				continue;
			}
			publishAction(action);
		}
	}

	SamplerEditAction* takeParked() {
		if (parked.empty())
			return 0;
		SamplerEditAction* action = parked.front();
		parked.erase(parked.begin());
		return action;
	}

	int parkedCount() {
		return (int)parked.size();
	}

	void queueQuietTake(int buffer, SamplerTake* take) {
		if (buffer < 0 || buffer > 1 || !take) {
			samplerReleaseTake(take);
			return;
		}
		quietLoadBits.fetch_or(1 << buffer);
		userLoadBits.fetch_and(~(1 << buffer));
		SamplerTake* old = store.loadSlot[buffer].exchange(take);
		if (old)
			samplerReleaseTake(old);
	}

	void queueQuietSamples(int buffer, const std::vector<float>& left, const std::vector<float>& right) {
		SamplerTake* take = samplerTakeFromFrames(buffer, left, right);
		if (take)
			queueQuietTake(buffer, take);
	}

	void onReset(const ResetEvent& e) override {
		bool hadAudio = store.length(0) > 0 || store.length(1) > 0;
		abortOpenEdits();
		int slot = -1;
		if (hadAudio)
			slot = historyOpen(-1, kHistClear, "XFX Sampler clear");
		if (APP && APP->engine)
			Module::onReset(e);
		tab = 0;
		sumMono = false;
		multiplyRatio = 2;
		divideRatio = 2;
		afterRecord = 0;
		voctSliceMode = 0;
		sliceRoot = 0;
		shownSlice = -1;
		bgRecord = 0;
		dynReleaseMs = 400;
		requestClear = 0;
		autoSwapQuant = 0;
		zoneCount = 0;
		gateStopsAtEnd = false;
		clearZones();
		cvAssign[0] = PLAY_SPEED;
		cvAssign[1] = PLAY_START;
		cvAssign[2] = PLAY_LENGTH;
		cropFlash = 0;
		cropThresholdDb = -60.f;
		fitLength.store(0);
		fitMode.store(0);
		beatLen[0].store(0);
		beatLen[1].store(0);
		store.clear(0);
		store.clear(1);
		resetTransport();
		for (int c = 0; c < kSamplerVoices; c++)
			voices[c].reset();
		for (int i = 0; i < 8; i++)
			setLatch(FN_REC + i, 0.f);
		disarmRecording();
		if (slot >= 0)
			historyClose(slot);
	}

	json_t* dataToJson() override {
		applyPathClears();
		json_t* root = json_object();
		json_object_set_new(root, "version", json_integer(2));
		json_object_set_new(root, "bufferFullScaleVolts", json_integer(10));
		json_object_set_new(root, "tab", json_integer(tab));
		json_object_set_new(root, "voctMode", json_integer(voctSliceMode));
		json_object_set_new(root, "sliceRoot", json_integer(sliceRoot));
		json_object_set_new(root, "sumMono", json_boolean(sumMono));
		json_object_set_new(root, "cropDb", json_real(cropThresholdDb));
		json_object_set_new(root, "gateStopsAtEnd", json_boolean(gateStopsAtEnd));
		json_object_set_new(root, "interp", json_integer(interp));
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
		for (int i = 0; i < kCvCount; i++)
			json_array_append_new(c, json_integer(cvAssign[i]));
		json_object_set_new(root, "cvAssign", c);
		int rate = sampleRateHeld > 0 ? sampleRateHeld : 48000;
		json_t* audio = json_array();
		for (int b = 0; b < 2; b++) {
			json_t* one = samplerBufferToJson(store, b, rate);
			if (!loadedPath[b].empty())
				json_object_set_new(one, "path", json_string(loadedPath[b].c_str()));
			json_object_set_new(one, "beats", json_integer(beatLen[b].load()));
			json_array_append_new(audio, one);
		}
		json_object_set_new(root, "audio", audio);
		json_object_set_new(root, "active", json_integer(store.active));
		json_object_set_new(root, "rev", json_integer(params[FN_REV].getValue() > 0.5f ? 1 : 0));
		json_object_set_new(root, "fitLength", json_integer(fitLength.load()));
		json_object_set_new(root, "fitMode", json_integer(fitMode.load()));
		json_object_set_new(root, "multiplyRatio", json_integer(multiplyRatio));
		json_object_set_new(root, "divideRatio", json_integer(divideRatio));
		json_object_set_new(root, "afterRecord", json_integer(afterRecord));
		json_object_set_new(root, "bgRecord", json_integer(bgRecord));
		json_object_set_new(root, "dynReleaseMs", json_integer(dynReleaseMs));
		if (tempoLive && tempoSpb > 1.0)
			json_object_set_new(root, "syncSpb", json_real(tempoSpb));
		json_t* edits = json_array();
		for (int b = 0; b < 2; b++) {
			int add[63];
			int rem[63];
			int remN = 0;
			int addN = readSliceEdit(b, add, rem, remN);
			json_t* one = json_object();
			json_t* ja = json_array();
			json_t* jr = json_array();
			for (int i = 0; i < addN; i++)
				json_array_append_new(ja, json_integer(add[i]));
			for (int i = 0; i < remN; i++)
				json_array_append_new(jr, json_integer(rem[i]));
			json_object_set_new(one, "add", ja);
			json_object_set_new(one, "remove", jr);
			json_object_set_new(one, "base", json_integer(sliceBase[b]));
			json_array_append_new(edits, one);
		}
		json_object_set_new(root, "sliceEdit", edits);
		return root;
	}

	// Nearest of 1, 2, 4, 8, 16, 32, and 64. Distance is logarithmic, and a
	// tie keeps the longer count.
	int nearestFitBeats(double beats) const {
		static const int choices[] = {1, 2, 4, 8, 16, 32, 64};
		if (!(beats > 0.0))
			return 1;
		int best = 1;
		double bestD = 1e300;
		for (int i = 0; i < 7; i++) {
			double d = std::fabs(std::log(beats) - std::log((double)choices[i]));
			if (d <= bestD) {
				bestD = d;
				best = choices[i];
			}
		}
		return best;
	}

	int resolvedBeats(int buffer, int length, double spb) const {
		if (buffer < 0 || buffer > 1)
			return 0;
		// Fit length is the beat count of the start-to-end region. A beat
		// count stored on the take does not replace it.
		int choice = fitLength.load();
		if (choice == 0)
			return 0;
		if (choice < 0) {
			if (!(spb > 1.0) || length < 2)
				return 0;
			return nearestFitBeats((double)length / spb);
		}
		if (choice > 8192)
			choice = 8192;
		return choice;
	}

	// Knob plus CV, clamped. End is start plus length as a fraction of what
	// remains, the same fraction the yellow markers draw.
	void regionNorms(float& start, float& end) {
		float startKnob = params[PLAY_START].getValue() + cvOffset(PLAY_START, 1.f);
		float lenKnob = params[PLAY_LENGTH].getValue() + cvOffset(PLAY_LENGTH, 1.f);
		if (startKnob < 0.f)
			startKnob = 0.f;
		if (startKnob > 1.f)
			startKnob = 1.f;
		if (lenKnob < 0.f)
			lenKnob = 0.f;
		if (lenKnob > 1.f)
			lenKnob = 1.f;
		start = startKnob;
		end = startKnob + lenKnob * (1.f - startKnob);
		if (end < start)
			end = start;
		if (end > 1.f)
			end = 1.f;
	}

	// A length of zero used to snap the window back to the whole buffer.
	// That jump is the dropout at the bottom of a length sweep. The shortest
	// loop the reader can play is two samples, still sitting on Start.
	void clampTinyWindow(int len, int& origin, int& win) {
		if (win >= 2)
			return;
		if (len < 2) {
			origin = 0;
			win = len;
			return;
		}
		win = 2;
		if (origin > len - 2)
			origin = len - 2;
		if (origin < 0)
			origin = 0;
	}

	void playbackWindow(int len, int& origin, int& win) {
		float startKnob = 0.f;
		float endKnob = 1.f;
		regionNorms(startKnob, endKnob);
		origin = (int)std::floor((double)startKnob * (double)len + 0.5);
		int endFrame = (int)std::floor((double)endKnob * (double)len + 0.5);
		if (origin < 0)
			origin = 0;
		if (origin > len)
			origin = len;
		if (endFrame < origin)
			endFrame = origin;
		if (endFrame > len)
			endFrame = len;
		win = endFrame - origin;
		clampTinyWindow(len, origin, win);
		int sliceCount = autoSliceCount(store.active);
		if ((sliceCount > 1 || hasSliceEdits(store.active)) && win >= 2) {
			int bounds[65];
			int n = sliceBounds(store.active, origin, win, sliceCount, bounds, 65);
			if (n < 1)
				n = 1;
			int sliceIndex = sliceIndexNow(n);
			if (sliceIndex < 0)
				sliceIndex = 0;
			if (sliceIndex >= n)
				sliceIndex = n - 1;
			origin = bounds[sliceIndex];
			win = bounds[sliceIndex + 1] - bounds[sliceIndex];
			if (win < 2)
				win = 2;
		}
	}

	// bounds[0..n] are slice edges in buffer frames. Equal mode splits the
	// window evenly. Transient mode uses the strongest stored onsets inside it.
	int sliceBounds(int buffer, int origin, int win, int sliceCount, int* bounds, int cap, bool edits = true) {
		if (!bounds || cap < 2)
			return 0;
		if (sliceCount < 1)
			sliceCount = 1;
		if (sliceCount > 64)
			sliceCount = 64;
		bounds[0] = origin;
		bounds[1] = origin + win;
		if (win < 2)
			return 1;
		if (sliceCount <= 1 && !hasSliceEdits(buffer))
			return 1;
		int transient = params[SLICE_MODE].getValue() > 0.5f ? 1 : 0;
		if (sliceCount <= 1)
			transient = 0;
		if (!transient) {
			if (win < sliceCount)
				return 1;
			int sliceLen = win / sliceCount;
			if (sliceLen < 2)
				sliceLen = 2;
			for (int i = 0; i <= sliceCount && i < cap; i++)
				bounds[i] = origin + i * sliceLen;
			if (!edits)
				return sliceCount;
			return applySliceEdits(buffer, origin, win, bounds, sliceCount, cap);
		}
		int picked[63];
		int n = 0;
		int frames[63];
		int count = readOnsets(buffer, frames, 63);
		int want = sliceCount - 1;
		if (want > 63)
			want = 63;
		for (int i = 0; i < count && n < want; i++) {
			int f = frames[i];
			if (f > origin && f < origin + win)
				picked[n++] = f;
		}
		for (int i = 1; i < n; i++) {
			int v = picked[i];
			int j = i;
			while (j > 0 && picked[j - 1] > v) {
				picked[j] = picked[j - 1];
				j--;
			}
			picked[j] = v;
		}
		if (n < 1) {
			// No onset landed in the window. Keep Slices working with equal divisions.
			if (win < sliceCount)
				return 1;
			int sliceLen = win / sliceCount;
			if (sliceLen < 2)
				sliceLen = 2;
			for (int i = 0; i <= sliceCount && i < cap; i++)
				bounds[i] = origin + i * sliceLen;
			if (sliceCount < cap)
				bounds[sliceCount] = origin + win;
			if (!edits)
				return sliceCount;
			return applySliceEdits(buffer, origin, win, bounds, sliceCount, cap);
		}
		for (int i = 0; i < n && i + 2 < cap; i++)
			bounds[i + 1] = picked[i];
		bounds[n + 1] = origin + win;
		if (!edits)
			return n + 1;
		return applySliceEdits(buffer, origin, win, bounds, n + 1, cap);
	}

	int sliceRegion(int buffer, int& origin, int& win) {
		int len = store.length(buffer);
		origin = 0;
		win = len;
		if (len < 2)
			return len;
		float start = 0.f;
		float end = 1.f;
		regionNorms(start, end);
		origin = (int)std::floor((double)start * (double)len + 0.5);
		int endFrame = (int)std::floor((double)end * (double)len + 0.5);
		win = endFrame - origin;
		clampTinyWindow(len, origin, win);
		return len;
	}

	int currentSliceBounds(int buffer, int* bounds, int cap) {
		int origin = 0;
		int win = 0;
		int len = sliceRegion(buffer, origin, win);
		if (len < 2)
			return 0;
		return sliceBounds(buffer, origin, win, autoSliceCount(buffer), bounds, cap, true);
	}

	// Store the visible internal boundaries as custom slices. SLICES stays put.
	void publishCustomBounds(int buffer, const int* bounds, int n) {
		if (buffer < 0 || buffer > 1 || !bounds || n < 2)
			return;
		int origin = 0;
		int win = 0;
		sliceRegion(buffer, origin, win);
		int autoBounds[65];
		int autoN = sliceBounds(buffer, origin, win, autoSliceCount(buffer), autoBounds, 65, false);
		int rem[63];
		int remN = 0;
		for (int i = 1; i < autoN && remN < 63; i++)
			rem[remN++] = autoBounds[i];
		int add[63];
		int addN = 0;
		for (int i = 1; i < n && addN < 63; i++)
			add[addN++] = bounds[i];
		if (!hasSliceEdits(buffer))
			sliceBase[buffer] = autoSliceCount(buffer);
		publishSliceEdit(buffer, add, addN, rem, remN);
	}

	bool moveSliceMarker(int buffer, int marker, int frame) {
		int bounds[65];
		int n = currentSliceBounds(buffer, bounds, 65);
		if (marker < 1 || marker >= n)
			return false;
		int gap = 8;
		int lo = bounds[marker - 1] + gap;
		int hi = bounds[marker + 1] - gap;
		if (hi < lo)
			return false;
		if (frame < lo)
			frame = lo;
		if (frame > hi)
			frame = hi;
		bounds[marker] = frame;
		publishCustomBounds(buffer, bounds, n);
		return true;
	}

	bool hasSliceEdits(int buffer) {
		if (buffer < 0 || buffer > 1)
			return false;
		SliceEditSnap& snap = sliceEdit[buffer];
		unsigned a = snap.seq.load(std::memory_order_acquire);
		if (a & 1u)
			return snap.addN > 0 || snap.remN > 0;
		return snap.addN > 0 || snap.remN > 0;
	}

	void publishSliceEdit(int buffer, const int* add, int addN, const int* rem, int remN) {
		if (buffer < 0 || buffer > 1)
			return;
		if (addN < 0)
			addN = 0;
		if (addN > 63)
			addN = 63;
		if (remN < 0)
			remN = 0;
		if (remN > 63)
			remN = 63;
		SliceEditSnap& snap = sliceEdit[buffer];
		snap.seq.fetch_add(1, std::memory_order_acq_rel);
		snap.addN = addN;
		snap.remN = remN;
		for (int i = 0; i < addN; i++)
			snap.add[i] = add[i];
		for (int i = 0; i < remN; i++)
			snap.rem[i] = rem[i];
		snap.seq.fetch_add(1, std::memory_order_release);
	}

	void clearSliceEdits(int buffer) {
		publishSliceEdit(buffer, NULL, 0, NULL, 0);
	}

	int readSliceEdit(int buffer, int* add, int* rem, int& remN) {
		remN = 0;
		if (buffer < 0 || buffer > 1)
			return 0;
		SliceEditSnap& snap = sliceEdit[buffer];
		for (int attempt = 0; attempt < 4; attempt++) {
			unsigned a = snap.seq.load(std::memory_order_acquire);
			if (a & 1u)
				continue;
			int addN = snap.addN;
			int nrem = snap.remN;
			if (addN > 63)
				addN = 63;
			if (nrem > 63)
				nrem = 63;
			for (int i = 0; i < addN; i++)
				add[i] = snap.add[i];
			for (int i = 0; i < nrem; i++)
				rem[i] = snap.rem[i];
			unsigned b = snap.seq.load(std::memory_order_acquire);
			if (a == b) {
				remN = nrem;
				return addN;
			}
		}
		return 0;
	}

	int applySliceEdits(int buffer, int origin, int win, int* bounds, int count, int cap) {
		int add[63];
		int rem[63];
		int remN = 0;
		int addN = readSliceEdit(buffer, add, rem, remN);
		if (addN < 1 && remN < 1)
			return count;
		int edge[65];
		int n = 0;
		int near = win / 100;
		if (near < 8)
			near = 8;
		for (int i = 0; i <= count && i < 65; i++)
			edge[n++] = bounds[i];
		for (int i = 1; i < n - 1; ) {
			bool drop = false;
			for (int r = 0; r < remN; r++) {
				if (std::abs(edge[i] - rem[r]) <= near)
					drop = true;
			}
			if (!drop) {
				i++;
				continue;
			}
			for (int k = i; k < n - 1; k++)
				edge[k] = edge[k + 1];
			n--;
		}
		for (int a = 0; a < addN; a++) {
			int f = add[a];
			if (f <= origin || f >= origin + win)
				continue;
			bool have = false;
			for (int i = 0; i < n; i++) {
				if (std::abs(edge[i] - f) <= 1)
					have = true;
			}
			if (have || n >= 65)
				continue;
			edge[n++] = f;
		}
		for (int i = 1; i < n; i++) {
			int v = edge[i];
			int j = i;
			while (j > 0 && edge[j - 1] > v) {
				edge[j] = edge[j - 1];
				j--;
			}
			edge[j] = v;
		}
		if (n > cap)
			n = cap;
		for (int i = 0; i < n; i++)
			bounds[i] = edge[i];
		return n - 1;
	}

	void addSliceAt(int buffer, int frame) {
		int add[63];
		int rem[63];
		int remN = 0;
		int addN = readSliceEdit(buffer, add, rem, remN);
		if (addN >= 63)
			return;
		if (buffer < 0 || buffer > 1)
			return;
		if (addN == 0 && remN == 0)
			sliceBase[buffer] = autoSliceCount(buffer);
		add[addN++] = frame;
		publishSliceEdit(buffer, add, addN, rem, remN);
		syncSliceCountParam(buffer);
	}

	// Keep SLICES equal to the effective slice count after a manual edit.
	// The guard stops that param write from clearing the custom slices.
	void syncSliceCountParam(int buffer) {
		if (buffer != store.active)
			return;
		int len = store.length(buffer);
		if (len < 2)
			return;
		float start = 0.f;
		float end = 1.f;
		regionNorms(start, end);
		int origin = (int)std::floor((double)start * (double)len + 0.5);
		int endFrame = (int)std::floor((double)end * (double)len + 0.5);
		int win = endFrame - origin;
		clampTinyWindow(len, origin, win);
		int sliceCount = sliceBase[buffer] < 1 ? 1 : sliceBase[buffer];
		int n = sliceCount;
		if (hasSliceEdits(buffer)) {
			int bounds[65];
			n = sliceBounds(buffer, origin, win, sliceCount, bounds, 65);
		}
		if (n < 1)
			n = 1;
		if (n > 63)
			n = 63;
		params[PLAY_SLICES].setValue((float)n);
		lastSliceParam = n;
	}

	int autoSliceCount(int buffer) {
		int param = (int)(params[PLAY_SLICES].getValue() + 0.5f);
		if (param < 1)
			param = 1;
		if (buffer >= 0 && buffer <= 1 && hasSliceEdits(buffer) && sliceBase[buffer] >= 1)
			return sliceBase[buffer];
		return param;
	}

	int effectiveSliceCount(int buffer) {
		int count = autoSliceCount(buffer);
		if (hasSliceEdits(buffer)) {
			int param = (int)(params[PLAY_SLICES].getValue() + 0.5f);
			if (param > count)
				count = param;
		}
		if (count < 1)
			count = 1;
		return count;
	}

	void watchSliceParam() {
		int now = (int)(params[PLAY_SLICES].getValue() + 0.5f);
		if (lastSliceParam < 0) {
			lastSliceParam = now;
			if (!hasSliceEdits(store.active))
				sliceBase[store.active] = now < 1 ? 1 : now;
			return;
		}
		if (now != lastSliceParam) {
			clearSliceEdits(store.active);
			sliceBase[store.active] = now < 1 ? 1 : now;
			lastSliceParam = now;
		}
	}

	void removeNearestSlice(int buffer, int frame, int origin, int win, int sliceCount) {
		int add0[63];
		int rem0[63];
		int remN0 = 0;
		int addN0 = readSliceEdit(buffer, add0, rem0, remN0);
		if (buffer < 0 || buffer > 1)
			return;
		if (addN0 == 0 && remN0 == 0)
			sliceBase[buffer] = autoSliceCount(buffer);
		int bounds[65];
		int n = sliceBounds(buffer, origin, win, autoSliceCount(buffer), bounds, 65);
		if (n < 2)
			return;
		(void)sliceCount;
		int best = 1;
		int bestD = std::abs(bounds[1] - frame);
		for (int i = 2; i < n; i++) {
			int d = std::abs(bounds[i] - frame);
			if (d < bestD) {
				bestD = d;
				best = i;
			}
		}
		int target = bounds[best];
		int add[63];
		int rem[63];
		int remN = 0;
		int addN = readSliceEdit(buffer, add, rem, remN);
		for (int i = 0; i < addN; i++) {
			if (add[i] == target) {
				for (int k = i; k < addN - 1; k++)
					add[k] = add[k + 1];
				addN--;
				publishSliceEdit(buffer, add, addN, rem, remN);
				syncSliceCountParam(buffer);
				return;
			}
		}
		if (remN < 63)
			rem[remN++] = target;
		publishSliceEdit(buffer, add, addN, rem, remN);
		syncSliceCountParam(buffer);
	}

	int readOnsets(int buffer, int* frames, int cap) {
		if (buffer < 0 || buffer > 1 || !frames || cap < 1)
			return 0;
		OnsetSnap& snap = onsetSnap[buffer];
		for (int attempt = 0; attempt < 4; attempt++) {
			unsigned a = snap.seq.load(std::memory_order_acquire);
			if (a & 1u)
				continue;
			int count = snap.count;
			if (count > cap)
				count = cap;
			if (count > 63)
				count = 63;
			for (int i = 0; i < count; i++)
				frames[i] = snap.frame[i];
			unsigned b = snap.seq.load(std::memory_order_acquire);
			if (a == b)
				return count;
		}
		return 0;
	}

	void markOnsetsDirty(int buffer) {
		if (buffer >= 0 && buffer <= 1)
			onsetDirty[buffer].store(1, std::memory_order_release);
	}

	// Worker only. Scans the slot and publishes the strongest onsets.
	void rebuildOnsets(int buffer) {
		if (buffer < 0 || buffer > 1)
			return;
		int len = store.length(buffer);
		unsigned gen = store.gen[buffer].load();
		int rate = sampleRateHeld > 0 ? sampleRateHeld : 48000;
		int hop = rate / 200;
		if (hop < 16)
			hop = 16;
		int gap = (int)(0.040f * (float)rate + 0.5f);
		if (gap < hop)
			gap = hop;
		int candN = 0;
		int candFrame[512];
		float candStr[512];
		float prev = 0.f;
		int last = -gap;
		for (int at = 0; at < len; at += hop) {
			int end = at + hop;
			if (end > len)
				end = len;
			float energy = 0.f;
			for (int i = at; i < end; i++) {
				float l = 0.f, r = 0.f;
				store.read(buffer, i, l, r);
				float a = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
				energy += a;
			}
			energy /= (float)(end - at);
			float flux = energy - prev;
			prev = energy;
			// 5 V now stores at 0.5, so the flux gate is half the old sample value.
			if (flux > 0.01f && at - last >= gap) {
				if (candN < 512) {
					candFrame[candN] = at;
					candStr[candN] = flux;
					candN++;
				}
				else {
					int weakest = 0;
					for (int i = 1; i < candN; i++) {
						if (candStr[i] < candStr[weakest])
							weakest = i;
					}
					if (flux > candStr[weakest]) {
						candFrame[weakest] = at;
						candStr[weakest] = flux;
					}
				}
				last = at;
			}
		}
		for (int i = 1; i < candN; i++) {
			int f = candFrame[i];
			float s = candStr[i];
			int j = i;
			while (j > 0 && candStr[j - 1] < s) {
				candFrame[j] = candFrame[j - 1];
				candStr[j] = candStr[j - 1];
				j--;
			}
			candFrame[j] = f;
			candStr[j] = s;
		}
		if (candN > 63)
			candN = 63;
		if (store.gen[buffer].load() != gen) {
			markOnsetsDirty(buffer);
			return;
		}
		OnsetSnap& snap = onsetSnap[buffer];
		snap.seq.fetch_add(1, std::memory_order_acq_rel);
		snap.gen = gen;
		snap.count = candN;
		for (int i = 0; i < candN; i++) {
			snap.frame[i] = candFrame[i];
			snap.strength[i] = candStr[i];
		}
		snap.seq.fetch_add(1, std::memory_order_release);
	}

	void onsetMain() {
		while (!ioStop.load()) {
			int did = 0;
			for (int b = 0; b < 2; b++) {
				if (onsetDirty[b].exchange(0, std::memory_order_acq_rel)) {
					rebuildOnsets(b);
					did = 1;
				}
			}
			if (!did)
				std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
	}

	void scaleBeats(int buffer, int oldLen, int newLen) {
		if (buffer < 0 || buffer > 1 || oldLen <= 0 || newLen <= 0)
			return;
		int b = beatLen[buffer].load();
		if (b <= 0)
			return;
		double scaled = (double)b * (double)newLen / (double)oldLen;
		int n = (int)(scaled + 0.5);
		if (n < 1)
			n = 1;
		if (n > 8192)
			n = 8192;
		beatLen[buffer].store(n);
	}

	void commitRecordedBeats(bool closedOnEdge) {
		if (!recTrackBeats || recBuffer < 0 || recBuffer > 1)
			return;
		recTrackBeats = 0;
		if (!recBeatSync || recBeatEdges <= 0) {
			beatLen[recBuffer].store(0);
			return;
		}
		int n = recBeatEdges;
		if (!closedOnEdge && clockPeriod > 0 && clockTimer > clockPeriod / 2)
			n++;
		if (n < 1)
			n = 1;
		if (n > 8192)
			n = 8192;
		beatLen[recBuffer].store(n);
	}

	// Rack restores params through ParamQuantity, which writes the engine's
	// copy. A raw params[].setValue is what the harness sees, and the engine
	// copy is what a running Rack keeps. Both have to be cleared or a saved
	// Play latch comes back on.
	void setLatch(int paramId, float value) {
		if (APP && APP->engine && paramQuantities[paramId])
			paramQuantities[paramId]->setImmediateValue(value);
		else
			params[paramId].setValue(value);
	}

	// Play, record, overdub, swap, multiply, and insert are actions. A load,
	// reset, paste, or duplicate must not leave them running. Reverse is
	// playback state and is restored separately.
	void disarmRecording() {
		setLatch(FN_REC, 0.f);
		setLatch(FN_PLAY, 0.f);
		setLatch(FN_ODUB, 0.f);
		setLatch(FN_SWAP, 0.f);
		setLatch(FN_LOAD, 0.f);
		setLatch(FN_CROP, 0.f);
		setLatch(FN_CLEAR, 0.f);
		setLatch(FN_SLOT_A, 0.f);
		setLatch(FN_SLOT_B, 0.f);
		loadPulse.store(0);
		loadOn = 0;
		cropOn = 0;
		clearOn = 0;
		slotOn[0] = 0;
		slotOn[1] = 0;
		setLatch(FN_UNDO, 0.f);
		setLatch(FN_MULT, 0.f);
		setLatch(FN_INS, 0.f);
		historyAbort(recHist);
		historyAbort(odubHist);
		historyAbort(multHist);
		historyAbort(insHist);
		recHist = -1;
		odubHist = -1;
		multHist = -1;
		insHist = -1;
		recOn = 0;
		recArm = 0;
		recLatched = 0;
		recClosing = 0;
		playOn = 0;
		odubOn = 0;
		odubArm = 0;
		odubLive = 0;
		multOn = 0;
		insOn = 0;
		swapOn = 0;
		swapArmed = 0;
	}

	void fromJson(json_t* rootJ) override {
		Module::fromJson(rootJ);
		// Paste and duplicate copy the param blob after the module is built.
		// fromJson applies that blob, then dataFromJson. Disarm again so a
		// param restore cannot leave Multiply or Insert running.
		disarmRecording();
		json_t* data = json_object_get(rootJ, "data");
		if (data) {
			json_t* rev = json_object_get(data, "rev");
			if (rev)
				params[FN_REV].setValue(json_integer_value(rev) ? 1.f : 0.f);
		}
	}

	void dataFromJson(json_t* root) override {
		json_t* fullScale = json_object_get(root, "bufferFullScaleVolts");
		legacyBufferScale = (fullScale && json_integer_value(fullScale) >= 10) ? 0 : 1;
		json_t* t = json_object_get(root, "tab");
		if (t)
			tab = (int)json_integer_value(t);
		tab = clamp(tab, 0, 2);
		json_t* vm = json_object_get(root, "voctMode");
		voctSliceMode = vm ? ((int)json_integer_value(vm) ? 1 : 0) : 0;
		json_t* sr = json_object_get(root, "sliceRoot");
		sliceRoot = sr ? clamp((int)json_integer_value(sr), 0, 3) : 0;
		json_t* s = json_object_get(root, "sumMono");
		if (s)
			sumMono = json_is_true(s);
		json_t* gs = json_object_get(root, "gateStopsAtEnd");
		if (gs)
			gateStopsAtEnd = json_is_true(gs);
		json_t* cdb = json_object_get(root, "cropDb");
		if (cdb)
			cropThresholdDb = (float)json_number_value(cdb);
		json_t* ip = json_object_get(root, "interp");
		if (ip)
			interp = json_integer_value(ip) ? 1 : 0;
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
				if (zones[i].keyLo > zones[i].keyHi) {
					int swapKeys = zones[i].keyLo;
					zones[i].keyLo = zones[i].keyHi;
					zones[i].keyHi = swapKeys;
				}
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
			for (int i = 0; i < kCvCount; i++) {
				int v = (int)json_integer_value(json_array_get(cv, i));
				if (v < -1 || (v >= NUM_PARAMS && v != kTargetVelocity && v != kTargetPhasor && v != kTargetRedo && v != kTargetDivide && v != kTargetMultiply && (v < kTargetDivide2 || v > kTargetMultiply4)))
					v = -1;
				cvAssign[i] = v;
			}
		}
		jsonAudio = 0;
		json_t* audio = json_object_get(root, "audio");
		if (audio) {
			for (int b = 0; b < 2 && b < (int)json_array_size(audio); b++) {
				json_t* one = json_array_get(audio, b);
				if (!one)
					continue;
				std::vector<float> left;
				std::vector<float> right;
				bool queued = false;
				if (samplerBufferFromJson(one, left, right) && !left.empty()) {
					if (legacyBufferScale) {
						for (size_t i = 0; i < left.size(); i++)
							left[i] *= 0.5f;
						for (size_t i = 0; i < right.size(); i++)
							right[i] *= 0.5f;
					}
					SamplerTake* take = samplerTakeFromFrames(b, left, right);
					if (take) {
						quietLoadBits.fetch_or(1 << b);
						SamplerTake* expected = 0;
						if (store.loadSlot[b].compare_exchange_strong(expected, take))
							queued = true;
						else {
							quietLoadBits.fetch_and(~(1 << b));
							samplerReleaseTake(take);
						}
					}
				}
				json_t* path = json_object_get(one, "path");
				if (path && json_is_string(path))
					setPathChars(b, json_string_value(path));
				if (!queued && path && json_is_string(path)) {
					requestLoad(b, loadedPath[b], false);
					if (loadThread.joinable())
						loadThread.join();
				}
				json_t* beats = json_object_get(one, "beats");
				int nb = beats ? (int)json_integer_value(beats) : 0;
				if (nb < 0)
					nb = 0;
				if (nb > 8192)
					nb = 8192;
				beatLen[b].store(nb);
				jsonAudio |= 1 << b;
			}
		}
		json_t* fitL = json_object_get(root, "fitLength");
		if (fitL)
			fitLength.store((int)json_integer_value(fitL));
		else
			fitLength.store(0);
		json_t* fitM = json_object_get(root, "fitMode");
		if (fitM)
			fitMode.store(json_integer_value(fitM) ? 1 : 0);
		else
			fitMode.store(0);
		json_t* ratioJ = json_object_get(root, "multiplyRatio");
		if (ratioJ) {
			int r = (int)json_integer_value(ratioJ);
			if (r < 2)
				r = 2;
			if (r > 4)
				r = 4;
			multiplyRatio = r;
		}
		else
			multiplyRatio = 2;
		json_t* divJ = json_object_get(root, "divideRatio");
		if (divJ) {
			int r = (int)json_integer_value(divJ);
			if (r < 2)
				r = 2;
			if (r > 4)
				r = 4;
			divideRatio = r;
		}
		else
			divideRatio = 2;
		json_t* afterJ = json_object_get(root, "afterRecord");
		if (afterJ) {
			int r = (int)json_integer_value(afterJ);
			if (r < 0)
				r = 0;
			if (r > 2)
				r = 2;
			afterRecord = r;
		}
		else
			afterRecord = 0;
		json_t* bgJ = json_object_get(root, "bgRecord");
		if (bgJ) {
			int r = (int)json_integer_value(bgJ);
			if (r < 0)
				r = 0;
			if (r > 2)
				r = 2;
			bgRecord = r;
		}
		else
			bgRecord = 0;
		json_t* dynJ = json_object_get(root, "dynReleaseMs");
		if (dynJ) {
			int r = (int)json_integer_value(dynJ);
			if (r != 50 && r != 100 && r != 200 && r != 400)
				r = 400;
			dynReleaseMs = r;
		}
		else
			dynReleaseMs = 400;
		json_t* edits = json_object_get(root, "sliceEdit");
		for (int b = 0; b < 2; b++) {
			clearSliceEdits(b);
			json_t* one = edits ? json_array_get(edits, b) : NULL;
			if (!one)
				continue;
			int add[63];
			int rem[63];
			int addN = 0;
			int remN = 0;
			json_t* ja = json_object_get(one, "add");
			json_t* jr = json_object_get(one, "remove");
			if (ja) {
				int n = (int)json_array_size(ja);
				if (n > 63)
					n = 63;
				for (int i = 0; i < n; i++)
					add[addN++] = (int)json_integer_value(json_array_get(ja, i));
			}
			if (jr) {
				int n = (int)json_array_size(jr);
				if (n > 63)
					n = 63;
				for (int i = 0; i < n; i++)
					rem[remN++] = (int)json_integer_value(json_array_get(jr, i));
			}
			publishSliceEdit(b, add, addN, rem, remN);
			json_t* base = json_object_get(one, "base");
			if (base)
				sliceBase[b] = (int)json_integer_value(base);
			if (sliceBase[b] < 1)
				sliceBase[b] = 1;
		}
		lastSliceParam = -1;
		json_t* spbJ = json_object_get(root, "syncSpb");
		if (spbJ) {
			double spb = json_number_value(spbJ);
			if (spb > 1.0 && spb < 192000.0 * 2.0) {
				tempoSpb = spb;
				tempoLive = 1;
				int period = (int)(spb + 0.5);
				if (period < 2)
					period = 2;
				clockPeriod = period - 1;
				for (int i = 0; i < 4; i++)
					clockAvg[i] = period;
				clockAvgN = 4;
				clockAvgPos = 0;
				clockTimer = 0;
				fitAvgSeen = -1.0;
				fitMul = 1.0;
				syncPrime = 1;
			}
		}
		disarmRecording();
		json_t* rev = json_object_get(root, "rev");
		if (rev)
			params[FN_REV].setValue(json_integer_value(rev) ? 1.f : 0.f);
		json_t* act = json_object_get(root, "active");
		if (act)
			store.active = json_integer_value(act) ? 1 : 0;
		monitorMix = 0.f;
		recOn = 0;
		playOn = 0;
	}

	int getCvTarget(int which) const {
		if (which < 0 || which >= kCvCount)
			return -1;
		return cvAssign[which].load(std::memory_order_acquire);
	}

	void setCvTarget(int which, int id) {
		if (which < 0 || which >= kCvCount)
			return;
		cvAssign[which].store(id, std::memory_order_release);
		refreshCvPorts();
	}

	std::string cvTargetName(int which) const {
		int a = getCvTarget(which);
		if (a == kTargetVelocity)
			return "Velocity";
		if (a == kTargetPhasor)
			return "Phasor";
		if (a == kTargetDivide)
			return "Divide";
		if (a == kTargetMultiply)
			return "Multiply";
		if (a == kTargetDivide2)
			return "Divide 1/2X";
		if (a == kTargetDivide3)
			return "Divide 1/3X";
		if (a == kTargetDivide4)
			return "Divide 1/4X";
		if (a == kTargetMultiply2)
			return "Multiply 2X";
		if (a == kTargetMultiply3)
			return "Multiply 3X";
		if (a == kTargetMultiply4)
			return "Multiply 4X";
		if (a >= 0 && a < CV_ATTEN1 && paramQuantities[a])
			return paramQuantities[a]->name;
		return "Unassigned";
	}

	void refreshCvPorts() {
		for (int i = 0; i < kCvCount; i++) {
			int id = CV1_INPUT + i;
			std::string name = string::f("CV %d", i + 1);
			std::string desc = "Unassigned";
			int a = getCvTarget(i);
			if (a == kTargetVelocity) {
				desc = "Velocity";
			}
			else if (a == kTargetPhasor) {
				desc = "Playhead position, 0 to 10 V. Trim does not scale this.";
			}
			else if (a == kTargetDivide) {
				desc = "Divide";
			}
			else if (a == kTargetMultiply) {
				desc = "Multiply";
			}
			else if (a >= kTargetDivide2 && a <= kTargetMultiply4) {
				desc = cvTargetName(i);
			}
			else if (a >= 0 && a < CV_ATTEN1 && paramQuantities[a]) {
				desc = paramQuantities[a]->name;
			}
			inputInfos[id]->name = name;
			inputInfos[id]->description = desc;
		}
	}

	int recordCap(float sampleRate) const {
		double cap = 120.0 * (double)sampleRate;
		if (cap > (double)kRecordCapFrames)
			cap = (double)kRecordCapFrames;
		int pages = kMaxPages * kPageFrames;
		if (cap > (double)pages)
			cap = (double)pages;
		return (int)cap;
	}

	float cvOffset(int paramId, float span) {
		float add = 0.f;
		for (int i = 0; i < kCvCount; i++) {
			if (cvAssign[i].load(std::memory_order_relaxed) != paramId || !inputs[CV1_INPUT + i].isConnected())
				continue;
			float volts = inputs[CV1_INPUT + i].getVoltageSum();
			if (!samplerFinite(volts))
				continue;
			add += params[CV_ATTEN1 + i].getValue() * 0.1f * volts * span;
		}
		auto addJack = [&](int inputId, float jackSpan) {
			if (!inputs[inputId].isConnected())
				return;
			float volts = inputs[inputId].getVoltageSum();
			if (!samplerFinite(volts))
				return;
			add += 0.1f * volts * jackSpan;
		};
		if (paramId == PLAY_START)
			addJack(START_CV_INPUT, span);
		else if (paramId == PLAY_LENGTH)
			addJack(LEN_CV_INPUT, span);
		else if (paramId == PLAY_SLICE)
			addJack(SLICE_CV_INPUT, span);
		else if (paramId == PLAY_SPEED)
			addJack(SPEED_CV_INPUT, span);
		else if (paramId == GRAIN_POSITION)
			addJack(POS_CV_INPUT, span);
		else if (paramId == GRAIN_SCAN)
			addJack(SCAN_CV_INPUT, span);
		else if (paramId == GRAIN_SIZE)
			addJack(SIZE_CV_INPUT, span);
		else if (paramId == GRAIN_DENSITY)
			addJack(DENS_CV_INPUT, span);
		else if (paramId == GRAIN_SPRAY)
			addJack(SPRAY_CV_INPUT, span);
		return add;
	}

	float sliceRootVolts() const {
		if (sliceRoot == 1)
			return -1.f;
		if (sliceRoot == 2)
			return -2.f;
		if (sliceRoot == 3)
			return -3.f;
		return 0.f;
	}

	bool sliceKeyMode() {
		return personality == 1 && voctSliceMode != 0 && inputs[VOCT_INPUT].isConnected();
	}

	// Slice 1 is the root note. Notes outside the slice count do not trigger.
	int voctSliceIndex(float volts, int numSlices) {
		if (numSlices < 1)
			return -1;
		int index = (int)std::lround((double)(volts - sliceRootVolts()) * 12.0);
		if (index < 0 || index >= numSlices)
			return -1;
		return index;
	}

	bool latchVoiceSlice(int voice, float volts) {
		int bounds[65];
		int n = currentSliceBounds(store.active, bounds, 65);
		int index = voctSliceIndex(volts, n);
		if (index < 0 || voice < 0 || voice >= kSamplerVoices)
			return false;
		voiceOrigin[voice] = bounds[index];
		voiceWin[voice] = bounds[index + 1] - bounds[index];
		if (voiceWin[voice] < 2)
			voiceWin[voice] = 2;
		shownSlice = index;
		voiceSlice[voice] = index;
		return true;
	}

	float sliceCvKey() {
		float key = 0.f;
		for (int i = 0; i < kCvCount; i++) {
			if (cvAssign[i].load(std::memory_order_relaxed) != PLAY_SLICE || !inputs[CV1_INPUT + i].isConnected())
				continue;
			key += (float)(i + 1) * 100.f + inputs[CV1_INPUT + i].getVoltageSum() + params[CV_ATTEN1 + i].getValue();
		}
		if (inputs[SLICE_CV_INPUT].isConnected())
			key += 400.f + inputs[SLICE_CV_INPUT].getVoltageSum();
		return key;
	}

	// Play - Slice CV stays on 0..10 V. The active slice count only subdivides
	// that range: floor(norm * N), clamped to the last slice.
	int sliceIndexNow(int sliceCount) {
		if (sliceCount < 1)
			sliceCount = 1;
		int index = (int)(params[PLAY_SLICE].getValue() + 0.5f);
		float norm = 0.f;
		for (int i = 0; i < kCvCount; i++) {
			if (cvAssign[i].load(std::memory_order_relaxed) != PLAY_SLICE || !inputs[CV1_INPUT + i].isConnected())
				continue;
			float volts = inputs[CV1_INPUT + i].getVoltageSum();
			if (!samplerFinite(volts))
				continue;
			norm += params[CV_ATTEN1 + i].getValue() * volts / 10.f;
		}
		if (inputs[SLICE_CV_INPUT].isConnected()) {
			float volts = inputs[SLICE_CV_INPUT].getVoltageSum();
			if (samplerFinite(volts))
				norm += volts / 10.f;
		}
		if (norm < 0.f)
			norm = 0.f;
		if (norm > 1.f)
			norm = 1.f;
		int add = (int)std::floor((double)norm * (double)sliceCount);
		if (add >= sliceCount)
			add = sliceCount - 1;
		index += add;
		if (index < 0)
			index = 0;
		if (index >= sliceCount)
			index = sliceCount - 1;
		return index;
	}

	float grainStartNow() {
		float pos = params[GRAIN_POSITION].getValue() + cvOffset(GRAIN_POSITION, 1.f);
		if (pos < 0.f)
			pos = 0.f;
		if (pos > 1.f)
			pos = 1.f;
		return pos;
	}

	// A waiting swap switches now. Otherwise the other slot arms SWAP, and the current slot does nothing.
	void pickBank(int index) {
		if (index < 0 || index > 1)
			return;
		bool pending = swapArmed != 0 || params[FN_SWAP].getValue() > 0.5f;
		if (pending) {
			bankPick.store(index + 1, std::memory_order_release);
			return;
		}
		if (store.active == index)
			return;
		setLatch(FN_SWAP, 1.f);
	}

	// Holding a momentary strip param, as CV-Map does for a gate, fires once.
	void pollStripEdges() {
		bool loadHigh = params[FN_LOAD].getValue() > 0.5f;
		if (loadHigh && !loadOn)
			loadPulse.store(1, std::memory_order_release);
		loadOn = loadHigh ? 1 : 0;
		bool cropHigh = params[FN_CROP].getValue() > 0.5f;
		if (cropHigh && !cropOn) {
			requestCrop = 1;
			cropFlash = 12000;
		}
		cropOn = cropHigh ? 1 : 0;
		bool clearHigh = params[FN_CLEAR].getValue() > 0.5f;
		if (clearHigh && !clearOn)
			requestClear = 1;
		clearOn = clearHigh ? 1 : 0;
		for (int i = 0; i < 2; i++) {
			bool high = params[FN_SLOT_A + i].getValue() > 0.5f;
			if (high && !slotOn[i])
				pickBank(i);
			slotOn[i] = high ? 1 : 0;
		}
	}

	void toggleLatch(int paramId) {
		setLatch(paramId, params[paramId].getValue() > 0.5f ? 0.f : 1.f);
	}

	// Dedicated panel jacks. A rising edge is the same action as the LCD cell.
	void applyPanelJacks() {
		if (personality == 1) {
			params[PLAY_ENGINE].setValue(0.f);
			params[PLAY_SPEED].setValue(1.f);
			params[GRAIN_BLUR].setValue(0.f);
		}
		else if (personality == 2) {
			params[PLAY_ENGINE].setValue(0.f);
			params[PLAY_MODE].setValue(2.f);
			params[GRAIN_BLUR].setValue(0.f);
			if (params[FN_SYNC].getValue() > 0.5f && params[LOOP_QUANTIZE].getValue() < 0.5f)
				params[LOOP_QUANTIZE].setValue(1.f);
		}
		else if (personality == 3) {
			params[PLAY_ENGINE].setValue(2.f);
			params[PLAY_SPEED].setValue(1.f);
			params[GRAIN_BLUR].setValue(0.f);
			int window = (int)(params[GRAIN_WINDOW].getValue() + 0.5f);
			if (window < 0)
				window = 0;
			if (window > 3)
				window = 3;
			params[GRAIN_SHAPE].setValue(window == 3 ? 1.f : 0.f);
		}
		if (inputs[REV_GATE_INPUT].isConnected() && revGate.process(inputs[REV_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			toggleLatch(FN_REV);
		if (inputs[CLEAR_GATE_INPUT].isConnected() && clearGate.process(inputs[CLEAR_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			requestClear = 1;
		if (inputs[CLRALL_GATE_INPUT].isConnected() && clrAllGate.process(inputs[CLRALL_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			requestClear = 2;
		if (inputs[SWAP_GATE_INPUT].isConnected() && swapGate.process(inputs[SWAP_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			toggleLatch(FN_SWAP);
		if (inputs[PLAY_GATE_INPUT].isConnected() && playJackGate.process(inputs[PLAY_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			toggleLatch(FN_PLAY);
		if (inputs[DUB_GATE_INPUT].isConnected() && dubGate.process(inputs[DUB_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			toggleLatch(FN_ODUB);
		if (inputs[MULT_GATE_INPUT].isConnected() && multGate.process(inputs[MULT_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			requestMultiply = 2;
		if (inputs[DIV_GATE_INPUT].isConnected() && divGate.process(inputs[DIV_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			requestDivide = 2;
		if (inputs[FREEZE_GATE_INPUT].isConnected() && freezeGate.process(inputs[FREEZE_GATE_INPUT].getVoltage(), 0.1f, 2.f))
			toggleLatch(FN_FREEZE);
		pollStripEdges();
		if (params[FN_CLRALL].getValue() > 0.5f) {
			requestClear = 2;
			setLatch(FN_CLRALL, 0.f);
		}
		if (params[FN_2X].getValue() > 0.5f) {
			requestMultiply = 2;
			setLatch(FN_2X, 0.f);
		}
		if (params[FN_HALF].getValue() > 0.5f) {
			requestDivide = 2;
			setLatch(FN_HALF, 0.f);
		}
		bool freeze = params[FN_FREEZE].getValue() > 0.5f;
		if (freeze && !freezeOn)
			scanHeld = params[GRAIN_SCAN].getValue();
		if (!freeze && freezeOn)
			params[GRAIN_SCAN].setValue(scanHeld);
		freezeOn = freeze ? 1 : 0;
		if (freeze)
			params[GRAIN_SCAN].setValue(0.f);
	}

	// Knob plus CV, clamped the same way the audio rate is, before the
	// near-1 snap. The waveform caption prints this, including 1.00x.
	float effectiveSpeed() {
		float speed = params[PLAY_SPEED].getValue() + cvOffset(PLAY_SPEED, 4.f);
		if (speed > 8.f)
			speed = 8.f;
		if (speed < -8.f)
			speed = -8.f;
		return speed;
	}

	void beginSwapTo(int target, int fadeFrames) {
		if (target < 0 || target > 1 || target == store.active)
			return;
		int slot = historyOpen(-2, kHistSwap, "XFX Sampler swap");
		swapBuffer = store.active;
		swapLen = store.length(swapBuffer);
		for (int c = 0; c < kSamplerVoices; c++) {
			// Tape's phase is already the next read. Other engines' phase is the
			// time clock, not the sample that was sounding, so hold that sample.
			swapPhase[c] = (swapEngine == 0) ? voices[c].phase : (voices[c].readValid ? voices[c].readPos : voices[c].phase);
			swapHoldL[c] = voices[c].lastL;
			swapHoldR[c] = voices[c].lastR;
		}
		store.active = target;
		if (fadeFrames < 1)
			fadeFrames = 1;
		swapTotal = fadeFrames;
		swapLeft = fadeFrames;
		// An idle swap has nothing to fade. Reading the old slot from phase 0
		// would burst the previous buffer while the new one is silent.
		int mode = (int)(params[PLAY_MODE].getValue() + 0.5f);
		bool sounding = playOn && (mode == kModeLoop || mode == kModeLoopGate);
		if (!sounding) {
			for (int c = 0; c < kSamplerVoices; c++) {
				if (voices[c].envStage != 0) {
					sounding = true;
					break;
				}
			}
		}
		if (!sounding)
			swapLeft = 0;
		loopClock = 0.0;
		armSeek = 1;
		for (int c = 0; c < kSamplerVoices; c++)
			voices[c].phase = 0.0;
		historyClose(slot);
	}

	void beginSwap(int fadeFrames) {
		beginSwapTo(store.active ? 0 : 1, fadeFrames);
	}

	void cancelArmedSwap() {
		swapArmed = 0;
		swapOn = 0;
		params[FN_SWAP].setValue(0.f);
	}

	// Keep the note that is still sounding on a free voice and run it through
	// Release. The channel voice is then free to start the new gate.
	int parkRelease(int from, int numChannels) {
		if (from < 0 || from >= kSamplerVoices)
			return -1;
		SamplerVoice& src = voices[from];
		if (src.envStage == 0 || src.env <= 1e-4f)
			return -1;
		if (numChannels >= kSamplerVoices)
			return -1;
		int slot = -1;
		for (int i = kSamplerVoices - 1; i >= numChannels; i--) {
			if (voices[i].envStage == 0) {
				slot = i;
				break;
			}
		}
		if (slot < 0)
			return -1;
		src.srcCh = from;
		voices[slot] = src;
		voices[slot].srcCh = from;
		voices[slot].envStage = 3;
		voices[slot].seek = 0;
		voices[slot].gateWas = 0;
		voices[slot].tailLeft = 0;
		return slot;
	}

	~XFXSampleCore() override {
		histAlive = 0;
		for (size_t i = 0; i < liveHist.size(); i++) {
			if (liveHist[i])
				liveHist[i]->owner = NULL;
		}
		liveHist.clear();
		abortOpenEdits();
		for (int i = 0; i < kSamplerHistSlots; i++) {
			int st = hist[i].state.load();
			if (st == 1 || st == 2 || st == 4) {
				dropHistSlot(hist[i]);
				hist[i].state.store(0);
			}
		}
		for (size_t i = 0; i < parked.size(); i++)
			delete parked[i];
		parked.clear();
		ioStop.store(1);
		if (loadThread.joinable())
			loadThread.join();
		if (saveThread.joinable())
			saveThread.join();
		if (onsetThread.joinable())
			onsetThread.join();
	}

	void divideLoop(int denom) {
		int buffer = store.active;
		int len = store.length(buffer);
		requestDivide = 0;
		if (denom < 2)
			denom = 2;
		if (denom > 4)
			denom = 4;
		if (len < denom * 2)
			return;
		int part = len / denom;
		if (part < 2)
			return;
		bufferEdit = 1;
		armSeam(32);
		int slot = historyOpen(buffer, kHistDivide, "XFX Sampler divide");
		int head = (int)loopClock;
		if (head < 0)
			head = 0;
		if (head >= len)
			head = len - 1;
		int slice = head / part;
		if (slice >= denom)
			slice = denom - 1;
		int start = slice * part;
		baseLen = 0;
		if (slot >= 0) {
			hist[slot].cropKeep = part;
			hist[slot].cropFade = 0;
			hist[slot].cropStart = start;
			hist[slot].oldFrames = len;
		}
		if (start > 0) {
			store.setOrigin(buffer, store.origin[buffer] + start);
			loopClock = (double)(head - start);
			if (loopClock < 0.0)
				loopClock = 0.0;
		}
		store.setLength(buffer, part);
		scaleBeats(buffer, len, part);
		if (slot >= 0)
			historyClose(slot);
	}

	// Repeat the current buffer in place. The original prefix is left untouched
	// so undo only has to drop the added frames. Each new copy starts with a
	// short crossfade from the sample that ended the previous copy.
	void multiplyLoop(int times) {
		int buffer = store.active;
		int len = store.length(buffer);
		requestMultiply = 0;
		if (times < 2)
			times = 2;
		if (times > 4)
			times = 4;
		if (len < 2)
			return;
		float rate = sampleRateHeld > 0 ? (float)sampleRateHeld : 48000.f;
		int cap = recordCap(rate);
		while (times > 1 && (long long)len * (long long)times > (long long)cap)
			times--;
		if (times < 2)
			return;
		bufferEdit = 1;
		int fade = (int)(0.008f * rate + 0.5f);
		if (fade < 8)
			fade = 8;
		if (fade > len / 4)
			fade = len / 4;
		if (fade < 1)
			fade = 1;
		armSeam(32);
		int slot = historyOpen(buffer, kHistMultiply, "XFX Sampler multiply");
		std::vector<float> left((size_t)len);
		std::vector<float> right((size_t)len);
		for (int i = 0; i < len; i++)
			store.read(buffer, i, left[(size_t)i], right[(size_t)i]);
		for (int copy = 1; copy < times; copy++) {
			int boundary = copy * len;
			for (int i = 0; i < len; i++) {
				float l = left[(size_t)i];
				float r = right[(size_t)i];
				if (i < fade) {
					float u = (float)i / (float)fade;
					float wTail = std::sqrt(1.f - u);
					float wHead = std::sqrt(u);
					float norm = wTail + wHead;
					int tail = len - 1 - i;
					if (tail < 0)
						tail = 0;
					l = (left[(size_t)tail] * wTail + left[(size_t)i] * wHead) / norm;
					r = (right[(size_t)tail] * wTail + right[(size_t)i] * wHead) / norm;
				}
				store.write(buffer, boundary + i, l, r);
			}
		}
		store.setLength(buffer, len * times);
		scaleBeats(buffer, len, len * times);
		if (slot >= 0)
			historyClose(slot);
	}

	int recordFadeFrames(float sampleRate) {
		int n = (int)(0.003f * sampleRate + 0.5f);
		if (n < 2)
			n = 2;
		return n;
	}

	// Advance the splice gain by one written frame. Fade-in rises to 1.
	// Fade-out falls to 0, and the caller ends the take on that frame.
	float stepRecordGain(float sampleRate) {
		float step = 1.f / (float)recordFadeFrames(sampleRate);
		if (recFadeOut) {
			recGain -= step;
			if (recGain < 0.f)
				recGain = 0.f;
		}
		else {
			recGain += step;
			if (recGain > 1.f)
				recGain = 1.f;
		}
		recStepped = 1;
		return recGain;
	}

	float stepOdubGain(float sampleRate) {
		float step = 1.f / (float)recordFadeFrames(sampleRate);
		if (odubFadeOut) {
			odubGain -= step;
			if (odubGain < 0.f)
				odubGain = 0.f;
		}
		else {
			odubGain += step;
			if (odubGain > 1.f)
				odubGain = 1.f;
		}
		return odubGain;
	}

	// Fade the last few milliseconds of a finished take so the stop splice
	// does not jump. Punch-in fades the written input back toward the loop
	// by rewriting only the tail gain of the samples just recorded.
	void fadeRecordTail(int buffer, float sampleRate, int mode) {
		if (buffer < 0 || buffer > 1)
			return;
		int len = store.length(buffer);
		int n = recordFadeFrames(sampleRate);
		if (mode == 1 || len < 4)
			return;
		// A take shorter than the ramp never reached full level. Undo that
		// rise, then fade only the ends so a short loop stays audible.
		if (len < 4 * n) {
			for (int i = 0; i < len; i++) {
				float gIn = (float)(i + 1) / (float)n;
				if (gIn > 1.f)
					gIn = 1.f;
				if (gIn < 0.001f)
					continue;
				float l = 0.f, r = 0.f;
				store.read(buffer, i, l, r);
				store.write(buffer, i, l / gIn, r / gIn);
			}
			n = len / 4;
			if (n < 2)
				n = 2;
		}
		if (n > len / 2)
			n = len / 2;
		for (int i = 0; i < n; i++) {
			float g = (float)(i + 1) / (float)n;
			float l = 0.f, r = 0.f;
			store.read(buffer, i, l, r);
			store.write(buffer, i, l * g, r * g);
			int at = len - n + i;
			g = 1.f - (float)(i + 1) / (float)n;
			store.read(buffer, at, l, r);
			store.write(buffer, at, l * g, r * g);
		}
		recGain = 0.f;
	}

	void finishRecording() {
		recLatched = 0;
		recArm = 0;
		recClosing = 0;
		recFadeOut = 0;
		recGain = 0.f;
		recOn = 0;
		setLatch(FN_REC, 0.f);
		commitRecordedBeats(false);
		if (recHist >= 0) {
			historyClose(recHist);
			recHist = -1;
		}
		followRecord();
		armBackgroundSwap();
		markOnsetsDirty(recBuffer);
	}

	void armBackgroundSwap() {
		if (bgRecord != 1 || !recAway)
			return;
		swapArmed = 1;
		swapOn = 1;
		autoSwapQuant = (params[LOOP_QUANTIZE].getValue() > 0.5f && clockPeriod > 0) ? 1 : 0;
		setLatch(FN_SWAP, 1.f);
	}

	void clearBuffers(int which) {
		// which 1 clears the active slot, 2 clears A and B. Preferences stay.
		int first = which == 2 ? 0 : store.active;
		int last = which == 2 ? 1 : store.active;
		for (int b = first; b <= last; b++) {
			if (store.length(b) < 1)
				continue;
			int slot = historyOpen(b, kHistRecord, b == 0 ? "XFX Sampler clear A" : "XFX Sampler clear B");
			if (slot >= 0)
				hist[slot].cleared = 1;
			store.clear(b);
			beatLen[b].store(0);
			clearSliceEdits(b);
			if (slot >= 0)
				historyClose(slot);
		}
		if (which == 2 || first == store.active) {
			loopClock = 0.0;
			armSeek = 1;
			bufferEdit = 1;
		}
	}

	void rebaseAfterCrop(int cut, int newLen, int oldOrigin, int oldWin) {
		if (newLen < 2)
			return;
		double span = (double)(oldWin > 1 ? oldWin : newLen);
		auto shift = [&](double pos) {
			while (pos >= span)
				pos -= span;
			while (pos < 0.0)
				pos += span;
			pos = (double)oldOrigin + pos - (double)cut;
			if (pos < 0.0)
				pos = 0.0;
			while (pos >= (double)newLen)
				pos -= (double)newLen;
			return pos;
		};
		for (int c = 0; c < kSamplerVoices; c++) {
			voices[c].phase = shift(voices[c].phase);
			voices[c].analysis = shift(voices[c].analysis);
			voices[c].stretchOrigin = shift(voices[c].stretchOrigin);
			voices[c].stretchPrevOrigin = shift(voices[c].stretchPrevOrigin);
			voices[c].readPos = shift(voices[c].readPos);
			voices[c].grainScanPos = shift(voices[c].grainScanPos);
			for (int g = 0; g < kSamplerGrains; g++)
				voices[c].grainPos[g] = shift(voices[c].grainPos[g]);
		}
		loopClock = shift(loopClock);
		bufferEdit = 1;
		lastWinOrigin = 0;
		lastWinLen = newLen;
		armSeam(32);
	}

	// A take that was not recorded onto the other slot can start the new
	// audio. Play rises once, so a loop seeks to Start a single time and a
	// one-shot gets one gate rise. Overdub waits for that seek.
	void followRecord() {
		if (recAway || afterRecord <= 0)
			return;
		setLatch(FN_PLAY, 1.f);
		if (afterRecord >= 2)
			setLatch(FN_ODUB, 1.f);
	}

	void finishInsert() {
		int buffer = store.active;
		if (insertAdded < 1 || insertBase < 1 || insertAt < 0 || insertAt > insertBase)
			return;
		int head = insertAt;
		int added = insertAdded;
		int oldLen = insertBase;
		int newLen = oldLen + added;
		int oldOrigin = 0;
		int oldWin = oldLen;
		playbackWindow(oldLen, oldOrigin, oldWin);
		int newOrigin = 0;
		int newWin = newLen;
		playbackWindow(newLen, newOrigin, newWin);
		// The capture grew the store past the loop the voice is still reading.
		// Once those frames are spliced in, a position at or past the join
		// moves forward by the inserted length so the voice stays on the
		// sample it was sounding.
		auto shiftPos = [&](double pos) {
			double span = (double)oldWin;
			if (span < 1.0)
				span = 1.0;
			while (pos >= span)
				pos -= span;
			while (pos < 0.0)
				pos += span;
			double bufPos = (double)oldOrigin + pos;
			if (bufPos >= (double)head)
				bufPos += (double)added;
			double rel = bufPos - (double)newOrigin;
			double nspan = (double)newWin;
			if (nspan < 1.0)
				return rel;
			while (rel >= nspan)
				rel -= nspan;
			while (rel < 0.0)
				rel += nspan;
			return rel;
		};
		for (int c = 0; c < kSamplerVoices; c++) {
			voices[c].phase = shiftPos(voices[c].phase);
			voices[c].analysis = shiftPos(voices[c].analysis);
			voices[c].stretchOrigin = shiftPos(voices[c].stretchOrigin);
			voices[c].stretchPrevOrigin = shiftPos(voices[c].stretchPrevOrigin);
			voices[c].readPos = shiftPos(voices[c].readPos);
			voices[c].grainScanPos = shiftPos(voices[c].grainScanPos);
			for (int g = 0; g < kSamplerGrains; g++)
				voices[c].grainPos[g] = shiftPos(voices[c].grainPos[g]);
		}
		if (loopClock >= (double)head)
			loopClock += (double)added;
		while (loopClock >= (double)newLen)
			loopClock -= (double)newLen;
		while (loopClock < 0.0)
			loopClock += (double)newLen;
		int src = store.origin[buffer] + oldLen;
		int base = store.origin[buffer];
		// setLength bumps the generation. This is the same take, not a restart.
		bufferEdit = 1;
		store.setLength(buffer, newLen);
		scaleBeats(buffer, oldLen, newLen);
		store.armInsert(buffer, head, added, src, base);
		int fade = 0;
		if (added >= 8) {
			float rate = sampleRateHeld > 0 ? (float)sampleRateHeld : 48000.f;
			fade = (int)(0.004f * rate + 0.5f);
			if (fade < 8)
				fade = 8;
			if (fade > added / 4)
				fade = added / 4;
		}
		if (fade >= 1) {
			std::vector<float> insL((size_t)added);
			std::vector<float> insR((size_t)added);
			for (int i = 0; i < added; i++)
				store.read(buffer, head + i, insL[(size_t)i], insR[(size_t)i]);
			auto blend = [&](int logical, float nearL, float nearR, float farL, float farR, float towardFar) {
				float wFar = std::sqrt(towardFar);
				float wNear = std::sqrt(1.f - towardFar);
				float norm = wNear + wFar;
				store.write(buffer, logical, (nearL * wNear + farL * wFar) / norm, (nearR * wNear + farR * wFar) / norm);
			};
			int before = head > 0 ? head - 1 : newLen - 1;
			int after = head + added < newLen ? head + added : 0;
			float beforeL = 0.f, beforeR = 0.f, afterL = 0.f, afterR = 0.f;
			store.read(buffer, before, beforeL, beforeR);
			store.read(buffer, after, afterL, afterR);
			for (int i = 0; i < fade; i++) {
				float u = (float)i / (float)fade;
				blend(head + i, beforeL, beforeR, insL[(size_t)i], insR[(size_t)i], u);
				int j = added - 1 - i;
				blend(head + j, afterL, afterR, insL[(size_t)j], insR[(size_t)j], u);
			}
		}
		baseLen = 0;
	}

	void armSeam(int frames) {
		if (frames < 8)
			frames = 8;
		seamTotal = frames;
		seamBuffer = store.active;
		seamLen = store.length(store.active);
		for (int c = 0; c < kSamplerVoices; c++) {
			seamHoldL[c] = voices[c].lastL;
			seamHoldR[c] = voices[c].lastR;
		}
		int base = lastWinOrigin >= 0 ? lastWinOrigin : 0;
		for (int c = 0; c < kSamplerVoices; c++)
			seamPhase[c] = voices[c].phase + (double)base;
		seamLeft = frames;
	}

	// phase is a count of samples from the start of the window. Moving Start
	// changes that origin, so a held phase would slide through the buffer.
	// With Fit off, keep the absolute sample. A position that lands outside
	// the new window wraps to Start (or End, in reverse) instead of being
	// dragged. Returns whether any voice had to wrap.
	bool holdPlayhead(int oldOrigin, int oldWin, int origin, int win, bool looping, bool reverse, int engine) {
		if (oldWin < 2 || win < 2)
			return false;
		bool wrapped = false;
		for (int c = 0; c < kSamplerVoices; c++) {
			// Idle voices sit at phase 0. Moving Start must not treat them as
			// a playhead that fell out of the window.
			bool live = voices[c].readValid || voices[c].envStage != 0 || (looping && c == 0);
			if (!live)
				continue;
			auto norm = [&](double pos, int span) {
				double s = (double)span;
				if (s < 1.0)
					return 0.0;
				while (pos >= s)
					pos -= s;
				while (pos < 0.0)
					pos += s;
				return pos;
			};
			// Tape follows phase. Resample follows its time cursor. Granular
			// follows the scan, which is what the display reads back.
			double oldPhase = voices[c].phase;
			if (engine == 1)
				oldPhase = voices[c].analysis;
			else if (engine == 2)
				oldPhase = voices[c].grainScanPos;
			oldPhase = norm(oldPhase, oldWin);
			double abs = (double)oldOrigin + oldPhase;
			double start = (double)origin;
			double end = start + (double)win;
			double newPhase;
			bool left = false;
			if (abs >= start && abs < end)
				newPhase = abs - start;
			else {
				left = true;
				if (!looping) {
					// Stay on the edge. Parking at the end used to wrap and
					// replay the one-shot from the start.
					newPhase = abs < start ? 0.0 : (double)win - 1.0;
					if (voices[c].envStage != 0) {
						float rate = sampleRateHeld > 0 ? (float)sampleRateHeld : 48000.f;
						int fade = (int)(0.005f * rate + 0.5f);
						if (fade < 8)
							fade = 8;
						voices[c].envStage = 3;
						voices[c].endRelease = 1;
						voices[c].releaseLeft = fade;
						voices[c].releaseStep = voices[c].env / (float)fade;
					}
				}
				else
					newPhase = reverse ? (double)win - 1.0 : 0.0;
			}
			double delta = newPhase - oldPhase;
			auto shift = [&](double pos) {
				pos = norm(pos, oldWin) + delta;
				if (pos < 0.0 || pos >= (double)win)
					pos = newPhase;
				return pos;
			};
			voices[c].phase = newPhase;
			voices[c].analysis = shift(voices[c].analysis);
			voices[c].stretchOrigin = shift(voices[c].stretchOrigin);
			voices[c].stretchPrevOrigin = shift(voices[c].stretchPrevOrigin);
			voices[c].readPos = shift(voices[c].readPos);
			voices[c].grainScanPos = shift(voices[c].grainScanPos);
			for (int g = 0; g < kSamplerGrains; g++)
				voices[c].grainPos[g] = shift(voices[c].grainPos[g]);
			if (!left)
				continue;
			wrapped = true;
			voices[c].loopSeam = 0;
			voices[c].loopLen = 0;
			// A looping voice that fell off the shrinking end keeps its grains
			// and its stretch frame. Clearing them here is the dropout.
			if (!looping) {
				voices[c].stretchHasPrev = 0;
				voices[c].stretchAge = 0;
				voices[c].alignOn = 0;
				voices[c].alignReady = 0;
				for (int g = 0; g < kSamplerGrains; g++)
					voices[c].grainAge[g] = voices[c].grainLen[g];
			}
		}
		return wrapped;
	}

	void ensureSaveThread() {
		if (saveThread.joinable())
			return;
		saveThread = std::thread([this]() {
			while (!ioStop.load()) {
				SamplerSnapshot* snap = store.saveInbox.exchange(0);
				if (!snap) {
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
					continue;
				}
				samplerWriteSnapshot(*snap);
				store.savesFinished.fetch_add(1);
				store.saveRelease.store(snap);
			}
		});
	}

	void requestLoad(int buffer, const std::string& path, bool user = true) {
		if (buffer < 0 || buffer > 1)
			return;
		if (loadBusy.exchange(1))
			return;
		if (loadThread.joinable())
			loadThread.join();
		setPathChars(buffer, path);
		if (user) {
			quietLoadBits.fetch_and(~(1 << buffer));
			userLoadBits.fetch_or(1 << buffer);
		}
		else {
			userLoadBits.fetch_and(~(1 << buffer));
			quietLoadBits.fetch_or(1 << buffer);
		}
		loadThread = std::thread([this, buffer, path, user]() {
			std::vector<float> left;
			std::vector<float> right;
			int rate = sampleRateHeld > 0 ? sampleRateHeld : 48000;
			if (APP && APP->engine) {
				float engineRate = APP->engine->getSampleRate();
				if (engineRate > 1000.f)
					rate = (int)(engineRate + 0.5f);
			}
			int cap = recordCap((float)rate);
			bool queued = false;
			if (samplerDecodeWav(path.c_str(), rate, cap, left, right)) {
				// User WAVs and the buffer both use 10 V = 1. A Beta 1-10 patch WAV
				// stored 5 V as 1, so that fallback is halved into the new buffer.
				if (!user && legacyBufferScale) {
					for (size_t i = 0; i < left.size(); i++)
						left[i] *= 0.5f;
					for (size_t i = 0; i < right.size(); i++)
						right[i] *= 0.5f;
				}
				SamplerTake* take = samplerTakeFromFrames(buffer, left, right);
				if (take) {
					SamplerTake* expected = 0;
					if (store.loadSlot[buffer].compare_exchange_strong(expected, take))
						queued = true;
					else {
						for (int i = 0; i < take->ownedCount; i++) {
							delete[] take->owned[i]->left;
							delete[] take->owned[i]->right;
							delete take->owned[i];
						}
						delete take;
					}
				}
			}
			if (!queued) {
				userLoadBits.fetch_and(~(1 << buffer));
				quietLoadBits.fetch_and(~(1 << buffer));
			}
			loadBusy.store(0);
		});
	}

	void requestSave(int buffer, const std::string& path) {
		std::string fixed = samplerWavSavePath(path);
		{
			std::lock_guard<std::mutex> lock(ioMu);
			armedSaveBuffer = buffer;
			armedSaveFileScale = 1;
			std::snprintf(armedSaveChars, sizeof(armedSaveChars), "%s", fixed.c_str());
		}
		saveArmed.store(1);
		ensureSaveThread();
	}

	void onSave(const SaveEvent& e) override {
		(void)e;
		std::string dir = patchDir;
		if (dir.empty()) {
			if (!APP || !APP->engine)
				return;
			try {
				dir = createPatchStorageDirectory();
			}
			catch (...) {
				return;
			}
		}
		ensureSaveThread();
		int rate = sampleRateHeld > 0 ? sampleRateHeld : 48000;
		if (APP && APP->engine) {
			float engineRate = APP->engine->getSampleRate();
			if (engineRate > 1000.f)
				rate = (int)(engineRate + 0.5f);
		}
		for (int b = 0; b < 2; b++) {
			if (!store.dirty[b].load() || store.length(b) < 1)
				continue;
			char path[512];
			std::snprintf(path, sizeof(path), "%s/%s", dir.c_str(), b == 0 ? "bufferA.wav" : "bufferB.wav");
			{
				std::lock_guard<std::mutex> lock(ioMu);
				std::snprintf(armedSaveChars, sizeof(armedSaveChars), "%s", path);
				armedSaveBuffer = b;
				armedSaveFileScale = 0;
			}
			saveArmed.store(1);
			int before = store.savesFinished.load();
			for (int spin = 0; spin < 2000 && store.savesFinished.load() == before; spin++) {
				if (!store.inProcess.load())
					store.publishSave(b, rate, path);
				if (store.savesFinished.load() != before)
					break;
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
			}
			saveArmed.store(0);
		}
	}

	void onAdd(const AddEvent& e) override {
		(void)e;
		// fromJson can run before the module is in the engine. Clear the
		// latches again once Rack can store the value. Reverse is left as
		// dataFromJson set it.
		disarmRecording();
		std::string dir = patchDir;
		if (dir.empty()) {
			if (!APP || !APP->engine)
				return;
			try {
				dir = getPatchStorageDirectory();
			}
			catch (...) {
				return;
			}
		}
		if ((jsonAudio & 1) == 0)
			requestLoad(0, dir + "/bufferA.wav", false);
		if (loadThread.joinable())
			loadThread.join();
		if ((jsonAudio & 2) == 0)
			requestLoad(1, dir + "/bufferB.wav", false);
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		int next = (int)(e.sampleRate + 0.5f);
		// A rate change can arrive before the first audio sample. Buffers loaded
		// in that window used the 48 kHz fallback, so resample from that rate.
		int held = sampleRateHeld > 0 ? sampleRateHeld : 48000;
		if (next > 0 && next != held) {
			for (int b = 0; b < 2; b++) {
				int n = store.length(b);
				if (n < 2)
					continue;
				std::vector<float> left((size_t)n);
				std::vector<float> right((size_t)n);
				for (int i = 0; i < n; i++)
					store.read(b, i, left[(size_t)i], right[(size_t)i]);
				samplerResampleVectors(left, right, held, next);
				int cap = recordCap((float)next);
				if ((int)left.size() > cap) {
					left.resize((size_t)cap);
					right.resize((size_t)cap);
				}
				SamplerTake* take = samplerTakeFromFrames(b, left, right);
				if (!take)
					continue;
				store.skipEditHistory.store(1);
				store.installTake(take);
				store.skipEditHistory.store(0);
			}
		}
		if (next > 0)
			sampleRateHeld = next;
	}

	void process(const ProcessArgs& args) override {
		watchSliceParam();
		struct AudioScope {
			SamplerStore* store;
		explicit AudioScope(SamplerStore* s) : store(s) {
			store->inProcess.store(1);
			store->beginAudio();
		}
		~AudioScope() {
			store->endAudio();
			store->inProcess.store(0);
		}
		} audioScope(&store);
		enableFlushToZero();
		int loadHist[2] = {-1, -1};
		bool quietInstalled[2] = {false, false};
		for (int b = 0; b < 2; b++) {
			if (!store.loadSlot[b].load())
				continue;
			bool quiet = quietLoadBits.load() & (1 << b);
			bool user = !quiet && (userLoadBits.load() & (1 << b));
			quietLoadBits.fetch_and(~(1 << b));
			userLoadBits.fetch_and(~(1 << b));
			quietInstalled[b] = quiet || !user;
			if (user)
				beatLen[b].store(0);
			if (user)
				loadHist[b] = historyOpen(b, kHistLoad, "XFX Sampler load");
		}
		store.serviceHandoff();
		for (int b = 0; b < 2; b++) {
			if (loadHist[b] >= 0)
				historyClose(loadHist[b]);
			if (quietInstalled[b])
				store.dirty[b].store(0);
			if (loadHist[b] >= 0 || quietInstalled[b]) {
				markOnsetsDirty(b);
				if (loadHist[b] >= 0)
					clearSliceEdits(b);
			}
		}
		if (histSuppress.load())
			histSuppress.store(0);
		if (saveArmed.load()) {
			char path[512];
			int buffer = 0;
			int fileScale = 0;
			{
				std::lock_guard<std::mutex> lock(ioMu);
				std::memcpy(path, armedSaveChars, sizeof(path));
				buffer = armedSaveBuffer;
				fileScale = armedSaveFileScale;
			}
			path[sizeof(path) - 1] = 0;
			if (path[0])
				store.publishSave(buffer, sampleRateHeld > 0 ? sampleRateHeld : 48000, path, fileScale);
			if (!store.saveInbox.load())
				saveArmed.store(0);
		}
		if (args.sampleRate > 0.f)
			sampleRateHeld = (int)(args.sampleRate + 0.5f);
		store.envSetRate(args.sampleRate);
		applyPanelJacks();
		int pitchCh = inputs[VOCT_INPUT].channels;
		int gateCh = inputs[GATE_INPUT].channels;
		int velCh = inputs[VEL_INPUT].channels;
		int numChannels = samplerVoiceCount(samplerVoiceCount(pitchCh, gateCh), velCh);
		if (cropFlash > 0)
			cropFlash--;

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
		float dryL = L;
		float dryR = R;
		float inKnob = params[LOOP_INPUT].getValue();
		if (!inGainValid || inKnob != inGainKnob) {
			inGainKnob = inKnob;
			float inDb = -60.f + 72.f * inKnob;
			inGain = std::pow(10.f, inDb / 20.f);
			inGainValid = 1;
		}
		// 10 V is full scale, matching Rack audio, VCV Recorder, and the VST3 host.
		L *= 0.1f * inGain;
		R *= 0.1f * inGain;

		float sync = inputs[SYNC_INPUT].isConnected() ? inputs[SYNC_INPUT].getVoltage() : 0.f;
		if (!samplerFinite(sync))
			sync = 0.f;
		bool clockEdge = lastSync < 1.f && sync >= 1.f;
		if (clockEdge) {
			int minPeriod = (int)(0.015f * args.sampleRate);
			int maxPeriod = (int)(2.f * args.sampleRate);
			// A restored period is already the tempo. The time since this
			// process() started is not a beat, so the first edge only resets
			// the timer. The next edge is a full interval.
			if (syncPrime) {
				syncPrime = 0;
			}
			else if (clockTimer >= minPeriod && clockTimer <= maxPeriod) {
				clockPeriod = clockTimer;
				// The edge sample is not counted in clockTimer, so a beat is one sample longer.
				int spb = clockTimer + 1;
				clockAvg[clockAvgPos] = spb;
				clockAvgPos = (clockAvgPos + 1) & 3;
				if (clockAvgN < 4)
					clockAvgN++;
				double sum = 0.0;
				for (int i = 0; i < clockAvgN; i++)
					sum += (double)clockAvg[i];
				tempoSpb = sum / (double)clockAvgN;
				tempoLive = 1;
			}
			clockTimer = 0;
			beatCount++;
			loopBeat++;
			if (tempoLive) {
				syncBeat++;
				syncFrac = 0.0;
			}
		}
		else {
			clockTimer++;
			if (tempoLive && tempoSpb > 1.0) {
				syncFrac = (double)clockTimer / tempoSpb;
				if (syncFrac > 0.999)
					syncFrac = 0.999;
			}
		}
		lastSync = sync;

		if (inputs[REC_GATE_INPUT].isConnected()) {
			if (recGate.process(inputs[REC_GATE_INPUT].getVoltage(), 0.1f, 2.f))
				params[FN_REC].setValue(params[FN_REC].getValue() > 0.5f ? 0.f : 1.f);
		}
		int playMode = (int)(params[PLAY_MODE].getValue() + 0.5f);
		if (playMode < 0)
			playMode = 0;
		if (playMode > 3)
			playMode = 3;
		// One gate cable still toggles Loop, matching a mono patch. Several gate
		// channels each start and stop their own voice. Loop gated, not Loop,
		// treats the gate as a level.
		bool multiGate = inputs[GATE_INPUT].isConnected() && inputs[GATE_INPUT].channels > 1;
		bool becameLoop = playMode == kModeLoop && lastPlayMode != kModeLoop;
		if (playMode == kModeLoop && inputs[GATE_INPUT].isConnected() && !multiGate) {
			float gv = inputs[GATE_INPUT].getVoltage();
			if (!samplerFinite(gv))
				gv = 0.f;
			// The Schmitt trigger does not fire when it first sees a gate that is
			// already high. Entering Loop, including the first sample after load,
			// starts playback instead of waiting for a new rising edge.
			bool edge = playGate.process(gv, 0.1f, 2.f);
			if (becameLoop && gv >= 2.f)
				params[FN_PLAY].setValue(1.f);
			else if (edge)
				params[FN_PLAY].setValue(params[FN_PLAY].getValue() > 0.5f ? 0.f : 1.f);
		}

		int quantize = (int)(params[LOOP_QUANTIZE].getValue() + 0.5f);
		int mode = (int)(params[LOOP_REC_MODE].getValue() + 0.5f);
		int bars = (int)(params[LOOP_BARS].getValue() + 0.5f);
		if (bars < 1)
			bars = 1;
		bool recButton = params[FN_REC].getValue() > 0.5f;
		bool barOk = quantize < 2 || (loopBeat % bars) == 0;
		bool boundary = quantize <= 0 || clockPeriod <= 0 || (clockEdge && barOk);
		if (recButton && !recOn)
			recArm = 1;
		bool justLatched = false;
		if (recArm && !recLatched && boundary) {
			recLatched = 1;
			recArm = 0;
			recClosing = 0;
			loopBeat = 0;
			dynamicLive = 0;
			silenceRun = 0;
			punchIn = 0;
			recGain = 0.f;
			recFadeOut = 0;
			bool playingLoop = playOn && store.length(store.active) >= 2;
			// Polyphonic gates sound a loop even when PLAY is off. Recording
			// then has to use the other slot, or the take clears the buffer
			// the voices are reading.
			if (!playingLoop && playMode == kModeLoop && store.length(store.active) >= 2) {
				for (int c = 0; c < kSamplerVoices; c++) {
					if (voices[c].envStage != 0) {
						playingLoop = true;
						break;
					}
				}
				if (!playingLoop && multiGate) {
					int gateCh = inputs[GATE_INPUT].channels;
					for (int c = 0; c < gateCh; c++) {
						if (inputs[GATE_INPUT].getVoltage(c) >= 1.f) {
							playingLoop = true;
							break;
						}
					}
				}
			}
			// Same-slot mode records into the buffer that is playing. The
			// default, and auto-swap, record onto the other slot.
			bool background = playingLoop && bgRecord != 2;
			if (background) {
				recBuffer = store.active ? 0 : 1;
				recAway = 1;
				if (recHist >= 0)
					historyAbort(recHist);
				recHist = historyOpen(recBuffer, kHistRecord, "XFX Sampler record");
				if (recHist >= 0)
					hist[recHist].cleared = 1;
				store.clearInsert(recBuffer);
				store.setOrigin(recBuffer, 0);
				store.setLength(recBuffer, 0);
			}
			else {
				recBuffer = store.active;
				recAway = 0;
				if (recHist >= 0)
					historyAbort(recHist);
				recHist = historyOpen(recBuffer, kHistRecord, "XFX Sampler record");
				// A stopped Dynamic take replaces the buffer. Appending onto
				// the old audio is what Fit length then played back as a
				// longer loop. New take already cleared. Punch-in keeps it.
				if (store.length(recBuffer) < 2 || mode == 0 || mode == 2) {
					if (recHist >= 0)
						hist[recHist].cleared = 1;
					store.clearInsert(recBuffer);
					store.setOrigin(recBuffer, 0);
					store.setLength(recBuffer, 0);
					loopClock = 0.0;
				}
			}
			justLatched = true;
		}
		if (justLatched) {
			// A cleared take learns its length from the clock. A punch into an
			// existing loop keeps the beat count it already has.
			bool cleared = recAway || store.length(recBuffer) < 2;
			recTrackBeats = cleared ? 1 : 0;
			recBeatEdges = 0;
			recBeatSync = inputs[SYNC_INPUT].isConnected() ? 1 : 0;
			if (recTrackBeats && recBuffer >= 0 && recBuffer <= 1)
				beatLen[recBuffer].store(0);
		}
		if (recLatched && !justLatched && recTrackBeats && recBeatSync && clockEdge)
			recBeatEdges++;
		if (recHist >= 0 && recLatched == 0 && recClosing == 0) {
			historyClose(recHist);
			recHist = -1;
		}
		if (!recButton && recOn) {
			if (quantize > 0 && clockPeriod > 0)
				recClosing = 1;
			else {
				recLatched = 0;
				recArm = 0;
				fadeRecordTail(recBuffer, args.sampleRate, mode);
				commitRecordedBeats(false);
				followRecord();
				armBackgroundSwap();
				markOnsetsDirty(recBuffer);
			}
		}
		if (recClosing && boundary) {
			recLatched = 0;
			recClosing = 0;
			recArm = 0;
			fadeRecordTail(recBuffer, args.sampleRate, mode);
			commitRecordedBeats(clockEdge != 0);
			followRecord();
			armBackgroundSwap();
			markOnsetsDirty(recBuffer);
		}
		if (!recButton && !recClosing)
			recArm = recLatched ? recArm : 0;
		recOn = recButton ? 1 : 0;

		int cap = recordCap(args.sampleRate);
		int len = store.length(store.active);
		int recLen = store.length(recBuffer);
		bool wantRec = recLatched != 0;
		recStepped = 0;
		if (wantRec && recBuffer >= 0 && recBuffer <= 1)
			pathClearBits.fetch_or(1 << recBuffer);
		if (mode == 2 && wantRec && !recAway) {
			float level = std::fabs(L) > std::fabs(R) ? std::fabs(L) : std::fabs(R);
			float db = -60.f + 60.f * params[LOOP_THRESHOLD].getValue();
			float thr = std::pow(10.f, db / 20.f);
			preL[prePos] = L;
			preR[prePos] = R;
			prePos++;
			if (prePos >= 960)
				prePos = 0;
			if (!dynamicLive) {
				if (level >= thr) {
					dynamicLive = 1;
					int preroll = (int)(0.02f * args.sampleRate);
					if (preroll > 960)
						preroll = 960;
					for (int i = preroll; i > 0; i--) {
						int idx = prePos - i;
						if (idx < 0)
							idx += 960;
						float g = stepRecordGain(args.sampleRate);
						if (recLen < cap && store.write(recBuffer, recLen, preL[idx] * g, preR[idx] * g)) {
							if (recHist >= 0 && !hist[recHist].cleared)
								noteEditFrame(recHist, recLen);
							recLen++;
						}
					}
				}
			}
			else {
				if (level < thr) {
					silenceRun++;
					int silenceCap = (int)((float)dynReleaseMs * 0.001f * args.sampleRate);
					if (silenceCap < 1)
						silenceCap = 1;
					if (silenceRun > silenceCap)
						dynamicLive = 0;
				}
				else {
					silenceRun = 0;
				}
				if (dynamicLive && recLen < cap) {
					float g = stepRecordGain(args.sampleRate);
					if (store.write(recBuffer, recLen, L * g, R * g)) {
						if (recHist >= 0 && !hist[recHist].cleared)
							noteEditFrame(recHist, recLen);
						recLen++;
					}
				}
			}
		}
		else if (wantRec && (recAway || recLen < 2 || mode == 0)) {
			float g = stepRecordGain(args.sampleRate);
			if (recLen < cap && store.write(recBuffer, recLen, L * g, R * g)) {
				if (recHist >= 0 && !hist[recHist].cleared)
					noteEditFrame(recHist, recLen);
				recLen++;
			}
		}
		else if (wantRec && mode == 1 && len >= 2) {
			int at = (int)loopClock;
			if (at < 0)
				at = 0;
			if (at >= len)
				at = len - 1;
			float ol, orr;
			store.read(store.active, at, ol, orr);
			float gain = stepRecordGain(args.sampleRate);
			store.write(store.active, at, ol * (1.f - gain) + L * gain, orr * (1.f - gain) + R * gain);
			if (recHist >= 0 && !hist[recHist].cleared)
				noteEditFrame(recHist, at);
		}

		// A new take, a dynamic take, and a take recorded onto the other slot
		// all grow the buffer. Punch-in writes inside the loop, so a loop that
		// is already at the cap stays armed. Hitting the cap ends the growing
		// take and turns REC off instead of leaving the button lit.
		bool growing = recAway || mode != 1;
		if (wantRec && recBuffer >= 0 && growing && store.length(recBuffer) >= cap)
			finishRecording();

		bool odub = params[FN_ODUB].getValue() > 0.5f;
		if (odub && !odubOn)
			odubArm = 1;
		if (!odub) {
			odubArm = 0;
			if (odubLive)
				odubFadeOut = 1;
			else
				odubGain = 0.f;
		}
		else {
			odubFadeOut = 0;
		}
		// A take that just raised PLAY still has the old read position. Wait
		// one sample so the seek lands on Start before the first overdub write.
		bool playRising = params[FN_PLAY].getValue() > 0.5f && !playOn;
		if (odubArm && !odubLive && boundary && len >= 2 && !playRising) {
			if (odubHist >= 0)
				historyAbort(odubHist);
			odubHist = historyOpen(store.active, kHistOverdub, "XFX Sampler overdub");
			odubLive = 1;
			odubArm = 0;
			odubGain = 0.f;
			odubFadeOut = 0;
			armSeam(32);
		}
		if (odubHist >= 0 && !odubLive) {
			historyClose(odubHist);
			odubHist = -1;
		}
		odubOn = odub ? 1 : 0;
		float feedback = params[LOOP_FEEDBACK].getValue() + cvOffset(LOOP_FEEDBACK, 1.f);
		if (feedback < 0.f)
			feedback = 0.f;
		if (feedback > 1.f)
			feedback = 1.f;
		if (odubLive && !wantRec && len >= 2) {
			int o = 0;
			int w = len;
			playbackWindow(len, o, w);
			int at = (int)loopClock;
			// Write on the sample that is sounding, not a separate clock that
			// walks the whole buffer from the start.
			if (voices[0].readValid && w >= 2) {
				double pos = voices[0].readPos;
				double span = (double)w;
				while (pos >= span)
					pos -= span;
				while (pos < 0.0)
					pos += span;
				at = o + (int)pos;
			}
			if (at < 0)
				at = 0;
			if (at >= len)
				at = 0;
			bool writeOdub = true;
			if (mode == 2) {
				float level = std::fabs(L) > std::fabs(R) ? std::fabs(L) : std::fabs(R);
				float db = -60.f + 60.f * params[LOOP_THRESHOLD].getValue();
				float thr = std::pow(10.f, db / 20.f);
				if (level >= thr) {
					dynamicLive = 1;
					silenceRun = 0;
				}
				else if (dynamicLive) {
					silenceRun++;
					int silenceCap = (int)((float)dynReleaseMs * 0.001f * args.sampleRate);
					if (silenceCap < 1)
						silenceCap = 1;
					if (silenceRun > silenceCap)
						dynamicLive = 0;
				}
				writeOdub = dynamicLive != 0;
			}
			if (writeOdub) {
				float ol, orr;
				store.read(store.active, at, ol, orr);
				float g = stepOdubGain(args.sampleRate);
				store.write(store.active, at, ol * feedback + L * g, orr * feedback + R * g);
				noteEditFrame(odubHist, at);
			}
			else if (odubFadeOut) {
				// Dynamic overdub stops writing during silence. The fade still
				// has to finish, or ODUB stays live after the button is off.
				stepOdubGain(args.sampleRate);
			}
			if (odubFadeOut && odubGain <= 0.f) {
				odubLive = 0;
				odubFadeOut = 0;
				odubHold = 1;
			}
		}

		bool mult = params[FN_MULT].getValue() > 0.5f;
		if (mult && !multOn && len >= 2) {
			if (multHist >= 0)
				historyAbort(multHist);
			multHist = historyOpen(store.active, kHistMultiply, "XFX Sampler append");
			baseLen = len;
			multPos = len;
			armSeam(32);
		}
		if (mult && (baseLen < 2 || baseLen > len)) {
			baseLen = len;
			multPos = len;
		}
		if (multHist >= 0 && !mult) {
			scaleBeats(store.active, baseLen, store.length(store.active));
			historyClose(multHist);
			multHist = -1;
		}
		multOn = mult ? 1 : 0;
		if (mult && baseLen >= 2 && multPos < cap) {
			int src = multPos % baseLen;
			float ol, orr;
			store.read(store.active, src, ol, orr);
			if (store.write(store.active, multPos, ol * feedback + L, orr * feedback + R))
				multPos++;
			len = store.length(store.active);
		}

		bool ins = params[FN_INS].getValue() > 0.5f;
		if (ins && !insOn && len >= 2) {
			if (insHist >= 0)
				historyAbort(insHist);
			insHist = historyOpen(store.active, kHistInsert, "XFX Sampler insert");
			int o = 0;
			int w = len;
			playbackWindow(len, o, w);
			int at = (int)loopClock;
			// Splice where the loop is sounding. loopClock walks the whole
			// buffer and does not follow RESAMPLE, GRANULAR, or a Start offset.
			if (voices[0].readValid && w >= 2) {
				double pos = voices[0].readPos;
				double span = (double)w;
				while (pos >= span)
					pos -= span;
				while (pos < 0.0)
					pos += span;
				at = o + (int)pos;
			}
			if (at < 0)
				at = 0;
			if (at > len)
				at = len;
			insertAt = at;
			insertBase = len;
			insertAdded = 0;
		}
		if (ins && insertBase >= 1 && insertBase + insertAdded < cap) {
			if (store.write(store.active, insertBase + insertAdded, L, R))
				insertAdded++;
		}
		if (!ins && insOn) {
			if (insertAdded < 1)
				historyAbort(insHist);
			else {
				finishInsert();
				if (insHist >= 0) {
					hist[insHist].rangeLo = insertAt;
					historyClose(insHist);
				}
			}
			insHist = -1;
		}
		insOn = ins ? 1 : 0;

		if (requestDivide)
			divideLoop(requestDivide);
		if (requestMultiply)
			multiplyLoop(requestMultiply);

		for (int i = 0; i < kCvCount; i++) {
			int target = cvAssign[i];
			if (!inputs[CV1_INPUT + i].isConnected())
				continue;
			bool high = inputs[CV1_INPUT + i].getVoltage() >= 1.f;
			bool edge = high && !cvHigh[i];
			cvHigh[i] = high ? 1 : 0;
			if (!edge)
				continue;
			if (target == kTargetDivide)
				requestDivide = divideRatio;
			else if (target == kTargetDivide2)
				requestDivide = 2;
			else if (target == kTargetDivide3)
				requestDivide = 3;
			else if (target == kTargetDivide4)
				requestDivide = 4;
			else if (target == kTargetMultiply) {
				int times = multiplyRatio;
				if (times < 2)
					times = 2;
				if (times > 4)
					times = 4;
				requestMultiply = times;
			}
			else if (target == kTargetMultiply2)
				requestMultiply = 2;
			else if (target == kTargetMultiply3)
				requestMultiply = 3;
			else if (target == kTargetMultiply4)
				requestMultiply = 4;
			else if (target >= FN_REC && target <= FN_SWAP && target != FN_UNDO) {
				if (target == FN_SWAP)
					params[target].setValue(1.f);
				else
					params[target].setValue(params[target].getValue() > 0.5f ? 0.f : 1.f);
			}
		}
		if (requestDivide)
			divideLoop(requestDivide);
		if (requestMultiply)
			multiplyLoop(requestMultiply);

		int play = params[FN_PLAY].getValue() > 0.5f ? 1 : 0;
		bool playStarted = play && !playOn;
		if (playStarted) {
			// A gate rise or PLAY starts at Start. The clock phase keeps
			// counting while the voice is idle, and it is not the read position.
			armSeek = 1;
			loopClock = 0.0;
			pongSign = 1;
		}
		playOn = play;
		if (sliceKeyMode() && playMode == kModeLoop && play) {
			float loopVolts = inputs[VOCT_INPUT].isConnected() ? channelVoltage(inputs[VOCT_INPUT], 0) : 0.f;
			if (samplerFinite(loopVolts))
				latchVoiceSlice(0, loopVolts);
		}

		len = store.length(store.active);
		// Samples captured for the splice sit past the old end until Insert
		// turns off. Leave them out of the loop so it does not play the
		// half-written tail.
		if (ins && insertBase >= 2 && len > insertBase)
			len = insertBase;
		int origin = 0;
		int win = len;
		if (len >= 2) {
			float startNow = params[PLAY_START].getValue() + cvOffset(PLAY_START, 1.f);
			float lengthNow = params[PLAY_LENGTH].getValue() + cvOffset(PLAY_LENGTH, 1.f);
			float sliceNowKnob = params[PLAY_SLICE].getValue();
			float slicesNow = params[PLAY_SLICES].getValue();
			float sliceModeNow = params[SLICE_MODE].getValue();
			unsigned genNow = store.gen[store.active].load(std::memory_order_relaxed);
			int editNow = hasSliceEdits(store.active) ? 1 : 0;
			bool windowSame = winCacheLen == len && winCacheBuf == store.active && winCacheGen == genNow && winCacheEdit == editNow
				&& winCacheStart == startNow && winCacheLength == lengthNow && winCacheSlice == sliceNowKnob
				&& winCacheSlices == slicesNow && winCacheMode == sliceModeNow && winCacheCv == sliceCvKey();
			if (windowSame) {
				origin = winCacheOrigin;
				win = winCacheWin;
			}
			else {
				playbackWindow(len, origin, win);
				winCacheLen = len;
				winCacheBuf = store.active;
				winCacheGen = genNow;
				winCacheEdit = editNow;
				winCacheStart = startNow;
				winCacheLength = lengthNow;
				winCacheSlice = sliceNowKnob;
				winCacheSlices = slicesNow;
				winCacheMode = sliceModeNow;
				winCacheCv = sliceCvKey();
				winCacheOrigin = origin;
				winCacheWin = win;
			}
		}
		bool wrapped = false;
		int direction = (int)(params[PLAY_DIRECTION].getValue() + 0.5f);
		// Leaving ping-pong forgets the reverse leg. The next ping-pong starts forward.
		if (direction != 2)
			pongSign = 1;
		int playSign = 1;
		if (params[FN_REV].getValue() > 0.5f)
			playSign = -playSign;
		if (direction == 1)
			playSign = -playSign;
		if (direction == 2)
			playSign *= pongSign;
		// Negative Speed is reverse even when the Reverse latch is off.
		// EOC, the loop clock, and SWAP all follow this signed rate.
		float speed = params[PLAY_SPEED].getValue() + cvOffset(PLAY_SPEED, 4.f);
		if (std::fabs(speed - 1.f) < 0.02f)
			speed = 1.f;
		speed *= (float)playSign;
		if (speed > 8.f)
			speed = 8.f;
		if (speed < -8.f)
			speed = -8.f;
		int motionSign = speed < 0.f ? -1 : 1;
		// Tempo fit is the choice of patching SYNC. It follows Loop and Loop
		// gated, including the PLAY transport. One-shot notes keep their pitch.
		bool fitLoop = playMode == kModeLoop || playMode == kModeLoopGate;
		int fitBeats = 0;
		bool fitActive = false;
		float fitTime = 1.f;
		if (fitLoop && inputs[SYNC_INPUT].isConnected() && tempoLive && tempoSpb > 1.0 && win >= 2) {
			fitBeats = resolvedBeats(store.active, win, tempoSpb);
			if (fitBeats > 0) {
				// The start-to-end region, not the whole buffer, lasts fitBeats clocks.
				double target = (double)win / ((double)fitBeats * tempoSpb);
				if (target < 1.0 / 64.0)
					target = 1.0 / 64.0;
				if (target > 8.0)
					target = 8.0;
				if (fitAvgSeen < 0.0) {
					fitMul = target;
					fitSlewLeft = 0;
				}
				else if (fitAvgSeen != tempoSpb) {
					fitSlewLeft = (int)(0.02 * args.sampleRate);
					if (fitSlewLeft < 1)
						fitSlewLeft = 1;
				}
				else if (fitSlewLeft > 0) {
					double tau = 0.02 * args.sampleRate;
					if (tau < 1.0)
						tau = 1.0;
					fitMul += (target - fitMul) * (1.0 - std::exp(-1.0 / tau));
					fitSlewLeft--;
					if (fitSlewLeft == 0)
						fitMul = target;
				}
				else {
					fitMul = target;
				}
				fitAvgSeen = tempoSpb;
				fitActive = true;
				fitTime = (float)fitMul;
			}
		}
		if (!fitActive) {
			fitMul = 1.0;
			fitAvgSeen = -1.0;
			fitSlewLeft = 0;
		}
		int loopSpan = len;
		if (fitActive && win >= 2)
			loopSpan = win;
		if (playStarted && motionSign < 0 && win >= 2)
			loopClock = (double)win;
		if (playMode == kModeLoop && play && len >= 2 && !mult) {
			// The bounce clock has to travel with the playhead. A 1x step
			// left ping-pong turning around while the reader was still
			// mid-loop, and returning Speed to 1x did not put them back together.
			double clockStep = (double)speed;
			int clockEngine = (int)(params[PLAY_ENGINE].getValue() + 0.5f);
			if (clockEngine == 0) {
				float pitchKnob = params[PLAY_PITCH].getValue() + cvOffset(PLAY_PITCH, 48.f);
				float volts = 0.f;
				if (inputs[VOCT_INPUT].isConnected())
					volts = channelVoltage(inputs[VOCT_INPUT], 0);
				if (!samplerFinite(volts))
					volts = 0.f;
				float pitchVolts = sliceKeyMode() ? 0.f : volts;
				int root = (int)(params[PLAY_ROOT].getValue() + 0.5f);
				if (root < 0)
					root = 0;
				if (root > 127)
					root = 127;
				int note = root;
				if (inputs[VOCT_INPUT].isConnected())
					note = samplerNote(pitchVolts);
				clockStep *= (double)std::pow(2.f, ((float)(note - root) + pitchKnob) / 12.f);
			}
			if (fitActive)
				clockStep *= fitMul;
			loopClock += clockStep;
			if (direction == 2) {
				if (loopClock >= (double)loopSpan || loopClock < 0.0) {
					if (loopClock >= (double)loopSpan)
						loopClock = 2.0 * (double)loopSpan - loopClock;
					else
						loopClock = -loopClock;
					if (loopClock < 0.0)
						loopClock = 0.0;
					if (loopClock >= (double)loopSpan)
						loopClock = (double)loopSpan - 1.0;
					pongSign = -pongSign;
					playSign = -playSign;
					wrapped = true;
				}
			}
			else {
				if (loopClock >= (double)loopSpan) {
					loopClock -= (double)loopSpan;
					wrapped = true;
				}
				if (loopClock < 0.0) {
					loopClock += (double)loopSpan;
					wrapped = true;
				}
			}
		}
		// Ping-pong flips playSign on the bounce. The reader on that same
		// sample follows the new direction, matching the previous transport.
		speed = params[PLAY_SPEED].getValue() + cvOffset(PLAY_SPEED, 4.f);
		if (std::fabs(speed - 1.f) < 0.02f)
			speed = 1.f;
		speed *= (float)playSign;
		if (speed > 8.f)
			speed = 8.f;
		if (speed < -8.f)
			speed = -8.f;
		motionSign = speed < 0.f ? -1 : 1;
		if (motionSign != transportSign) {
			// A grain or stretch frame built on the old leg would keep playing that way.
			transportSign = motionSign;
			for (int c = 0; c < kSamplerVoices; c++) {
				voices[c].stretchHasPrev = 0;
				voices[c].stretchAge = 0;
				voices[c].alignOn = 0;
				voices[c].alignReady = 0;
				for (int g = 0; g < kSamplerGrains; g++)
					voices[c].grainAge[g] = voices[c].grainLen[g];
			}
		}
		if (trigLeft < 0)
			trigLeft = 0;

		float fadeNow = params[LOOP_FADE].getValue();
		int rateNow = (int)(args.sampleRate + 0.5f);
		if (fadeNow != fadeKnob || rateNow != fadeRate) {
			fadeKnob = fadeNow;
			fadeRate = rateNow;
			float fadeMs = std::pow(50.f, fadeNow);
			if (fadeMs < 1.f)
				fadeMs = 1.f;
			if (fadeMs > 50.f)
				fadeMs = 50.f;
			fadeFramesHeld = (int)(fadeMs * 0.001f * args.sampleRate);
			if (fadeFramesHeld < 1)
				fadeFramesHeld = 1;
		}
		int fadeFrames = fadeFramesHeld;
		if (fadeFrames < 1)
			fadeFrames = 1;
		int picked = bankPick.exchange(0, std::memory_order_acq_rel);
		if (picked == 1 || picked == 2) {
			int want = picked - 1;
			bool pending = swapArmed != 0 || params[FN_SWAP].getValue() > 0.5f;
			if (pending) {
				cancelArmedSwap();
				if (want != store.active) {
					int quick = (int)(0.015f * args.sampleRate);
					if (quick < 1)
						quick = 1;
					swapEngine = (int)(params[PLAY_ENGINE].getValue() + 0.5f);
					beginSwapTo(want, quick);
					len = store.length(store.active);
				}
			}
		}
		bool swapButton = params[FN_SWAP].getValue() > 0.5f;
		if (swapButton && !swapOn)
			swapArmed = 1;
		// Pressing SWAP again, while it is still waiting, cancels it.
		if (!swapButton && swapArmed)
			swapArmed = 0;
		swapOn = swapButton ? 1 : 0;
		bool sounding = playMode == kModeLoop && play;
		if (!sounding) {
			for (int c = 0; c < kSamplerVoices; c++) {
				if (voices[c].envStage != 0) {
					sounding = true;
					break;
				}
			}
		}
		// Loop waits for the sounding playhead to wrap. One-shot and Loop gated
		// do too, while a note is still running, so a gate does not cut the swap
		// the way a stopped transport does. Nothing playing swaps immediately.
		int useWrap = heardWrap;
		heardWrap = 0;
		bool didSwap = false;
		bool quantHold = autoSwapQuant && quantize > 0 && clockPeriod > 0 && !boundary;
		if (swapArmed && !quantHold && (useWrap || !sounding || len < 2)) {
			autoSwapQuant = 0;
			swapEngine = (int)(params[PLAY_ENGINE].getValue() + 0.5f);
			beginSwap(fadeFrames);
			swapArmed = 0;
			didSwap = true;
			params[FN_SWAP].setValue(0.f);
			swapOn = 0;
			swapPrevValid = 0;
			len = store.length(store.active);
		}
		float pitchKnob = params[PLAY_PITCH].getValue() + cvOffset(PLAY_PITCH, 48.f);

		float velCable[kSamplerVoices];
		int velChannels = 0;
		bool velAssigned = false;
		for (int i = 0; i < kCvCount; i++) {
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

		float startKnob = params[PLAY_START].getValue() + cvOffset(PLAY_START, 1.f);
		float lenKnob = params[PLAY_LENGTH].getValue() + cvOffset(PLAY_LENGTH, 1.f);
		if (startKnob < 0.f)
			startKnob = 0.f;
		if (startKnob > 1.f)
			startKnob = 1.f;
		if (lenKnob < 0.f)
			lenKnob = 0.f;
		if (lenKnob > 1.f)
			lenKnob = 1.f;
		int engine = (int)(params[PLAY_ENGINE].getValue() + 0.5f);
		if (engine < 0)
			engine = 0;
		if (engine > 2)
			engine = 2;
		int sliceNow = sliceIndexNow(effectiveSliceCount(store.active));
		bool sliceJumped = lastSlice >= 0 && sliceNow != lastSlice;
		bool windowMoved = lastWinOrigin >= 0 && lastWinLen >= 2 && (lastWinOrigin != origin || lastWinLen != win);
		if (windowMoved && lastWinOrigin != origin) {
			for (int c = 0; c < kSamplerVoices; c++) {
				voices[c].loopSeam = 0;
				voices[c].loopLen = 0;
			}
		}
		// Fit keeps the phase in window units, because the region is the
		// timeline. Fit off keeps the absolute sample, so a moving Start or
		// Length does not drag the sound. A slice change is a real jump.
		if (windowMoved && !sliceJumped && !fitActive && !armSeek && win >= 2) {
			bool reverse = motionSign < 0;
			bool looping = playMode == kModeLoop || playMode == kModeLoopGate;
			int oldOrigin = lastWinOrigin;
			double oldAbs[kSamplerVoices];
			for (int c = 0; c < kSamplerVoices; c++) {
				double pos = voices[c].phase;
				double span = (double)lastWinLen;
				while (pos >= span)
					pos -= span;
				while (pos < 0.0)
					pos += span;
				oldAbs[c] = (double)oldOrigin + pos;
			}
			bool wrapped = holdPlayhead(oldOrigin, lastWinLen, origin, win, looping, reverse, engine);
			bool audible = looping && play;
			if (!audible) {
				for (int c = 0; c < kSamplerVoices; c++) {
					if (voices[c].envStage != 0) {
						audible = true;
						break;
					}
				}
			}
			// A seam that is still fading must finish. Re-arming it every
			// sample while the knob moves keeps the old audio alive.
			if (wrapped && audible && !wantRec && seamLeft <= 0) {
				int fade = fadeFrames;
				if (fade > win / 2)
					fade = win / 2;
				if (fade < 2)
					fade = 2;
				armSeam(fade);
				for (int c = 0; c < kSamplerVoices; c++)
					seamPhase[c] = oldAbs[c];
			}
		}
		else if ((windowMoved || sliceJumped) && !wantRec && lastWinLen >= 2 && seamLeft <= 0) {
			bool audible = (playMode == kModeLoop || playMode == kModeLoopGate) && play;
			if (!audible) {
				for (int c = 0; c < kSamplerVoices; c++) {
					if (voices[c].envStage != 0) {
						audible = true;
						break;
					}
				}
			}
			if (audible) {
				int fade = fadeFrames;
				if (fade > win / 2)
					fade = win / 2;
				if (fade < 2)
					fade = 2;
				armSeam(fade);
			}
		}
		lastWinOrigin = origin;
		lastWinLen = win;
		lastSlice = sliceNow;
		if (engine != lastEngine || playMode != lastPlayMode) {
			armSeek = 1;
			lastEngine = engine;
			lastPlayMode = playMode;
		}
		unsigned genNow = store.gen[store.active].load();
		unsigned flatNow = store.flattenSerial[store.active].load();
		bool flattenEdit = flatNow != heardFlatten;
		heardFlatten = flatNow;
		if (genNow != heardGen) {
			heardGen = genNow;
			// Overdub, multiply, and punch-in write the buffer they are playing.
			// That bumps the edit counter. It is not a new take, so the playhead
			// stays where it is. Flattening a finished insert is the same take.
			// A load or a clear still restarts.
			bool selfEdit = odubLive || odubHold || multOn || (wantRec && !recAway) || bufferEdit || ins || flattenEdit;
			if (!selfEdit)
				armSeek = 1;
		}
		bufferEdit = 0;
		odubHold = 0;
		float blur = params[GRAIN_BLUR].getValue() + cvOffset(GRAIN_BLUR, 1.f);
		if (blur < 0.f)
			blur = 0.f;
		if (blur > 1.f)
			blur = 1.f;
		bool phasorOn = false;
		float phasorVolt[kSamplerVoices];
		for (int c = 0; c < kSamplerVoices; c++)
			phasorVolt[c] = 0.f;
		for (int i = 0; i < kCvCount; i++) {
			if (cvAssign[i] != kTargetPhasor || !inputs[CV1_INPUT + i].isConnected())
				continue;
			phasorOn = true;
			for (int c = 0; c < kSamplerVoices; c++) {
				float v = channelVoltage(inputs[CV1_INPUT + i], c);
				if (!samplerFinite(v))
					v = 0.f;
				if (v < 0.f)
					v = 0.f;
				if (v > 10.f)
					v = 10.f;
				phasorVolt[c] = v;
			}
		}

		if (requestClear) {
			int which = requestClear;
			requestClear = 0;
			clearBuffers(which);
			len = store.length(store.active);
		}
		if (requestCrop) {
			requestCrop = 0;
			bool region = startKnob > 0.001f || lenKnob < 0.999f;
			if (region && len >= 2 && win >= 2 && (origin > 0 || win < len)) {
				int base = store.origin[store.active];
				int keptOrigin = origin;
				int keptWin = win;
				int slot = historyOpen(store.active, kHistCrop, "XFX Sampler crop");
				if (slot >= 0) {
					hist[slot].cropStart = origin;
					hist[slot].cropKeep = win;
					hist[slot].cropFade = 0;
				}
				store.setOrigin(store.active, base + origin);
				store.setLength(store.active, win);
				scaleBeats(store.active, len, win);
				if (slot >= 0) {
					hist[slot].playStart = params[PLAY_START].getValue();
					hist[slot].playLength = params[PLAY_LENGTH].getValue();
				}
				params[PLAY_START].setValue(0.f);
				params[PLAY_LENGTH].setValue(1.f);
				len = win;
				origin = 0;
				historyClose(slot);
				rebaseAfterCrop(keptOrigin, keptWin, keptOrigin, keptWin);
				markOnsetsDirty(store.active);
			}
			else if (!region && len >= 2) {
				// Keep crop at the same voltage now that 5 V stores at 0.5.
				float thr = 0.5f * std::pow(10.f, cropThresholdDb / 20.f);
				int first = -1;
				int last = -1;
				for (int i = 0; i < len; i++) {
					float sl = 0.f, sr = 0.f;
					store.read(store.active, i, sl, sr);
					float a = std::fabs(sl) > std::fabs(sr) ? std::fabs(sl) : std::fabs(sr);
					if (a >= thr) {
						if (first < 0)
							first = i;
						last = i;
					}
				}
				if (first >= 0) {
					int preroll = (int)(0.005f * args.sampleRate);
					if (preroll < 1)
						preroll = 1;
					int start = first - preroll;
					if (start < 0)
						start = 0;
					int end = last;
					int span = end - start + 1;
					if (span >= 2 && (start > 0 || end < len - 1)) {
						int fadeN = preroll;
						if (fadeN > span / 2)
							fadeN = span / 2;
						if (fadeN < 1)
							fadeN = 1;
						int slot = historyOpen(store.active, kHistCrop, "XFX Sampler crop");
						if (slot >= 0) {
							hist[slot].cropStart = start;
							hist[slot].cropKeep = span;
							hist[slot].cropFade = fadeN;
						}
						if (start > 0) {
							for (int i = 0; i < fadeN; i++) {
								float g = (float)(i + 1) / (float)fadeN;
								float sl = 0.f, sr = 0.f;
								store.read(store.active, start + i, sl, sr);
								store.write(store.active, start + i, sl * g, sr * g);
							}
						}
						if (end < len - 1) {
							for (int i = 0; i < fadeN; i++) {
								float g = (float)(i + 1) / (float)fadeN;
								float sl = 0.f, sr = 0.f;
								store.read(store.active, end - i, sl, sr);
								store.write(store.active, end - i, sl * g, sr * g);
							}
						}
						int base = store.origin[store.active];
						store.setOrigin(store.active, base + start);
						store.setLength(store.active, span);
						scaleBeats(store.active, len, span);
						if (slot >= 0) {
							hist[slot].playStart = params[PLAY_START].getValue();
							hist[slot].playLength = params[PLAY_LENGTH].getValue();
						}
						params[PLAY_START].setValue(0.f);
						params[PLAY_LENGTH].setValue(1.f);
						len = span;
						origin = 0;
						win = span;
						historyClose(slot);
						rebaseAfterCrop(start, span, lastWinOrigin >= 0 ? lastWinOrigin : 0, lastWinLen);
						markOnsetsDirty(store.active);
					}
				}
			}
		}

		int rootNote = (int)(params[PLAY_ROOT].getValue() + 0.5f);
		if (rootNote < 0)
			rootNote = 0;
		if (rootNote > 127)
			rootNote = 127;
		float atkP = params[SAMPLE_ATTACK].getValue();
		float relP = params[SAMPLE_RELEASE].getValue();
		if (atkP < 0.f)
			atkP = 0.f;
		if (atkP > 1.f)
			atkP = 1.f;
		if (relP < 0.f)
			relP = 0.f;
		if (relP > 1.f)
			relP = 1.f;
		if (atkP != envAtkP || relP != envRelP || rateNow != envRate) {
			envAtkP = atkP;
			envRelP = relP;
			envRate = rateNow;
			float atkSec = 0.001f * std::pow(2000.f, atkP);
			float relSec = 0.002f * std::pow(2500.f, relP);
			envAtkN = (int)(atkSec * args.sampleRate);
			envRelN = (int)(relSec * args.sampleRate);
			if (envAtkN < 1)
				envAtkN = 1;
			if (envRelN < 1)
				envRelN = 1;
		}
		int atkN = envAtkN;
		int relN = envRelN;
		// A polyphonic Loop release uses the Release knob, and never shorter
		// than the 15 ms declick used by the monitor crossfade.
		int polyRelN = relN;
		int declickN = (int)(0.015f * args.sampleRate + 0.5f);
		if (declickN < 1)
			declickN = 1;
		if (polyRelN < declickN)
			polyRelN = declickN;
		int polyAtkN = atkN;
		if (polyAtkN < declickN)
			polyAtkN = declickN;
		bool polyLoop = playMode == kModeLoop && multiGate;
		float velAmt = params[SAMPLE_VEL].getValue();
		if (velAmt < 0.f)
			velAmt = 0.f;
		if (velAmt > 1.f)
			velAmt = 1.f;

		int voiceLimit = numChannels;
		if (playMode != kModeLoop) {
			for (int c = numChannels; c < kSamplerVoices; c++) {
				if (voices[c].envStage != 0)
					voiceLimit = c + 1;
			}
		}

		float outL[kSamplerVoices];
		float outR[kSamplerVoices];
		float sumL = 0.f;
		float sumR = 0.f;
		bool jobRun[kSamplerVoices];
		bool jobGate[kSamplerVoices];
		float jobRate[kSamplerVoices];
		float jobSpeed[kSamplerVoices];
		float jobTime[kSamplerVoices];
		SamplerRender jobRender[kSamplerVoices];
		float jobL[kSamplerVoices];
		float jobR[kSamplerVoices];
		for (int c = 0; c < kSamplerVoices; c++) {
			outL[c] = 0.f;
			outR[c] = 0.f;
			jobRun[c] = false;
			jobGate[c] = false;
			jobRate[c] = 1.f;
			jobSpeed[c] = 1.f;
			jobTime[c] = 1.f;
			jobL[c] = 0.f;
			jobR[c] = 0.f;
		}
		float grainSizeNow = 0.f;
		float grainDensityNow = 0.f;
		float grainPositionNow = 0.f;
		float grainSprayNow = 0.f;
		float grainScanNow = 1.f;
		float grainShapeNow = 0.f;
		float grainDetuneNow = 0.f;
		float grainSpreadNow = 0.f;
		if (engine == 2) {
			grainSizeNow = params[GRAIN_SIZE].getValue() + cvOffset(GRAIN_SIZE, 1.f);
			grainDensityNow = params[GRAIN_DENSITY].getValue() + cvOffset(GRAIN_DENSITY, 1.f);
			grainPositionNow = grainStartNow();
			grainSprayNow = params[GRAIN_SPRAY].getValue() + cvOffset(GRAIN_SPRAY, 1.f);
			grainScanNow = params[GRAIN_SCAN].getValue() + cvOffset(GRAIN_SCAN, 4.f);
			grainShapeNow = params[GRAIN_SHAPE].getValue();
			grainDetuneNow = params[GRAIN_DETUNE].getValue();
			grainSpreadNow = params[GRAIN_SPREAD].getValue();
		}
		for (int c = 0; c < voiceLimit; c++) {
			if (c < numChannels)
				voices[c].srcCh = c;
			voices[c].readValid = 0;
			float volts = 0.f;
			if (inputs[VOCT_INPUT].isConnected())
				volts = channelVoltage(inputs[VOCT_INPUT], c);
			if (!samplerFinite(volts))
				volts = 0.f;
			// Slice mode uses V/Oct to pick the slice. Pitch stays on the knobs.
			float pitchVolts = sliceKeyMode() ? 0.f : volts;
			int note = rootNote;
			if (inputs[VOCT_INPUT].isConnected())
				note = samplerNote(pitchVolts);
			bool gate = false;
			if (playMode != kModeLoop || multiGate) {
				if (c < numChannels && inputs[GATE_INPUT].isConnected()) {
					float gv = channelVoltage(inputs[GATE_INPUT], c);
					if (!samplerFinite(gv))
						gv = 0.f;
					gate = gv >= 1.f;
				}
				else if (c == 0 && !inputs[GATE_INPUT].isConnected() && params[FN_PLAY].getValue() > 0.5f) {
					gate = true;
				}
				bool rising = gate && !voices[c].gateWas;
				bool falling = !gate && voices[c].gateWas;
				voices[c].gateWas = gate ? 1 : 0;
				// A held gate that moves to another in-range note retriggers that slice.
				if (sliceKeyMode() && gate && !rising && win >= 2) {
					int bounds[65];
					int n = currentSliceBounds(store.active, bounds, 65);
					int next = voctSliceIndex(volts, n);
					if (next >= 0 && next != voiceSlice[c])
						rising = true;
				}
				if (rising) {
					float sampled = 10.f;
					if (inputs[VEL_INPUT].isConnected()) {
						sampled = channelVoltage(inputs[VEL_INPUT], c);
						if (!samplerFinite(sampled))
							sampled = 0.f;
						if (sampled < 0.f)
							sampled = 0.f;
						if (sampled > 10.f)
							sampled = 10.f;
					}
					else if (velAssigned)
						sampled = (c < velChannels) ? velCable[c] : velCable[0];
					voices[c].noteVel = sampled;
				}
				if (rising && win >= 2) {
					if (sliceKeyMode() && !latchVoiceSlice(c, volts))
						rising = false;
				}
				if (rising && win >= 2) {
					int parked = -1;
					if (voices[c].envStage != 0 && voices[c].env > 1e-3f)
						parked = parkRelease(c, numChannels);
					if (parked >= 0) {
						if (parked + 1 > voiceLimit)
							voiceLimit = parked + 1;
						voices[c].tailLeft = 0;
					}
					else if (voices[c].envStage != 0) {
						// No free voice for the release. A short ramp is the
						// fallback so the restart does not click.
						int fade = recordFadeFrames(args.sampleRate);
						voices[c].tailN = fade;
						voices[c].tailLeft = fade;
						voices[c].tailL = voices[c].lastL;
						voices[c].tailR = voices[c].lastR;
					}
					voices[c].seek = 1;
					voices[c].played = 0.0;
					// A retrigger on this voice keeps the level it already has.
					// Snapping to 0 clicks, and the attack then rises from there.
					// A parked release is a different voice, so this one starts at 0.
					if (parked >= 0 || voices[c].envStage == 0)
						voices[c].env = 0.f;
					voices[c].envStage = 1;
					voices[c].endRelease = 0;
					voices[c].releaseLeft = 0;
					voices[c].releaseStep = 0.f;
				}
				if ((playMode == kModeOneShotGate || playMode == kModeLoopGate) && falling && voices[c].envStage != 0 && voices[c].envStage != 3)
					voices[c].envStage = 3;
				// Polyphonic Loop plays at full level while the gate is held, including
				// a gate that was already high when Loop became active. A falling gate
				// takes the same release ramp as Loop gated, so the voice is not cut.
				if (polyLoop && gate && voices[c].envStage != 3) {
					if (voices[c].envStage == 0) {
						voices[c].seek = 1;
						voices[c].played = 0.0;
						voices[c].env = 0.f;
						voices[c].envStage = 1;
					}
				}
				if (polyLoop && falling && voices[c].envStage != 0) {
					if (voices[c].env < 0.001f)
						voices[c].env = 1.f;
					voices[c].envStage = 3;
				}
			}
			float vel = voices[c].noteVel;
			if (playMode == kModeLoop) {
				vel = 10.f;
				if (inputs[VEL_INPUT].isConnected()) {
					vel = channelVoltage(inputs[VEL_INPUT], c);
					if (!samplerFinite(vel))
						vel = 0.f;
					if (vel < 0.f)
						vel = 0.f;
					if (vel > 10.f)
						vel = 10.f;
				}
				else if (velAssigned)
					vel = (c < velChannels) ? velCable[c] : velCable[0];
			}
			voices[c].level = 1.f;
			voices[c].zone = -1;
			bool audible = true;
			int useRoot = rootNote;
			int semisNote = note;
			if (zoneCount > 0) {
				int z = samplerMatchZone(zones, zoneCount, note, vel);
				voices[c].zone = z;
				if (z < 0) {
					audible = false;
				}
				else {
					useRoot = zones[z].root;
					semisNote = zones[z].track ? note : useRoot;
					voices[c].level = samplerZoneGain(zones[z], vel);
				}
			}
			if (voices[c].ratioNote != semisNote || voices[c].ratioRoot != useRoot || voices[c].ratioPitch != pitchKnob) {
				voices[c].cachedRatio = std::pow(2.f, ((float)(semisNote - useRoot) + pitchKnob) / 12.f);
				voices[c].ratioNote = semisNote;
				voices[c].ratioRoot = useRoot;
				voices[c].ratioPitch = pitchKnob;
			}
			float ratio = voices[c].cachedRatio;
			// Idle voices still track V/Oct, but they do not need reader setup
			// until a note or a loop is sounding.
			bool loopSounding = (playMode == kModeLoop || playMode == kModeLoopGate) && play;
			if (polyLoop)
				loopSounding = gate || voices[c].envStage == 3;
			if (!loopSounding && voices[c].envStage == 0 && voices[c].tailLeft <= 0 && swapLeft <= 0 && seamLeft <= 0)
				continue;
			float velGain = 1.f - velAmt * (1.f - vel / 10.f);
			if (velGain < 0.f)
				velGain = 0.f;
			voices[c].level *= velGain;
			if (!audible && playMode != kModeLoop)
				voices[c].envStage = 0;
			if (!audible && playMode != kModeLoop)
				voices[c].envStage = 0;
			float sampleL = 0.f;
			float sampleR = 0.f;
			float glide = params[PLAY_GLIDE].getValue();
			float follow = 1.f;
			if (glide > 0.001f) {
				float tau = glide * 2.f * args.sampleRate;
				if (tau < 1.f)
					tau = 1.f;
				follow = 1.f - std::exp(-1.f / tau);
			}
			float targetRate = speed * ratio;
			glideRate[c] += (targetRate - glideRate[c]) * follow;
			float usedRate = glide <= 0.001f ? targetRate : glideRate[c];
			float usedSpeed = ratio != 0.f ? usedRate / ratio : usedRate;
			if (glide > 0.001f)
				glidePitch[c] += (ratio - glidePitch[c]) * follow;
			else
				glidePitch[c] = ratio;
			float musical = glidePitch[c];
			float pitched = musical < 0.001f ? 0.001f : musical;
			SamplerRender render;
			render.alignMemo = &alignMemo;
			render.engine = engine;
			// OFF is tape: the read rate is Speed times the musical ratio, so
			// pitch and time move together. RESAMPLE keeps Speed as time and
			// the musical ratio as pitch. GRANULAR uses that same split.
			if (engine == 0) {
				render.timeRate = usedSpeed;
				render.pitchRatio = ratio;
			}
			else if (engine == 1) {
				render.timeRate = speed;
				render.pitchRatio = pitched;
			}
			else {
				render.timeRate = usedSpeed;
				render.pitchRatio = musical;
			}
			if (fitActive) {
				int keepPitch = fitMode.load() == 1;
				if (engine == 1) {
					// Fit changes timing only. Pitch stays the knob and V/Oct.
					render.timeRate = speed * fitTime;
					render.pitchRatio = pitched;
				}
				else if (keepPitch) {
					// OFF and GRANULAR keep-pitch use the RESAMPLE reader.
					render.engine = 1;
					render.timeRate = usedSpeed * fitTime;
					render.pitchRatio = musical;
				}
				else if (engine == 0) {
					render.timeRate = usedSpeed * fitTime;
					render.pitchRatio = ratio;
				}
				else {
					render.timeRate = usedSpeed * fitTime;
					render.pitchRatio = musical * fitTime;
				}
				// A stable clock already lands on the downbeat. A small miss is
				// spread across the next beat so the loop does not click.
				bool plain = std::fabs(ratio - 1.f) < 0.001f && std::fabs(std::fabs(speed) - 1.f) < 0.02f;
				bool whole = origin == 0 && win == len;
				if (!armSeek && !voices[c].seek && !keepPitch && engine == 0 && plain && whole && clockEdge && fitBeats > 0 && (syncBeat % fitBeats) == 0) {
					double err = voices[c].phase;
					if (err > (double)win * 0.5)
						err -= (double)win;
					if (err < -1.0 || err > 1.0) {
						fitCorrect[c] = err;
						int span = (int)tempoSpb;
						if (span < 1)
							span = 1;
						fitCorrectSpan[c] = span;
						fitCorrectLeft[c] = span;
					}
				}
				if (!armSeek && !voices[c].seek && !keepPitch && engine == 0 && plain && fitCorrectLeft[c] > 0 && fitCorrectSpan[c] > 0) {
					float corr = (float)(-fitCorrect[c] / (double)fitCorrectSpan[c]);
					float cap = 0.02f * std::fabs(render.timeRate);
					if (cap < 1e-4f)
						cap = 1e-4f;
					if (corr > cap)
						corr = cap;
					if (corr < -cap)
						corr = -cap;
					render.timeRate += corr;
					fitCorrectLeft[c]--;
				}
			}
			render.interp = interp;
			render.sampleRate = args.sampleRate;
			render.blur = blur;
			render.grainSize = grainSizeNow;
			render.grainDensity = grainDensityNow;
			render.grainPosition = grainPositionNow;
			render.grainSpray = grainSprayNow;
			render.grainScan = grainScanNow;
			if (render.grainSize < 0.f) render.grainSize = 0.f;
			if (render.grainSize > 1.f) render.grainSize = 1.f;
			if (render.grainDensity < 0.f) render.grainDensity = 0.f;
			if (render.grainDensity > 1.f) render.grainDensity = 1.f;
			if (render.grainPosition < 0.f) render.grainPosition = 0.f;
			if (render.grainPosition > 1.f) render.grainPosition = 1.f;
			if (render.grainSpray < 0.f) render.grainSpray = 0.f;
			if (render.grainSpray > 1.f) render.grainSpray = 1.f;
			render.grainShape = grainShapeNow;
			render.grainWindow = personality == 3 ? (int)(params[GRAIN_WINDOW].getValue() + 0.5f) : 0;
			render.grainDetune = grainDetuneNow;
			render.grainSpread = grainSpreadNow;
			render.holdPhase = 0;
			render.loopFade = 0;
			render.looping = (playMode == kModeLoop || playMode == kModeLoopGate) ? 1 : 0;
			// Loop Fade is the wrap crossfade. It used to be a fixed 8 ms, so
			// the knob changed the bank swap and nothing else. A window shorter
			// than the fade uses half the window, including a slice at full length.
			if ((playMode == kModeLoop || playMode == kModeLoopGate) && win >= 4) {
				int fade = fadeFrames;
				if (fade > win / 2)
					fade = win / 2;
				if (fade >= 2)
					render.loopFade = fade;
			}
			int voiceWinNow = win;
			if (sliceKeyMode() && voiceWin[c] >= 2)
				voiceWinNow = voiceWin[c];
			bool didSeek = (voices[c].seek || armSeek) && voiceWinNow >= 2;
			if (didSeek)
				swapPrevValid = 0;
			if (didSeek) {
				// A gate edge already stored the tail. Any other restart of a
				// voice that is still sounding, such as a new window, ramps too.
				if (voices[c].envStage != 0 && voices[c].tailLeft <= 0) {
					int fade = recordFadeFrames(args.sampleRate);
					voices[c].tailN = fade;
					voices[c].tailLeft = fade;
					voices[c].tailL = voices[c].lastL;
					voices[c].tailR = voices[c].lastR;
				}
				samplerVoiceSeek(voices[c], voiceWinNow, motionSign < 0, (c / 2) * 128);
				endHold[c] = 0;
			}
			// The clock phase keeps counting while the voice is idle. A gate
			// rise or PLAY starts at Start. The fit rate, not that phase,
			// is what makes the region last N clocks.
			if (phasorOn && voiceWinNow >= 2) {
				// 0 V is the start of the region and 10 V is the end. The trim
				// knob is not applied: this is a position, like Velocity.
				double pos = (double)(phasorVolt[c] / 10.f) * (double)voiceWinNow;
				if (pos < 0.0)
					pos = 0.0;
				if (pos >= (double)voiceWinNow)
					pos = (double)voiceWinNow - 1e-4;
				voices[c].phase = pos;
				voices[c].analysis = pos;
				voices[c].grainScanPos = pos;
				voices[c].readPos = pos;
				render.holdPhase = 1;
			}
			bool runVoice = false;
			if (polyLoop)
				runVoice = audible && voiceWinNow >= 2 && ((c < numChannels && gate) || voices[c].envStage == 3);
			else if (playMode == kModeLoop)
				runVoice = play && audible && voiceWinNow >= 2;
			else
				runVoice = voices[c].envStage != 0 && audible && voiceWinNow >= 2;
			jobRun[c] = runVoice;
			jobGate[c] = gate;
			jobRate[c] = usedRate;
			jobSpeed[c] = usedSpeed;
			jobTime[c] = std::fabs(render.timeRate);
			jobRender[c] = render;
		}
		alignMemo.polyVoices = voiceLimit;
		alignMemo.rowBudget = voiceLimit > 1 ? 2 : 16;
		alignMemo.grainBudget = voiceLimit > 1 ? 1 : 4;
		alignMemo.rebuildBudget = voiceLimit > 1 ? 2 : 16;
		for (int c = 0; c + 1 < voiceLimit; c += 2) {
			if (jobRun[c])
				samplerVoiceRender(voices[c], store, store.active, sliceKeyMode() && voiceWin[c] >= 2 ? voiceOrigin[c] : origin, sliceKeyMode() && voiceWin[c] >= 2 ? voiceWin[c] : win, jobRender[c], jobL[c], jobR[c]);
			if (jobRun[c + 1])
				samplerVoiceRender(voices[c + 1], store, store.active, sliceKeyMode() && voiceWin[c + 1] >= 2 ? voiceOrigin[c + 1] : origin, sliceKeyMode() && voiceWin[c + 1] >= 2 ? voiceWin[c + 1] : win, jobRender[c + 1], jobL[c + 1], jobR[c + 1]);
		}
		if (voiceLimit % 2 == 1 && jobRun[voiceLimit - 1]) {
			int c = voiceLimit - 1;
			samplerVoiceRender(voices[c], store, store.active, sliceKeyMode() && voiceWin[c] >= 2 ? voiceOrigin[c] : origin, sliceKeyMode() && voiceWin[c] >= 2 ? voiceWin[c] : win, jobRender[c], jobL[c], jobR[c]);
		}
		for (int c = 0; c < voiceLimit; c++) {
			float sampleL = jobL[c];
			float sampleR = jobR[c];
			float usedRate = jobRate[c];
			float usedSpeed = jobSpeed[c];
			bool gate = jobGate[c];
			bool voiceSounding = voices[c].envStage != 0 || ((playMode == kModeLoop || playMode == kModeLoopGate) && play);
			if (swapLeft > 0 && swapLen >= 2 && (voiceSounding || std::fabs(voices[c].lastL) > 1e-6f || std::fabs(voices[c].lastR) > 1e-6f)) {
				float t = swapTotal > 0 ? (float)swapLeft / (float)swapTotal : 0.f;
				if (t < 0.f)
					t = 0.f;
				if (t > 1.f)
					t = 1.f;
				float fadeOut = std::sqrt(t);
				float fadeIn = std::sqrt(1.f - t);
				float ol, orr;
				if (swapEngine == 0) {
					double pos = swapPhase[c];
					double slen = (double)swapLen;
					while (pos >= slen)
						pos -= slen;
					while (pos < 0.0)
						pos += slen;
					int i0 = (int)pos;
					float frac = (float)(pos - (double)i0);
					if (i0 < 0)
						i0 = 0;
					if (i0 >= swapLen)
						i0 = swapLen - 1;
					int i1 = i0 + 1;
					if (i1 >= swapLen)
						i1 = 0;
					float l0, r0, l1, r1;
					store.read(swapBuffer, i0, l0, r0);
					store.read(swapBuffer, i1, l1, r1);
					ol = (l0 + (l1 - l0) * frac) * voices[c].level;
					orr = (r0 + (r1 - r0) * frac) * voices[c].level;
					swapPhase[c] += (double)speed;
				}
				else {
					ol = swapHoldL[c];
					orr = swapHoldR[c];
				}
				sampleL = ol * fadeOut + sampleL * fadeIn;
				sampleR = orr * fadeOut + sampleR * fadeIn;
			}
			// The seam blends the raw loop point back in. Tape is reading that
			// point; a pitched or stretched voice is not, and the blend clicks.
			bool seamAudible = ((playMode == kModeLoop || playMode == kModeLoopGate) && play) || voices[c].envStage != 0;
			if (seamAudible && seamLeft > 0 && seamLen >= 2) {
				float ol, orr;
				if (engine == 0) {
					double pos = seamPhase[c];
					double slen = (double)seamLen;
					while (pos >= slen)
						pos -= slen;
					while (pos < 0.0)
						pos += slen;
					store.read(seamBuffer, (int)pos, ol, orr);
					ol *= voices[c].level;
					orr *= voices[c].level;
					seamPhase[c] += (double)speed;
				}
				else {
					// The stretch and grain readers are not at seamPhase.
					// Fade from the sample that was sounding when the seam armed.
					ol = seamHoldL[c];
					orr = seamHoldR[c];
				}
				float denom = seamTotal > 0 ? (float)seamTotal : 32.f;
				float t = (float)seamLeft / denom;
				if (t < 0.f)
					t = 0.f;
				if (t > 1.f)
					t = 1.f;
				float fadeOut = std::sqrt(t);
				float fadeIn = std::sqrt(1.f - t);
				sampleL = ol * fadeOut + sampleL * fadeIn;
				sampleR = orr * fadeOut + sampleR * fadeIn;
			}
			int endWin = (sliceKeyMode() && voiceWin[c] >= 2) ? voiceWin[c] : win;
			if (playMode == kModeLoopGate && windowMoved && loopHeard[c] && voices[c].readValid && loopDeclick[c] <= 0) {
				float jump = std::fabs(sampleL - voices[c].lastL);
				float jumpR = std::fabs(sampleR - voices[c].lastR);
				if (jumpR > jump)
					jump = jumpR;
				if (jump > 0.075f) {
					int fade = fadeFrames;
					if (fade < 16)
						fade = 16;
					if (fade > 64)
						fade = 64;
					loopDeclickN[c] = fade;
					loopDeclick[c] = fade;
					loopDeclickL[c] = voices[c].lastL;
					loopDeclickR[c] = voices[c].lastR;
				}
			}
			if (playMode == kModeLoopGate && loopDeclick[c] > 0) {
				int n = loopDeclickN[c] > 1 ? loopDeclickN[c] : 1;
				float u = 1.f - (float)loopDeclick[c] / (float)n;
				if (u < 0.f)
					u = 0.f;
				if (u > 1.f)
					u = 1.f;
				float w = u * u * (3.f - 2.f * u);
				sampleL = loopDeclickL[c] * (1.f - w) + sampleL * w;
				sampleR = loopDeclickR[c] * (1.f - w) + sampleR * w;
				loopDeclick[c]--;
			}
			if (playMode != kModeLoop && voices[c].envStage != 0 && endWin >= 2) {
				// The end point is the rate the reader just used. Keep-pitch plays
				// through the RESAMPLE reader while the engine param stays OFF
				// or GRANULAR, so the param is not the reader. RESAMPLE's rate
				// is Speed, or Speed times the clock fit, and never Pitch.
				int readEngine = jobRender[c].engine;
				float step = readEngine == 1 ? jobTime[c] : (readEngine == 0 ? std::fabs(usedRate) : std::fabs(usedSpeed));
				if (readEngine == 2) {
					// One pass at the scan rate. Pitch is not part of the count,
					// so +24 does not play the region four times.
					float scan = jobRender[c].grainScan;
					if (scan < 0.f)
						scan = -scan;
					step *= scan;
				}
				if (step < 1e-4f)
					step = 1e-4f;
				double playedBefore = voices[c].played;
				voices[c].played += (double)step;
				bool loopHeld = playMode == kModeLoopGate && gate && !gateStopsAtEnd;
				// Release can finish on the last sample before `played` lands on `win`.
				// The reader clamp holds a one-shot at endWin - 1e-4. Use that same
				// limit here, and treat a played count that does not advance as the end.
				bool reachedEnd = voices[c].played >= (double)endWin - (double)step;
				if (loopHeld)
					reachedEnd = voices[c].played >= (double)endWin;
				if (!loopHeld && voices[c].readValid && voices[c].readPos >= (double)endWin - 1e-4)
					reachedEnd = true;
				if (!loopHeld && !(voices[c].played > playedBefore))
					reachedEnd = true;
				if (!loopHeld && (playMode == kModeOneShot || playMode == kModeOneShotGate)) {
					// The tape reader holds on the last frame until played catches up.
					// If that hold lasts longer than twice the end fade, fire EOC anyway.
					bool held = voices[c].readValid && voices[c].readPos >= (double)endWin - 1e-4;
					if (held && voices[c].endTrig <= 0) {
						endHold[c]++;
						int fade = relN;
						if (fade < 1)
							fade = 1;
						if (endHold[c] > fade * 2)
							reachedEnd = true;
					}
					else
						endHold[c] = 0;
				}
				if (reachedEnd) {
					if (voices[c].endTrig <= 0) {
						voices[c].endTrig = (int)(0.005f * args.sampleRate);
						if (voices[c].endTrig < 1)
							voices[c].endTrig = 1;
					}
					if (loopHeld) {
						while (voices[c].played >= (double)endWin)
							voices[c].played -= (double)endWin;
					}
					else if ((playMode == kModeOneShot || playMode == kModeOneShotGate) && !voices[c].endRelease) {
						// Hold the end fade until attack has risen. A long
						// release on a short window used to enter release at 0.
						if (voices[c].envStage == 2 || voices[c].env >= 1.f) {
							voices[c].envStage = 3;
							voices[c].endRelease = 1;
							voices[c].releaseLeft = 1;
							voices[c].releaseStep = voices[c].env;
						}
					}
					else if (!voices[c].endRelease) {
						voices[c].envStage = 3;
					}
				}
				double windowSamples = (double)endWin / (double)step;
				int attackSpan = atkN;
				if ((double)atkN + (double)relN > windowSamples) {
					int cap = (int)(windowSamples * 0.5);
					if (cap < 1)
						cap = 1;
					if (attackSpan > cap)
						attackSpan = cap;
				}
				if (voices[c].envStage == 1) {
					voices[c].env += 1.f / (float)attackSpan;
					if (voices[c].env >= 1.f) {
						voices[c].env = 1.f;
						voices[c].envStage = 2;
					}
				}
				// Attack rises before any end-of-window release. Starting that
				// release on sample 0 left the envelope at zero.
				if ((playMode == kModeOneShot || playMode == kModeOneShotGate) && voices[c].envStage == 2) {
					double remain = ((double)endWin - voices[c].played) / (double)step;
					bool attackDone = voices[c].env >= 1.f || voices[c].played >= (double)attackSpan;
					if (attackDone && remain <= (double)relN) {
						voices[c].envStage = 3;
						voices[c].endRelease = 1;
						double fade = (double)relN;
						if (remain < fade)
							fade = remain;
						if (fade < 1.0)
							fade = 1.0;
						voices[c].releaseLeft = (int)(fade + 0.5);
						if (voices[c].releaseLeft < 1)
							voices[c].releaseLeft = 1;
						voices[c].releaseStep = voices[c].env / (float)voices[c].releaseLeft;
					}
				}
				else if (voices[c].envStage == 1 && (playMode == kModeOneShot || playMode == kModeOneShotGate) && (double)atkN + (double)relN > windowSamples && voices[c].played >= (double)attackSpan) {
					// The capped attack has reached its peak. Fade from here
					// across whatever window is left.
					double remain = ((double)endWin - voices[c].played) / (double)step;
					voices[c].envStage = 3;
					voices[c].endRelease = 1;
					double fade = remain;
					if (fade < 1.0)
						fade = 1.0;
					voices[c].releaseLeft = (int)(fade + 0.5);
					if (voices[c].releaseLeft < 1)
						voices[c].releaseLeft = 1;
					voices[c].releaseStep = voices[c].env / (float)voices[c].releaseLeft;
				}
				if (voices[c].envStage == 3) {
					if (voices[c].endRelease) {
						// The end fade follows the playhead. A speed drop during
						// that fade used to finish the envelope before the region
						// ended, and the voice stopped with no EOC pulse.
						double remain = ((double)endWin - voices[c].played) / (double)step;
						if (remain < 1.0)
							remain = 1.0;
						if (!reachedEnd) {
							voices[c].releaseLeft = (int)(remain + 0.5);
							if (voices[c].releaseLeft < 1)
								voices[c].releaseLeft = 1;
							voices[c].releaseStep = voices[c].env / (float)voices[c].releaseLeft;
							voices[c].env -= voices[c].releaseStep;
							if (voices[c].env < 0.f)
								voices[c].env = 0.f;
						}
						else {
							voices[c].env = 0.f;
						}
					}
					else
						voices[c].env -= 1.f / (float)relN;
					if (voices[c].env <= 0.f && (!voices[c].endRelease || reachedEnd)) {
						voices[c].env = 0.f;
						voices[c].envStage = 0;
						voices[c].endRelease = 0;
						voices[c].releaseLeft = 0;
						for (int g = 0; g < kSamplerGrains; g++) {
							voices[c].grainLen[g] = 0;
							voices[c].grainAge[g] = 0;
						}
						voices[c].grainTimer = 0;
					}
				}
				sampleL *= voices[c].env;
				sampleR *= voices[c].env;
				if (voices[c].tailLeft > 0) {
					int n = voices[c].tailN > 1 ? voices[c].tailN : 1;
					float u = 1.f - (float)voices[c].tailLeft / (float)n;
					if (u < 0.f)
						u = 0.f;
					if (u > 1.f)
						u = 1.f;
					// Smoothstep, so the ramp leaves and arrives flat.
					float w = u * u * (3.f - 2.f * u);
					sampleL = voices[c].tailL * (1.f - w) + sampleL * w;
					sampleR = voices[c].tailR * (1.f - w) + sampleR * w;
					voices[c].tailLeft--;
				}
			}
			if (polyLoop && voices[c].envStage == 1 && win >= 2) {
				voices[c].env += 1.f / (float)polyAtkN;
				if (voices[c].env >= 1.f) {
					voices[c].env = 1.f;
					voices[c].envStage = 2;
				}
				sampleL *= voices[c].env;
				sampleR *= voices[c].env;
			}
			if (polyLoop && voices[c].envStage == 3 && win >= 2) {
				voices[c].env -= 1.f / (float)polyRelN;
				if (voices[c].env <= 0.f) {
					voices[c].env = 0.f;
					voices[c].envStage = 0;
					for (int g = 0; g < kSamplerGrains; g++) {
						voices[c].grainLen[g] = 0;
						voices[c].grainAge[g] = 0;
					}
					voices[c].grainTimer = 0;
				}
				sampleL *= voices[c].env;
				sampleR *= voices[c].env;
			}
			if (polyLoop && voices[c].tailLeft > 0) {
				int n = voices[c].tailN > 1 ? voices[c].tailN : 1;
				float u = 1.f - (float)voices[c].tailLeft / (float)n;
				if (u < 0.f)
					u = 0.f;
				if (u > 1.f)
					u = 1.f;
				float w = u * u * (3.f - 2.f * u);
				sampleL = voices[c].tailL * (1.f - w) + sampleL * w;
				sampleR = voices[c].tailR * (1.f - w) + sampleR * w;
				voices[c].tailLeft--;
			}
			// A shrinking loop can change the wrap slip while the playhead is
			// inside the fade. The read then jumps. Crossfade that jump from
			// the sample that was just sounding.
			if (playMode == kModeLoop && windowMoved && loopHeard[c] && voices[c].readValid && loopDeclick[c] <= 0) {
				float jump = std::fabs(sampleL - voices[c].lastL);
				float jumpR = std::fabs(sampleR - voices[c].lastR);
				if (jumpR > jump)
					jump = jumpR;
				if (jump > 0.075f) {
					int fade = fadeFrames;
					if (fade < 16)
						fade = 16;
					if (fade > 64)
						fade = 64;
					loopDeclickN[c] = fade;
					loopDeclick[c] = fade;
					loopDeclickL[c] = voices[c].lastL;
					loopDeclickR[c] = voices[c].lastR;
				}
			}
			if (playMode == kModeLoop && loopDeclick[c] > 0) {
				int n = loopDeclickN[c] > 1 ? loopDeclickN[c] : 1;
				float u = 1.f - (float)loopDeclick[c] / (float)n;
				if (u < 0.f)
					u = 0.f;
				if (u > 1.f)
					u = 1.f;
				float w = u * u * (3.f - 2.f * u);
				sampleL = loopDeclickL[c] * (1.f - w) + sampleL * w;
				sampleR = loopDeclickR[c] * (1.f - w) + sampleR * w;
				loopDeclick[c]--;
			}
			loopHeard[c] = voices[c].readValid ? 1 : 0;
			voices[c].lastL = sampleL;
			voices[c].lastR = sampleR;
			if (!samplerFinite(sampleL))
				sampleL = 0.f;
			if (!samplerFinite(sampleR))
				sampleR = 0.f;
			outL[c] = sampleL * 10.f;
			outR[c] = sampleR * 10.f;
			if (outL[c] > 11.f) outL[c] = 11.f;
			if (outL[c] < -11.f) outL[c] = -11.f;
			if (outR[c] > 11.f) outR[c] = 11.f;
			if (outR[c] < -11.f) outR[c] = -11.f;
			sumL += outL[c];
			sumR += outR[c];
		}

		{
			int shown = store.active;
			float primary = -1.f;
			for (int c = 0; c < kSamplerVoices; c++) {
				float norm = -1.f;
				int headOrigin = (sliceKeyMode() && voiceWin[c] >= 2) ? voiceOrigin[c] : origin;
				int headWin = (sliceKeyMode() && voiceWin[c] >= 2) ? voiceWin[c] : win;
				if (c >= voiceLimit) {
					if (playheadCh[c].load(std::memory_order_relaxed) >= 0.f)
						playheadCh[c].store(-1.f, std::memory_order_relaxed);
					continue;
				}
				if (c < voiceLimit && voices[c].readValid && headWin >= 2) {
					double pos = voices[c].readPos;
					double span = (double)headWin;
					while (pos >= span)
						pos -= span;
					while (pos < 0.0)
						pos += span;
					double total = (double)len;
					if (total > 1.0)
						norm = (float)(((double)headOrigin + pos) / total);
					if (norm < 0.f)
						norm = 0.f;
					else if (norm > 1.f)
						norm = 1.f;
					if (primary < 0.f)
						primary = norm;
				}
				playheadCh[c].store(norm, std::memory_order_relaxed);
			}
			playheadNorm.store(primary, std::memory_order_release);
			// Release after the channel stores so the display's acquire sees them.
			playheadBuffer.store(shown, std::memory_order_release);
			// A wrap is the playhead jumping from the end back to the start, or
			// the other way in reverse. A seek clears swapPrevValid above.
			heardWrap = 0;
			int wrapWin = win;
			if (sliceKeyMode() && voiceWin[0] >= 2)
				wrapWin = voiceWin[0];
			if (swapPrevValid && voices[0].readValid && wrapWin >= 2) {
				double pos = voices[0].readPos;
				double span = (double)wrapWin;
				while (pos >= span)
					pos -= span;
				while (pos < 0.0)
					pos += span;
				// Forward playback only jumps backward when the region wraps.
				// Reverse only jumps forward. A seek clears the previous sample.
				if (motionSign > 0 && swapPrevPos - pos > 1.0)
					heardWrap = 1;
				if (motionSign < 0 && pos - swapPrevPos > 1.0)
					heardWrap = 1;
			}
			if (voices[0].readValid && wrapWin >= 2) {
				double pos = voices[0].readPos;
				double span = (double)wrapWin;
				while (pos >= span)
					pos -= span;
				while (pos < 0.0)
					pos += span;
				swapPrevPos = pos;
				swapPrevValid = 1;
			}
			else {
				swapPrevValid = 0;
			}
			if (playMode == kModeLoop && play && heardWrap)
				trigLeft = (int)(0.005f * args.sampleRate);
		}
		armSeek = 0;
		if (swapLeft > 0)
			swapLeft--;
		if (seamLeft > 0)
			seamLeft--;
		if (store.status[0])
			statusCode.store(5);
		else if (recLatched)
			statusCode.store(1);
		else if (recAway && store.length(recBuffer) >= 2)
			statusCode.store(recBuffer == 0 ? 3 : 4);
		else if (play || (playMode != kModeLoop && voiceLimit > 0 && voices[0].envStage != 0))
			statusCode.store(2);
		else
			statusCode.store(0);
		float trigV = 0.f;
		if (playMode == kModeLoop && trigLeft > 0) {
			trigV = 10.f;
			trigLeft--;
		}
		float mix = params[LOOP_MIX].getValue() + cvOffset(LOOP_MIX, 1.f);
		if (mix < 0.f)
			mix = 0.f;
		if (mix > 1.f)
			mix = 1.f;
		float wetG = playMode == kModeLoop ? std::sqrt(mix) : 1.f;
		if (personality == 1)
			wetG = mix;
		if (personality == 2) {
			float levelA = params[LEVEL_A].getValue();
			float levelB = params[LEVEL_B].getValue();
			if (levelA < 0.f) levelA = 0.f;
			if (levelA > 1.f) levelA = 1.f;
			if (levelB < 0.f) levelB = 0.f;
			if (levelB > 1.f) levelB = 1.f;
			float activeLevel = store.active ? levelB : levelA;
			float otherLevel = store.active ? levelA : levelB;
			wetG *= activeLevel;
			if (otherLevel > 0.001f && play && store.length(store.active ? 0 : 1) >= 2) {
				int other = store.active ? 0 : 1;
				int otherLen = store.length(other);
				double pos = voices[0].readValid ? voices[0].readPos : 0.0;
				if (otherLen > 1) {
					while (pos >= (double)otherLen)
						pos -= (double)otherLen;
					while (pos < 0.0)
						pos += (double)otherLen;
					int i0 = (int)pos;
					float frac = (float)(pos - (double)i0);
					int i1 = i0 + 1;
					if (i1 >= otherLen)
						i1 = 0;
					float l0, r0, l1, r1;
					store.read(other, i0, l0, r0);
					store.read(other, i1, l1, r1);
					float ol = (l0 + (l1 - l0) * frac) * 10.f * otherLevel * std::sqrt(mix);
					float orr = (r0 + (r1 - r0) * frac) * 10.f * otherLevel * std::sqrt(mix);
					sumL += ol;
					sumR += orr;
					outL[0] += ol;
					outR[0] += orr;
				}
			}
		}
		if (personality == 3)
			wetG = mix;
		float monitorTarget = params[MONITOR_PARAM].getValue() > 0.5f ? 1.f : 0.f;
		float monitorDenom = 0.015f * args.sampleRate;
		float monitorStep = monitorDenom > 1.f ? 1.f / monitorDenom : 1.f;
		if (monitorMix < monitorTarget)
			monitorMix = std::min(monitorTarget, monitorMix + monitorStep);
		else if (monitorMix > monitorTarget)
			monitorMix = std::max(monitorTarget, monitorMix - monitorStep);
		float dryG = monitorMix;
		// Release tails stay on the input channel that started the note.
		// Spare voice slots are an allocation detail, not extra output channels.
		int outCount = numChannels;
		if (outCount < 1)
			outCount = 1;
		if (playMode != kModeLoop) {
			float mixL[kSamplerVoices];
			float mixR[kSamplerVoices];
			for (int c = 0; c < kSamplerVoices; c++) {
				mixL[c] = 0.f;
				mixR[c] = 0.f;
			}
			for (int v = 0; v < voiceLimit; v++) {
				int src = voices[v].srcCh;
				if (src < 0 || src >= outCount)
					src = 0;
				mixL[src] += outL[v];
				mixR[src] += outR[v];
			}
			for (int c = 0; c < outCount; c++) {
				if (mixL[c] > 11.f) mixL[c] = 11.f;
				if (mixL[c] < -11.f) mixL[c] = -11.f;
				if (mixR[c] > 11.f) mixR[c] = 11.f;
				if (mixR[c] < -11.f) mixR[c] = -11.f;
				outL[c] = mixL[c];
				outR[c] = mixR[c];
			}
			float mixedL = 0.f;
			float mixedR = 0.f;
			for (int c = 0; c < outCount; c++) {
				mixedL += outL[c];
				mixedR += outR[c];
			}
			sumL = mixedL;
			sumR = mixedR;
		}
		if (sumMono) {
			float trigMono = trigV;
			if (playMode != kModeLoop) {
				trigMono = 0.f;
				for (int c = 0; c < outCount; c++) {
					if (voices[c].endTrig > 0)
						trigMono = 10.f;
				}
				for (int c = 0; c < kSamplerVoices; c++) {
					if (voices[c].endTrig > 0)
						voices[c].endTrig--;
				}
			}
			outputs[OUT_L_OUTPUT].setChannels(1);
			outputs[OUT_R_OUTPUT].setChannels(1);
			outputs[TRIG_OUTPUT].setChannels(1);
			outputs[OUT_L_OUTPUT].setVoltage(sumL * wetG + dryL * dryG, 0);
			outputs[OUT_R_OUTPUT].setVoltage(sumR * wetG + dryR * dryG, 0);
			outputs[TRIG_OUTPUT].setVoltage(trigMono, 0);
		}
		else {
			outputs[OUT_L_OUTPUT].setChannels(outCount);
			outputs[OUT_R_OUTPUT].setChannels(outCount);
			// EOC follows the input cable, not the spare release-tail slots.
			int eocCount = outCount;
			outputs[TRIG_OUTPUT].setChannels(eocCount);
			for (int c = 0; c < outCount; c++) {
				float dryHere = c == 0 ? dryG : 0.f;
				outputs[OUT_L_OUTPUT].setVoltage(outL[c] * wetG + dryL * dryHere, c);
				outputs[OUT_R_OUTPUT].setVoltage(outR[c] * wetG + dryR * dryHere, c);
			}
			for (int c = 0; c < eocCount; c++) {
				float chTrig = trigV;
				if (playMode != kModeLoop) {
					chTrig = 0.f;
					for (int v = 0; v < kSamplerVoices; v++) {
						int src = voices[v].srcCh;
						if (src < 0 || src >= eocCount)
							src = 0;
						if (src == c && voices[v].endTrig > 0)
							chTrig = 10.f;
					}
				}
				outputs[TRIG_OUTPUT].setVoltage(chTrig, c);
			}
			if (playMode != kModeLoop) {
				for (int v = 0; v < kSamplerVoices; v++) {
					if (voices[v].endTrig > 0)
						voices[v].endTrig--;
				}
			}
		}
	}
};

