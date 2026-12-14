#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "types.h"
#include "simd.h"
#include "properties.h"
#include "dsp.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "simd.h"
#include "sin.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "circular_mono.h"
#include "delay.h"

#define my_fabs(a) (((a) < 0) ? -(a) : (a))

float delay_feedback_saturate(float x) {
	const float k = 1.6f;
	const float c = 2.0f;
	float ax = x < 0.f ? -x : x;
	if (ax <= k)
		return x;
	float y = k + (c - k) * (1.f - expf(-(ax - k) / (c - k)));
	return x < 0.f ? -y : y;
} 

delay_t::delay_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (routing) {
    }
    lfo_x = 0.0;
    delay_enable_prev = false;
	delay_line_l = new circular_buffer_mono_t(true);
	delay_line_r = new circular_buffer_mono_t(true);
	vcf_hp = new vcf_t();
	vcf_hp2 = new vcf_t();
	vcf_lp = new vcf_t();
	vcf_lp2 = new vcf_t();
    l_delay_time_filtered = -1.0;
    r_delay_time_filtered = -1.0;
    filt_frequency = 0.0;
    delay_mod_amt_with_mod_filtered_prev = 0.0;
    delay_fb_tone_value_prev = 0.0;
    delay_feedback_value_filtered = 0.0;
	delay_mix_value_filtered = 0.0;
    update_counter = 0;
    l_rev_delay_offset = 0.0;
    r_rev_delay_offset = 0.0;
    l_rev_delay_offset_cf = 0.0;
    r_rev_delay_offset_cf = 0.0;
    l_rev_crossfade_counter = 0.0;
    r_rev_crossfade_counter = 0.0;
    rev_time_match = false;
    iir_new = iir_old = iir_new_time = iir_old_time = 0.f;
    new_l_delay_time = new_r_delay_time = 0.f;
    delay_feedback_value = 0.f;
    delay_width_value = 0.f;
    delay_fb_tone_value = 0.f;
    delay_fb_pan_value = 0.f;
    delay_mix_value = 0.f;
    dcFbX[0] = dcFbX[1] = dcFbY[0] = dcFbY[1] = 0.f;
    dcOutX[0] = dcOutX[1] = dcOutY[0] = dcOutY[1] = 0.f;
}

delay_t::~delay_t() {
	delete delay_line_l;
	delete delay_line_r;
	delete vcf_hp;
	delete vcf_hp2;
	delete vcf_lp;
	delete vcf_lp2;
}

void delay_t::reset(void) {
	delay_line_l->clear();
	delay_line_r->clear();
	vcf_hp->reset();
	vcf_hp2->reset();
	vcf_lp->reset();
	vcf_lp2->reset();
    l_rev_delay_offset = 0.0;
    r_rev_delay_offset = 0.0;
    l_rev_delay_offset_cf = 0.0;
    r_rev_delay_offset_cf = 0.0;
    l_rev_crossfade_counter = 0.0;
    r_rev_crossfade_counter = 0.0;
    dcFbX[0] = dcFbX[1] = dcFbY[0] = dcFbY[1] = 0.f;
    dcOutX[0] = dcOutX[1] = dcOutY[0] = dcOutY[1] = 0.f;
    lfo_x = 0.f;
    l_delay_time_filtered = -1.f;
    r_delay_time_filtered = -1.f;
}

