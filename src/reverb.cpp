#include <math.h>
#include <stdlib.h>
#include "types.h"
#include "properties.h"
#include "dsp.h"
#include "simd.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "sin.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "reverb.h"

reverb_t::reverb_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (routing) {
    }
    lfo_x = 0.0;
    fx_reverb_mod_amt_filtered_prev = 0.0;
    mod_amt = 0.0;
    reverb_enable_prev = false;
	zita_rev1_stereo = new mydsp();
	zita_rev1_stereo->init(INTERNAL_SAMPLE_RATE);
	reverb_mix_value_filtered = 0.0;
	reverb_mix_value_filtered_prev = 0.0;
	dry_wet = 0.0;
	voice = 0;
	update_counter = 0;
	system_sample_rate_prev = 0;
	wetLpL = wetLpR = 0.f;
	wetLpA = 0.7f;
	iir_new = iir_old = 0.f;
	reverb_time_low_value = reverb_time_mid_value = 0.f;
	reverb_damping_value = reverb_mix_value = 0.f;
}

reverb_t::~reverb_t() {
	delete zita_rev1_stereo;
}

void reverb_t::reset(void) {
	zita_rev1_stereo->init(INTERNAL_SAMPLE_RATE);
	lfo_x = 0.f;
	wetLpL = wetLpR = 0.f;
	update_counter = 0;
}

TJBox_Float32 reverb_t::tri_sample(TJBox_Float32 x_offset) {
    x_offset -= (int)x_offset;
    TJBox_Float32 output = 0.0;
    TJBox_Float32 duty = 0.5f;
    if (x_offset < 0.5*duty) {
        // going up
        TJBox_Float32 t = x_offset/(0.5f*duty);
        output = t;
    }
    else if (x_offset < 0.5) {
        // going down
        TJBox_Float32 t = (x_offset - 0.5f*duty)/(0.5f - 0.5f*duty);
        output = 1.0f - t;
    }
    else if (x_offset < 1.0f - 0.5f*duty) {
        // going down
        TJBox_Float32 t = (x_offset - 0.5f)/(1.0f - 0.5f*duty - 0.5f);
        output = -t;
    }
    else {
        // going up
        TJBox_Float32 t = (x_offset - (1.0f - 0.5f*duty))/(1.0f - (1.0f - 0.5f*duty));
        output = -1.0f + t;
    }
    return output;
}

