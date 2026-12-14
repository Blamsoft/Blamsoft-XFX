#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"
#include "properties.h"
#include "debug.h"
#include "simd.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "dsp.h"
#include "sin.h"

static void clampVcf(int& sr, TJBox_Float32& freq) {
	if (sr < 1) sr = 48000;
	freq = xfxCutoffHz(freq, (float)sr);
}

vcf_t::vcf_t(void) : g(0.0), k(0.0), alpha(0.0), alpha_4(0.0), mult_0(0.0), mult_1(0.0), mult_2(0.0), mult_3(0.0), mult_4(0.0) {
    // Previous
    freq_prev = -1;
	lp_1_freq_prev = -1;
	hp_1_freq_prev = -1;
    res_prev = -1;
	lp_1_res_prev = -1;
	hp_1_res_prev = -1;
    system_sample_rate_prev = 0;
	lp_1_system_sample_rate_prev = 0;
	hp_1_system_sample_rate_prev = 0;
    // Poles
    lp_pole_simd_1 = new pirkle_pole_lp_simd_t();
	lp_pole_simd_2 = new pirkle_pole_lp_simd_t();
	lp_pole_simd_3 = new pirkle_pole_lp_simd_t();
	lp_pole_simd_4 = new pirkle_pole_lp_simd_t();
    hp_pole_simd_1 = new pirkle_pole_hp_simd_t();
    hp_pole_simd_2 = new pirkle_pole_hp_simd_t();
    sv_pole_simd_1 = new pirkle_pole_sv_simd_t();
    sv_pole_simd_2 = new pirkle_pole_sv_simd_t();
    sv_pole_simd_3 = new pirkle_pole_sv_simd_t();
    sv_pole_simd_4 = new pirkle_pole_sv_simd_t();
    // Combs
    fb_comb_plus = new fb_comb_plus_t();
    fb_comb_minus = new fb_comb_minus_t();
    // Resonators
    resonator_1 = new resonator_t();
    resonator_2 = new resonator_t();
    // Resonance Compensation
	float4x32 comp_vec_temp = {0.25f, 0.25f, 0.25f, 0.25f};
	comp_vec = comp_vec_temp;
    // Oversampling
    in_samples = new circular_buffer_t();
    up_samples = new circular_buffer_t();
    filt_samples = new circular_buffer_t();
    out_samples = new circular_buffer_t();
    oversampler = new oversample_t();
    resampler = new resample_t();
    // Analog
    y_a = zeros;
    y_b = zeros;
    y_c = zeros;
    y_d = zeros;
    y_d_est = zeros;
    y_a_prev  = zeros;
    y_b_prev  = zeros;
    y_c_prev  = zeros;
    y_d_prev = zeros;
    y_a_prev_prev = zeros;
    y_b_prev_prev = zeros;
    y_c_prev_prev = zeros;
    y_d_prev_prev = zeros;
    tanh_y_a = zeros;
    tanh_y_b = zeros;
    tanh_y_c = zeros;
    tanh_y_d = zeros;
    // Peaking
    v_prev = zeros;
    v_prev_prev = zeros;
    // Amplitude Modulation
    sin_x = 0.0;
}

vcf_t::~vcf_t() {
	delete lp_pole_simd_1;
	delete lp_pole_simd_2;
	delete lp_pole_simd_3;
	delete lp_pole_simd_4;
	delete hp_pole_simd_1;
	delete hp_pole_simd_2;
	delete sv_pole_simd_1;
	delete sv_pole_simd_2;
	delete sv_pole_simd_3;
	delete sv_pole_simd_4;
	delete fb_comb_plus;
	delete fb_comb_minus;
	delete resonator_1;
	delete resonator_2;
	delete in_samples;
	delete up_samples;
	delete filt_samples;
	delete out_samples;
	delete oversampler;
	delete resampler;
}