inline TJBox_Float32 triangle_sample(TJBox_Float32 x) {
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

float4x32 delay_t::tick(int enable, float4x32 samples) {
	if (enable && !delay_enable_prev) {
		delay_line_l->clear();
		delay_line_r->clear();
	}
	delay_enable_prev = enable != 0;
	if (enable) {
		if (update_counter == 0) {
			update_counter = DELAY_UPDATE_DIVIDER;
			update_counter--;

			// Times. Unsynced: free seconds. Synced: Expanse divisions at the clock tempo.
			new_l_delay_time = properties->fx_delay_left_sync
				? delay_time(properties->tempo, properties->fx_delay_left_time)
				: properties->fx_delay_left_free;
			new_r_delay_time = properties->fx_delay_right_sync
				? delay_time(properties->tempo, properties->fx_delay_right_time)
				: properties->fx_delay_right_free;
            new_l_delay_time *= fastpow2((127.0f/24)*routing->destination_delay_l_time_value(routing->cur_voice));
            new_r_delay_time *= fastpow2((127.0f/24)*routing->destination_delay_r_time_value(routing->cur_voice));
		
			// Feedback
            delay_feedback_value = properties->fx_delay_feedback_with_mod_value; // + 100*routing->destination_delay_feedback_value(velocity, random, note_number, voice);
			if (delay_feedback_value < 0) {
				delay_feedback_value = 0;
			}
			else if (delay_feedback_value > 110.f) {
				delay_feedback_value = 110.f;
			}

			// Width. Zero's 0..1 crossfade (the panel knob is 0..10).
			delay_width_value = properties->fx_delay_width;
			delay_width_value += routing->destination_delay_spread_value(routing->cur_voice);
			if (delay_width_value < 0) {
				delay_width_value = 0;
			}
			else if (delay_width_value > 1.0f) {
				delay_width_value = 1.0f;
			}

            // Tone
            delay_fb_tone_value = properties->fx_delay_tone_with_mod_value; // + 100*routing->destination_delay_fb_tone_value(velocity, random, note_number, voice);
			
			// Pan
            delay_fb_pan_value = 0.0; //0.2f*properties->delay_fb_pan_value + routing->destination_delay_fb_pan_value(velocity, random, note_number, voice);
			if (delay_fb_pan_value < -1.0f) {
				delay_fb_pan_value = -1.0f;
			}
			else if (delay_fb_pan_value > 1.0f) {
				delay_fb_pan_value = 1.0f;
			}

			// Mix
            delay_mix_value = properties->fx_delay_mix_with_mod_filtered; // + routing->destination_delay_mix_value(velocity, random, note_number, voice);
			if (delay_mix_value < 0.0) {
				delay_mix_value = 0.0;
			}
			else if (delay_mix_value > 1.0f) {
				delay_mix_value = 1.0f;
			}

			{
				float os = (float)(properties->oversampling + 1);
				iir_new = xfxSmooth(100.f * os, (float)INTERNAL_SAMPLE_RATE);
				iir_new_time = xfxSmooth(1000.f * os, (float)INTERNAL_SAMPLE_RATE);
			}
			iir_old = 1.0f - iir_new;
			iir_old_time = 1.0f - iir_new_time;
		}
		else {
			update_counter--;
		}

        // time not set yet
        if (l_delay_time_filtered == -1.0f) {
            l_delay_time_filtered = properties->fx_delay_left_sync ? delay_time(properties->tempo, properties->fx_delay_left_time) : properties->fx_delay_left_free;
        }
        if (r_delay_time_filtered == -1.0f) {
            r_delay_time_filtered = properties->fx_delay_right_sync ? delay_time(properties->tempo, properties->fx_delay_right_time) : properties->fx_delay_right_free;
        }
        
        // filtering
        l_delay_time_filtered = iir_old_time*l_delay_time_filtered + iir_new_time*new_l_delay_time;
        r_delay_time_filtered = iir_old_time*r_delay_time_filtered + iir_new_time*new_r_delay_time;
        delay_feedback_value_filtered = iir_old*delay_feedback_value_filtered + iir_new*delay_feedback_value;
		delay_mix_value_filtered = iir_old*delay_mix_value_filtered + iir_new*delay_mix_value;
        
        // reverse mode time sync
        if (properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_25PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_50PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_75PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_100PERCENT_SPREAD) {
            if (l_rev_crossfade_counter == 0.0 && r_rev_delay_offset > 2*delayRevFadeSamples()) {
                bool equal = my_fabs(*(int*)&l_delay_time_filtered - *(int*)&r_delay_time_filtered) < 1000;
                if (equal && rev_time_match == false) {
                    l_delay_time_filtered = r_delay_time_filtered;
                    l_rev_delay_offset_cf = l_rev_delay_offset;
                    l_rev_delay_offset = r_rev_delay_offset;
                    l_rev_crossfade_counter = delayRevFadeSamples();
                    rev_time_match = true;
                }
                else if (equal) {
                }
                else {
                    rev_time_match = false;
                }
                if (properties->fx_delay_mod_amt_with_mod_filtered == 0.0 && delay_mod_amt_with_mod_filtered_prev != 0.0) {
                    l_delay_time_filtered = r_delay_time_filtered;
                    l_rev_delay_offset_cf = l_rev_delay_offset;
                    l_rev_delay_offset = r_rev_delay_offset;
                    l_rev_crossfade_counter = delayRevFadeSamples();
                }
                delay_mod_amt_with_mod_filtered_prev = properties->fx_delay_mod_amt_with_mod_filtered;
            }
        }
        
		// effect
		TJBox_Float32 l_delay_samples = l_delay_time_filtered*INTERNAL_SAMPLE_RATE;
		TJBox_Float32 r_delay_samples = r_delay_time_filtered*INTERNAL_SAMPLE_RATE;
		TJBox_Float32 delay_l;
		TJBox_Float32 delay_r;
		if (properties->fx_delay_mod_amt_with_mod_filtered > 0 && properties->fx_delay_left_time > FX_DELAY_LEFT_TIME_1_128 && properties->fx_delay_right_time > FX_DELAY_RIGHT_TIME_1_128) {
            TJBox_Float32 samples_mod = 0.64f*0.01f*properties->fx_delay_mod_amt_with_mod_filtered*INTERNAL_SAMPLE_RATE;
            lfo_x = xfxAdvancePhase(lfo_x, properties->fx_delay_mod_rate_with_mod_value, (float)INTERNAL_SAMPLE_RATE);
            delay_l = l_delay_samples + triangle_sample(lfo_x)*samples_mod;
            TJBox_Float32 lfo_r_x = lfo_x + 0.5f;
            lfo_r_x -= (int)lfo_r_x;
            delay_r = r_delay_samples + triangle_sample(lfo_r_x)*samples_mod;
		}
        else if (properties->fx_delay_mod_amt_with_mod_filtered > 0) {
            TJBox_Float32 samples_mod = 0.75f*0.01f*properties->fx_delay_mod_amt_with_mod_filtered*INTERNAL_SAMPLE_RATE;
            lfo_x = xfxAdvancePhase(lfo_x, properties->fx_delay_mod_rate_with_mod_value, (float)INTERNAL_SAMPLE_RATE);
            delay_l = l_delay_samples + sin_lookup(lfo_x)*samples_mod;
            TJBox_Float32 lfo_r_x = lfo_x + 0.25f;
            lfo_r_x -= (int)lfo_r_x;
            delay_r = r_delay_samples + sin_lookup(lfo_r_x)*samples_mod;
        }
		else {
			delay_l = l_delay_samples;
			delay_r = r_delay_samples;
		}
		TJBox_Float32 l_delayed = 0.0;
		TJBox_Float32 r_delayed = 0.0;
        if (properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_25PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_50PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_75PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_100PERCENT_SPREAD) {
			l_delayed = delay_line_l->delayed(delay_l);
			r_delayed = delay_line_r->delayed(delay_r);
		}
        else if (properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_LEFT_25PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_LEFT_50PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_LEFT_75PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_LEFT_100PERCENT_SPREAD) {
			l_delayed = delay_line_l->delayed(delay_l);
			r_delayed = delay_line_r->delayed(delay_l+delay_r);
		}
        else if (properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_RIGHT_25PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_RIGHT_50PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_RIGHT_75PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_PING_PONG_RIGHT_100PERCENT_SPREAD) {
			l_delayed = delay_line_l->delayed(delay_l+delay_r);
			r_delayed = delay_line_r->delayed(delay_r);
		}
        else if (properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_25PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_50PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_75PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_100PERCENT_SPREAD) {
            /*
            TJBox_Float32 beat = properties->play_pos/4/240/16;
            TJBox_Float32 divider_l = delay_l*properties->tempo/60/INTERNAL_SAMPLE_RATE;
            TJBox_Float32 sync_l = fmodf(beat, divider_l);
            if (sync_l < sync_l_prev) {
                l_rev_delay_offset = delay_l;
                l_rev_crossfade_counter = 100.0f;
            }
            sync_l_prev = sync_l;
            TJBox_Float32 divider_r = delay_r*properties->tempo/60/INTERNAL_SAMPLE_RATE;
            TJBox_Float32 sync_r = fmodf(beat, divider_r);
            if (sync_r < sync_r_prev) {
                r_rev_delay_offset = delay_r;
                r_rev_crossfade_counter = 100.0f;
            }
            sync_r_prev = sync_r;
            */
            if (l_rev_delay_offset < 0.0) {
                l_rev_delay_offset_cf = l_rev_delay_offset;
                l_rev_delay_offset += delay_l;
                l_rev_crossfade_counter = delayRevFadeSamples();
            }
            if (r_rev_delay_offset < 0.0) {
                r_rev_delay_offset_cf = r_rev_delay_offset;
                r_rev_delay_offset += delay_r;
                r_rev_crossfade_counter = delayRevFadeSamples();
            }
            if (l_rev_crossfade_counter > 0) {
                TJBox_Float32 cross_fader = l_rev_crossfade_counter/delayRevFadeSamples();
                l_delayed = (1.0f - cross_fader)*delay_line_l->delayed(delay_l-l_rev_delay_offset) + cross_fader*delay_line_l->delayed(delay_l-l_rev_delay_offset_cf);
                l_rev_crossfade_counter -= 1.0f;
            }
            else {
                l_delayed = delay_line_l->delayed(delay_l-l_rev_delay_offset);
            }
            if (r_rev_crossfade_counter > 0) {
                TJBox_Float32 cross_fader = r_rev_crossfade_counter/delayRevFadeSamples();
                r_delayed = (1.0f - cross_fader)*delay_line_r->delayed(delay_r-r_rev_delay_offset) + cross_fader*delay_line_r->delayed(delay_r-r_rev_delay_offset_cf);
                r_rev_crossfade_counter -= 1.0f;
            }
            else {
                r_delayed = delay_line_r->delayed(delay_r-r_rev_delay_offset);
            }
            l_rev_delay_offset -= 2.0f;
            r_rev_delay_offset -= 2.0f;
            l_rev_delay_offset_cf -= 2.0f;
            r_rev_delay_offset_cf -= 2.0f;
        }
		TJBox_Float32 l_mult;
		TJBox_Float32 r_mult;
		if (delay_fb_pan_value > 0.0) {
			l_mult = 1.0f - delay_fb_pan_value;
			r_mult = 1.0f;
		}
		else {
			l_mult = 1.0f;
			r_mult = 1.0f + delay_fb_pan_value;
		}
		TJBox_Float32 l_delayed_fb;
		TJBox_Float32 r_delayed_fb;
        if (properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_25PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_50PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_75PERCENT_SPREAD ||
            properties->fx_delay_mode == FX_DELAY_MODE_NORMAL_100PERCENT_SPREAD) {
			l_delayed_fb = delay_line_l->delayed(l_delay_samples);
			r_delayed_fb = delay_line_r->delayed(r_delay_samples);
		}
        else if (properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_25PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_50PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_75PERCENT_SPREAD ||
                 properties->fx_delay_mode == FX_DELAY_MODE_REVERSE_100PERCENT_SPREAD) { // Reverse
            l_delayed_fb = delay_line_l->delayed(l_delay_samples);
            r_delayed_fb = delay_line_r->delayed(r_delay_samples);
        }
        else { // Ping pong. Both loops regenerate on the round trip (left time + right time).
            // The right tap was 2*right, so unequal left and right times ran the two loops at different periods.
            float round_trip = l_delay_samples + r_delay_samples;
            l_delayed_fb = delay_line_l->delayed(round_trip);
            r_delayed_fb = delay_line_r->delayed(round_trip);
        }
        l_delayed_fb = dcBlock(l_delayed_fb, dcFbX[0], dcFbY[0], (float)INTERNAL_SAMPLE_RATE);
		r_delayed_fb = dcBlock(r_delayed_fb, dcFbX[1], dcFbY[1], (float)INTERNAL_SAMPLE_RATE);
        l_delayed_fb = l_mult*samples[0] + l_mult*0.01f*delay_feedback_value_filtered*l_delayed_fb;
		r_delayed_fb = r_mult*samples[1] + r_mult*0.01f*delay_feedback_value_filtered*r_delayed_fb;
		if (delay_fb_tone_value > KNOB_AT_ZERO) {
			if (delay_fb_tone_value != delay_fb_tone_value_prev) {
				// 2*10^(1 + 0.011761*t) is about 300 Hz at t = 100. Two one-pole passes are 12 dB/oct.
				filt_frequency = 2*powf(10, 1 + 0.011761f*delay_fb_tone_value);
				if (filt_frequency > 20e3) {
					filt_frequency = 20e3;
				}
				delay_fb_tone_value_prev = delay_fb_tone_value;
			}
            float4x32 delayed_fb_vec = {l_delayed_fb, r_delayed_fb, 0.0, 0.0};
			delayed_fb_vec = vcf_hp->hp_1(INTERNAL_SAMPLE_RATE, filt_frequency, delayed_fb_vec);
			delayed_fb_vec = vcf_hp2->hp_1(INTERNAL_SAMPLE_RATE, filt_frequency, delayed_fb_vec);
            l_delayed_fb = delayed_fb_vec[0];
            r_delayed_fb = delayed_fb_vec[1];
		}
		else if (delay_fb_tone_value < -KNOB_AT_ZERO) {
			if (delay_fb_tone_value != delay_fb_tone_value_prev) {
				filt_frequency = 2*powf(10, 1 + 3*(1.0f + 0.1f*0.05f*delay_fb_tone_value));
				delay_fb_tone_value_prev = delay_fb_tone_value;
			}
            float4x32 delayed_fb_vec = {l_delayed_fb, r_delayed_fb, 0.0, 0.0};
			delayed_fb_vec = vcf_lp->lp_1(INTERNAL_SAMPLE_RATE, filt_frequency, delayed_fb_vec);
			delayed_fb_vec = vcf_lp2->lp_1(INTERNAL_SAMPLE_RATE, filt_frequency, delayed_fb_vec);
            l_delayed_fb = delayed_fb_vec[0];
            r_delayed_fb = delayed_fb_vec[1];
		}
		// After the tone filter, before the lines are written. Keeps 110% feedback from running away.
		l_delayed_fb = delay_feedback_saturate(l_delayed_fb);
		r_delayed_fb = delay_feedback_saturate(r_delayed_fb);
		delay_line_l->pushSample(l_delayed_fb);
		delay_line_r->pushSample(r_delayed_fb);
		delay_line_l->popSample();
		delay_line_r->popSample();
		float delay_out_l = (0.5f - 0.5f*delay_width_value)*r_delayed + (0.5f + 0.5f*delay_width_value)*l_delayed;
		float delay_out_r = (0.5f - 0.5f*delay_width_value)*l_delayed + (0.5f + 0.5f*delay_width_value)*r_delayed;
		delay_out_l = dcBlock(delay_out_l, dcOutX[0], dcOutY[0], (float)INTERNAL_SAMPLE_RATE);
		delay_out_r = dcBlock(delay_out_r, dcOutX[1], dcOutY[1], (float)INTERNAL_SAMPLE_RATE);
		samples[0] = delay_mix_value_filtered*delay_out_l + (1 - delay_mix_value_filtered)*samples[0];
		samples[1] = delay_mix_value_filtered*delay_out_r + (1 - delay_mix_value_filtered)*samples[1];
	}
    return samples;
}
