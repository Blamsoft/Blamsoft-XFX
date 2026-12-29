#pragma once
#include "sampler_core.h"

extern Model* modelXFXSampler;
extern Model* modelXFXLooper;
extern Model* modelXFXGranular;

struct XFXSamplerPanelModule : XFXSampleCore {
	XFXSamplerPanelModule();
};
struct XFXLooperModule : XFXSampleCore {
	XFXLooperModule();
};
struct XFXGranularModule : XFXSampleCore {
	XFXGranularModule();
};
