#include "sampler_panel.h"
#include <osdialog.h>
#include <cmath>
#include <cstdio>
#include <cstring>

static const float kPanelW = 360.f;
static const float kDispX = 16.f;
static const float kDispY = 50.f;
static const float kDispW = 328.f;
static const float kDispH = 70.f;
static const float kLcdY = 218.f;
static const float kLcdH = 26.f;
static const float kCvY = 278.5f;
static const float kAudY = 325.f;

struct XFXSplitKnob : SvgKnob {
	XFXSplitKnob() {
		minAngle = -0.75 * M_PI;
		maxAngle = 0.75 * M_PI;
		box.size = Vec(25.78f, 25.78f);
		setSvg(loadResSvg("res/XFXSamplerKnob.svg"));
	}
};

struct XFXSplitPort : SvgPort {
	XFXSplitPort() {
		setSvg(loadResSvg("res/XFXSamplerPort.svg"));
	}
};

static float jackX(int i, int n) {
	float margin = 28.f;
	if (n <= 1)
		return kPanelW * 0.5f;
	return margin + (float)i * (kPanelW - 2.f * margin) / (float)(n - 1);
}

static float knobX(int i, int n) {
	if (n == 5) {
		static const float xs[] = {40.f, 110.f, 180.f, 250.f, 320.f};
		return xs[i];
	}
	static const float xs[] = {54.f, 138.f, 222.f, 306.f};
	return xs[i];
}

static void lowerJackXs(const char** labels, int n, const char** outs, int outN, float* xs) {
	float outPitch = 36.f;
	float outRight = kPanelW - 28.f;
	float outXs[3];
	for (int i = 0; i < outN; i++)
		outXs[i] = outRight - (float)(outN - 1 - i) * outPitch;
	int leftN = n - outN;
	float leftLeft = 28.f;
	float leftRight = outXs[0] - 42.f;
	int pair = leftN == 2 && std::strcmp(labels[0], "IN L") == 0;
	int looper = leftN == 5 && std::strcmp(labels[0], "CLR ALL") == 0;
	// Looper lower-left jacks. IN L/IN R share the 36 px output pitch, and
	// CLR ALL starts at 40 so its label clears the left frame.
	static const float kLooperLeft[] = {40.f, 40.f + (185.f - 40.f) / 3.f, 40.f + 2.f * (185.f - 40.f) / 3.f, 185.f, 221.f};
	int li = 0;
	for (int i = 0; i < n; i++) {
		int outIndex = -1;
		for (int o = 0; o < outN; o++) {
			if (std::strcmp(labels[i], outs[o]) == 0)
				outIndex = o;
		}
		if (outIndex >= 0)
			xs[i] = outXs[outIndex];
		else if (looper)
			xs[i] = kLooperLeft[li++];
		else if (pair)
			xs[i] = li++ == 0 ? 38.f : 78.f;
		else {
			if (leftN <= 1)
				xs[i] = leftLeft;
			else
				xs[i] = leftLeft + (float)li * (leftRight - leftLeft) / (float)(leftN - 1);
			li++;
		}
	}
}

// Segment14 advances measured at 9 px. Layout uses these so hit-testing does
// not need a NanoVG context, and a 15% margin covers the wider Rack raster.
static float lcdGlyphWidth(char c, float fontPx) {
	float w = 5.4f;
	if (c == ' ')
		w = 3.4f;
	else if (c == '/' || c == '-' || c == 'I' || c == '1' || c == '.')
		w = 3.8f;
	else if (c == '2')
		w = 5.2f;
	return w * (fontPx / 9.f);
}

static float lcdLabelWidth(const char* text, float fontPx) {
	float w = 0.f;
	if (!text)
		return 0.f;
	for (const char* p = text; *p; p++)
		w += lcdGlyphWidth(*p, fontPx);
	return w * 1.15f;
}

struct LcdStrip : Widget {
	XFXSampleCore* core = NULL;
	int count = 0;
	const char** names = NULL;
	int* paramIds = NULL;
	int* kinds = NULL; // 0 toggle, 1 button, 2 cycle mode, 3 slot, 4 load, 5 window, 6 recdub, 7 undo

	// Widest text this cell can show, so a mode or window change does not resize the strip.
	const char* widestLabel(int i) const {
		if (kinds && kinds[i] == 2)
			return "ONE-SHOT";
		if (kinds && kinds[i] == 3)
			return "SLOT A";
		if (kinds && kinds[i] == 5)
			return "GAUSS";
		return names[i];
	}

	void layout(float* xs, float* ws, float& fontPx) const {
		const float stripPad = 2.f;
		const float gap = 3.f;
		const float textPad = 4.f;
		float avail = box.size.x - 2.f * stripPad - (float)(count - 1) * gap;
		fontPx = 9.f;
		float need = 0.f;
		for (int step = 0; step < 6; step++) {
			need = 0.f;
			for (int i = 0; i < count; i++) {
				ws[i] = lcdLabelWidth(widestLabel(i), fontPx) + 2.f * textPad;
				need += ws[i];
			}
			if (need <= avail || fontPx <= 7.f)
				break;
			fontPx -= 0.5f;
		}
		float extra = avail - need;
		if (extra < 0.f)
			extra = 0.f;
		float x = stripPad;
		for (int i = 0; i < count; i++) {
			if (need > 1.f)
				ws[i] += extra * (ws[i] / need);
			xs[i] = x;
			x += ws[i] + gap;
		}
	}