float4x32 reverb_t::tick(int enable, float4x32 samples) {
	if ((enable && !reverb_enable_prev) || (INTERNAL_SAMPLE_RATE != system_sample_rate_prev)) {
		zita_rev1_stereo->init(INTERNAL_SAMPLE_RATE);
		wetLpL = wetLpR = 0.f;
		{
			float lpHz = xfxCutoffHz(10000.f, (float)INTERNAL_SAMPLE_RATE);
			wetLpA = 1.f - expf(-2.f * 3.14159265f * lpHz / (float)INTERNAL_SAMPLE_RATE);
		}
	}
	reverb_enable_prev = enable != 0;
	system_sample_rate_prev = INTERNAL_SAMPLE_RATE;
	if (enable) {
        if (update_counter == 0) {
            update_counter = REVERB_UPDATE_DIVIDER;
            update_counter--;
            
            // Time Low
            reverb_time_low_value = properties->fx_reverb_low_time_with_mod_value;
            //reverb_time_low_value += reverb_time_low_value*routing->destination_reverb_low_time_value(velocity, random, note_number, voice);
            if (reverb_time_low_value < 1.0f) {
                reverb_time_low_value = 1.0f;
            }
            else if (reverb_time_low_value > 32.0f) {
                reverb_time_low_value = 32.0f;
            }

            // Time Mid
            reverb_time_mid_value = properties->fx_reverb_mid_time_with_mod_value;
            //reverb_time_mid_value += reverb_time_mid_value*routing->destination_reverb_mid_time_value(velocity, random, note_number, voice);
            if (reverb_time_mid_value < 1.0f) {
                reverb_time_mid_value = 1.0f;
            }
            else if (reverb_time_mid_value > 32.0f) {
                reverb_time_mid_value = 32.0f;
            }

            // Damping
            reverb_damping_value = properties->fx_reverb_damping_with_mod_value;
            //reverb_damping_value += reverb_damping_value*routing->destination_reverb_damping_value(velocity, random, note_number, voice);
            if (reverb_damping_value < 1.5f) {
                reverb_damping_value = 1.5f;
            }
            else if (reverb_damping_value > 22.0f) {
                reverb_damping_value = 22.0f;
            }

            // Mix
            reverb_mix_value = properties->fx_reverb_mix_with_mod_filtered; // + routing->destination_reverb_mix_value(velocity, random, note_number, voice);
            if (reverb_mix_value < 0.0) {
                reverb_mix_value = 0.0;
            }
            else if (reverb_mix_value > 1.0f) {
                reverb_mix_value = 1.0f;
            }

            iir_new = xfxSmooth(100.f * (float)(properties->oversampling + 1), (float)INTERNAL_SAMPLE_RATE);
            iir_old = 1.0f - iir_new;

        }
        else {
            update_counter--;
        }
        // internal modulation
        TJBox_Float32 mod_low = 0.0;
        TJBox_Float32 mod_mid = 0.0;
        if (properties->fx_reverb_mod_amt_with_mod_filtered > 0) {
            if (properties->fx_reverb_mod_amt_with_mod_filtered != fx_reverb_mod_amt_filtered_prev) {
                mod_amt = sqrt(properties->fx_reverb_mod_amt_with_mod_filtered);
                fx_reverb_mod_amt_filtered_prev = properties->fx_reverb_mod_amt_with_mod_filtered;
            }
            lfo_x = xfxAdvancePhase(lfo_x, properties->fx_reverb_mod_rate_with_mod_value, (float)INTERNAL_SAMPLE_RATE);
            //mod_low = (0.5f + sin_lookup(0.00f + lfo_x))*mod_amt;
            //mod_mid = (0.5f + sin_lookup(0.25f + lfo_x))*mod_amt;
            mod_low = 1.3f*(0.3f + tri_sample(0.00f + lfo_x))*mod_amt;
            mod_mid = 1.3f*(0.3f + tri_sample(0.25f + lfo_x))*mod_amt;
        }
        // modulation filtering
        reverb_mix_value_filtered = iir_old*reverb_mix_value_filtered + iir_new*reverb_mix_value;
        // effect
        zita_rev1_stereo->set_del(properties->fx_reverb_delay_with_mod_value);
        zita_rev1_stereo->set_t60m(reverb_time_mid_value + reverb_time_mid_value*mod_mid);
        zita_rev1_stereo->set_t60l(reverb_time_low_value + reverb_time_low_value*mod_low);
        zita_rev1_stereo->set_xover(properties->fx_reverb_crossover_with_mod_value);
        zita_rev1_stereo->set_damp(reverb_damping_value);
        TJBox_Float32 l_in_sample = samples[0];
        TJBox_Float32 r_in_sample = samples[1];
        TJBox_Float32 *inputs[2] = {&l_in_sample, &r_in_sample}; 
        TJBox_Float32 l_out_sample;
        TJBox_Float32 r_out_sample;
        TJBox_Float32 *outputs[2] = {&l_out_sample, &r_out_sample}; 
        zita_rev1_stereo->compute(1, inputs, outputs);
        wetLpL += wetLpA * (l_out_sample - wetLpL);
        wetLpR += wetLpA * (r_out_sample - wetLpR);
        l_out_sample = wetLpL;
        r_out_sample = wetLpR;
        if (reverb_mix_value_filtered != reverb_mix_value_filtered_prev) {
            dry_wet = logf(1.0f + 1.718281828459046f*reverb_mix_value_filtered);
            //dry_wet = sqrt(properties->reverb_mix_filtered);
            reverb_mix_value_filtered_prev = reverb_mix_value_filtered;
        }
        samples[0] = dry_wet*l_out_sample + (1 - dry_wet)*samples[0];
        samples[1] = dry_wet*r_out_sample + (1 - dry_wet)*samples[1];
        samples[0] *= 1.0f + 0.75f*dry_wet;
        samples[1] *= 1.0f + 0.75f*dry_wet;

	}
    return samples;
}
