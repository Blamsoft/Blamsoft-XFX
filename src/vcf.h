#include "debug.h"
#include "dsp.h"
#include "tan.h"
#include "tanh.h"
#include <cmath>

#ifndef PI
#define PI 3.14159265358979323846f
#endif
#define fabs(x) ((x) > 0 ? (x) : -(x))

inline float4x32 pow(float4x32 x, TJBox_Float32 y) {
    //float4x32 result;
    //result[0] = powf(x[0], y);
    //result[1] = powf(x[1], y);
    //return result;
    if (y) {
        return x*x;
    }
    else {
        return x*x;
    }
}

inline float4x32 fabs_vec(float4x32 x) {
    float4x32 result;
    result[0] = fabs(x[0]);
    result[1] = fabs(x[1]);
    return result;
}

inline TJBox_Float32 tan_lookup(TJBox_Float32 x) {
	// NaN, Inf, and huge values must not become an index. cvttss2si turns those into INT_MIN.
	if (!std::isfinite(x)) return 0.f;
	bool neg = x < 0.f;
	if (neg) x = -x;
	TJBox_Float32 findex = x * TAN_TABLE_MULT;
	if (!(findex >= 0.f) || !(findex < (TJBox_Float32)(TAN_TABLE_SIZE - 1))) {
		TJBox_Float32 edge = *(TJBox_Float32*)(tan_table + TAN_TABLE_SIZE - 1);
		return neg ? -edge : edge;
	}
	int floored = (int)findex;
	if (floored < 0) floored = 0;
	if (floored > TAN_TABLE_SIZE - 2) floored = TAN_TABLE_SIZE - 2;
	TJBox_Float32 frac = findex - floored;
	TJBox_Float32 val_1 = *(TJBox_Float32*)(tan_table + floored);
	TJBox_Float32 val_2 = *(TJBox_Float32*)(tan_table + floored + 1);
	TJBox_Float32 v = (1.f - frac) * val_1 + frac * val_2;
	return neg ? -v : v;
}

/*
inline TJBox_Float32 tan_lookup_fast(TJBox_Float32 x) {
	if (x < 0) {
		x = -x;
		TJBox_Float32 findex = x*TAN_TABLE_MULT;
		int floored = (int)findex;
		TJBox_Float32 val_1 = *(TJBox_Float32*)(tan_table+floored);
		return -val_1;
	}
	else {
		TJBox_Float32 findex = x*TAN_TABLE_MULT;
		int floored = (int)findex;
		TJBox_Float32 val_1 = *(TJBox_Float32*)(tan_table+floored);
		return val_1;
	}
}
*/

inline TJBox_Float32 tanh_lookup(TJBox_Float32 x) {
	// Reject non-finite input, then clamp the index on both sides. A signed upper-bound
	// check lets INT_MIN (NaN, Inf, or |x| >= 32768) through and reads before the table.
	if (!std::isfinite(x)) return std::isnan(x) ? 0.f : (x > 0.f ? 1.f : -1.f);
	bool neg = x < 0.f;
	if (neg) x = -x;
	TJBox_Float32 findex = x * TANH_TABLE_MULT;
	if (!(findex >= 0.f) || findex >= (TJBox_Float32)(TANH_TABLE_SIZE - 1))
		return neg ? -1.f : 1.f;
	int floored = (int)findex;
	if (floored < 0) floored = 0;
	if (floored > TANH_TABLE_SIZE - 2) return neg ? -1.f : 1.f;
	TJBox_Float32 frac = findex - (TJBox_Float32)floored;
	TJBox_Float32 val_1 = *(TJBox_Float32*)(tanh_table + floored);
	TJBox_Float32 val_2 = *(TJBox_Float32*)(tanh_table + floored + 1);
	TJBox_Float32 v = (1.f - frac) * val_1 + frac * val_2;
	return neg ? -v : v;
}

inline float4x32 tanh(float4x32 x) {
    float4x32 result;
    result[0] = 4.0f*tanh_lookup(0.25f*x[0]);
    result[1] = 4.0f*tanh_lookup(0.25f*x[1]);
    return result;
}