	int hit(float x) const {
		float xs[12];
		float ws[12];
		float fontPx = 9.f;
		layout(xs, ws, fontPx);
		for (int i = 0; i < count; i++) {
			if (x >= xs[i] && x <= xs[i] + ws[i])
				return i;
		}
		return -1;
	}
	const char* label(int i) const {
		if (!core)
			return names[i];
		if (kinds[i] == 2) {
			int mode = (int)(core->params[XFXSampleCore::PLAY_MODE].getValue() + 0.5f);
			if (mode == 1)
				return "GATED";
			if (mode == 2 || mode == 3)
				return "LOOP";
			return "ONE-SHOT";
		}
		if (kinds[i] == 3)
			return core->store.active ? "SLOT B" : "SLOT A";
		if (kinds[i] == 5) {
			int w = (int)(core->params[XFXSampleCore::GRAIN_WINDOW].getValue() + 0.5f);
			static const char* wins[] = {"HANN", "GAUSS", "TRI", "RECT"};
			if (w < 0) w = 0;
			if (w > 3) w = 3;
			return wins[w];
		}
		return names[i];
	}
	void draw(const DrawArgs& args) override {
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::plugin(pluginInstance, "res/Segment14.ttf"));
		float xs[12];
		float ws[12];
		float fontPx = 9.f;
		layout(xs, ws, fontPx);
		nvgFontSize(args.vg, fontPx);
		if (font)
			nvgFontFaceId(args.vg, font->handle);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int i = 0; i < count; i++) {
			bool on = false;
			if (core && paramIds[i] >= 0)
				on = core->params[paramIds[i]].getValue() > 0.5f;
			if (core && kinds[i] == 2)
				on = true;
			if (core && kinds[i] == 3)
				on = true;
			if (core && kinds[i] == 5)
				on = true;
			if (core && kinds[i] == 6)
				on = core->recLatched || core->odubLive || core->params[XFXSampleCore::FN_REC].getValue() > 0.5f || core->params[XFXSampleCore::FN_ODUB].getValue() > 0.5f;
			NVGcolor col = on ? nvgRGB(0xff, 0xce, 0x3a) : nvgRGB(0xc6, 0xc6, 0xc6);
			if (core && kinds[i] == 0 && paramIds[i] == XFXSampleCore::FN_PLAY && core->playOn)
				col = nvgRGB(0x3c, 0xc8, 0x6a);
			if (core && (kinds[i] == 6 || paramIds[i] == XFXSampleCore::FN_REC) && (core->recLatched || core->recOn))
				col = nvgRGB(0xe0, 0x3c, 0x3c);
			if (core && kinds[i] == 0 && paramIds[i] == XFXSampleCore::FN_FREEZE && core->freezeOn)
				col = nvgRGB(0xff, 0xce, 0x3a);
			float x = xs[i];
			float y = 4.f;
			float w = ws[i];
			float h = 18.f;
			nvgBeginPath(args.vg);
			nvgRoundedRect(args.vg, x, y, w, h, h * 0.25f);
			nvgStrokeColor(args.vg, col);
			nvgStrokeWidth(args.vg, 1.f);
			nvgStroke(args.vg);
			nvgFillColor(args.vg, col);
			nvgText(args.vg, x + w * 0.5f, y + h * 0.5f, label(i), NULL);
		}
	}
	void setParam(int id, float value) {
		if (!core || id < 0)
			return;
		if (APP && APP->engine && core->paramQuantities[id])
			core->paramQuantities[id]->setValue(value);
		else
			core->params[id].setValue(value);
	}
	void activate(int i) {
		if (!core || i < 0)
			return;
		int kind = kinds[i];
		if (kind == 4) {
			// Momentary. process() raises one load pulse on the rising edge.
			setParam(XFXSampleCore::FN_LOAD, 1.f);
			return;
		}
		if (kind == 1 && paramIds[i] == XFXSampleCore::FN_CLEAR) {
			setParam(XFXSampleCore::FN_CLEAR, 1.f);
			return;
		}
		if (kind == 2) {
			int mode = (int)(core->params[XFXSampleCore::PLAY_MODE].getValue() + 0.5f);
			int next = 0;
			if (mode == 0)
				next = 1;
			else if (mode == 1)
				next = 2;
			else
				next = 0;
			core->params[XFXSampleCore::PLAY_MODE].setValue((float)next);
			return;
		}
		if (kind == 3) {
			int other = core->store.active ? XFXSampleCore::FN_SLOT_A : XFXSampleCore::FN_SLOT_B;
			setParam(other, 1.f);
			return;
		}
		if (kind == 5) {
			int w = (int)(core->params[XFXSampleCore::GRAIN_WINDOW].getValue() + 0.5f);
			core->params[XFXSampleCore::GRAIN_WINDOW].setValue((float)((w + 1) & 3));
			return;
		}
		if (kind == 6) {
			// Empty or stopped: record. Recording: close and play. Playing: overdub.
			if (core->recLatched || core->params[XFXSampleCore::FN_REC].getValue() > 0.5f) {
				core->params[XFXSampleCore::FN_REC].setValue(0.f);
				core->params[XFXSampleCore::FN_PLAY].setValue(1.f);
			}
			else if (core->playOn && core->store.length(core->store.active) >= 2) {
				float od = core->params[XFXSampleCore::FN_ODUB].getValue() > 0.5f ? 0.f : 1.f;
				core->params[XFXSampleCore::FN_ODUB].setValue(od);
			}
			else {
				core->params[XFXSampleCore::FN_REC].setValue(1.f);
			}
			return;
		}
		if (kind == 7) {
			if (APP && APP->history)
				APP->history->undo();
			return;
		}
		if (paramIds[i] < 0)
			return;
		float cur = core->params[paramIds[i]].getValue();
		core->params[paramIds[i]].setValue(cur > 0.5f ? 0.f : 1.f);
	}
	void onButton(const event::Button& e) override {
		if (e.button != GLFW_MOUSE_BUTTON_LEFT && e.button != GLFW_MOUSE_BUTTON_RIGHT)
			return;
		if (e.action != GLFW_PRESS && e.action != GLFW_RELEASE)
			return;
		e.consume(this);
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS)
			activate(hit(e.pos.x));
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_RELEASE && core)
			releaseMomentary();
	}
	void step() override {
		Widget::step();
		syncCells();
	}
	void onDragDrop(const event::DragDrop& e) override {
		if (e.origin != this)
			Widget::onDragDrop(e);
	}
	void releaseMomentary() {
		setParam(XFXSampleCore::FN_LOAD, 0.f);
		setParam(XFXSampleCore::FN_CLEAR, 0.f);
		setParam(XFXSampleCore::FN_SLOT_A, 0.f);
		setParam(XFXSampleCore::FN_SLOT_B, 0.f);
	}
	int mapParam(int i) const {
		if (i < 0 || i >= count)
			return -1;
		if (paramIds[i] >= 0)
			return paramIds[i];
		if (kinds[i] == 2)
			return XFXSampleCore::PLAY_MODE;
		if (kinds[i] == 3)
			return XFXSampleCore::FN_SLOT_A;
		if (kinds[i] == 4)
			return XFXSampleCore::FN_LOAD;
		if (kinds[i] == 5)
			return XFXSampleCore::GRAIN_WINDOW;
		if (kinds[i] == 6)
			return XFXSampleCore::FN_REC;
		if (kinds[i] == 7)
			return XFXSampleCore::FN_UNDO;
		return -1;
	}
	void syncCells();
};

// Transparent ParamWidget over one LCD cell so CV-Map, MIDI-Map, and
// PatchMaster can see the button. The strip still paints the label.
struct LcdCell : ParamWidget {
	LcdStrip* strip = NULL;
	int index = 0;
	void draw(const DrawArgs& args) override {
		(void)args;
	}
	void onDoubleClick(const event::DoubleClick& e) override {
		(void)e;
	}
	void onButton(const event::Button& e) override {
		if (e.action != GLFW_PRESS && e.action != GLFW_RELEASE)
			return;
		if (APP && APP->scene && APP->scene->rack)
			ParamWidget::onButton(e);
		else
			e.consume(this);
		if (!strip || e.button != GLFW_MOUSE_BUTTON_LEFT)
			return;
		if (e.action == GLFW_PRESS)
			strip->activate(index);
		if (e.action == GLFW_RELEASE)
			strip->releaseMomentary();
	}
};

