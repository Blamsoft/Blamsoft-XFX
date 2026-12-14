#include <math.h>
#include <stdlib.h>
#include <cmath>
#include "types.h"
#include "simd.h"
#include "properties.h"
#include "dsp.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "distortion.h"
#include "sin.h"

distortion_t::distortion_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (routing) {
    }
    // Oversampling
    in_samples = new circular_buffer_t();
    up_samples = new circular_buffer_t();
    dist_samples = new circular_buffer_t();
    out_samples = new circular_buffer_t();
    oversampler = new oversample_t();
    vcf_hp_1 = new vcf_t();
    vcf_hp_2 = new vcf_t();
    vcf_lp_1 = new vcf_t();
    vcf_lp_2 = new vcf_t();
    amount_1 = 0.0;
    amount_2 = 0.0;
    dec_counter_1 = 0.0;
    dec_counter_2 = 0.0;
    dec_output_1 = zeros;
    dec_output_2 = zeros;
    fx_dist_tone_1_value_prev = -999;
    fx_dist_tone_2_value_prev = -999;
    tone_frequency_1 = 1000.f;
    tone_frequency_2 = 1000.f;
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.f;
}

distortion_t::~distortion_t() {
    delete in_samples;
    delete up_samples;
    delete dist_samples;
    delete out_samples;
    delete oversampler;
    delete vcf_hp_1;
    delete vcf_hp_2;
    delete vcf_lp_1;
    delete vcf_lp_2;
}

void distortion_t::reset(void) {
    in_samples->clear();
    up_samples->clear();
    dist_samples->clear();
    out_samples->clear();
    vcf_hp_1->reset();
    vcf_hp_2->reset();
    vcf_lp_1->reset();
    vcf_lp_2->reset();
    oversampler->reset();
    dec_counter_1 = 0.f;
    dec_counter_2 = 0.f;
    dec_output_1 = zeros;
    dec_output_2 = zeros;
    amount_1 = 0.f;
    amount_2 = 0.f;
    fx_dist_tone_1_value_prev = -999;
    fx_dist_tone_2_value_prev = -999;
    tone_frequency_1 = 1000.f;
    tone_frequency_2 = 1000.f;
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.f;
}

static float distortionFinite(float x) {
    return std::isfinite(x) ? x : 0.f;
}