/*
inline TJBox_Float32 tanh_lookup_fast(TJBox_Float32 x) {
	if (x < 0) {
		x = -x;
		TJBox_Float32 findex = x*TANH_TABLE_MULT;
		int floored = (int)findex;
		if (floored > TANH_TABLE_SIZE-2) { 
			return -1.0f;
		}
		else {
			TJBox_Float32 val_1 = *(TJBox_Float32*)(tanh_table+floored);
			return -val_1;
		}
	}
	else {
		TJBox_Float32 findex = x*TANH_TABLE_MULT;
		int floored = (int)findex;
		if (floored > TANH_TABLE_SIZE-2) { 
			return 1.0f;
		}
		else {
			TJBox_Float32 val_1 = *(TJBox_Float32*)(tanh_table+floored);
			return val_1;
		}
	}
}
*/

class pirkle_pole_lp_simd_t {
public:
	float4x32 s_n;
public:
	pirkle_pole_lp_simd_t(void) {
		s_n = zeros;
	}
	void reset(void) {
		s_n = zeros;
	}
	inline float4x32 tick(float4x32 alpha, float4x32 input) {
		float4x32 sum_l = input - s_n;
		float4x32 v_n = alpha*sum_l;
		float4x32 sum_r = v_n + s_n;
		s_n = v_n + sum_r;
		return sum_r;
	}
};

class pirkle_pole_hp_simd_t {
public:
    float4x32 s_n;
public:
    pirkle_pole_hp_simd_t(void) {
        s_n = zeros;
    }
    void reset(void) {
        s_n = zeros;
    }
    inline float4x32 tick(float4x32 alpha, float4x32 input) {
        float4x32 sum_l = input - s_n;
        float4x32 v_n = alpha*sum_l;
        float4x32 sum_r = v_n + s_n;
        s_n = v_n + sum_r;
        return input - sum_r;
    }
};

class pirkle_pole_sv_simd_t {
public:
    float4x32 s_n;
public:
    pirkle_pole_sv_simd_t(void) {
        s_n = zeros;
    }
    void reset(void) {
        s_n = zeros;
    }
    inline float4x32 tick(float4x32 alpha, float4x32 input) {
        float4x32 v_n = alpha*input;
        float4x32 sum_r = v_n + s_n;
        s_n = v_n + sum_r;
        return sum_r;
    }
    inline float4x32 tick_sat(float4x32 alpha, float4x32 input) {
        float4x32 v_n = alpha*input;
        float4x32 sum_r = v_n + s_n;
        sum_r[0] = 4.0f*tanh_lookup(0.25f*sum_r[0]);
        sum_r[1] = 4.0f*tanh_lookup(0.25f*sum_r[1]);
        s_n = v_n + sum_r;
        return sum_r;
    }
};

class ff_comb_t {
public:
    TJBox_Float32 g;
    TJBox_Float32 M;
    class circular_buffer_t *delay;
public:
    ff_comb_t(void) {
        g = 0.0;
        M = 0.0;
        delay = new circular_buffer_t();
    }
    ~ff_comb_t() { delete delay; }
    ff_comb_t(const ff_comb_t&) = delete;
    ff_comb_t& operator=(const ff_comb_t&) = delete;
    void reset(void) {
        g = 0.0;
        M = 0.0;
        delay->clear();
    }
    inline float4x32 tick(float4x32 input) {
        float4x32 output = {0.0, 0.0, 0.0, 0.0};
        float4x32 g_vec = {g, g, g, g};
        output = (input + g_vec*delay->delayed(M))/(ones + g_vec);
        delay->pushSample(input);
        delay->sync();
        return output;
    }
};

class fb_comb_plus_t {
public:
    TJBox_Float32 g;
    TJBox_Float32 M;
    class circular_buffer_t *delay;
public:
    fb_comb_plus_t(void) {
        g = 0.0;
        M = 0.0;
        delay = new circular_buffer_t();
    }
    ~fb_comb_plus_t() { delete delay; }
    fb_comb_plus_t(const fb_comb_plus_t&) = delete;
    fb_comb_plus_t& operator=(const fb_comb_plus_t&) = delete;
    void reset(void) {
        g = 0.0;
        M = 0.0;
        delay->clear();
    }
    inline float4x32 tick(float4x32 input) {
        float4x32 output = {0.0, 0.0, 0.0, 0.0};
        float4x32 g_vec = {g, g, g, g};
        output = (input + g_vec*delay->delayed(M));
        delay->pushSample(output);
        delay->sync();
        output /= (ones + g_vec);
        return output;
    }
};