void LcdStrip::syncCells() {
	float xs[12];
	float ws[12];
	float fontPx = 9.f;
	layout(xs, ws, fontPx);
	int n = 0;
	for (Widget* child : children) {
		LcdCell* cell = dynamic_cast<LcdCell*>(child);
		if (!cell || n >= count)
			continue;
		cell->box.pos = Vec(xs[n], 0.f);
		cell->box.size = Vec(ws[n], box.size.y);
		n++;
	}
}

static void attachLcdCells(LcdStrip* lcd, Module* module) {
	if (!lcd)
		return;
	for (int i = 0; i < lcd->count; i++) {
		LcdCell* cell = new LcdCell();
		cell->strip = lcd;
		cell->index = i;
		cell->module = module;
		cell->paramId = lcd->mapParam(i);
		cell->box.size = Vec(20.f, lcd->box.size.y);
		if (module)
			cell->initParamQuantity();
		lcd->addChild(cell);
	}
	lcd->syncCells();
}

static void drawWave(NVGcontext* vg, XFXSampleCore* core, int buffer, float x, float y, float w, float h, bool dim) {
	if (!core)
		return;
	int frames = core->store.length(buffer);
	float mid = y + h * 0.5f;
	float amp = h * 0.42f;
	nvgBeginPath(vg);
	const int cols = 96;
	float peak = 0.f;
	float colv[97];
	for (int i = 0; i <= cols; i++) {
		colv[i] = 0.f;
		if (frames < 2)
			continue;
		int f0 = (int)((double)i / (double)cols * (double)frames);
		int f1 = (int)((double)(i + 1) / (double)cols * (double)frames);
		if (f1 <= f0)
			f1 = f0 + 1;
		float p = 0.f;
		int step = (f1 - f0) / 32;
		if (step < 1)
			step = 1;
		for (int f = f0; f < f1 && f < frames; f += step) {
			float l = 0.f, r = 0.f;
			core->store.read(buffer, f, l, r);
			float a = std::fabs(l) > std::fabs(r) ? std::fabs(l) : std::fabs(r);
			if (a > p)
				p = a;
		}
		colv[i] = p;
		if (p > peak)
			peak = p;
	}
	if (peak < 0.1f)
		peak = 0.1f;
	for (int i = 0; i <= cols; i++) {
		float px = x + w * (float)i / (float)cols;
		float e = colv[i] / peak;
		if (i == 0)
			nvgMoveTo(vg, px, mid - amp * e);
		else
			nvgLineTo(vg, px, mid - amp * e);
	}
	for (int i = cols; i >= 0; i--) {
		float px = x + w * (float)i / (float)cols;
		float e = colv[i] / peak;
		nvgLineTo(vg, px, mid + amp * e);
	}
	nvgClosePath(vg);
	nvgFillColor(vg, dim ? nvgRGBA(0xa7, 0x8b, 0xfa, 0x33) : nvgRGBA(0xa7, 0x8b, 0xfa, 0x66));
	nvgFill(vg);
	nvgStrokeColor(vg, dim ? nvgRGB(0x6d, 0x5a, 0xa8) : nvgRGB(0xa7, 0x8b, 0xfa));
	nvgStrokeWidth(vg, 1.1f);
	nvgStroke(vg);
}