float4x32 distortion_t::tick(int enable, float4x32 input) {
    float4x32 output = input;
    if (enable) {
        input[0] = distortionFinite(input[0]);
        input[1] = distortionFinite(input[1]);
        TJBox_Float32 amount_1_new = properties->fx_dist_amount_1_with_mod_filtered;
        {
            float a = xfxSmooth(100.f, (float)INTERNAL_SAMPLE_RATE);
            amount_1 = (1.f - a)*amount_1 + a*amount_1_new;
        }
        
        TJBox_Float32 amount_2_new = properties->fx_dist_amount_2_with_mod_filtered;
        {
            float a = xfxSmooth(100.f, (float)INTERNAL_SAMPLE_RATE);
            amount_2 = (1.f - a)*amount_2 + a*amount_2_new;
        }
        
        int oversample_factor = 1<<properties->distortion_oversampling;
        in_samples->pushSample(input);
        oversampler->upsample(in_samples, up_samples, oversample_factor);
        while (up_samples->offset() > 0) {
            float4x32 input_up = up_samples->popSample();
            
            // **** Stage 1 ****
            float4x32 output_up_1 = {0.0, 0.0, 0.0, 0.0};
            
            if (properties->fx_dist_balance_with_mod_filtered < 1.0f) {
            
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_SATURATE) {
                    TJBox_Float32 sat_drive = 25.0f*0.6f*amount_1;
                    float4x32 sat_drive_vec = {sat_drive, sat_drive, 0.0, 0.0};
                    TJBox_Float32 sat_undo = 0.3f*sat_drive;
                    float4x32 sat_undo_vec = {sat_undo, sat_undo, 0.0, 0.0};
                    output_up_1 = saturate((ones + sat_drive_vec)*input_up)/(ones + sat_undo_vec);
                }

                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_SOFT_CLIP) {
                    TJBox_Float32 sc_drive = 30.0f*0.6f*amount_1;
                    float4x32 sc_drive_vec = {sc_drive, sc_drive, 0.0, 0.0};
                    TJBox_Float32 sc_undo = 0.15f*sc_drive;
                    float4x32 sc_undo_vec = {sc_undo, sc_undo, 0.0, 0.0};
                    output_up_1 = soft_clip((ones + sc_drive_vec)*input_up)/(ones + sc_undo_vec);
                }
                
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_HARD_CLIP) {
                    TJBox_Float32 hc_drive = 25.0f*0.6f*amount_1;
                    float4x32 hc_drive_vec = {hc_drive, hc_drive, 0.0, 0.0};
                    TJBox_Float32 hc_undo = 0.3f*hc_drive;
                    float4x32 hc_undo_vec = {hc_undo, hc_undo, 0.0, 0.0};
                    output_up_1 = hard_clip((ones + hc_drive_vec)*input_up)/(ones + hc_undo_vec);
                }
                
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_SINE) {
                    TJBox_Float32 sine_drive = 25.0f*0.7f*amount_1;
                    float4x32 sine_drive_vec = {sine_drive, sine_drive, 0.0, 0.0};
                    TJBox_Float32 sine_undo = 0.0f*sine_drive;
                    float4x32 sine_undo_vec = {sine_undo, sine_undo, 0.0, 0.0};
                    output_up_1 = sine((ones + sine_drive_vec)*input_up)/(ones + sine_undo_vec);
                }
                
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_FOLD_BACK) {
                    TJBox_Float32 fb_drive = 25.0f*0.7f*amount_1;
                    float4x32 fb_drive_vec = {fb_drive, fb_drive, 0.0, 0.0};
                    TJBox_Float32 fb_undo = 0.3f*fb_drive;
                    float4x32 fb_undo_vec = {fb_undo, fb_undo, 0.0, 0.0};
                    output_up_1 = fold_back((ones + fb_drive_vec)*input_up)/(ones + fb_undo_vec);
                }
                
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_DECIMATE) {
                    if (amount_1 == 0.0) {
                        output_up_1 = input_up;
                    }
                    else {
                        if (dec_counter_1 >= 1.0f) {
                            dec_counter_1 -= 1.0f;
                            dec_output_1 = input_up;
                        }
                        {
                            float sr = (float)INTERNAL_SAMPLE_RATE;
                            if (!(sr > 1.f)) sr = 48000.f;
                            dec_counter_1 += (44100.0f/sr)/((1.0f + amount_1*100.f)*(float)oversample_factor);
                        }
                        output_up_1 = dec_output_1;
                    }
                    TJBox_Float32 dec_undo = 0.3f*amount_1;
                    float4x32 dec_undo_vec = {dec_undo, dec_undo, 0.0, 0.0};
                    output_up_1 /= (ones + dec_undo_vec);
                }
                
                if (properties->fx_dist_mode_1 == FX_DIST_MODE_1_QUANTIZE) {
                    TJBox_Float32 number_of_levels = fastpow2(14.0f - 11.0f*1.1f*amount_1);
                    TJBox_Float32 level_size = 2.0f/number_of_levels;
                    for (int i = 0; i < 2; i++) {
                        int my_level = my_floor((input_up[i] + 0.5*level_size)/level_size); // round
                        output_up_1[i] = my_level*level_size; // midtread
                    }
                    TJBox_Float32 quant_undo = 0.3f*amount_1;
                    float4x32 quant_undo_vec = {quant_undo, quant_undo, 0.0, 0.0};
                    output_up_1 /= (ones + quant_undo_vec);
                }
                
                if (properties->fx_dist_tone_1_with_mod_value > KNOB_AT_ZERO) {
                    if (properties->fx_dist_tone_1_with_mod_value != fx_dist_tone_1_value_prev) {
                        tone_frequency_1 = 2*powf(10, 1 + 3*0.15f*0.05f*properties->fx_dist_tone_1_with_mod_value);
                        if (tone_frequency_1 > 20e3) {
                            tone_frequency_1 = 20e3;
                        }
                        fx_dist_tone_1_value_prev = properties->fx_dist_tone_1_with_mod_value;
                    }
                    output_up_1 = vcf_hp_1->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, tone_frequency_1, output_up_1);
                    output_up_1 = vcf_lp_1->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20000, output_up_1);
                }
                else if (properties->fx_dist_tone_1_with_mod_value < -KNOB_AT_ZERO) {
                    if (properties->fx_dist_tone_1_with_mod_value != fx_dist_tone_1_value_prev) {
                        tone_frequency_1 = 2*powf(10, 1 + 3*(1.0f + 0.1f*0.05f*properties->fx_dist_tone_1_with_mod_value));
                        fx_dist_tone_1_value_prev = properties->fx_dist_tone_1_with_mod_value;
                    }
                    output_up_1 = vcf_hp_1->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20, output_up_1);
                    output_up_1 = vcf_lp_1->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, tone_frequency_1, output_up_1);
                }
                else {
                    output_up_1 = vcf_hp_1->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20, output_up_1);
                    output_up_1 = vcf_lp_1->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20000, output_up_1);
                }
                
            }
            
            // **** Stage 2 ****
            float4x32 output_up_2 = {0.0, 0.0, 0.0, 0.0};
            
            if (properties->fx_dist_balance_with_mod_filtered > 0.0f) {
            
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_SATURATE) {
                    TJBox_Float32 sat_drive = 25.0f*0.6f*amount_2;
                    float4x32 sat_drive_vec = {sat_drive, sat_drive, 0.0, 0.0};
                    TJBox_Float32 sat_undo = 0.3f*sat_drive;
                    float4x32 sat_undo_vec = {sat_undo, sat_undo, 0.0, 0.0};
                    output_up_2 = saturate((ones + sat_drive_vec)*input_up)/(ones + sat_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_SOFT_CLIP) {
                    TJBox_Float32 sc_drive = 30.0f*0.6f*amount_2;
                    float4x32 sc_drive_vec = {sc_drive, sc_drive, 0.0, 0.0};
                    TJBox_Float32 sc_undo = 0.15f*sc_drive;
                    float4x32 sc_undo_vec = {sc_undo, sc_undo, 0.0, 0.0};
                    output_up_2 = soft_clip((ones + sc_drive_vec)*input_up)/(ones + sc_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_HARD_CLIP) {
                    TJBox_Float32 hc_drive = 25.0f*0.6f*amount_2;
                    float4x32 hc_drive_vec = {hc_drive, hc_drive, 0.0, 0.0};
                    TJBox_Float32 hc_undo = 0.3f*hc_drive;
                    float4x32 hc_undo_vec = {hc_undo, hc_undo, 0.0, 0.0};
                    output_up_2 = hard_clip((ones + hc_drive_vec)*input_up)/(ones + hc_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_SINE) {
                    TJBox_Float32 sine_drive = 25.0f*0.7f*amount_2;
                    float4x32 sine_drive_vec = {sine_drive, sine_drive, 0.0, 0.0};
                    TJBox_Float32 sine_undo = 0.0f*sine_drive;
                    float4x32 sine_undo_vec = {sine_undo, sine_undo, 0.0, 0.0};
                    output_up_2 = sine((ones + sine_drive_vec)*input_up)/(ones + sine_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_FOLD_BACK) {
                    TJBox_Float32 fb_drive = 25.0f*0.7f*amount_2;
                    float4x32 fb_drive_vec = {fb_drive, fb_drive, 0.0, 0.0};
                    TJBox_Float32 fb_undo = 0.3f*fb_drive;
                    float4x32 fb_undo_vec = {fb_undo, fb_undo, 0.0, 0.0};
                    output_up_2 = fold_back((ones + fb_drive_vec)*input_up)/(ones + fb_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_DECIMATE) {
                    if (amount_2 == 0.0) {
                        output_up_2 = input_up;
                    }
                    else {
                        if (dec_counter_2 >= 1.0f) {
                            dec_counter_2 -= 1.0f;
                            dec_output_2 = input_up;
                        }
                        {
                            float sr = (float)INTERNAL_SAMPLE_RATE;
                            if (!(sr > 1.f)) sr = 48000.f;
                            dec_counter_2 += (44100.0f/sr)/((1.0f + amount_2*100.f)*(float)oversample_factor);
                        }
                        output_up_2 = dec_output_2;
                    }
                    TJBox_Float32 dec_undo = 0.3f*amount_2;
                    float4x32 dec_undo_vec = {dec_undo, dec_undo, 0.0, 0.0};
                    output_up_2 /= (ones + dec_undo_vec);
                }
                
                if (properties->fx_dist_mode_2 == FX_DIST_MODE_2_QUANTIZE) {
                    TJBox_Float32 number_of_levels = fastpow2(14.0f - 11.0f*1.1f*amount_2);
                    TJBox_Float32 level_size = 2.0f/number_of_levels;
                    for (int i = 0; i < 2; i++) {
                        int my_level = my_floor((input_up[i] + 0.5*level_size)/level_size); // round
                        output_up_2[i] = my_level*level_size; // midtread
                    }
                    TJBox_Float32 quant_undo = 0.3f*amount_2;
                    float4x32 quant_undo_vec = {quant_undo, quant_undo, 0.0, 0.0};
                    output_up_2 /= (ones + quant_undo_vec);
                }
                
                if (properties->fx_dist_tone_2_with_mod_value > KNOB_AT_ZERO) {
                    if (properties->fx_dist_tone_2_with_mod_value != fx_dist_tone_2_value_prev) {
                        tone_frequency_2 = 2*powf(10, 1 + 3*0.15f*0.05f*properties->fx_dist_tone_2_with_mod_value);
                        if (tone_frequency_2 > 20e3) {
                            tone_frequency_2 = 20e3;
                        }
                        fx_dist_tone_2_value_prev = properties->fx_dist_tone_2_with_mod_value;
                    }
                    output_up_2 = vcf_hp_2->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, tone_frequency_2, output_up_2);
                    output_up_2 = vcf_lp_2->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20000, output_up_2);
                }
                else if (properties->fx_dist_tone_2_with_mod_value < -KNOB_AT_ZERO) {
                    if (properties->fx_dist_tone_2_with_mod_value != fx_dist_tone_2_value_prev) {
                        tone_frequency_2 = 2*powf(10, 1 + 3*(1.0f + 0.1f*0.05f*properties->fx_dist_tone_2_with_mod_value));
                        fx_dist_tone_2_value_prev = properties->fx_dist_tone_2_with_mod_value;
                    }
                    output_up_2 = vcf_hp_2->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20, output_up_2);
                    output_up_2 = vcf_lp_2->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, tone_frequency_2, output_up_2);
                }
                else {
                    output_up_2 = vcf_hp_2->hp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20, output_up_2);
                    output_up_2 = vcf_lp_2->lp_1(oversample_factor*INTERNAL_SAMPLE_RATE, 20000, output_up_2);
                }
                
            }
            
            // **** Mix ****
            float4x32 bal_vec = {properties->fx_dist_balance_with_mod_filtered, properties->fx_dist_balance_with_mod_filtered, 0.0, 0.0};
            float4x32 output_up = (ones - bal_vec)*output_up_1 + bal_vec*output_up_2;
            float osr = (float)(oversample_factor * INTERNAL_SAMPLE_RATE);
            output_up[0] = dcBlock(output_up[0], dcX[0], dcY[0], osr);
            output_up[1] = dcBlock(output_up[1], dcX[1], dcY[1], osr);

            float4x32 mix_vec = {properties->fx_dist_mix_with_mod_filtered, properties->fx_dist_mix_with_mod_filtered, 0.0, 0.0};
            output_up = (ones - mix_vec)*input_up + mix_vec*output_up;
            
            dist_samples->pushSample(output_up);
        }
        oversampler->downsample(dist_samples, out_samples, oversample_factor);
        output = out_samples->popSample();
        output[0] = distortionFinite(output[0]);
        output[1] = distortionFinite(output[1]);
    }
    return output;
}