float4x32 vcf_t::tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, int oversample_factor, float4x32 input_in) {
    if (system_sample_rate < 1) system_sample_rate = 48000;
    if (oversample_factor < 1) oversample_factor = 1;
    if (mode != mode_prev) {
        reset();
    }
    //oversample_factor = 2; //(int)pow(2.0f, oversample_test);  // !!! remove after testing
    in_samples->pushSample(input_in);
    oversampler->upsample(in_samples, up_samples, oversample_factor);
    //resampler->ccrma(in_samples, up_samples, oversample_factor);
    while (up_samples->offset() > 0) {
        float4x32 input_up = up_samples->popSample();
        float4x32 output_up = {0.0, 0.0, 0.0, 0.0};
        if (mode == FILTER1_TYPE_DUAL_RESONATOR_1) {
            const float4x32 scale = {0.8f, 0.8f, 0.0, 0.0};
            output_up = scale*(resonator_1->tick(oversample_factor*system_sample_rate, res, 0.707106781186547f*freq, input_up) + resonator_2->tick(oversample_factor*system_sample_rate, res, 1.414213562373095f*freq, input_up));
        }
        else if (mode == FILTER1_TYPE_DUAL_RESONATOR_2) {
            const float4x32 scale = {0.8f, 0.8f, 0.0, 0.0};
            output_up = scale*(resonator_1->tick(oversample_factor*system_sample_rate, res, 0.5f*freq, input_up) + resonator_2->tick(oversample_factor*system_sample_rate, res, 2.0f*freq, input_up));
        }
        else if (mode == FILTER1_TYPE_DUAL_RESONATOR_3) {
            const float4x32 scale = {0.8f, 0.8f, 0.0, 0.0};
            if (freq != freq_prev || res != res_prev) {
                dual_reso_freq1 = fastpow2(1.0f - 2.0f*res)*freq;
                dual_reso_freq2 = fastpow2(1.0f + 2.0f*res)*freq;
            }
            output_up = scale*(resonator_1->tick(oversample_factor*system_sample_rate, 0.95f, dual_reso_freq1, input_up) + resonator_2->tick(oversample_factor*system_sample_rate, 0.95f, dual_reso_freq2, input_up));
        }
        else if (mode == FILTER1_TYPE_COMB_PLUS) {
            int combSr = oversample_factor*system_sample_rate;
            freq = xfxCutoffHz(freq < 22.f ? 22.f : freq, (float)combSr);
            fb_comb_plus->g = 0.25f + 0.7f*res;
            fb_comb_plus->M = combSr/freq;
            output_up = fb_comb_plus->tick(input_up);
        }
        else if (mode == FILTER1_TYPE_COMB_MINUS) {
            int combSr = oversample_factor*system_sample_rate;
            freq = xfxCutoffHz(freq < 22.f ? 22.f : freq, (float)combSr);
            fb_comb_minus->g = 0.25f + 0.7f*res;
            fb_comb_minus->M = combSr/freq;
            output_up = fb_comb_minus->tick(input_up);
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_6 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_12 || mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_24) {
            output_up = pirkle_sv_tick_simd(oversample_factor*system_sample_rate, freq, res, mode, input_up);
        }
        else if (mode == FILTER1_TYPE_SALLEN_KEY_LOWPASS_12) {
            output_up = pirkle_sk_lp_tick_simd(oversample_factor*system_sample_rate, freq, res, mode, input_up);
        }
        else if (mode == FILTER1_TYPE_SALLEN_KEY_HIGHPASS_6) {
            output_up = pirkle_sk_hp_tick_simd(oversample_factor*system_sample_rate, freq, res, mode, input_up);
        }
        else if (mode == FILTER1_TYPE_AM) {
            output_up = amplitude_modulation(oversample_factor*system_sample_rate, freq, res, input_up);
        }
        /*
        else if (mode == FILTER1_TYPE_VIKING_24) {
            output_up = viking_moog_tick_simd(oversample_factor*system_sample_rate, freq, res, mode, input_up);
        }
        else if (mode == FILTER1_TYPE_SPECIAL_24) {
            output_up = viking_moog_centered_tick_simd(oversample_factor*system_sample_rate, freq, res, mode, input_up);
        }
        */
        else {
            output_up = pirkle_f16_tick_simd(oversample_factor*system_sample_rate, oversample_factor>=4, freq, res, mode, input_up);
        }
        filt_samples->pushSample(output_up);
    }
    oversampler->downsample(filt_samples, out_samples, oversample_factor);
    //resampler->ccrma(filt_samples, out_samples, 1.0f/oversample_factor);
    float4x32 output = out_samples->popSample();
	system_sample_rate_prev = oversample_factor*system_sample_rate;
	freq_prev = freq;
	res_prev = res;
    mode_prev = mode;
	return output;
}

inline float4x32 vcf_t::amplitude_modulation(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    TJBox_Float32 amplitude = 1.0f - res + res*sin_lookup(sin_x);
    sin_x += freq/system_sample_rate;
    sin_x -= (int)sin_x;
    float4x32 amplitude_vec = {amplitude, amplitude, 0.0, 0.0};
    return amplitude_vec*input;
}

inline float4x32 vcf_t::viking_moog_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (res != res_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        k = 3.9f*res;
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        k_vec = k_vec_tmp;
    }
    
    if (freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        g = 1.0f - exp(-2.0f*PI*freq/(1*system_sample_rate));
        float4x32 g_vec_tmp = {g, g, 0.0, 0.0};
        g_vec = g_vec_tmp;
    }
    
    float4x32 final_output = {0.0, 0.0, 0.0, 0.0};
    
    float4x32 x = input - k_vec*half*(y_d + y_d_prev);
    float4x32 tanh_x = zeros;
    tanh_x[0] = 4.0f*tanh_lookup(0.25f*x[0]);
    tanh_x[1] = 4.0f*tanh_lookup(0.25f*x[1]);
    y_a += g_vec*(tanh_x - tanh_y_a);
    tanh_y_a[0] = 4.0f*tanh_lookup(0.25f*y_a[0]);
    tanh_y_a[1] = 4.0f*tanh_lookup(0.25f*y_a[1]);
    y_b += g_vec*(tanh_y_a - tanh_y_b);
    tanh_y_b[0] = 4.0f*tanh_lookup(0.25f*y_b[0]);
    tanh_y_b[1] = 4.0f*tanh_lookup(0.25f*y_b[1]);
    y_c += g_vec*(tanh_y_b - tanh_y_c);
    tanh_y_c[0] = 4.0f*tanh_lookup(0.25f*y_c[0]);
    tanh_y_c[1] = 4.0f*tanh_lookup(0.25f*y_c[1]);
    y_d_prev = y_d;
    y_d += g_vec*(tanh_y_c - tanh_y_d);
    tanh_y_d[0] = 4.0f*tanh_lookup(0.25f*y_d[0]);
    tanh_y_d[1] = 4.0f*tanh_lookup(0.25f*y_d[1]);
    
    float4x32 scale = {1.0f, 1.0f, 1.0f, 1.0f};
    scale += k_vec*comp_vec;
    
    final_output = scale*y_d;
    
    return final_output;
}