struct SamplerDisplay : Widget {
	XFXSampleCore* core = NULL;
	int hoverMarker = -1;
	int dragMarker = -1;
	float dragX = 0.f;
	GLFWcursor* resizeCursor = NULL;
	~SamplerDisplay() {
		if (resizeCursor)
			glfwDestroyCursor(resizeCursor);
	}
	int markerAt(float x) {
		if (!core)
			return -1;
		int bounds[65];
		int n = core->currentSliceBounds(core->store.active, bounds, 65);
		int frames = core->store.length(core->store.active);
		if (n < 2 || frames < 2)
			return -1;
		float left = 4.f;
		float right = box.size.x - 4.f;
		int best = -1;
		float bestD = 6.f;
		for (int i = 1; i < n; i++) {
			float mx = left + (right - left) * ((float)bounds[i] / (float)frames);
			float d = std::fabs(x - mx);
			if (d <= bestD) {
				bestD = d;
				best = i;
			}
		}
		return best;
	}
	GLFWwindow* glfwWin() {
		if (APP && APP->window && APP->window->win)
			return APP->window->win;
		return glfwGetCurrentContext();
	}
	void setResizeCursor(bool on) {
		GLFWwindow* win = glfwWin();
		if (!win)
			return;
		if (on) {
			if (!resizeCursor)
				resizeCursor = glfwCreateStandardCursor(GLFW_HRESIZE_CURSOR);
			glfwSetCursor(win, resizeCursor);
		}
		else {
			glfwSetCursor(win, NULL);
		}
	}
	int frameAt(float x) {
		int frames = core ? core->store.length(core->store.active) : 0;
		float left = 4.f;
		float right = box.size.x - 4.f;
		float norm = (right > left) ? (x - left) / (right - left) : 0.f;
		if (norm < 0.f)
			norm = 0.f;
		if (norm > 1.f)
			norm = 1.f;
		return (int)std::floor((double)norm * (double)frames + 0.5);
	}
	void onHover(const event::Hover& e) override {
		hoverMarker = markerAt(e.pos.x);
		setResizeCursor(hoverMarker > 0);
		Widget::onHover(e);
	}
	void onLeave(const event::Leave& e) override {
		hoverMarker = -1;
		dragMarker = -1;
		setResizeCursor(false);
		Widget::onLeave(e);
	}
	void endSliceDrag() {
		dragMarker = -1;
		setResizeCursor(hoverMarker > 0);
	}
	void step() override {
		Widget::step();
		GLFWwindow* win = glfwWin();
		if (dragMarker > 0 && win && glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_RELEASE)
			endSliceDrag();
		if (dragMarker < 1 && hoverMarker > 0 && APP && APP->scene) {
			math::Vec origin = getAbsoluteOffset(math::Vec(0.f, 0.f));
			math::Vec mouse = APP->scene->getMousePos();
			if (mouse.x < origin.x || mouse.y < origin.y || mouse.x > origin.x + box.size.x || mouse.y > origin.y + box.size.y) {
				hoverMarker = -1;
				setResizeCursor(false);
			}
		}
	}
	void onDragMove(const event::DragMove& e) override {
		if (dragMarker < 1 || !core)
			return;
		float zoom = getAbsoluteZoom();
		if (zoom < 1e-6f)
			zoom = 1.f;
		dragX += e.mouseDelta.x / zoom;
		core->moveSliceMarker(core->store.active, dragMarker, frameAt(dragX));
	}
	void onDragEnd(const event::DragEnd& e) override {
		(void)e;
		endSliceDrag();
	}
	void onButton(const event::Button& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_RELEASE && dragMarker > 0) {
			endSliceDrag();
			e.consume(this);
			return;
		}
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && core) {
			int hit = markerAt(e.pos.x);
			if (hit > 0) {
				dragMarker = hit;
				hoverMarker = hit;
				dragX = e.pos.x;
				setResizeCursor(true);
				e.consume(this);
				return;
			}
		}
		if (e.button != GLFW_MOUSE_BUTTON_RIGHT || e.action != GLFW_PRESS || !core) {
			Widget::onButton(e);
			return;
		}
		e.consume(this);
		if (!(APP && APP->scene && APP->scene->rack))
			return;
		int frames = core->store.length(core->store.active);
		if (frames < 2)
			return;
		float left = 4.f;
		float right = box.size.x - 4.f;
		float norm = (e.pos.x - left) / (right - left);
		if (norm < 0.f)
			norm = 0.f;
		if (norm > 1.f)
			norm = 1.f;
		int frame = (int)std::floor((double)norm * (double)frames + 0.5);
		float start = 0.f;
		float end = 1.f;
		core->regionNorms(start, end);
		int origin = (int)std::floor((double)start * (double)frames + 0.5);
		int endFrame = (int)std::floor((double)end * (double)frames + 0.5);
		int win = endFrame - origin;
		int slices = core->autoSliceCount(core->store.active);
		int bounds[65];
		int n = core->sliceBounds(core->store.active, origin, win, slices, bounds, 65);
		bool canRemove = n > 1;
		bool canReset = core->hasSliceEdits(core->store.active);
		XFXSampleCore* sampler = core;
		ui::Menu* menu = createMenu();
		menu->addChild(createMenuItem("Add slice here", "", [=]() {
			sampler->addSliceAt(sampler->store.active, frame);
		}));
		menu->addChild(createMenuItem("Remove nearest slice", "", [=]() {
			sampler->removeNearestSlice(sampler->store.active, frame, origin, win, slices);
		}, !canRemove));
		menu->addChild(createMenuItem("Reset custom slices", "", [=]() {
			sampler->clearSliceEdits(sampler->store.active);
		}, !canReset));
	}
	void draw(const DrawArgs& args) override {
		drawWave(args.vg, core, core ? core->store.active : 0, 4.f, 12.f, box.size.x - 8.f, box.size.y - 16.f, false);
		if (!core)
			return;
		int frames = core->store.length(core->store.active);
		float left = 4.f;
		float right = box.size.x - 4.f;
		float start = core->params[XFXSampleCore::PLAY_START].getValue();
		float length = core->params[XFXSampleCore::PLAY_LENGTH].getValue();
		float end = start + length;
		if (end > 1.f)
			end = 1.f;
		nvgStrokeColor(args.vg, nvgRGB(0xff, 0xce, 0x3a));
		nvgBeginPath(args.vg);
		nvgMoveTo(args.vg, left + (right - left) * start, 12.f);
		nvgLineTo(args.vg, left + (right - left) * start, box.size.y - 3.f);
		nvgMoveTo(args.vg, left + (right - left) * end, 12.f);
		nvgLineTo(args.vg, left + (right - left) * end, box.size.y - 3.f);
		nvgStroke(args.vg);
		int slices = core->autoSliceCount(core->store.active);
		int slice = core->sliceIndexNow(core->effectiveSliceCount(core->store.active));
		if (core->sliceKeyMode() && core->shownSlice >= 0)
			slice = core->shownSlice;
		if (slice < 0)
			slice = 0;
		int bounds[65];
		int boundN = 0;
		if (frames > 1 && (slices > 1 || core->hasSliceEdits(core->store.active))) {
			int origin = (int)std::floor((double)start * (double)frames + 0.5);
			int endFrame = (int)std::floor((double)end * (double)frames + 0.5);
			int win = endFrame - origin;
			boundN = core->sliceBounds(core->store.active, origin, win, slices, bounds, 65);
			slices = boundN;
		}
		if (slices > 0 && slice >= slices)
			slice = slices - 1;
		if (slices > 1 && boundN > 1) {
			std::shared_ptr<Font> font;
			if (APP && APP->window)
				font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
			if (font)
				nvgFontFaceId(args.vg, font->handle);
			nvgFontSize(args.vg, 8.f);
			nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
			for (int s = 0; s < slices; s++) {
				float a = (float)bounds[s] / (float)frames;
				float b = (float)bounds[s + 1] / (float)frames;
				float x0 = left + (right - left) * a;
				float x1 = left + (right - left) * b;
				if (s == slice) {
					nvgBeginPath(args.vg);
					nvgRect(args.vg, x0, 12.f, x1 - x0, box.size.y - 16.f);
					nvgFillColor(args.vg, nvgRGBA(0xff, 0xce, 0x3a, 0x28));
					nvgFill(args.vg);
				}
				nvgStrokeColor(args.vg, nvgRGBA(0xf4, 0xf4, 0xe6, 0x88));
				nvgBeginPath(args.vg);
				nvgMoveTo(args.vg, x0, 14.f);
				nvgLineTo(args.vg, x0, box.size.y - 4.f);
				nvgStroke(args.vg);
				char num[16];
				std::snprintf(num, sizeof(num), "%d", s + 1);
				nvgFillColor(args.vg, s == slice ? nvgRGB(0xff, 0xce, 0x3a) : nvgRGB(0xc6, 0xc6, 0xc6));
				nvgText(args.vg, (x0 + x1) * 0.5f, 13.f, num, NULL);
			}
			int lit = dragMarker > 0 ? dragMarker : hoverMarker;
			if (lit > 0 && lit < boundN) {
				float x = left + (right - left) * ((float)bounds[lit] / (float)frames);
				nvgStrokeColor(args.vg, nvgRGB(0xff, 0xff, 0xff));
				nvgStrokeWidth(args.vg, 2.f);
				nvgBeginPath(args.vg);
				nvgMoveTo(args.vg, x, 12.f);
				nvgLineTo(args.vg, x, box.size.y - 4.f);
				nvgStroke(args.vg);
			}
		}
		float head = core->playheadNorm.load(std::memory_order_acquire);
		if (frames > 1 && head >= 0.f) {
			nvgStrokeColor(args.vg, nvgRGB(0xf4, 0xf4, 0xe6));
			nvgBeginPath(args.vg);
			float x = left + (right - left) * head;
			nvgMoveTo(args.vg, x, 12.f);
			nvgLineTo(args.vg, x, box.size.y - 2.f);
			nvgStroke(args.vg);
		}
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font)
			nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 9.f);
		nvgFillColor(args.vg, nvgRGB(0xff, 0xce, 0x3a));
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
		const char* name = core->loadedPath[core->store.active].empty() ? "no sample" : core->loadedPath[core->store.active].c_str();
		const char* slash = std::strrchr(name, '/');
		nvgText(args.vg, 6.f, 1.f, slash ? slash + 1 : name, NULL);
		char info[48];
		std::snprintf(info, sizeof(info), "SLOT %s  SLICE %d/%d", core->store.active ? "B" : "A", slice + 1, slices > 0 ? slices : 1);
		nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
		nvgFillColor(args.vg, nvgRGB(0xc6, 0xc6, 0xc6));
		nvgText(args.vg, box.size.x - 6.f, 1.f, info, NULL);
	}
};

