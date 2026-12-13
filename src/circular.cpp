#include <string.h>
#include "types.h"
#include "simd.h"
#include "circular.h"

circular_buffer_t::circular_buffer_t() :
	head(0),
	tail(0) {
	buffer_size = 32768;
	samples = new float4x32[32768];
	for (int i = 0; i < buffer_size; i++) {
		samples[i] = zeros;
	}
}

circular_buffer_t::~circular_buffer_t() {
	delete[] samples;
}


