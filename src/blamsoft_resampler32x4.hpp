//------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
//  Blamsoft Resampler
//  Copyright (c) 2019-2026 Blamsoft, Inc.
//  SPDX-License-Identifier: MIT
//------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

#ifndef blamsoft_resampler_hpp
#define blamsoft_resampler_hpp

#define SAMPLES_PER_ZERO_CROSSING 512
#define RESAMPLE_KAISER_BETA 8
#define NUMBER_OF_ZERO_CROSSINGS 6
#define PI 3.14159265358979323846f

typedef float float32x4 __attribute__((__vector_size__(16)));
typedef float int32x4 __attribute__((__vector_size__(16)));
typedef float uint32x4 __attribute__((__vector_size__(16)));

const float32x4 zeros = {0.0, 0.0, 0.0, 0.0};
const float32x4 ones = {1.0, 1.0, 1.0, 1.0};

class circular_buffer {
  private:
    float32x4 *samples;
    int buffer_size;
    int head;
    int tail;

  public:
    circular_buffer();
    ~circular_buffer();
    inline void pushSample(float32x4 sample);
    inline float32x4 popSample();
    inline float32x4 readSample(int i);
    inline void moveTail(int i);
    inline bool isEmpty();
    inline int offset();
    inline void clear();
    inline void sync();
    inline float32x4 delayed(float d);
};

circular_buffer::circular_buffer()
    : head(0),
      tail(0) {
    buffer_size = 32798;
    samples = new float32x4[32798];
    for (int i = 0; i < buffer_size; i++) {
        samples[i] = zeros;
    }
}

circular_buffer::~circular_buffer() {
    delete[] samples;
}

inline void circular_buffer::pushSample(float32x4 sample) {
    samples[head++] = sample;
    if (head >= buffer_size) {
        head %= buffer_size;
    }
}

inline float32x4 circular_buffer::popSample(void) {
    float32x4 sample = samples[tail++];
    if (tail >= buffer_size) {
        tail %= buffer_size;
    }
    return sample;
}

inline float32x4 circular_buffer::readSample(int i) {
    i += tail;
    while (i < 0) {
        i += buffer_size;
    }
    if (i >= buffer_size) {
        i %= buffer_size;
    }
    return samples[i];
}

inline void circular_buffer::moveTail(int i) {
    tail += i;
    if (tail >= buffer_size) {
        tail %= buffer_size;
    }
}

inline bool circular_buffer::isEmpty(void) {
    return tail == head;
}

inline int circular_buffer::offset(void) {
    if (head < tail) {
        return head + buffer_size - tail;
    } else {
        return head - tail;
    }
}

inline void circular_buffer::clear(void) {
    for (int i = 0; i < buffer_size; i++) {
        samples[i] = zeros;
    }
    head = tail = 0;
}

inline void circular_buffer::sync(void) {
    tail = head;
}

inline float32x4 circular_buffer::delayed(float d) {
    // order 1
    d++;
    int i0 = (int)d;
    int i1 = i0 + 1;
    float frac = d - i0;
    float32x4 frac_vec = {frac, frac, frac, frac};
    return (ones - frac_vec) * readSample(-i0) + frac_vec * readSample(-i1);
    /*
	// order 2
	int i1 = (int)(d+0.5);
	int i0 = i1 - 1;
	int i2 = i1 + 1;
	float eta = d - i1;
	float delta = 1 + eta;
	return (delta-1)*(delta-2)*0.5f*readSample(-i0) - delta*(delta-2)*readSample(-i1) + delta*(delta-1)*0.5f*readSample(-i2);
	*/
}

static inline int quickFloor(double value) {
    if (value < 0) {
        return (int)value - 1;
    } else {
        return (int)value;
    }
}

static unsigned int factorial(unsigned int x) {
    unsigned int accumulator;
    if (x <= 1) {
        return 1;
    }
    accumulator = x * factorial(x - 1);
    return accumulator;
}

static float bessel(float x) {
    float y = 0;
    for (int k = 0; k < 10; k++) {
        y += pow(pow(x / 2, k) / factorial((unsigned int)k), 2);
    }
    return y;
}

static float kaiser(int n, int M, int beta) {
    if (n > 0.5 * (M - 1)) {
        return 0.0;
    } else {
        return bessel(beta * sqrt(1 - pow((float)n / ((float)M / 2), 2))) / bessel((float)beta);
    }
}

static float sinc(float x) {
    if (x == 0) {
        return 1;
    } else {
        return sin(PI * x) / (PI * x);
    }
}