struct LooperDisplay : Widget {
	XFXSampleCore* core = NULL;
	void draw(const DrawArgs& args) override {
		float half = (box.size.y - 16.f) * 0.5f;
		int active = core ? core->store.active : 0;
		drawWave(args.vg, core, 0, 14.f, 12.f, box.size.x - 20.f, half - 1.f, active != 0);
		drawWave(args.vg, core, 1, 14.f, 12.f + half, box.size.x - 20.f, half - 1.f, active != 1);
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font)
			nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 8.f);
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		for (int b = 0; b < 2; b++) {
			const char* state = "STANDBY";
			NVGcolor col = nvgRGB(0xc6, 0xc6, 0xc6);
			if (core && core->recLatched && core->recBuffer == b) {
				state = "REC";
				col = nvgRGB(0xe0, 0x3c, 0x3c);
			}
			else if (core && core->store.active == b && core->playOn) {
				state = "PLAY";
				col = nvgRGB(0x3c, 0xc8, 0x6a);
			}
			else if (core && core->store.active == b) {
				state = "ACTIVE";
				col = nvgRGB(0xa7, 0x8b, 0xfa);
			}
			nvgFillColor(args.vg, col);
			nvgText(args.vg, 3.f, 12.f + half * (b + 0.5f), b ? "B" : "A", NULL);
			nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			nvgText(args.vg, box.size.x - 4.f, 12.f + half * b, state, NULL);
			nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
		}
		if (core) {
			float head = core->playheadNorm.load(std::memory_order_acquire);
			if (head >= 0.f) {
				float x = 14.f + (box.size.x - 20.f) * head;
				float y0 = 12.f + (active ? half : 0.f);
				nvgStrokeColor(args.vg, nvgRGB(0xf4, 0xf4, 0xe6));
				nvgBeginPath(args.vg);
				nvgMoveTo(args.vg, x, y0);
				nvgLineTo(args.vg, x, y0 + half - 1.f);
				nvgStroke(args.vg);
			}
			char info[48];
			int bars = core->beatLen[core->store.active].load();
			std::snprintf(info, sizeof(info), "%s  %s", bars > 0 ? "SYNC" : "FREE", core->params[XFXSampleCore::FN_SYNC].getValue() > 0.5f ? "SYNC CLK" : "SYNC OFF");
			nvgFontSize(args.vg, 9.f);
			nvgFillColor(args.vg, nvgRGB(0xff, 0xce, 0x3a));
			nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
			nvgText(args.vg, 6.f, 1.f, core->store.active ? "B PLAY  A STANDBY" : "A PLAY  B STANDBY", NULL);
			nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
			nvgFillColor(args.vg, nvgRGB(0xc6, 0xc6, 0xc6));
			nvgText(args.vg, box.size.x - 6.f, 1.f, info, NULL);
		}
	}
};

struct GranularDisplay : Widget {
	XFXSampleCore* core = NULL;
	void draw(const DrawArgs& args) override {
		drawWave(args.vg, core, core ? core->store.active : 0, 4.f, 12.f, box.size.x - 8.f, box.size.y - 16.f, false);
		if (!core)
			return;
		float left = 4.f;
		float right = box.size.x - 4.f;
		float pos = core->grainStartNow();
		float spray = core->params[XFXSampleCore::GRAIN_SPRAY].getValue();
		float x0 = left + (right - left) * std::max(0.f, pos - spray);
		float x1 = left + (right - left) * std::min(1.f, pos + spray);
		nvgBeginPath(args.vg);
		nvgRect(args.vg, x0, 14.f, std::max(2.f, x1 - x0), box.size.y - 18.f);
		nvgFillColor(args.vg, nvgRGBA(0xa7, 0x8b, 0xfa, 0x33));
		nvgFill(args.vg);
		float head = core->playheadNorm.load(std::memory_order_acquire);
		if (head < 0.f)
			head = pos;
		float hx = left + (right - left) * head;
		nvgStrokeColor(args.vg, nvgRGB(0xf4, 0xf4, 0xe6));
		nvgBeginPath(args.vg);
		nvgMoveTo(args.vg, hx, 12.f);
		nvgLineTo(args.vg, hx, box.size.y - 2.f);
		nvgStroke(args.vg);
		float startX = left + (right - left) * pos;
		nvgStrokeColor(args.vg, nvgRGB(0x5a, 0xd0, 0xff));
		nvgStrokeWidth(args.vg, 1.4f);
		nvgBeginPath(args.vg);
		nvgMoveTo(args.vg, startX, 10.f);
		nvgLineTo(args.vg, startX, box.size.y - 3.f);
		nvgStroke(args.vg);
		// Live grain cloud from voice 0.
		for (int g = 0; g < kSamplerGrains; g++) {
			if (core->voices[0].grainLen[g] < 2 || core->voices[0].grainAge[g] >= core->voices[0].grainLen[g])
				continue;
			int frames = core->store.length(core->store.active);
			if (frames < 2)
				continue;
			float gx = left + (right - left) * (float)(core->voices[0].grainPos[g] / (double)frames);
			float phase = (float)core->voices[0].grainAge[g] / (float)core->voices[0].grainLen[g];
			float rad = 2.2f + 3.5f * (1.f - std::fabs(phase - 0.5f) * 2.f);
			nvgBeginPath(args.vg);
			nvgCircle(args.vg, gx, box.size.y * 0.55f, rad);
			nvgFillColor(args.vg, nvgRGBA(0xc4, 0xb5, 0xfd, 0xcc));
			nvgFill(args.vg);
		}
		// Window-shape icon.
		int win = (int)(core->params[XFXSampleCore::GRAIN_WINDOW].getValue() + 0.5f);
		float ix = box.size.x - 28.f;
		float iy = box.size.y - 16.f;
		nvgStrokeColor(args.vg, nvgRGB(0xff, 0xce, 0x3a));
		nvgBeginPath(args.vg);
		for (int i = 0; i <= 16; i++) {
			float t = (float)i / 16.f;
			float w = 0.5f - 0.5f * std::cos(2.f * 3.14159265f * t);
			if (win == 1) {
				float z = (t - 0.5f) / 0.18f;
				w = std::exp(-0.5f * z * z);
			}
			else if (win == 2)
				w = t < 0.5f ? t * 2.f : (1.f - t) * 2.f;
			else if (win == 3)
				w = 1.f;
			float px = ix + t * 20.f;
			float py = iy - w * 10.f;
			if (i == 0)
				nvgMoveTo(args.vg, px, py);
			else
				nvgLineTo(args.vg, px, py);
		}
		nvgStroke(args.vg);
		std::shared_ptr<Font> font;
		if (APP && APP->window)
			font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (font)
			nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, 9.f);
		nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
		nvgFillColor(args.vg, nvgRGB(0xff, 0xce, 0x3a));
		const char* name = core->loadedPath[core->store.active].empty() ? "no sample" : core->loadedPath[core->store.active].c_str();
		const char* slash = std::strrchr(name, '/');
		nvgText(args.vg, 6.f, 1.f, slash ? slash + 1 : name, NULL);
		nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
		nvgFillColor(args.vg, core->freezeOn ? nvgRGB(0xff, 0xce, 0x3a) : nvgRGB(0xc6, 0xc6, 0xc6));
		nvgText(args.vg, box.size.x - 6.f, 1.f, core->freezeOn ? "FROZEN" : (core->store.active ? "SLOT B" : "SLOT A"), NULL);
	}
};