float4x32 distortion_t::saturate(float4x32 input) {
    float4x32 output = {0.0, 0.0, 0.0, 0.0};
    output[0] = tanh_lookup(input[0]);
    output[1] = tanh_lookup(input[1]);
    return output;
}

float4x32 distortion_t::soft_clip(float4x32 input) {
    float4x32 output = input;
    for (int i = 0; i < 2; i++) {
        if (output[i] > 1.0f) {
            output[i] = 2.0f/3.0f;
        }
        else if (output[i] < -1.0f) {
            output[i] = -2.0f/3.0f;
        }
        else {
            output[i] = (output[i] - output[i]*output[i]*output[i]/3.0f);
        }
    }
    return output;
}

float4x32 distortion_t::hard_clip(float4x32 input) {
    float4x32 output = input;
    for (int i = 0; i < 2; i++) {
        if (output[i] > 1.0f) {
            output[i] = 1.0f;
        }
        else if (output[i] < -1.0f) {
            output[i] = -1.0f;
        }
    }
    return output;
}

float4x32 distortion_t::sine(float4x32 input) {
    float4x32 output = input;
    for (int i = 0; i < 2; i++) {
        output[i] = sin_lookup(input[i])/(2.0f*PI);
    }
    return output;
}

/*
float4x32 distortion_t::sine_clip(float4x32 input) {
    float4x32 output = input;
    for (int i = 0; i < 2; i++) {
        if (output[i] > 1.0f) {
            output[i] = (2.0f/PI);
        }
        else if (output[i] < -1.0f) {
            output[i] = -(2.0f/PI);
        }
        else {
            output[i] = (2.0f/PI)*sinf(PI*input[1]/2.0f);
        }
    }
    return output;
}
*/

float4x32 distortion_t::fold_back(float4x32 input) {
    float4x32 output = input;
    for (int i = 0; i < 2; i++) {
        while (output[i] > 1.0f || output[i] < -1.0f) {
            if (output[i] > 1.0f) {
                output[i] = 1.0f - (output[i] - 1.0f);
            }
            if (output[i] < -1.0f) {
                output[i] = -1.0f + (-1.0f - output[i]);
            }
        }
    }
    return output;
}
