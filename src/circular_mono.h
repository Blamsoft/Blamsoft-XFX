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

// 6-point Lagrange. A 4-point Hermite leaves a fractional-delay error that
// flips with the direction of the read, which shows up as channel offset
// and as inharmonic images when the delay sweeps a long way. Delay and the
// phaser's ordinary reads stay on delayed().
inline TJBox_Float32 circular_buffer_mono_t::delayed_cubic(TJBox_Float32 d) {
	if (d < 2.f)
		d = 2.f;
	d++;
	int i0 = (int)d;
	TJBox_Float32 t = d - i0;
	TJBox_Float32 ys[6];
	ys[0] = readSample(-(i0 - 2));
	ys[1] = readSample(-(i0 - 1));
	ys[2] = readSample(-i0);
	ys[3] = readSample(-(i0 + 1));
	ys[4] = readSample(-(i0 + 2));
	ys[5] = readSample(-(i0 + 3));
	// Positions -2..3, t = 0 sits on ys[2].
	const float xs[6] = {-2.f, -1.f, 0.f, 1.f, 2.f, 3.f};
	TJBox_Float32 y = 0.f;
	for (int i = 0; i < 6; i++) {
		float L = 1.f;
		for (int j = 0; j < 6; j++) {
			if (i == j)
				continue;
			L *= (t - xs[j]) / (xs[i] - xs[j]);
		}
		y += L * ys[i];
	}
	return y;
}