static void addScrews(ModuleWidget* w) {
	w->addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
	w->addChild(createWidget<ScrewSilver>(Vec(w->box.size.x - 2 * RACK_GRID_WIDTH, 0)));
	w->addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
	w->addChild(createWidget<ScrewSilver>(Vec(w->box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
}

static void appendDirectionMenu(Menu* menu, XFXSampleCore* m) {
	int direction = (int)(m->params[XFXSampleCore::PLAY_DIRECTION].getValue() + 0.5f);
	menu->addChild(createSubmenuItem("Direction", direction == 1 ? "Reverse" : direction == 2 ? "Ping-pong" : "Forward", [=](Menu* sub) {
		sub->addChild(createMenuItem("Forward", direction == 0 ? "✓" : "", [=]() { m->params[XFXSampleCore::PLAY_DIRECTION].setValue(0.f); }));
		sub->addChild(createMenuItem("Reverse", direction == 1 ? "✓" : "", [=]() { m->params[XFXSampleCore::PLAY_DIRECTION].setValue(1.f); }));
		sub->addChild(createMenuItem("Ping-pong", direction == 2 ? "✓" : "", [=]() { m->params[XFXSampleCore::PLAY_DIRECTION].setValue(2.f); }));
	}));
}

static void wavMenu(Menu* menu, XFXSampleCore* m) {
	auto item = [=](int buffer, bool save) {
		const char* label = save ? (buffer ? "Save B as WAV..." : "Save A as WAV...") : (buffer ? "Load WAV into B..." : "Load WAV into A...");
		menu->addChild(createMenuItem(label, "", [=]() {
			osdialog_filters* filters = osdialog_filters_parse("WAV:wav");
			char* path = osdialog_file(save ? OSDIALOG_SAVE : OSDIALOG_OPEN, NULL, save ? "loop.wav" : NULL, filters);
			if (path) {
				if (save)
					m->requestSave(buffer, path);
				else
					m->requestLoad(buffer, path);
				std::free(path);
			}
			osdialog_filters_free(filters);
		}));
	};
	item(0, false);
	item(1, false);
	item(0, true);
	item(1, true);
}

struct XFXSamplerPanelWidget : ModuleWidget {
	XFXSamplerPanelWidget(XFXSamplerPanelModule* module) {
		setModule(module);
		setPanel(loadResSvg("res/XFXSamplerPanel.svg"));
		box.size = Vec(360, 380);
		addScrews(this);
		static const int knobs[] = {
			XFXSampleCore::PLAY_PITCH, XFXSampleCore::PLAY_START, XFXSampleCore::PLAY_LENGTH, XFXSampleCore::LOOP_MIX,
			XFXSampleCore::PLAY_SLICES, XFXSampleCore::PLAY_SLICE, XFXSampleCore::SAMPLE_ATTACK, XFXSampleCore::SAMPLE_RELEASE
		};
		for (int i = 0; i < 8; i++) {
			int row = i / 4;
			int col = i % 4;
			addParam(createParamCentered<XFXSplitKnob>(Vec(knobX(col, 4), row ? 184.f : 138.f), module, knobs[i]));
		}
		SamplerDisplay* display = new SamplerDisplay();
		display->core = module;
		display->box.pos = Vec(kDispX, kDispY);
		display->box.size = Vec(kDispW, kDispH);
		addChild(display);
		static const char* lcdNames[] = {"PLAY", "REC", "REV", "ONE-SHOT", "SLOT A", "LOAD", "CLEAR"};
		static int lcdParams[] = {
			XFXSampleCore::FN_PLAY, XFXSampleCore::FN_REC, XFXSampleCore::FN_REV, -1, -1, -1, XFXSampleCore::FN_CLEAR
		};
		static int lcdKinds[] = {0, 0, 0, 2, 3, 4, 1};
		LcdStrip* lcd = new LcdStrip();
		lcd->core = module;
		lcd->count = 7;
		lcd->names = lcdNames;
		lcd->paramIds = lcdParams;
		lcd->kinds = lcdKinds;
		lcd->box.pos = Vec(14.f, kLcdY);
		lcd->box.size = Vec(332.f, kLcdH);
		attachLcdCells(lcd, module);
		addChild(lcd);
		static const int upper[] = {
			XFXSampleCore::VOCT_INPUT, XFXSampleCore::GATE_INPUT, XFXSampleCore::START_CV_INPUT, XFXSampleCore::LEN_CV_INPUT,
			XFXSampleCore::SLICE_CV_INPUT, XFXSampleCore::REV_GATE_INPUT, XFXSampleCore::REC_GATE_INPUT, XFXSampleCore::CLEAR_GATE_INPUT
		};
		for (int i = 0; i < 8; i++)
			addInput(createInputCentered<XFXSplitPort>(Vec(jackX(i, 8), kCvY), module, upper[i]));
		static const char* lowerLabs[] = {"IN L", "IN R", "OUT L", "OUT R", "EOC"};
		static const char* outs[] = {"OUT L", "OUT R", "EOC"};
		float xs[5];
		lowerJackXs(lowerLabs, 5, outs, 3, xs);
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[0], kAudY), module, XFXSampleCore::IN_L_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[1], kAudY), module, XFXSampleCore::IN_R_INPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[2], kAudY), module, XFXSampleCore::OUT_L_OUTPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[3], kAudY), module, XFXSampleCore::OUT_R_OUTPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[4], kAudY), module, XFXSampleCore::TRIG_OUTPUT));
	}
	void step() override {
		ModuleWidget::step();
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (m) {
			m->applyPathClears();
			m->drainHistory();
			if (m->loadPulse.exchange(0, std::memory_order_acq_rel) && APP && APP->window) {
				osdialog_filters* filters = osdialog_filters_parse("WAV:wav");
				char* path = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
				if (path) {
					m->requestLoad(m->store.active, path);
					std::free(path);
				}
				osdialog_filters_free(filters);
			}
		}
	}
	void appendContextMenu(Menu* menu) override {
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Crop silence", "", [=]() { m->requestCrop = 1; }));
		menu->addChild(createSubmenuItem("Slice mode", m->params[XFXSampleCore::SLICE_MODE].getValue() > 0.5f ? "Transient" : "Equal", [=](Menu* mode) {
			mode->addChild(createMenuItem("Equal", m->params[XFXSampleCore::SLICE_MODE].getValue() < 0.5f ? "✓" : "", [=]() {
				m->params[XFXSampleCore::SLICE_MODE].setValue(0.f);
			}));
			mode->addChild(createMenuItem("Transient", m->params[XFXSampleCore::SLICE_MODE].getValue() > 0.5f ? "✓" : "", [=]() {
				m->params[XFXSampleCore::SLICE_MODE].setValue(1.f);
			}));
		}));
		menu->addChild(createSubmenuItem("V/Oct Mode", m->voctSliceMode ? "Slice" : "Pitch", [=](Menu* mode) {
			mode->addChild(createMenuItem("Pitch", m->voctSliceMode == 0 ? "✓" : "", [=]() { m->voctSliceMode = 0; }));
			mode->addChild(createMenuItem("Slice", m->voctSliceMode == 1 ? "✓" : "", [=]() { m->voctSliceMode = 1; }));
			mode->addChild(new MenuSeparator);
			mode->addChild(createMenuItem("Slice Root: C4 (0V)", m->sliceRoot == 0 ? "✓" : "", [=]() { m->sliceRoot = 0; }));
			mode->addChild(createMenuItem("Slice Root: C3 (-1V)", m->sliceRoot == 1 ? "✓" : "", [=]() { m->sliceRoot = 1; }));
			mode->addChild(createMenuItem("Slice Root: C2 (-2V / MIDI 36)", m->sliceRoot == 2 ? "✓" : "", [=]() { m->sliceRoot = 2; }));
			mode->addChild(createMenuItem("Slice Root: C1 (-3V / MIDI 24)", m->sliceRoot == 3 ? "✓" : "", [=]() { m->sliceRoot = 3; }));
		}));
		menu->addChild(createBoolPtrMenuItem("Sum outputs to mono", "", &m->sumMono));
		appendDirectionMenu(menu, m);
		wavMenu(menu, m);
	}
};