class blamsoft_resampler {
  public:
    blamsoft_resampler(int channels);
    ~blamsoft_resampler();
    double rho;
    void process_interleaved_float(const float *in, unsigned int *inFrames, float *out, unsigned int *outFrames);
    int ccrma(circular_buffer *input,
              circular_buffer *output,
              double rho,
              bool move_index);
    void reset();
    void resetIndex() {
        index_up = 0.0;
        index_dn = 0.0;
    }

  private:
    void create_window(int number_of_zero_crossings);
    // windowed sinc
    float *h;
    double index_up;
    double index_dn;
    int num_buffers;
    int num_channels;
    circular_buffer **input_buffers;
    circular_buffer **output_buffers;
};

blamsoft_resampler::blamsoft_resampler(int channels) {
    num_channels = channels;
    num_buffers = channels / 4;
    int h_size = SAMPLES_PER_ZERO_CROSSING * NUMBER_OF_ZERO_CROSSINGS;
    h = new float[h_size];
    create_window(NUMBER_OF_ZERO_CROSSINGS);
    index_up = 0.0;
    index_dn = 0.0;
    rho = 1.0;
    input_buffers = new circular_buffer *[num_buffers];
    output_buffers = new circular_buffer *[num_buffers];
    for (int i = 0; i < num_buffers; i++) {
        input_buffers[i] = new circular_buffer();
        output_buffers[i] = new circular_buffer();
    }
}

blamsoft_resampler::~blamsoft_resampler() {
    for (int i = 0; i < num_buffers; i++) {
        delete input_buffers[i];
        delete output_buffers[i];
    }
    delete[] input_buffers;
    delete[] output_buffers;
    delete[] h;
}

void blamsoft_resampler::process_interleaved_float(const float *in, unsigned int *inFrames, float *out, unsigned int *outFrames) {
    //printf("A, inFrames: %d, inOffset: %d, outFrames: %d, outOffset: %d, rho: %f\n", *inFrames, input_buffers[0]->offset(), *outFrames, output_buffers[0]->offset(), rho);
    for (unsigned int frame = 0; frame < *inFrames; frame++) {
        int channel = 0;
        for (int buffer_num = 0; buffer_num < num_buffers; buffer_num++) {
            float32x4 sample_vec = zeros;
            for (int i = 0; i < 4; i++) {
                sample_vec[i] = *(in + frame * num_channels + channel);
                //printf("input %d, %d, %d, %d: %f\n", num_buffers, buffer_num, i, channel, sample_vec[i]);
                channel++;
                if (channel == num_channels) {
                    break;
                }
            }
            input_buffers[buffer_num]->pushSample(sample_vec);
            if (channel == num_channels) {
                break;
            }
        }
    }
    //printf("B, inFrames: %d, inOffset: %d, outFrames: %d, outOffset: %d, rho: %f\n", *inFrames, input_buffers[0]->offset(), *outFrames, output_buffers[0]->offset(), rho);
    for (int buffer_num = 0; buffer_num < num_buffers; buffer_num++) {
        if (buffer_num < num_buffers - 1) {
            ccrma(input_buffers[buffer_num], output_buffers[buffer_num], rho, false);
        } else {
            ccrma(input_buffers[buffer_num], output_buffers[buffer_num], rho, true);
        }
    }
    *outFrames = output_buffers[0]->offset();
    //printf("C, inFrames: %d, inOffset: %d, outFrames: %d, outOffset: %d, rho: %f\n", *inFrames, input_buffers[0]->offset(), *outFrames, output_buffers[0]->offset(), rho);
    for (unsigned int frame = 0; frame < *outFrames; frame++) {
        int channel = 0;
        for (int buffer_num = 0; buffer_num < num_buffers; buffer_num++) {
            float32x4 sample_vec = output_buffers[buffer_num]->popSample();
            for (int i = 0; i < 4; i++) {
                *(out + frame * num_channels + channel) = sample_vec[i];
                //printf("output %d, %d, %d, %d: %f\n", num_buffers, buffer_num, i, channel, sample_vec[i]);
                channel++;
                if (channel == num_channels) {
                    break;
                }
            }
            if (channel == num_channels) {
                break;
            }
        }
    }
    //printf("D, inFrames: %d, inOffset: %d, outFrames: %d, outOffset: %d, rho: %f\n", *inFrames, input_buffers[0]->offset(), *outFrames, output_buffers[0]->offset(), rho);
}

