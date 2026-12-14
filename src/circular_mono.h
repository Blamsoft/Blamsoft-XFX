#include <string.h>
#include "debug.h"

class circular_buffer_mono_t {
private:
	TJBox_Float32 *samples;
	int buffer_size;
	int head;
	int tail;
public:
	circular_buffer_mono_t(bool large);
	~circular_buffer_mono_t();
	circular_buffer_mono_t(const circular_buffer_mono_t&) = delete;
	circular_buffer_mono_t& operator=(const circular_buffer_mono_t&) = delete;
	inline void pushSample(TJBox_Float32 sample);
	inline TJBox_Float32 popSample();
	inline TJBox_Float32 readSample(int i);
	inline void moveTail(int i);
	inline bool isEmpty();
	inline int offset();
	inline void clear();
	inline void sync();
	inline TJBox_Float32 delayed(TJBox_Float32 d);
	inline TJBox_Float32 delayed_cubic(TJBox_Float32 d);
};

// circular_buffer_t
inline void circular_buffer_mono_t::pushSample(TJBox_Float32 sample) {
	samples[head++] = sample;
	if (head >= buffer_size) {
		head %= buffer_size;
	}
}

inline TJBox_Float32 circular_buffer_mono_t::popSample(void) {
	TJBox_Float32 sample = samples[tail++];
	if (tail >= buffer_size) {
		tail %= buffer_size;
	}
	return sample;
}

inline TJBox_Float32 circular_buffer_mono_t::readSample(int i) {
	#if BLAM_DEBUG
	if (i >= offset()) {
		WriteDebug("Error! Read overrun, %d, %d\n", i, offset());
	}
	else if (i < -buffer_size) {
		WriteDebug("Error! Read underrun, %d\n", i);
	}
	#endif
	i += tail;
	while (i < 0) {
		i += buffer_size;
	}
	if (i >= buffer_size) {
		i %= buffer_size;
	}
	return samples[i];
}

inline void circular_buffer_mono_t::moveTail(int i) {
	tail += i;
	if (tail >= buffer_size) {
		tail %= buffer_size;
	}
}

inline bool circular_buffer_mono_t::isEmpty(void) {
	return tail == head;
}

inline int circular_buffer_mono_t::offset(void) {
	if (head < tail) {
		return head + buffer_size - tail;
	}
	else {
		return head - tail;
	}
}

inline void circular_buffer_mono_t::clear(void) {
	//for (int i = 0; i < buffer_size; i++) {
	//	samples[i] = 0;
	//}
	memset(samples, 0, (unsigned long)buffer_size*sizeof(TJBox_Float32));
	head = tail = 0;
}

inline void circular_buffer_mono_t::sync(void) {
	tail = head;
}

inline TJBox_Float32 circular_buffer_mono_t::delayed(TJBox_Float32 d) {
	// order 1
	d++;
	int i0 = (int)d;
	int i1 = i0 + 1;
	TJBox_Float32 frac = d - i0;
	return (1-frac)*readSample(-i0) + frac*readSample(-i1);
}

// 4-point 3rd-order Hermite. Chorus only; delay and phaser stay on delayed().
inline TJBox_Float32 circular_buffer_mono_t::delayed_cubic(TJBox_Float32 d) {
	if (d < 1.f)
		d = 1.f;
	d++;
	int i0 = (int)d;
	TJBox_Float32 f = d - i0;
	TJBox_Float32 xm1 = readSample(-(i0 - 1));
	TJBox_Float32 x0 = readSample(-i0);
	TJBox_Float32 x1 = readSample(-(i0 + 1));
	TJBox_Float32 x2 = readSample(-(i0 + 2));
	TJBox_Float32 c1 = 0.5f * (x1 - xm1);
	TJBox_Float32 c2 = xm1 - 2.5f * x0 + 2.f * x1 - 0.5f * x2;
	TJBox_Float32 c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
	return ((c3 * f + c2) * f + c1) * f + x0;
}