inline float4x32 vcf_t::viking_moog_centered_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (res != res_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        k = 3.9f*res;
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        k_vec = k_vec_tmp;
    }
    
    if (freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T;
        float4x32 g_vec_tmp = {g, g, 0.0, 0.0};
        g_vec = g_vec_tmp;
    }
    
    float4x32 final_output = {0.0, 0.0, 0.0, 0.0};
    
    float4x32 error = {1.0f, 1.0f, 0.0, 0.0};
    while (1) {
        float4x32 x = input - k_vec*half*(y_d + y_d_prev);
        float4x32 tanh_x_centered = tanh(x);
        float4x32 tanh_y_a_centered = tanh(half*(y_a + y_a_prev));
        float4x32 tanh_y_b_centered = tanh(half*(y_b + y_b_prev));
        float4x32 tanh_y_c_centered = tanh(half*(y_c + y_c_prev));
        float4x32 tanh_y_d_centered = tanh(half*(y_d + y_d_prev));
                                           
        error = pow(-y_a+y_a_prev+g_vec*(tanh_x_centered-tanh_y_a_centered),2.0)+pow(-y_b+y_b_prev+g_vec*(tanh_y_a_centered-tanh_y_b_centered),2.0)+pow(-y_c+y_c_prev+g_vec*(tanh_y_b_centered-tanh_y_c_centered),2.0)+pow(-y_d+y_d_prev+g_vec*(tanh_y_c_centered-tanh_y_d_centered),2.0);
                                           
        if (error[0] < 1e-10 && error[1] < 1e-10) {
            break;
        }

        float4x32 step_a = ((y_a*-twos+y_a_prev*twos+g_vec*(tanh_x_centered-tanh_y_a_centered)*twos)*(pow(-y_a+y_a_prev+g_vec*(tanh_x_centered-tanh_y_a_centered),2.0)+pow(-y_b+y_b_prev+g_vec*(tanh_y_a_centered-tanh_y_b_centered),2.0)+pow(-y_c+y_c_prev+g_vec*(tanh_y_b_centered-tanh_y_c_centered),2.0)+pow(-y_d+y_d_prev+g_vec*(tanh_y_c_centered-tanh_y_d_centered),2.0)))/(pow(y_a*-twos+y_a_prev*twos+g_vec*(tanh_x_centered-tanh_y_a_centered)*twos,2.0)+pow(y_b*-twos+y_b_prev*twos+g_vec*(tanh_y_a_centered-tanh_y_b_centered)*twos,2.0)+pow(y_c*-twos+y_c_prev*twos+g_vec*(tanh_y_b_centered-tanh_y_c_centered)*twos,2.0)+pow(y_d*-twos+y_d_prev*twos+g_vec*(tanh_y_c_centered-tanh_y_d_centered)*twos,2.0));
        float4x32 step_b = ((y_b*-twos+y_b_prev*twos+g_vec*(tanh_y_a_centered-tanh_y_b_centered)*twos)*(pow(-y_a+y_a_prev+g_vec*(tanh_x_centered-tanh_y_a_centered),2.0)+pow(-y_b+y_b_prev+g_vec*(tanh_y_a_centered-tanh_y_b_centered),2.0)+pow(-y_c+y_c_prev+g_vec*(tanh_y_b_centered-tanh_y_c_centered),2.0)+pow(-y_d+y_d_prev+g_vec*(tanh_y_c_centered-tanh_y_d_centered),2.0)))/(pow(y_a*-twos+y_a_prev*twos+g_vec*(tanh_x_centered-tanh_y_a_centered)*twos,2.0)+pow(y_b*-twos+y_b_prev*twos+g_vec*(tanh_y_a_centered-tanh_y_b_centered)*twos,2.0)+pow(y_c*-twos+y_c_prev*twos+g_vec*(tanh_y_b_centered-tanh_y_c_centered)*twos,2.0)+pow(y_d*-twos+y_d_prev*twos+g_vec*(tanh_y_c_centered-tanh_y_d_centered)*twos,2.0));
        float4x32 step_c = ((y_c*-twos+y_c_prev*twos+g_vec*(tanh_y_b_centered-tanh_y_c_centered)*twos)*(pow(-y_a+y_a_prev+g_vec*(tanh_x_centered-tanh_y_a_centered),2.0)+pow(-y_b+y_b_prev+g_vec*(tanh_y_a_centered-tanh_y_b_centered),2.0)+pow(-y_c+y_c_prev+g_vec*(tanh_y_b_centered-tanh_y_c_centered),2.0)+pow(-y_d+y_d_prev+g_vec*(tanh_y_c_centered-tanh_y_d_centered),2.0)))/(pow(y_a*-twos+y_a_prev*twos+g_vec*(tanh_x_centered-tanh_y_a_centered)*twos,2.0)+pow(y_b*-twos+y_b_prev*twos+g_vec*(tanh_y_a_centered-tanh_y_b_centered)*twos,2.0)+pow(y_c*-twos+y_c_prev*twos+g_vec*(tanh_y_b_centered-tanh_y_c_centered)*twos,2.0)+pow(y_d*-twos+y_d_prev*twos+g_vec*(tanh_y_c_centered-tanh_y_d_centered)*twos,2.0));
        float4x32 step_d = ((y_d*-twos+y_d_prev*twos+g_vec*(tanh_y_c_centered-tanh_y_d_centered)*twos)*(pow(-y_a+y_a_prev+g_vec*(tanh_x_centered-tanh_y_a_centered),2.0)+pow(-y_b+y_b_prev+g_vec*(tanh_y_a_centered-tanh_y_b_centered),2.0)+pow(-y_c+y_c_prev+g_vec*(tanh_y_b_centered-tanh_y_c_centered),2.0)+pow(-y_d+y_d_prev+g_vec*(tanh_y_c_centered-tanh_y_d_centered),2.0)))/(pow(y_a*-twos+y_a_prev*twos+g_vec*(tanh_x_centered-tanh_y_a_centered)*twos,2.0)+pow(y_b*-twos+y_b_prev*twos+g_vec*(tanh_y_a_centered-tanh_y_b_centered)*twos,2.0)+pow(y_c*-twos+y_c_prev*twos+g_vec*(tanh_y_b_centered-tanh_y_c_centered)*twos,2.0)+pow(y_d*-twos+y_d_prev*twos+g_vec*(tanh_y_c_centered-tanh_y_d_centered)*twos,2.0));
            
        y_a += step_a;
        y_b += step_b;
        y_c += step_c;
        y_d += step_d;
    }
    
    float4x32 y_a_next = twos*y_a - y_a_prev;
    float4x32 y_b_next = twos*y_b - y_b_prev;
    float4x32 y_c_next = twos*y_c - y_c_prev;
    float4x32 y_d_next = twos*y_d - y_d_prev;
    
    y_a_prev = y_a;
    y_b_prev = y_b;
    y_c_prev = y_c;
    y_d_prev = y_d;
    
    y_a = y_a_next;
    y_b = y_b_next;
    y_c = y_c_next;
    y_d = y_d_next;
    
    float4x32 scale = {1.0f, 1.0f, 1.0f, 1.0f};
    scale += k_vec*comp_vec;
    
    final_output = scale*y_d;
    
    return final_output;
}

