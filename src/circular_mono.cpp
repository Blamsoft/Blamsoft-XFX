#include <string.h>
#include "types.h"
#include "circular_mono.h"

circular_buffer_mono_t::circular_buffer_mono_t(bool large) :
	head(0),
	tail(0) {
	if (large) {
		buffer_size = 1048576;
		samples = new TJBox_Float32[1048576];
	}
	else {
		buffer_size = 8192;
		samples = new TJBox_Float32[8192];
	}
	for (int i = 0; i < buffer_size; i++) {
		samples[i] = 0;
	}
}

circular_buffer_mono_t::~circular_buffer_mono_t() {
	delete[] samples;
}