void blamsoft_resampler::reset(void) {
    for (int i = 0; i < num_buffers; i++) {
        input_buffers[i]->clear();
        output_buffers[i]->clear();
    }
    index_up = 0.0;
    index_dn = 0.0;
}

void blamsoft_resampler::create_window(int number_of_zero_crossings) {
    int h_size = SAMPLES_PER_ZERO_CROSSING * number_of_zero_crossings;
    int M = 2 * h_size;
    int j = 0;
    for (float i = 0; i < number_of_zero_crossings; i += 1.0 / SAMPLES_PER_ZERO_CROSSING) {
        h[j] = sinc(i) * kaiser(j, M, RESAMPLE_KAISER_BETA);
        j++;
    }
}

int blamsoft_resampler::ccrma(circular_buffer *input,
                              circular_buffer *output,
                              double rho,
                              bool move_index) {
    bool downsampling;
    if (rho < 1.0) {
        downsampling = true;
    } else {
        downsampling = false;
    }
    int h_size = SAMPLES_PER_ZERO_CROSSING * NUMBER_OF_ZERO_CROSSINGS;
    // receive the index
    double i_double = 0.0;
    // latency calculation
    int k_max;
    if (!(rho > 1.0e-8) || rho > 1.0e6)
        rho = 1.0;
    if (downsampling) { // down
        double span = (double)NUMBER_OF_ZERO_CROSSINGS / rho;
        if (span > 4096.0)
            span = 4096.0;
        k_max = (int)ceil(span);
        i_double = index_dn;
    } else { // up
        k_max = NUMBER_OF_ZERO_CROSSINGS;
        i_double = index_up;
    }
    // process
    int j = 0;
    int in_size = input->offset();
    while (i_double < in_size) {
        float32x4 sum = zeros;
        int i_int = quickFloor(i_double);
        float frac = (float)(i_double - i_int);
        // left side convolution
        float l_float_incr;
        if (downsampling) { // down
            l_float_incr = (float)(rho * SAMPLES_PER_ZERO_CROSSING);
        } else { // up
            l_float_incr = SAMPLES_PER_ZERO_CROSSING;
        }
        float l_float = frac * l_float_incr;
        int k = 0;
        // The published header left this side's braces one line off, so the
        // else was outside the loop. The body matches the right-hand side.
        while (l_float < h_size) {
            int l_int = (int)l_float; // Always positive - floor(l_float);
            float eta = l_float - l_int;
            if (l_int < 0 || l_int >= h_size || !(l_float_incr > 1.0e-6f))
                break;
            if (l_int + 1 == h_size) {
                float mult = (1 - eta) * h[l_int];
                float32x4 mult_vec = {mult, mult, mult, mult};
                sum += input->readSample(i_int - k - k_max) * mult_vec;
            } else {
                float mult = (1 - eta) * h[l_int] + eta * h[l_int + 1];
                float32x4 mult_vec = {mult, mult, mult, mult};
                sum += input->readSample(i_int - k - k_max) * mult_vec;
            }
            k++;
            l_float += l_float_incr;
        }
// right side convolution
l_float = (1 - frac) * l_float_incr;
k = 0;
if (!(l_float_incr > 1.0e-6f))
    l_float = h_size;
while (l_float < h_size) {
    int l_int = (int)l_float; // Always positive - floor(l_float);
    if (l_int < 0 || l_int >= h_size)
        break;
    float eta = l_float - l_int;
    if (l_int + 1 == h_size) {
        float mult = (1 - eta) * h[l_int];
        float32x4 mult_vec = {mult, mult, mult, mult};
        sum += input->readSample(i_int + 1 + k - k_max) * mult_vec;
    } else {
        float mult = (1 - eta) * h[l_int] + eta * h[l_int + 1];
        float32x4 mult_vec = {mult, mult, mult, mult};
        sum += input->readSample(i_int + 1 + k - k_max) * mult_vec;
    }
    k++;
    l_float += l_float_incr;
}
if (downsampling) { // down
    float rho_float = (float)rho;
    float32x4 rho_vec = {rho_float, rho_float, rho_float, rho_float};
    output->pushSample(rho_vec * sum);
} else { // up
    output->pushSample(sum);
}
i_double += 1 / rho;
j++;
}
i_double -= in_size;
input->moveTail((int)in_size);
// store the index
if (move_index) {
    if (downsampling) { // down
        index_dn = i_double;
    } else { // up
        index_up = i_double;
    }
}
return j;
}

#endif