// ccrma.stanford.edu/~jos/fp/Peaking_Equalizers.html
float4x32 vcf_t::peaking(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (freq != freq_prev || res != res_prev || system_sample_rate != system_sample_rate_prev) {
        TJBox_Float32 gain = powf(10.0f, (8 + 24*res)/20.0f);
        TJBox_Float32 bw = freq/(1e-3f + 0.5f*res*res);
        TJBox_Float32 c = tan_lookup(PI/2 - PI*freq/system_sample_rate);
        TJBox_Float32 cs = c*c;
        TJBox_Float32 csp1 = cs+1;
        TJBox_Float32 Bc = (bw/(float)system_sample_rate)*c;
        TJBox_Float32 gBc = gain*Bc;
        TJBox_Float32 nrm = 1/(csp1 + Bc);
        TJBox_Float32 peaking_b0 =  (csp1 + gBc)*nrm;
        TJBox_Float32 peaking_b1 =  2*(1 - cs)*nrm;
        TJBox_Float32 peaking_b2 =  (csp1 - gBc)*nrm;
        TJBox_Float32 peaking_a1 =  peaking_b1;
        TJBox_Float32 peaking_a2 =  (csp1 - Bc)*nrm;
        
        float4x32 peaking_b0_tmp = {peaking_b0, peaking_b0, 0.0, 0.0};
        float4x32 peaking_b1_tmp = {peaking_b1, peaking_b1, 0.0, 0.0};
        float4x32 peaking_b2_tmp = {peaking_b2, peaking_b2, 0.0, 0.0};
        float4x32 peaking_a1_tmp = {peaking_a1, peaking_a1, 0.0, 0.0};
        float4x32 peaking_a2_tmp = {peaking_a2, peaking_a2, 0.0, 0.0};
        
        peaking_b0_vec = peaking_b0_tmp;
        peaking_b1_vec = peaking_b1_tmp;
        peaking_b2_vec = peaking_b2_tmp;
        peaking_a1_vec = peaking_a1_tmp;
        peaking_a2_vec = peaking_a2_tmp;
    }
    
    float4x32 v = input - peaking_a1_vec*v_prev - peaking_a2_vec*v_prev_prev;
    float4x32 final_output = peaking_b0_vec*v + peaking_b1_vec*v_prev + peaking_b2_vec*v_prev_prev;
    
    v_prev_prev = v_prev;
    v_prev = v;
    
    TJBox_Float32 gain = 0.3981f; //powf(10.0f, -8/20.0f);
    float4x32 gain_vec = {gain, gain, 0.0, 0.0};
    final_output *= gain_vec;
    
    return final_output;
}