struct XFXLooperWidget : ModuleWidget {
	XFXLooperWidget(XFXLooperModule* module) {
		setModule(module);
		setPanel(loadResSvg("res/XFXLooperPanel.svg"));
		box.size = Vec(360, 380);
		addScrews(this);
		static const int knobs[] = {
			XFXSampleCore::PLAY_SPEED, XFXSampleCore::LOOP_FEEDBACK, XFXSampleCore::PLAY_START, XFXSampleCore::PLAY_LENGTH,
			XFXSampleCore::LOOP_FADE, XFXSampleCore::LOOP_MIX, XFXSampleCore::LEVEL_A, XFXSampleCore::LEVEL_B
		};
		for (int i = 0; i < 8; i++) {
			int row = i / 4;
			int col = i % 4;
			addParam(createParamCentered<XFXSplitKnob>(Vec(knobX(col, 4), row ? 184.f : 138.f), module, knobs[i]));
		}
		LooperDisplay* display = new LooperDisplay();
		display->core = module;
		display->box.pos = Vec(kDispX, kDispY);
		display->box.size = Vec(kDispW, kDispH);
		addChild(display);
		static const char* lcdNames[] = {"PLAY", "REC/DUB", "A/B SWAP", "REV", "2X", "/2", "UNDO", "CLEAR", "SYNC"};
		static int lcdParams[] = {
			XFXSampleCore::FN_PLAY, -1, XFXSampleCore::FN_SWAP, XFXSampleCore::FN_REV,
			XFXSampleCore::FN_2X, XFXSampleCore::FN_HALF, -1, XFXSampleCore::FN_CLEAR, XFXSampleCore::FN_SYNC
		};
		static int lcdKinds[] = {0, 6, 0, 0, 1, 1, 7, 1, 0};
		LcdStrip* lcd = new LcdStrip();
		lcd->core = module;
		lcd->count = 9;
		lcd->names = lcdNames;
		lcd->paramIds = lcdParams;
		lcd->kinds = lcdKinds;
		lcd->box.pos = Vec(14.f, kLcdY);
		lcd->box.size = Vec(332.f, kLcdH);
		attachLcdCells(lcd, module);
		addChild(lcd);
		static const int upper[] = {
			XFXSampleCore::REC_GATE_INPUT, XFXSampleCore::PLAY_GATE_INPUT, XFXSampleCore::DUB_GATE_INPUT, XFXSampleCore::SWAP_GATE_INPUT,
			XFXSampleCore::REV_GATE_INPUT, XFXSampleCore::MULT_GATE_INPUT, XFXSampleCore::DIV_GATE_INPUT, XFXSampleCore::CLEAR_GATE_INPUT
		};
		for (int i = 0; i < 8; i++)
			addInput(createInputCentered<XFXSplitPort>(Vec(jackX(i, 8), kCvY), module, upper[i]));
		static const char* lowerLabs[] = {"CLR ALL", "CLK", "SPEED", "IN L", "IN R", "OUT L", "OUT R", "EOC"};
		static const char* outs[] = {"OUT L", "OUT R", "EOC"};
		float xs[8];
		lowerJackXs(lowerLabs, 8, outs, 3, xs);
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[0], kAudY), module, XFXSampleCore::CLRALL_GATE_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[1], kAudY), module, XFXSampleCore::SYNC_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[2], kAudY), module, XFXSampleCore::SPEED_CV_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[3], kAudY), module, XFXSampleCore::IN_L_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[4], kAudY), module, XFXSampleCore::IN_R_INPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[5], kAudY), module, XFXSampleCore::OUT_L_OUTPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[6], kAudY), module, XFXSampleCore::OUT_R_OUTPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[7], kAudY), module, XFXSampleCore::TRIG_OUTPUT));
	}
	void step() override {
		ModuleWidget::step();
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (m) {
			m->applyPathClears();
			m->drainHistory();
			m->loadPulse.store(0, std::memory_order_release);
		}
	}
	void appendContextMenu(Menu* menu) override {
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Quantized auto-swap on record end", m->bgRecord == 1 ? "on" : "off", [=]() {
			m->bgRecord = m->bgRecord == 1 ? 0 : 1;
			m->afterRecord = 1;
		}));
		menu->addChild(createMenuItem("Dynamic threshold recording", m->params[XFXSampleCore::LOOP_REC_MODE].getValue() > 1.5f ? "on" : "off", [=]() {
			float v = m->params[XFXSampleCore::LOOP_REC_MODE].getValue() > 1.5f ? 0.f : 2.f;
			m->params[XFXSampleCore::LOOP_REC_MODE].setValue(v);
		}));
		menu->addChild(createMenuItem("Clear both slots", "", [=]() { m->requestClear = 2; }));
		menu->addChild(createSubmenuItem("Multiply", string::f("%dX", m->multiplyRatio), [=](Menu* ratio) {
			auto pick = [=](int times) {
				m->multiplyRatio = times;
				m->requestMultiply = times;
			};
			ratio->addChild(createMenuItem("2X", m->multiplyRatio == 2 ? "✓" : "", [=]() { pick(2); }));
			ratio->addChild(createMenuItem("3X", m->multiplyRatio == 3 ? "✓" : "", [=]() { pick(3); }));
			ratio->addChild(createMenuItem("4X", m->multiplyRatio == 4 ? "✓" : "", [=]() { pick(4); }));
		}));
		menu->addChild(createSubmenuItem("Divide", string::f("1/%d", m->divideRatio), [=](Menu* ratio) {
			auto pick = [=](int denom) {
				m->divideRatio = denom;
				m->requestDivide = denom;
			};
			ratio->addChild(createMenuItem("1/2", m->divideRatio == 2 ? "✓" : "", [=]() { pick(2); }));
			ratio->addChild(createMenuItem("1/3", m->divideRatio == 3 ? "✓" : "", [=]() { pick(3); }));
			ratio->addChild(createMenuItem("1/4", m->divideRatio == 4 ? "✓" : "", [=]() { pick(4); }));
		}));
		appendDirectionMenu(menu, m);
		wavMenu(menu, m);
	}
};

