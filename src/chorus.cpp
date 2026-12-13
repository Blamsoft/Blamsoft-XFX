#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"
#include "properties.h"
#include "simd.h"
#include "circular_mono.h"
#include "circular.h"
#include "resample.h"
#include "oversample.h"
#include "chorus.h"
#include "vcf.h"
#include "dsp.h"

chorus_t::chorus_t(data_t const *const properties_init) : properties(properties_init) {
    update_counter = 0;
    silence_counter = 44100;
    chorus_enable_prev = false;
    lfo_x = 0.0;
	delay_line_l = new circular_buffer_mono_t(false);
	delay_line_r = new circular_buffer_mono_t(false);
	vcf = new vcf_t();
	velocity = 0;
	random = 0.0;
	note_number = 0;
	voice = 0;
	chorus_rate_value = 0.0;
	values = zeros;
	values_filtered = zeros;
}

chorus_t::~chorus_t() {
	delete delay_line_l;
	delete delay_line_r;
	delete vcf;
}

inline TJBox_Float32 chorus_t::triangle_sample(TJBox_Float32 x) {
	TJBox_Float32 waveform = 0.0;
	if (x < 0.25) {
		// going up
		TJBox_Float32 t = x/(0.25f);
		waveform = t;
	}
	else if (x < 0.5) {
		// going down
		TJBox_Float32 t = (x - 0.25f)/0.25f;
		waveform = 1.0f - t;
	}
	else if (x < 0.75f) {
		// going down
		TJBox_Float32 t = (x - 0.5f)/0.25f;
		waveform = -t;
	}
	else {
		TJBox_Float32 t = (x - 0.75f)/0.25f;
		// going up
		waveform = -1.0f + t;
	}
	return waveform;
}

void chorus_t::reset(void) {
	delay_line_l->clear();
	delay_line_r->clear();
}

// Dimension-D Style Chorus
// www.willpirkle.com/fx-book/project-gallery/
#define DELAY_VALUE 0
#define DEPTH_VALUE 1
#define FEEDBACK_VALUE 2
#define MIX_VALUE 3

float4x32 chorus_t::tick(int enable, float4x32 samples) {
	if (enable && !chorus_enable_prev) {
		delay_line_l->clear();
		delay_line_r->clear();
	}
	chorus_enable_prev = enable != 0;
	if (enable) {
		if (my_fabs(samples[0]) > 2e-8 || my_fabs(samples[1]) > 2e-8) {
			silence_counter = 0;
		}
		if (silence_counter < 44100) {
			if (update_counter == 0) {
				update_counter = CHORUS_UPDATE_DIVIDER;
				update_counter--;

				// Delay
                values[DELAY_VALUE] = properties->fx_chorus_delay_value;

				// Rate
				chorus_rate_value = properties->fx_chorus_rate_value;

				// Depth
				values[DEPTH_VALUE] = properties->fx_chorus_depth_filtered;

				// Feedback
				values[FEEDBACK_VALUE] = properties->fx_chorus_feedback_value;
				
				// Mix
				values[MIX_VALUE] = properties->fx_chorus_mix_filtered;
				if (values[MIX_VALUE] < 0.0) {
					values[MIX_VALUE] = 0.0;
				}
				else if (values[MIX_VALUE] > 1.0f) {
					values[MIX_VALUE] = 1.0f;
				}

				TJBox_Float32 iir_new = 0.01f;
				float4x32 iir_new_vec_tmp = {iir_new, iir_new, iir_new, iir_new};
				iir_new_vec = iir_new_vec_tmp;
				iir_old_vec = ones - iir_new_vec;
			}
			else {
				update_counter--;
			}
			// modulation filtering
			values_filtered = iir_old_vec*values_filtered + iir_new_vec*values;
			// effect
			TJBox_Float32 lfo_sample = triangle_sample(lfo_x);
			lfo_x += chorus_rate_value/INTERNAL_SAMPLE_RATE;
			lfo_x -= (int)lfo_x;
			TJBox_Float32 base_delay_samples = values_filtered[DELAY_VALUE]*0.001f*INTERNAL_SAMPLE_RATE;
			TJBox_Float32 samples_mod = 0.5f*values_filtered[DEPTH_VALUE]*lfo_sample*base_delay_samples;
			TJBox_Float32 delay_l = base_delay_samples + samples_mod;
			if (delay_l < 0.0) {
				delay_l = 0.0;
			}
			TJBox_Float32 delay_r = base_delay_samples - samples_mod;
			if (delay_r < 0.0) {
				delay_r = 0.0;
			}
			TJBox_Float32 l_delayed = delay_line_l->delayed(delay_l);
			TJBox_Float32 r_delayed = delay_line_r->delayed(delay_r);
			delay_line_l->pushSample(samples[0] + 0.01f*values_filtered[FEEDBACK_VALUE]*l_delayed);
			delay_line_r->pushSample(samples[1] + 0.01f*values_filtered[FEEDBACK_VALUE]*r_delayed);
			delay_line_l->popSample();
			delay_line_r->popSample();
            float4x32 delayed = {l_delayed, r_delayed, 0.0, 0.0};
            float4x32 delayed_neg_hp = vcf->hp_1(INTERNAL_SAMPLE_RATE, 500, -delayed);
			TJBox_Float32 l_delayed_neg_hp = delayed_neg_hp[0];
			TJBox_Float32 r_delayed_neg_hp = delayed_neg_hp[1];
			TJBox_Float32 chorus_out_l = l_delayed + 0.6f*r_delayed_neg_hp;
			TJBox_Float32 chorus_out_r = r_delayed + 0.6f*l_delayed_neg_hp;
			//chorus_out_l /= 1.6f;
			//chorus_out_r /= 1.6f;
			samples[0] = values_filtered[MIX_VALUE]*chorus_out_l + (1 - values_filtered[MIX_VALUE])*samples[0];
			samples[1] = values_filtered[MIX_VALUE]*chorus_out_r + (1 - values_filtered[MIX_VALUE])*samples[1];
			silence_counter++;
		}
		if (my_fabs(samples[0]) > 2e-8 || my_fabs(samples[1]) > 2e-8) {
			silence_counter = 0;
		}
	}
	if (enable) {
		TJBox_Float32 s = properties->fx_chorus_spread_filtered;
		if (s < 0.f) s = 0.f;
		else if (s > 1.f) s = 1.f;
		TJBox_Float32 l = samples[0];
		TJBox_Float32 r = samples[1];
		samples[0] = (0.5f + 0.5f * s) * l + 0.5f * (1.f - s) * r;
		samples[1] = (0.5f + 0.5f * s) * r + 0.5f * (1.f - s) * l;
	}
    return samples;
}