inline float4x32 vcf_t::pirkle_sk_lp_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (res != res_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        k = 0.01f + 2.02f*powf(res, 0.3f);
        mult_0 = 1.8f*res;
        
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        k_vec = k_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    if (res != res_prev || freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T/2;
        TJBox_Float32 one_over_1_plus_g = 1.0f/(1.0f + g);
        alpha = g*one_over_1_plus_g;
        TJBox_Float32 alpha_2 = alpha*alpha;
        
        TJBox_Float32 alpha_0 = 1.0f/(1 - k*alpha + k*alpha_2);
        TJBox_Float32 beta_2 = -one_over_1_plus_g;
        TJBox_Float32 beta_3 = (k - k*alpha)*one_over_1_plus_g;
        
        float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
        float4x32 alpha_0_vec_tmp = {alpha_0, alpha_0, 0.0, 0.0};
        float4x32 beta_2_vec_tmp = {beta_2, beta_2, 0.0, 0.0};
        float4x32 beta_3_vec_tmp = {beta_3, beta_3, 0.0, 0.0};
        
        alpha_vec = alpha_vec_tmp;
        alpha_0_vec = alpha_0_vec_tmp;
        beta_2_vec = beta_2_vec_tmp;
        beta_3_vec = beta_3_vec_tmp;
    }
    
    float4x32 final_output = {0.0, 0.0, 0.0, 0.0};

    float4x32 x = input;
    float4x32 y1 = lp_pole_simd_1->tick(alpha_vec, x);
    float4x32 u = alpha_0_vec*(y1 + beta_2_vec*hp_pole_simd_1->s_n + beta_3_vec*lp_pole_simd_2->s_n);
    u[0] = tanh_lookup(u[0]);
    u[1] = tanh_lookup(u[1]);
    float4x32 y3 = lp_pole_simd_2->tick(alpha_vec, u);
    float4x32 y = k_vec*y3;
    hp_pole_simd_1->tick(alpha_vec, y);
    final_output = y/(k_vec + mult_0_vec);

    return final_output;
}

inline float4x32 vcf_t::pirkle_sk_hp_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (res != res_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        k = 0.01f + 2.02f*sqrt(res);
        mult_0 = 1.8f*res;
        
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        k_vec = k_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    if (res != res_prev || freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T/2;
        TJBox_Float32 one_over_1_plus_g = 1.0f/(1.0f + g);
        alpha = g*one_over_1_plus_g;
        TJBox_Float32 alpha_2 = alpha*alpha;
        
        TJBox_Float32 alpha_0 = 1.0f/(1 - k*alpha + k*alpha_2);
        TJBox_Float32 beta_2 = -alpha*one_over_1_plus_g;
        TJBox_Float32 beta_3 = one_over_1_plus_g;
        
        float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
        float4x32 alpha_0_vec_tmp = {alpha_0, alpha_0, 0.0, 0.0};
        float4x32 beta_2_vec_tmp = {beta_2, beta_2, 0.0, 0.0};
        float4x32 beta_3_vec_tmp = {beta_3, beta_3, 0.0, 0.0};
        
        alpha_vec = alpha_vec_tmp;
        alpha_0_vec = alpha_0_vec_tmp;
        beta_2_vec = beta_2_vec_tmp;
        beta_3_vec = beta_3_vec_tmp;
    }
    
    float4x32 final_output;
    
    float4x32 x = input;
    float4x32 y1 = hp_pole_simd_1->tick(alpha_vec, x);
    float4x32 u = alpha_0_vec*(y1 + beta_3_vec*lp_pole_simd_1->s_n + beta_2_vec*hp_pole_simd_2->s_n);
    u[0] = 1.0f*tanh_lookup(u[0]);
    u[1] = 1.0f*tanh_lookup(u[1]);
    float4x32 y = k_vec*u;
    float4x32 y2 = hp_pole_simd_2->tick(alpha_vec, y);
    lp_pole_simd_1->tick(alpha_vec, y2);
    
    final_output = y/(k_vec + mult_0_vec);
    
    return final_output;
}