struct XFXGranularWidget : ModuleWidget {
	XFXGranularWidget(XFXGranularModule* module) {
		setModule(module);
		setPanel(loadResSvg("res/XFXGranularPanel.svg"));
		box.size = Vec(360, 380);
		addScrews(this);
		static const int row1[] = {
			XFXSampleCore::GRAIN_POSITION, XFXSampleCore::GRAIN_SCAN, XFXSampleCore::GRAIN_SIZE, XFXSampleCore::GRAIN_DENSITY, XFXSampleCore::GRAIN_SPRAY
		};
		static const int row2[] = {
			XFXSampleCore::PLAY_PITCH, XFXSampleCore::GRAIN_DETUNE, XFXSampleCore::GRAIN_SPREAD, XFXSampleCore::LOOP_MIX
		};
		for (int i = 0; i < 5; i++)
			addParam(createParamCentered<XFXSplitKnob>(Vec(knobX(i, 5), 138.f), module, row1[i]));
		for (int i = 0; i < 4; i++)
			addParam(createParamCentered<XFXSplitKnob>(Vec(knobX(i, 4), 184.f), module, row2[i]));
		GranularDisplay* display = new GranularDisplay();
		display->core = module;
		display->box.pos = Vec(kDispX, kDispY);
		display->box.size = Vec(kDispW, kDispH);
		addChild(display);
		static const char* lcdNames[] = {"FREEZE", "PLAY", "REC", "REV", "HANN", "SLOT A", "LOAD", "CLEAR"};
		static int lcdParams[] = {
			XFXSampleCore::FN_FREEZE, XFXSampleCore::FN_PLAY, XFXSampleCore::FN_REC, XFXSampleCore::FN_REV,
			-1, -1, -1, XFXSampleCore::FN_CLEAR
		};
		static int lcdKinds[] = {0, 0, 0, 0, 5, 3, 4, 1};
		LcdStrip* lcd = new LcdStrip();
		lcd->core = module;
		lcd->count = 8;
		lcd->names = lcdNames;
		lcd->paramIds = lcdParams;
		lcd->kinds = lcdKinds;
		lcd->box.pos = Vec(14.f, kLcdY);
		lcd->box.size = Vec(332.f, kLcdH);
		attachLcdCells(lcd, module);
		addChild(lcd);
		static const int upper[] = {
			XFXSampleCore::VOCT_INPUT, XFXSampleCore::GATE_INPUT, XFXSampleCore::POS_CV_INPUT, XFXSampleCore::SCAN_CV_INPUT,
			XFXSampleCore::SIZE_CV_INPUT, XFXSampleCore::DENS_CV_INPUT, XFXSampleCore::SPRAY_CV_INPUT, XFXSampleCore::FREEZE_GATE_INPUT
		};
		for (int i = 0; i < 8; i++)
			addInput(createInputCentered<XFXSplitPort>(Vec(jackX(i, 8), kCvY), module, upper[i]));
		static const char* lowerLabs[] = {"VEL", "REC", "IN L", "IN R", "OUT L", "OUT R"};
		static const char* outs[] = {"OUT L", "OUT R"};
		float xs[6];
		lowerJackXs(lowerLabs, 6, outs, 2, xs);
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[0], kAudY), module, XFXSampleCore::VEL_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[1], kAudY), module, XFXSampleCore::REC_GATE_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[2], kAudY), module, XFXSampleCore::IN_L_INPUT));
		addInput(createInputCentered<XFXSplitPort>(Vec(xs[3], kAudY), module, XFXSampleCore::IN_R_INPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[4], kAudY), module, XFXSampleCore::OUT_L_OUTPUT));
		addOutput(createOutputCentered<XFXSplitPort>(Vec(xs[5], kAudY), module, XFXSampleCore::OUT_R_OUTPUT));
	}
	void step() override {
		ModuleWidget::step();
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (m) {
			m->applyPathClears();
			m->drainHistory();
			if (m->loadPulse.exchange(0, std::memory_order_acq_rel) && APP && APP->window) {
				osdialog_filters* filters = osdialog_filters_parse("WAV:wav");
				char* path = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
				if (path) {
					m->requestLoad(m->store.active, path);
					std::free(path);
				}
				osdialog_filters_free(filters);
			}
		}
	}
	void appendContextMenu(Menu* menu) override {
		XFXSampleCore* m = dynamic_cast<XFXSampleCore*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Sum outputs to mono", "", &m->sumMono));
		appendDirectionMenu(menu, m);
		wavMenu(menu, m);
	}
};

XFXSamplerPanelModule::XFXSamplerPanelModule() {
	personality = 1;
	params[PLAY_MODE].setValue(0.f);
	params[PLAY_ENGINE].setValue(0.f);
	params[LOOP_MIX].setValue(1.f);
	params[PLAY_SLICES].setValue(8.f);
	params[PLAY_SPEED].setValue(1.f);
	params[SAMPLE_VEL].setValue(1.f);
}

XFXLooperModule::XFXLooperModule() {
	personality = 2;
	params[PLAY_MODE].setValue(2.f);
	params[PLAY_ENGINE].setValue(0.f);
	params[LOOP_MIX].setValue(1.f);
	params[LOOP_FEEDBACK].setValue(1.f);
	params[LEVEL_A].setValue(1.f);
	params[LEVEL_B].setValue(1.f);
	params[PLAY_SPEED].setValue(1.f);
	afterRecord = 1;
	bgRecord = 1;
}

XFXGranularModule::XFXGranularModule() {
	personality = 3;
	params[PLAY_MODE].setValue(2.f);
	params[PLAY_ENGINE].setValue(2.f);
	params[LOOP_MIX].setValue(1.f);
	params[PLAY_SPEED].setValue(1.f);
	params[GRAIN_SCAN].setValue(1.f);
	params[SAMPLE_VEL].setValue(1.f);
	scanHeld = 1.f;
}

Model* modelXFXSampler = createModel<XFXSamplerPanelModule, XFXSamplerPanelWidget>("Sampler");
Model* modelXFXLooper = createModel<XFXLooperModule, XFXLooperWidget>("Looper");
Model* modelXFXGranular = createModel<XFXGranularModule, XFXGranularWidget>("Granular");

#ifdef SAMPLER_SELF_TEST
int samplerCheckLeaks();
int samplerCheckAll(const char* pluginDir);
#endif