class fb_comb_minus_t {
public:
    TJBox_Float32 g;
    TJBox_Float32 M;
    class circular_buffer_t *delay;
public:
    fb_comb_minus_t(void) {
        g = 0.0;
        M = 0.0;
        delay = new circular_buffer_t();
    }
    ~fb_comb_minus_t() { delete delay; }
    fb_comb_minus_t(const fb_comb_minus_t&) = delete;
    fb_comb_minus_t& operator=(const fb_comb_minus_t&) = delete;
    void reset(void) {
        g = 0.0;
        M = 0.0;
        delay->clear();
    }
    inline float4x32 tick(float4x32 input) {
        float4x32 output = {0.0, 0.0, 0.0, 0.0};
        float4x32 g_vec = {g, g, g, g};
        output = (input - g_vec*delay->delayed(M));
        delay->pushSample(output);
        delay->sync();
        output /= (ones + g_vec);
        return output;
    }
};

class resonator_t {
private:
    float4x32 fConst0;
    float4x32 fConst1;
    float4x32 fConst2;
    float4x32 fVec0[3];
    float4x32 fRec0[3];
    int system_sample_rate_prev;
    TJBox_Float32 res_prev;
    TJBox_Float32 freq_prev;
public:
    resonator_t() : system_sample_rate_prev(-1), res_prev(-1.0f), freq_prev(-1.0f) {
        for (int i=0; i<3; i++) fVec0[i] = zeros;
        for (int i=0; i<3; i++) fRec0[i] = zeros;
    }
    float4x32 tick(int system_sample_rate, TJBox_Float32 res, TJBox_Float32 freq, float4x32 input) {
        if (system_sample_rate < 1) system_sample_rate = 48000;
        if (!(freq >= 20.f)) freq = 20.f;
        {
            float cap = kMaxCutoffRatio * (float)system_sample_rate;
            if (cap > 20000.f) cap = 20000.f;
            if (freq > cap) freq = cap;
        }
        if (res != res_prev || freq != freq_prev || system_sample_rate != system_sample_rate_prev) {
            TJBox_Float32 bw = 1.0f*(1.0f - 0.9f*res)*freq;
            TJBox_Float32 fConst0_single = expf((0 - (bw*3.141592653589793f / system_sample_rate)));
            TJBox_Float32 fConst1_single = (2 * cosf((freq*2*3.141592653589793f / system_sample_rate)));
            TJBox_Float32 fConst2_single = (0.5f * (1 - 0.99f*fConst0_single*fConst0_single));
            float4x32 fConst0_tmp = {fConst0_single, fConst0_single, fConst0_single, fConst0_single};
            float4x32 fConst1_tmp = {fConst1_single, fConst1_single, fConst1_single, fConst1_single};
            float4x32 fConst2_tmp = {fConst2_single, fConst2_single, fConst2_single, fConst2_single};
            fConst0 = fConst0_tmp;
            fConst1 = fConst1_tmp;
            fConst2 = fConst2_tmp;
            system_sample_rate_prev = system_sample_rate;
            res_prev = res;
            freq_prev = freq;
        }
        float4x32 input0 = input;
        float4x32 output0 = {0.0, 0.0, 0.0, 0.0};
        float4x32 fTemp0 = input0;
        fVec0[0] = fTemp0;
        fRec0[0] = ((fConst2 * (fVec0[0] - fVec0[2])) + (fConst0 * ((fConst1 * fRec0[1]) - (fConst0 * fRec0[2]))));
        output0 = fRec0[0];
        // post processing
        fRec0[2] = fRec0[1]; fRec0[1] = fRec0[0];
        fVec0[2] = fVec0[1]; fVec0[1] = fVec0[0];
        return output0;
    }
};