inline float4x32 vcf_t::pirkle_sv_tick_simd(int system_sample_rate, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (res != res_prev || freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T/2;
        alpha = g;
        
        TJBox_Float32 Q_mult = 60.0f;
        TJBox_Float32 mult_0_comp = 1.0f;
        if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12) {
            Q_mult = 18.0f;
        }
        if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_24) {
            mult_0_comp = 1.0f;
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12) {
            mult_0_comp = 2.0f;
        }
        
        TJBox_Float32 Q = 0.5f + Q_mult*powf(res, 5);
        TJBox_Float32 R = 1.0f/(2*Q);
        TJBox_Float32 rho = 2*R + g;
        TJBox_Float32 alpha_0 = 1.0f/(1 + 2*R*g + g*g);
        mult_0 = 1.0f + 0.75f*mult_0_comp*res;
        
        float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
        float4x32 alpha_0_vec_tmp = {alpha_0, alpha_0, 0.0, 0.0};
        float4x32 rho_vec_tmp = {rho, rho, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        alpha_vec = alpha_vec_tmp;
        alpha_0_vec = alpha_0_vec_tmp;
        rho_vec = rho_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    float4x32 final_output;
    
    {
        float4x32 x = input;
        float4x32 yhp = alpha_0_vec*(x - rho_vec*sv_pole_simd_1->s_n - sv_pole_simd_2->s_n);
        float4x32 ybp = sv_pole_simd_1->tick_sat(alpha_vec, yhp);
        float4x32 ylp = sv_pole_simd_2->tick(alpha_vec, ybp);
        if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24) {
            final_output = ylp;
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_6 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12) {
            const float4x32 scale = {2.0f, 2.0f, 0, 0};
            final_output = scale*ybp;
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_12 || mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_24) {
            final_output = ylp - yhp;
        }
        else {
            final_output = yhp;
        }
        final_output /= mult_0_vec;
    }
    
    if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_HIGHPASS_24 || mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_24) {
        float4x32 x = final_output;
        float4x32 yhp = alpha_0_vec*(x - rho_vec*sv_pole_simd_3->s_n - sv_pole_simd_4->s_n);
        float4x32 ybp = sv_pole_simd_3->tick_sat(alpha_vec, yhp);
        float4x32 ylp = sv_pole_simd_4->tick(alpha_vec, ybp);
        if (mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_12 || mode == FILTER1_TYPE_STATE_VARIABLE_LOWPASS_24) {
            final_output = ylp;
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_6 || mode == FILTER1_TYPE_STATE_VARIABLE_BANDPASS_12) {
            const float4x32 scale = {2.0f, 2.0f, 0, 0};
            final_output = scale*ybp;
        }
        else if (mode == FILTER1_TYPE_STATE_VARIABLE_PEAK_24) {
            final_output = ylp - yhp;
        }
        else {
            final_output = yhp;
        }
        final_output /= mult_0_vec;
    }
    
    return final_output;
}

