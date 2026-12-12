#pragma once
#include "types.h"

// Tracing macros. No host-SDK logger is linked.
#define BLAM_DEBUG 0
#define BLAM_MALLOC 0
#define BLAM_CONST 1

#if BLAM_CONST
#define CONST_FLOAT_TYPE TJBox_UInt32
#else
#define CONST_FLOAT_TYPE TJBox_Float32
#endif

#define MALLOC(arg) malloc(arg)
#define SetupDebug()
#define WriteDebug(...)