class vcf_t {
private:
	// Pirkle Values
    TJBox_Float32 g, k;
	TJBox_Float32 alpha, alpha_4, mult_0, mult_1, mult_2, mult_3, mult_4;
	float4x32 comp_vec, k_vec, alpha_vec, mult_0_vec, mult_1_vec, mult_2_vec, mult_3_vec, mult_4_vec;
    float4x32 alpha_0_vec, beta_2_vec, beta_3_vec;
    float4x32 rho_vec;
    // Peaking Values
    float4x32 peaking_b0_vec;
    float4x32 peaking_b1_vec;
    float4x32 peaking_b2_vec;
    float4x32 peaking_a1_vec;
    float4x32 peaking_a2_vec;
    float4x32 v_prev;
    float4x32 v_prev_prev;
    // Amplitude Modulation
    TJBox_Float32 sin_x;
    // Previous
    int mode_prev;
	TJBox_Float32 freq_prev;
	TJBox_Float32 lp_1_freq_prev;
	TJBox_Float32 hp_1_freq_prev;
	TJBox_Float32 res_prev;
	TJBox_Float32 lp_1_res_prev;
	TJBox_Float32 hp_1_res_prev;
	int system_sample_rate_prev;
	int lp_1_system_sample_rate_prev;
	int hp_1_system_sample_rate_prev;
	// Poles
	pirkle_pole_lp_simd_t *lp_pole_simd_1;
	pirkle_pole_lp_simd_t *lp_pole_simd_2;
	pirkle_pole_lp_simd_t *lp_pole_simd_3;
	pirkle_pole_lp_simd_t *lp_pole_simd_4;
    pirkle_pole_hp_simd_t *hp_pole_simd_1;
    pirkle_pole_hp_simd_t *hp_pole_simd_2;
    pirkle_pole_sv_simd_t *sv_pole_simd_1;
    pirkle_pole_sv_simd_t *sv_pole_simd_2;
    pirkle_pole_sv_simd_t *sv_pole_simd_3;
    pirkle_pole_sv_simd_t *sv_pole_simd_4;
    // Combs
    fb_comb_plus_t *fb_comb_plus;
    fb_comb_minus_t *fb_comb_minus;
    // Resonators
    resonator_t *resonator_1;
    resonator_t *resonator_2;
    TJBox_Float32 dual_reso_freq1;
    TJBox_Float32 dual_reso_freq2;
    // Oversampling
    circular_buffer_t *in_samples;
    circular_buffer_t *up_samples;
    circular_buffer_t *filt_samples;
    circular_buffer_t *out_samples;
    oversample_t *oversampler;
    resample_t *resampler;
    //int oversample_factor;
    // Analog
    float4x32 y_a, y_b, y_c, y_d;
    float4x32 y_d_est;
    float4x32 y_a_prev, y_b_prev, y_c_prev, y_d_prev;
    float4x32 y_a_prev_prev, y_b_prev_prev, y_c_prev_prev, y_d_prev_prev;
    float4x32 tanh_y_a, tanh_y_b, tanh_y_c, tanh_y_d;
    float4x32 g_vec;
public:
	vcf_t(void);
	~vcf_t();
	vcf_t(const vcf_t&) = delete;
	vcf_t& operator=(const vcf_t&) = delete;
    float4x32 lp_1(int system_sample_rate, TJBox_Float32 freq, float4x32 input);
    float4x32 hp_1(int system_sample_rate, TJBox_Float32 freq, float4x32 input);
    float4x32 peaking(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, float4x32 input);
	float4x32 tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, int oversample_factor, float4x32 input);
	float4x32 pirkle_f16_tick_simd(int system_sample_rate, bool high_quality, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 pirkle_sk_lp_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 pirkle_sk_hp_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 pirkle_sv_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 viking_moog_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 viking_moog_centered_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input);
    float4x32 amplitude_modulation(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, float4x32 input);
	void reset(void) {
		lp_pole_simd_1->reset();
		lp_pole_simd_2->reset();
		lp_pole_simd_3->reset();
		lp_pole_simd_4->reset();
        hp_pole_simd_1->reset();
        hp_pole_simd_2->reset();
        sv_pole_simd_1->reset();
        sv_pole_simd_2->reset();
        freq_prev = -1;
        res_prev = -1;
        lp_1_freq_prev = -1;
        hp_1_freq_prev = -1;
        lp_1_system_sample_rate_prev = 0;
        hp_1_system_sample_rate_prev = 0;
        y_a = zeros;
        y_b = zeros;
        y_c = zeros;
        y_d = zeros;
        y_d_est = zeros;
        y_a_prev = zeros;
        y_b_prev = zeros;
        y_c_prev = zeros;
        y_d_prev = zeros;
        y_a_prev_prev = zeros;
        y_b_prev_prev = zeros;
        y_c_prev_prev = zeros;
        y_d_prev_prev = zeros;
        tanh_y_a = zeros;
        tanh_y_b = zeros;
        tanh_y_c = zeros;
        tanh_y_d = zeros;
        v_prev_prev = zeros;
        v_prev = zeros;
        sin_x = 0.f;
	}
};