float4x32 vcf_t::lp_1(int system_sample_rate, TJBox_Float32 freq, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (freq != lp_1_freq_prev || system_sample_rate != lp_1_system_sample_rate_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T/2;
        TJBox_Float32 one_over_1_plus_g = 1.0f/(1.0f + g);
        alpha = g*one_over_1_plus_g;
        TJBox_Float32 alpha_2 = alpha*alpha;
        TJBox_Float32 alpha_3 = alpha_2*alpha;
        alpha_4 = alpha_3*alpha;
        mult_4 = one_over_1_plus_g;
        mult_3 = alpha*one_over_1_plus_g;
        mult_2 = alpha_2*one_over_1_plus_g;
        mult_1 = alpha_3*one_over_1_plus_g;
        mult_0 = 1.0f/(1 + k*alpha_4);
        
        float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
        float4x32 mult_4_vec_tmp = {mult_4, mult_4, 0.0, 0.0};
        float4x32 mult_3_vec_tmp = {mult_3, mult_3, 0.0, 0.0};
        float4x32 mult_2_vec_tmp = {mult_2, mult_2, 0.0, 0.0};
        float4x32 mult_1_vec_tmp = {mult_1, mult_1, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        alpha_vec = alpha_vec_tmp;
        mult_4_vec = mult_4_vec_tmp;
        mult_3_vec = mult_3_vec_tmp;
        mult_2_vec = mult_2_vec_tmp;
        mult_1_vec = mult_1_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }

    TJBox_Float32 res = 0.0;
    if (res != lp_1_res_prev || system_sample_rate != lp_1_system_sample_rate_prev) {
        k = 0.0;
        mult_0 = 1.0f;
        
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        k_vec = k_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    float4x32 final_output;
    
    float4x32 in_sample;
    float4x32 x;
    in_sample = input;
    float4x32 sum_l = mult_1_vec*lp_pole_simd_1->s_n + mult_2_vec*lp_pole_simd_2->s_n + mult_3_vec*lp_pole_simd_3->s_n + mult_4_vec*lp_pole_simd_4->s_n;
    float4x32 u_n = (in_sample - k_vec*sum_l)*mult_0_vec;
    x = u_n;
    float4x32 lp1 = lp_pole_simd_1->tick(alpha_vec, x);

    final_output = lp1;

	lp_1_freq_prev = freq;
	lp_1_res_prev = res;
	lp_1_system_sample_rate_prev = system_sample_rate;
    
    return final_output;
}

float4x32 vcf_t::hp_1(int system_sample_rate, TJBox_Float32 freq, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (freq != hp_1_freq_prev || system_sample_rate != hp_1_system_sample_rate_prev) {
        TJBox_Float32 omega_d = 2*PI*freq;
        TJBox_Float32 T = 1.0f/(1*system_sample_rate);
        TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
        g = omega_a*T/2;
        TJBox_Float32 one_over_1_plus_g = 1.0f/(1.0f + g);
        alpha = g*one_over_1_plus_g;
        TJBox_Float32 alpha_2 = alpha*alpha;
        TJBox_Float32 alpha_3 = alpha_2*alpha;
        alpha_4 = alpha_3*alpha;
        mult_4 = one_over_1_plus_g;
        mult_3 = alpha*one_over_1_plus_g;
        mult_2 = alpha_2*one_over_1_plus_g;
        mult_1 = alpha_3*one_over_1_plus_g;
        mult_0 = 1.0f/(1 + k*alpha_4);
        
        float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
        float4x32 mult_4_vec_tmp = {mult_4, mult_4, 0.0, 0.0};
        float4x32 mult_3_vec_tmp = {mult_3, mult_3, 0.0, 0.0};
        float4x32 mult_2_vec_tmp = {mult_2, mult_2, 0.0, 0.0};
        float4x32 mult_1_vec_tmp = {mult_1, mult_1, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        alpha_vec = alpha_vec_tmp;
        mult_4_vec = mult_4_vec_tmp;
        mult_3_vec = mult_3_vec_tmp;
        mult_2_vec = mult_2_vec_tmp;
        mult_1_vec = mult_1_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    TJBox_Float32 res = 0.0;
    if (res != hp_1_res_prev || system_sample_rate != hp_1_system_sample_rate_prev) {
        k = 0.0;
        mult_0 = 1.0f;
        
        float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
        float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};
        
        k_vec = k_vec_tmp;
        mult_0_vec = mult_0_vec_tmp;
    }
    
    float4x32 final_output;
    
    float4x32 in_sample;
    float4x32 x;
    in_sample = input;
    float4x32 sum_l = mult_1_vec*lp_pole_simd_1->s_n + mult_2_vec*lp_pole_simd_2->s_n + mult_3_vec*lp_pole_simd_3->s_n + mult_4_vec*lp_pole_simd_4->s_n;
    float4x32 u_n = (in_sample - k_vec*sum_l)*mult_0_vec;
    x = u_n;
    float4x32 lp1 = lp_pole_simd_1->tick(alpha_vec, x);
    
    final_output = x - lp1;

	hp_1_freq_prev = freq;
	hp_1_res_prev = res;
	hp_1_system_sample_rate_prev = system_sample_rate;
    
    return final_output;
}


inline float4x32 vcf_t::pirkle_f16_tick_simd(int system_sample_rate, bool high_quality, TJBox_Float32 freq, TJBox_Float32 res, int mode, float4x32 input) {
    clampVcf(system_sample_rate, freq);
    if (freq != freq_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
		TJBox_Float32 omega_d = 2*PI*freq;
		TJBox_Float32 T = 1.0f/(1*system_sample_rate);
		TJBox_Float32 omega_a = (2.0f/T)*tan_lookup(omega_d*T/2.0f);
		g = omega_a*T/2;
		TJBox_Float32 one_over_1_plus_g = 1.0f/(1.0f + g);
		alpha = g*one_over_1_plus_g;
		TJBox_Float32 alpha_2 = alpha*alpha;
		TJBox_Float32 alpha_3 = alpha_2*alpha;
		alpha_4 = alpha_3*alpha;
		mult_4 = one_over_1_plus_g;
		mult_3 = alpha*one_over_1_plus_g;
		mult_2 = alpha_2*one_over_1_plus_g;
		mult_1 = alpha_3*one_over_1_plus_g;
		mult_0 = 1.0f/(1 + k*alpha_4);

		float4x32 alpha_vec_tmp = {alpha, alpha, 0.0, 0.0};
		float4x32 mult_4_vec_tmp = {mult_4, mult_4, 0.0, 0.0};
		float4x32 mult_3_vec_tmp = {mult_3, mult_3, 0.0, 0.0};
		float4x32 mult_2_vec_tmp = {mult_2, mult_2, 0.0, 0.0};
		float4x32 mult_1_vec_tmp = {mult_1, mult_1, 0.0, 0.0};
		float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};

		alpha_vec = alpha_vec_tmp;
		mult_4_vec = mult_4_vec_tmp;
		mult_3_vec = mult_3_vec_tmp;
		mult_2_vec = mult_2_vec_tmp;
		mult_1_vec = mult_1_vec_tmp;
		mult_0_vec = mult_0_vec_tmp;
	}

	if (res != res_prev || system_sample_rate != system_sample_rate_prev || mode != mode_prev) {
		k = 3.82f*res;
        if (high_quality) {
            k *= 1.02f;
        }
		mult_0 = 1.0f/(1 + k*alpha_4);

		float4x32 k_vec_tmp = {k, k, 0.0, 0.0};
		float4x32 mult_0_vec_tmp = {mult_0, mult_0, 0.0, 0.0};

		k_vec = k_vec_tmp;
		mult_0_vec = mult_0_vec_tmp;
	}

	float4x32 final_output;

	float4x32 in_sample;
	float4x32 x;
    in_sample = input;
    float4x32 sum_l = mult_1_vec*lp_pole_simd_1->s_n + mult_2_vec*lp_pole_simd_2->s_n + mult_3_vec*lp_pole_simd_3->s_n + mult_4_vec*lp_pole_simd_4->s_n;
    float4x32 u_n = (in_sample - k_vec*sum_l)*mult_0_vec;
    x[0] = 2.5f*tanh_lookup(0.4f*u_n[0]);
    x[1] = 2.5f*tanh_lookup(0.4f*u_n[1]);
    float4x32 lp1;
    float4x32 lp2;
    float4x32 lp3;
    float4x32 lp4;
    if (high_quality) {
        lp1 = lp_pole_simd_1->tick(alpha_vec, x);
        lp1[0] = 2.5f*tanh_lookup(0.4f*lp1[0]);
        lp1[1] = 2.5f*tanh_lookup(0.4f*lp1[1]);
        lp2 = lp_pole_simd_2->tick(alpha_vec, lp1);
        lp2[0] = 2.5f*tanh_lookup(0.4f*lp2[0]);
        lp2[1] = 2.5f*tanh_lookup(0.4f*lp2[1]);
        lp3 = lp_pole_simd_3->tick(alpha_vec, lp2);
        lp3[0] = 2.5f*tanh_lookup(0.4f*lp3[0]);
        lp3[1] = 2.5f*tanh_lookup(0.4f*lp3[1]);
        lp4 = lp_pole_simd_4->tick(alpha_vec, lp3);
    }
    else {
        lp1 = lp_pole_simd_1->tick(alpha_vec, x);
        lp2 = lp_pole_simd_2->tick(alpha_vec, lp1);
        lp3 = lp_pole_simd_3->tick(alpha_vec, lp2);
        lp4 = lp_pole_simd_4->tick(alpha_vec, lp3);
    }

    float4x32 scale = {1.0f, 1.0f, 1.0f, 1.0f};
	switch (mode) {
        case FILTER1_TYPE_LADDER_LOWPASS_6:
			final_output = lp1;
            scale += k_vec*comp_vec;
			break;
		case FILTER1_TYPE_LADDER_LOWPASS_12:
			final_output = lp2;
            scale += k_vec*comp_vec;
			break;
		case FILTER1_TYPE_LADDER_LOWPASS_18:
			final_output = lp3;
            scale += k_vec*comp_vec;
			break;
		case FILTER1_TYPE_LADDER_LOWPASS_24:
			final_output = lp4;
            scale += k_vec*comp_vec;
			break;
        case FILTER1_TYPE_LADDER_HIGHPASS_6:
			final_output = x - lp1;
			break;
		case FILTER1_TYPE_LADDER_HIGHPASS_12:
			{
				float4x32 two = {2, 2, 2, 2};
				final_output = x - two*lp1 + lp2;
				break;
			}
		case FILTER1_TYPE_LADDER_HIGHPASS_18:
			{
				float4x32 three = {3, 3, 3, 3};
				final_output = x - three*lp1 + three*lp2 - lp3;
				break;
			}
		case FILTER1_TYPE_LADDER_HIGHPASS_24:
			{
				float4x32 four = {4, 4, 4, 4};
				float4x32 six = {6, 6, 6, 6};
                final_output = x - four*lp1 + six*lp2 - four*lp3 + lp4;
				break;
			}
		case FILTER1_TYPE_LADDER_BANDPASS_6:
			{
				float4x32 two = {2, 2, 2, 2};
				final_output = two*lp1 - two*lp2;
				break;
			}
		case FILTER1_TYPE_LADDER_BANDPASS_12:
			{
				float4x32 four = {4, 4, 4, 4};
				float4x32 eight = {8, 8, 8, 8};
				final_output = four*lp2 - eight*lp3 + four*lp4;
				break;
			}
		case FILTER1_TYPE_LADDER_NOTCH:
			{
				float4x32 two = {2, 2, 2, 2};
				final_output = x - two*lp1 + two*lp2;
				break;
			}
		case FILTER1_TYPE_LADDER_PHASE:
			{
				float4x32 three = {3, 3, 3, 3};
				float4x32 four = {4, 4, 4, 4};
				float4x32 six = {6, 6, 6, 6};
				final_output = x - three*lp1 + six*lp2 - four*lp3;
				break;
			}
		case FILTER1_TYPE_LADDER_HIGHPASS_12_LOWPASS_6:
			{
				float4x32 two = {2, 2, 2, 2};
				float4x32 div = {0.384900179457943f, 0.384900179457943f, 0.0, 0.0};
				final_output = (lp1 - two*lp2 + lp3)/div;
				break;
			}
		case FILTER1_TYPE_LADDER_HIGHPASS_18_LOWPASS_6:
			{
				float4x32 three = {3, 3, 3, 3};
				float4x32 div = {0.3247595264189695f, 0.3247595264189695f, 0.0, 0.0};
				final_output = (lp1 - three*lp2 + three*lp3 - lp4)/div;
				break;
			}
		case FILTER1_TYPE_LADDER_NOTCH_LOWPASS_6:
			{
				float4x32 two = {2, 2, 2, 2};
				final_output = lp1 - two*lp2 + two*lp3;
				break;
			}
		case FILTER1_TYPE_LADDER_PHASE_LOWPASS_6:
			{
				float4x32 three = {3, 3, 3, 3};
				float4x32 four = {4, 4, 4, 4};
				float4x32 six = {6, 6, 6, 6};
				float4x32 div = {0.880086296522053f, 0.880086296522053f, 0.0, 0.0};
				final_output = (lp1 - three*lp2 + six*lp3 - four*lp4)/div;
				break;
			}
		default:
			{
				final_output = zeros;
			}
	}

	return scale*final_output;
}

