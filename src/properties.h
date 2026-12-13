#pragma once
// Slim property block for the seven XFX Chain effects.
// Value curves match Expanse/VK-2 motherboard_def.lua and the generated data_t::tick().
#include "dsp.h"

// play_pos counts 15360 units per beat (beat = play_pos / 4 / 240 / 16).
// The wrap is the least common multiple of every synced division's period in
// beats (phaser, chorus, delay, and the LFOs). 256 is not a whole number of
// cycles of 12/4, 7/4, 3/2, 5/4, 3/4, 3/8, 3/16, or 3/32, so those LFOs jumped.
static const double kPlayPosUnitsPerBeat = 15360.0;
static const double kPlayPosWrapBeats = 3360.0;

#define FX_DIST_MODE_1_SATURATE 0
#define FX_DIST_MODE_1_SOFT_CLIP 1
#define FX_DIST_MODE_1_HARD_CLIP 2
#define FX_DIST_MODE_1_FOLD_BACK 3
#define FX_DIST_MODE_1_SINE 4
#define FX_DIST_MODE_1_DECIMATE 5
#define FX_DIST_MODE_1_QUANTIZE 6
#define FX_DIST_MODE_2_SATURATE 0
#define FX_DIST_MODE_2_SOFT_CLIP 1
#define FX_DIST_MODE_2_HARD_CLIP 2
#define FX_DIST_MODE_2_FOLD_BACK 3
#define FX_DIST_MODE_2_SINE 4
#define FX_DIST_MODE_2_DECIMATE 5
#define FX_DIST_MODE_2_QUANTIZE 6

#define FX_PHASER_NUM_STAGES_MAX 7
#define FX_PHASER_RATE_32_4 0
#define FX_PHASER_RATE_16_4 1
#define FX_PHASER_RATE_12_4 2
#define FX_PHASER_RATE_8_4 3
#define FX_PHASER_RATE_7_4 4
#define FX_PHASER_RATE_3_2 5
#define FX_PHASER_RATE_5_4 6
#define FX_PHASER_RATE_4_4 7
#define FX_PHASER_RATE_3_4 8
#define FX_PHASER_RATE_1_2 9
#define FX_PHASER_RATE_3_8 10
#define FX_PHASER_RATE_1_4 11
#define FX_PHASER_RATE_3_16 12
#define FX_PHASER_RATE_1_4T 13
#define FX_PHASER_RATE_1_8 14
#define FX_PHASER_RATE_3_32 15
#define FX_PHASER_RATE_1_8T 16
#define FX_PHASER_RATE_1_16 17
#define FX_PHASER_RATE_1_16T 18
#define FX_PHASER_RATE_1_32 19
#define FX_PHASER_RATE_1_64 20
#define FX_PHASER_RATE_1_128 21

#define FX_PHASER_SHAPE_OFF 0
#define FX_PHASER_SHAPE_SINE 1
#define FX_PHASER_SHAPE_TRI 2
#define FX_PHASER_SHAPE_SAW 3
#define FX_PHASER_SHAPE_SQUARE 4
#define FX_PHASER_SHAPE_RANDOM 5

#define FX_PHASER_OFFSET_0_DEGREES 0
#define FX_PHASER_OFFSET_90_DEGREES 1
#define FX_PHASER_OFFSET_180_DEGREES 2
#define FX_PHASER_OFFSET_270_DEGREES 3

#define FX_DELAY_MODE_NORMAL_25PERCENT_SPREAD 0
#define FX_DELAY_MODE_NORMAL_50PERCENT_SPREAD 1
#define FX_DELAY_MODE_NORMAL_75PERCENT_SPREAD 2
#define FX_DELAY_MODE_NORMAL_100PERCENT_SPREAD 3
#define FX_DELAY_MODE_PING_PONG_LEFT_25PERCENT_SPREAD 4
#define FX_DELAY_MODE_PING_PONG_LEFT_50PERCENT_SPREAD 5
#define FX_DELAY_MODE_PING_PONG_LEFT_75PERCENT_SPREAD 6
#define FX_DELAY_MODE_PING_PONG_LEFT_100PERCENT_SPREAD 7
#define FX_DELAY_MODE_PING_PONG_RIGHT_25PERCENT_SPREAD 8
#define FX_DELAY_MODE_PING_PONG_RIGHT_50PERCENT_SPREAD 9
#define FX_DELAY_MODE_PING_PONG_RIGHT_75PERCENT_SPREAD 10
#define FX_DELAY_MODE_PING_PONG_RIGHT_100PERCENT_SPREAD 11
#define FX_DELAY_MODE_REVERSE_25PERCENT_SPREAD 12
#define FX_DELAY_MODE_REVERSE_50PERCENT_SPREAD 13
#define FX_DELAY_MODE_REVERSE_75PERCENT_SPREAD 14
#define FX_DELAY_MODE_REVERSE_100PERCENT_SPREAD 15

#define FX_DELAY_LEFT_TIME_4_4 0
#define FX_DELAY_LEFT_TIME_1_128 14
#define FX_DELAY_LEFT_TIME_12_1_MS 15
#define FX_DELAY_LEFT_TIME_8_0_MS 16
#define FX_DELAY_LEFT_TIME_6_4_MS 17
#define FX_DELAY_RIGHT_TIME_4_4 0
#define FX_DELAY_RIGHT_TIME_1_128 14
#define FX_DELAY_RIGHT_TIME_12_1_MS 15
#define FX_DELAY_RIGHT_TIME_8_0_MS 16
#define FX_DELAY_RIGHT_TIME_6_4_MS 17

class data_t {
public:
	int counter;

	// Normalized 0..1 knobs (module writes these, including CV).
	TJBox_Float32 fx_comp_input_gain_with_mod;
	TJBox_Float32 fx_comp_threshold_with_mod;
	TJBox_Float32 fx_comp_knee_with_mod;
	TJBox_Float32 fx_comp_ratio_with_mod;
	TJBox_Float32 fx_comp_attack_with_mod;
	TJBox_Float32 fx_comp_release_with_mod;
	TJBox_Float32 fx_comp_output_gain_with_mod;
	TJBox_Float32 fx_comp_mix_with_mod;

	TJBox_Float32 fx_eq_low_freq_with_mod;
	TJBox_Float32 fx_eq_mid_freq_with_mod;
	TJBox_Float32 fx_eq_high_freq_with_mod;
	TJBox_Float32 fx_eq_mid_q_with_mod;
	TJBox_Float32 fx_eq_low_gain_with_mod;
	TJBox_Float32 fx_eq_mid_gain_with_mod;
	TJBox_Float32 fx_eq_high_gain_with_mod;
	TJBox_Float32 fx_eq_mix_with_mod;

	TJBox_Float32 fx_chorus_delay;
	TJBox_Float32 fx_chorus_rate;
	int fx_chorus_sync;
	int fx_chorus_rate_div;
	TJBox_Float32 fx_chorus_depth;
	TJBox_Float32 fx_chorus_feedback;
	TJBox_Float32 fx_chorus_mix;
	TJBox_Float32 fx_chorus_spread;

	int fx_phaser_num_stages;
	int fx_phaser_rate;
	int fx_phaser_free;
	TJBox_Float32 fx_phaser_rate_hz;
	TJBox_Float32 fx_phaser_freq_with_mod;
	TJBox_Float32 fx_phaser_feedback_with_mod;
	int fx_phaser_shape;
	int fx_phaser_offset;
	TJBox_Float32 fx_phaser_spread_with_mod;
	TJBox_Float32 fx_phaser_mix_with_mod;

	int fx_dist_mode_1;
	TJBox_Float32 fx_dist_amount_1_with_mod;
	TJBox_Float32 fx_dist_tone_1_with_mod;
	TJBox_Float32 fx_dist_balance_with_mod;
	int fx_dist_mode_2;
	TJBox_Float32 fx_dist_amount_2_with_mod;
	TJBox_Float32 fx_dist_tone_2_with_mod;
	TJBox_Float32 fx_dist_mix_with_mod;

	int fx_delay_mode;
	int fx_delay_left_time;
	int fx_delay_right_time;
	int fx_delay_free;
	int fx_delay_left_sync;
	int fx_delay_right_sync;
	int fx_delay_mod_sync;
	int fx_reverb_mod_sync;
	TJBox_Float32 fx_delay_left_free;
	TJBox_Float32 fx_delay_right_free;
	TJBox_Float32 fx_delay_feedback_with_mod;
	TJBox_Float32 fx_delay_mod_amt_with_mod;
	TJBox_Float32 fx_delay_tone_with_mod;
	TJBox_Float32 fx_delay_width;
	TJBox_Float32 fx_delay_mod_rate_with_mod;
	TJBox_Float32 fx_delay_mix_with_mod;

	TJBox_Float32 fx_reverb_low_time_with_mod;
	TJBox_Float32 fx_reverb_mid_time_with_mod;
	TJBox_Float32 fx_reverb_crossover_with_mod;
	TJBox_Float32 fx_reverb_damping_with_mod;
	TJBox_Float32 fx_reverb_delay_with_mod;
	TJBox_Float32 fx_reverb_mod_amt_with_mod;
	TJBox_Float32 fx_reverb_mod_rate_with_mod;
	TJBox_Float32 fx_reverb_mix_with_mod;

	int fx_comp_enable, fx_eq_enable, fx_chorus_enable, fx_phaser_enable;
	int fx_dist_enable, fx_delay_enable, fx_reverb_enable;
	int fx_comp_slot, fx_eq_slot, fx_chorus_slot, fx_phaser_slot;
	int fx_dist_slot, fx_delay_slot, fx_reverb_slot;

	int oversampling;
	int distortion_oversampling;
	TJBox_Float32 tempo;
	double play_pos;
	int sync_on;
	// When sync is patched, mod-rate knobs select a division (0..14) instead of Hz.
	int fx_delay_mod_rate_div;
	int fx_reverb_mod_rate_div;

	// Smoothed / converted values the effect sources read.
	TJBox_Float32 fx_comp_input_gain_with_mod_filtered, fx_comp_input_gain_with_mod_value;
	TJBox_Float32 fx_comp_threshold_with_mod_filtered, fx_comp_threshold_with_mod_value;
	TJBox_Float32 fx_comp_knee_with_mod_filtered, fx_comp_knee_with_mod_value;
	TJBox_Float32 fx_comp_ratio_with_mod_filtered, fx_comp_ratio_with_mod_value;
	TJBox_Float32 fx_comp_ratio_with_mod_filtered_prev;
	TJBox_Float32 fx_comp_attack_with_mod_filtered, fx_comp_attack_with_mod_value;
	TJBox_Float32 fx_comp_release_with_mod_filtered, fx_comp_release_with_mod_value;
	TJBox_Float32 fx_comp_output_gain_with_mod_filtered, fx_comp_output_gain_with_mod_value;
	TJBox_Float32 fx_comp_mix_with_mod_filtered, fx_comp_mix_with_mod_value;

	TJBox_Float32 fx_eq_low_freq_with_mod_filtered, fx_eq_low_freq_with_mod_value, fx_eq_low_freq_with_mod_filtered_prev;
	TJBox_Float32 fx_eq_mid_freq_with_mod_filtered, fx_eq_mid_freq_with_mod_value, fx_eq_mid_freq_with_mod_filtered_prev;
	TJBox_Float32 fx_eq_high_freq_with_mod_filtered, fx_eq_high_freq_with_mod_value, fx_eq_high_freq_with_mod_filtered_prev;
	TJBox_Float32 fx_eq_mid_q_with_mod_filtered, fx_eq_mid_q_with_mod_value;
	TJBox_Float32 fx_eq_low_gain_with_mod_filtered, fx_eq_low_gain_with_mod_value;
	TJBox_Float32 fx_eq_mid_gain_with_mod_filtered, fx_eq_mid_gain_with_mod_value;
	TJBox_Float32 fx_eq_high_gain_with_mod_filtered, fx_eq_high_gain_with_mod_value;
	TJBox_Float32 fx_eq_mix_with_mod_filtered, fx_eq_mix_with_mod_value;

	TJBox_Float32 fx_chorus_delay_filtered, fx_chorus_delay_value;
	TJBox_Float32 fx_chorus_rate_filtered, fx_chorus_rate_value, fx_chorus_rate_filtered_prev;
	TJBox_Float32 fx_chorus_depth_filtered, fx_chorus_depth_value;
	TJBox_Float32 fx_chorus_feedback_filtered, fx_chorus_feedback_value;
	TJBox_Float32 fx_chorus_mix_filtered, fx_chorus_mix_value;
	TJBox_Float32 fx_chorus_spread_filtered;

	int fx_phaser_num_stages_value;
	TJBox_Float32 fx_phaser_freq_with_mod_filtered, fx_phaser_freq_with_mod_value, fx_phaser_freq_with_mod_filtered_prev;
	TJBox_Float32 fx_phaser_feedback_with_mod_filtered, fx_phaser_feedback_with_mod_value;
	TJBox_Float32 fx_phaser_spread_with_mod_filtered;
	TJBox_Float32 fx_phaser_spread_with_mod_value;
	TJBox_Float32 fx_phaser_mix_with_mod_filtered, fx_phaser_mix_with_mod_value;

	TJBox_Float32 fx_dist_amount_1_with_mod_filtered, fx_dist_amount_1_with_mod_value;
	TJBox_Float32 fx_dist_tone_1_with_mod_filtered, fx_dist_tone_1_with_mod_value;
	TJBox_Float32 fx_dist_balance_with_mod_filtered, fx_dist_balance_with_mod_value;
	TJBox_Float32 fx_dist_amount_2_with_mod_filtered, fx_dist_amount_2_with_mod_value;
	TJBox_Float32 fx_dist_tone_2_with_mod_filtered, fx_dist_tone_2_with_mod_value;
	TJBox_Float32 fx_dist_mix_with_mod_filtered, fx_dist_mix_with_mod_value;

	TJBox_Float32 fx_delay_feedback_with_mod_filtered, fx_delay_feedback_with_mod_value;
	TJBox_Float32 fx_delay_mod_amt_with_mod_filtered, fx_delay_mod_amt_with_mod_value;
	TJBox_Float32 fx_delay_tone_with_mod_filtered, fx_delay_tone_with_mod_value;
	TJBox_Float32 fx_delay_mod_rate_with_mod_filtered, fx_delay_mod_rate_with_mod_value, fx_delay_mod_rate_with_mod_filtered_prev;
	TJBox_Float32 fx_delay_mix_with_mod_filtered, fx_delay_mix_with_mod_value;

	TJBox_Float32 fx_reverb_low_time_with_mod_filtered, fx_reverb_low_time_with_mod_value, fx_reverb_low_time_with_mod_filtered_prev;
	TJBox_Float32 fx_reverb_mid_time_with_mod_filtered, fx_reverb_mid_time_with_mod_value, fx_reverb_mid_time_with_mod_filtered_prev;
	TJBox_Float32 fx_reverb_crossover_with_mod_filtered, fx_reverb_crossover_with_mod_value, fx_reverb_crossover_with_mod_filtered_prev;
	TJBox_Float32 fx_reverb_damping_with_mod_filtered, fx_reverb_damping_with_mod_value, fx_reverb_damping_with_mod_filtered_prev;
	TJBox_Float32 fx_reverb_delay_with_mod_value;
	TJBox_Float32 fx_reverb_mod_amt_with_mod_filtered, fx_reverb_mod_amt_with_mod_value;
	TJBox_Float32 fx_reverb_mod_rate_with_mod_filtered, fx_reverb_mod_rate_with_mod_value, fx_reverb_mod_rate_with_mod_filtered_prev;
	TJBox_Float32 fx_reverb_mix_with_mod_filtered, fx_reverb_mix_with_mod_value;

	data_t() : counter(0) { setDefaults(); }

	void setDefaults() {
		fx_comp_input_gain_with_mod = 0.5f;
		fx_comp_threshold_with_mod = 0.7f;
		fx_comp_knee_with_mod = 0.003611111f;
		fx_comp_ratio_with_mod = 0.21f;
		fx_comp_attack_with_mod = 0.343434343f;
		fx_comp_release_with_mod = 0.314545455f;
		fx_comp_output_gain_with_mod = 0.5f;
		fx_comp_mix_with_mod = 1.f;

		fx_eq_low_freq_with_mod = 0.5f;
		fx_eq_mid_freq_with_mod = 0.5f;
		fx_eq_high_freq_with_mod = 0.5f;
		fx_eq_mid_q_with_mod = 0.444444444f;
		fx_eq_low_gain_with_mod = 0.5f;
		fx_eq_mid_gain_with_mod = 0.5f;
		fx_eq_high_gain_with_mod = 0.5f;
		fx_eq_mix_with_mod = 1.f;

		fx_chorus_delay = 10.f / 30.f;
		fx_chorus_rate = 0.5f;
		fx_chorus_sync = 0;
		fx_chorus_rate_div = 7;
		fx_chorus_depth = 0.1f;
		fx_chorus_feedback = 0.5f;
		fx_chorus_mix = 0.25f;
		fx_chorus_spread = 1.f;

		fx_phaser_num_stages = 5;
		fx_phaser_rate = 7;
		fx_phaser_free = 1;
		fx_phaser_rate_hz = 0.5f;
		fx_phaser_freq_with_mod = 0.5f;
		fx_phaser_feedback_with_mod = 0.510204082f;
		fx_phaser_shape = 2;
		fx_phaser_offset = 1;
		fx_phaser_spread_with_mod = 1.f;
		fx_phaser_mix_with_mod = 0.5f;

		fx_dist_mode_1 = 0;
		fx_dist_amount_1_with_mod = 0.25f;
		fx_dist_tone_1_with_mod = 0.5f;
		fx_dist_balance_with_mod = 0.f;
		fx_dist_mode_2 = 0;
		fx_dist_amount_2_with_mod = 0.25f;
		fx_dist_tone_2_with_mod = 0.5f;
		fx_dist_mix_with_mod = 1.f;

		fx_delay_mode = FX_DELAY_MODE_NORMAL_100PERCENT_SPREAD;
		fx_delay_left_time = 7;
		fx_delay_right_time = 7;
		fx_delay_free = 1;
		fx_delay_left_sync = 0;
		fx_delay_right_sync = 0;
		fx_delay_mod_sync = 0;
		fx_reverb_mod_sync = 0;
		fx_delay_left_free = 0.25f;
		fx_delay_right_free = 0.25f;
		fx_delay_feedback_with_mod = 39.f / 110.f;
		fx_delay_mod_amt_with_mod = 0.2f;
		fx_delay_tone_with_mod = 0.5f;
		fx_delay_width = 1.f;
		fx_delay_mod_rate_with_mod = 0.215682f;
		fx_delay_mix_with_mod = 0.25f;

		fx_reverb_low_time_with_mod = 0.597494f;
		fx_reverb_mid_time_with_mod = 0.5f;
		fx_reverb_crossover_with_mod = 0.880939f;
		fx_reverb_damping_with_mod = 0.5162f;
		fx_reverb_delay_with_mod = 0.08f;
		fx_reverb_mod_amt_with_mod = 0.38f;
		fx_reverb_mod_rate_with_mod = 0.440598f;
		fx_reverb_mix_with_mod = 0.25f;

		fx_comp_enable = fx_eq_enable = fx_chorus_enable = fx_phaser_enable = 1;
		fx_dist_enable = fx_delay_enable = fx_reverb_enable = 1;
		fx_comp_slot = 0;
		fx_eq_slot = 1;
		fx_chorus_slot = 2;
		fx_phaser_slot = 3;
		fx_dist_slot = 4;
		fx_delay_slot = 5;
		fx_reverb_slot = 6;

		oversampling = 0;
		distortion_oversampling = 0;
		tempo = 120.f;
		play_pos = 0.f;
		sync_on = 0;
		fx_delay_mod_rate_div = 7;
		fx_reverb_mod_rate_div = 11;

		// prev sentinels so the first conversion always runs
		fx_comp_ratio_with_mod_filtered_prev = -1.f;
		fx_eq_low_freq_with_mod_filtered_prev = -1.f;
		fx_eq_mid_freq_with_mod_filtered_prev = -1.f;
		fx_eq_high_freq_with_mod_filtered_prev = -1.f;
		fx_chorus_rate_filtered_prev = -1.f;
		fx_phaser_freq_with_mod_filtered_prev = -1.f;
		fx_delay_mod_rate_with_mod_filtered_prev = -1.f;
		fx_reverb_low_time_with_mod_filtered_prev = -1.f;
		fx_reverb_mid_time_with_mod_filtered_prev = -1.f;
		fx_reverb_crossover_with_mod_filtered_prev = -1.f;
		fx_reverb_damping_with_mod_filtered_prev = -1.f;
		fx_reverb_mod_rate_with_mod_filtered_prev = -1.f;
		prime();
	}

	void prime() {
		fx_comp_input_gain_with_mod_filtered = fx_comp_input_gain_with_mod;
		fx_comp_threshold_with_mod_filtered = fx_comp_threshold_with_mod;
		fx_comp_knee_with_mod_filtered = fx_comp_knee_with_mod;
		fx_comp_ratio_with_mod_filtered = fx_comp_ratio_with_mod;
		fx_comp_attack_with_mod_filtered = fx_comp_attack_with_mod;
		fx_comp_release_with_mod_filtered = fx_comp_release_with_mod;
		fx_comp_output_gain_with_mod_filtered = fx_comp_output_gain_with_mod;
		fx_comp_mix_with_mod_filtered = fx_comp_mix_with_mod;
		fx_eq_low_freq_with_mod_filtered = fx_eq_low_freq_with_mod;
		fx_eq_mid_freq_with_mod_filtered = fx_eq_mid_freq_with_mod;
		fx_eq_high_freq_with_mod_filtered = fx_eq_high_freq_with_mod;
		fx_eq_mid_q_with_mod_filtered = fx_eq_mid_q_with_mod;
		fx_eq_low_gain_with_mod_filtered = fx_eq_low_gain_with_mod;
		fx_eq_mid_gain_with_mod_filtered = fx_eq_mid_gain_with_mod;
		fx_eq_high_gain_with_mod_filtered = fx_eq_high_gain_with_mod;
		fx_eq_mix_with_mod_filtered = fx_eq_mix_with_mod;
		fx_chorus_delay_filtered = fx_chorus_delay;
		fx_chorus_rate_filtered = fx_chorus_rate;
		fx_chorus_depth_filtered = fx_chorus_depth;
		fx_chorus_feedback_filtered = fx_chorus_feedback;
		fx_chorus_mix_filtered = fx_chorus_mix;
		fx_chorus_spread_filtered = fx_chorus_spread;
		fx_phaser_freq_with_mod_filtered = fx_phaser_freq_with_mod;
		fx_phaser_feedback_with_mod_filtered = fx_phaser_feedback_with_mod;
		fx_phaser_spread_with_mod_filtered = fx_phaser_spread_with_mod;
		fx_phaser_mix_with_mod_filtered = fx_phaser_mix_with_mod;
		fx_dist_amount_1_with_mod_filtered = fx_dist_amount_1_with_mod;
		fx_dist_tone_1_with_mod_filtered = fx_dist_tone_1_with_mod;
		fx_dist_balance_with_mod_filtered = fx_dist_balance_with_mod;
		fx_dist_amount_2_with_mod_filtered = fx_dist_amount_2_with_mod;
		fx_dist_tone_2_with_mod_filtered = fx_dist_tone_2_with_mod;
		fx_dist_mix_with_mod_filtered = fx_dist_mix_with_mod;
		fx_delay_feedback_with_mod_filtered = fx_delay_feedback_with_mod;
		fx_delay_mod_amt_with_mod_filtered = fx_delay_mod_amt_with_mod;
		fx_delay_tone_with_mod_filtered = fx_delay_tone_with_mod;
		fx_delay_mod_rate_with_mod_filtered = fx_delay_mod_rate_with_mod;
		fx_delay_mix_with_mod_filtered = fx_delay_mix_with_mod;
		fx_reverb_low_time_with_mod_filtered = fx_reverb_low_time_with_mod;
		fx_reverb_mid_time_with_mod_filtered = fx_reverb_mid_time_with_mod;
		fx_reverb_crossover_with_mod_filtered = fx_reverb_crossover_with_mod;
		fx_reverb_damping_with_mod_filtered = fx_reverb_damping_with_mod;
		fx_reverb_mod_amt_with_mod_filtered = fx_reverb_mod_amt_with_mod;
		fx_reverb_mod_rate_with_mod_filtered = fx_reverb_mod_rate_with_mod;
		fx_reverb_mix_with_mod_filtered = fx_reverb_mix_with_mod;
		convert();
	}

	void tick(int divider, int oversample_factor = 1) {
		if (counter == 0) {
			counter = divider;
			counter--;
		}
		else {
			counter--;
			return;
		}
		smooth(fx_comp_input_gain_with_mod_filtered, fx_comp_input_gain_with_mod, oversample_factor);
		smooth(fx_comp_threshold_with_mod_filtered, fx_comp_threshold_with_mod, oversample_factor);
		smooth(fx_comp_knee_with_mod_filtered, fx_comp_knee_with_mod, oversample_factor);
		smooth(fx_comp_ratio_with_mod_filtered, fx_comp_ratio_with_mod, oversample_factor);
		smooth(fx_comp_attack_with_mod_filtered, fx_comp_attack_with_mod, oversample_factor);
		smooth(fx_comp_release_with_mod_filtered, fx_comp_release_with_mod, oversample_factor);
		smooth(fx_comp_output_gain_with_mod_filtered, fx_comp_output_gain_with_mod, oversample_factor);
		smooth(fx_comp_mix_with_mod_filtered, fx_comp_mix_with_mod, oversample_factor);
		smooth(fx_eq_low_freq_with_mod_filtered, fx_eq_low_freq_with_mod, oversample_factor);
		smooth(fx_eq_mid_freq_with_mod_filtered, fx_eq_mid_freq_with_mod, oversample_factor);
		smooth(fx_eq_high_freq_with_mod_filtered, fx_eq_high_freq_with_mod, oversample_factor);
		smooth(fx_eq_mid_q_with_mod_filtered, fx_eq_mid_q_with_mod, oversample_factor);
		smooth(fx_eq_low_gain_with_mod_filtered, fx_eq_low_gain_with_mod, oversample_factor);
		smooth(fx_eq_mid_gain_with_mod_filtered, fx_eq_mid_gain_with_mod, oversample_factor);
		smooth(fx_eq_high_gain_with_mod_filtered, fx_eq_high_gain_with_mod, oversample_factor);
		smooth(fx_eq_mix_with_mod_filtered, fx_eq_mix_with_mod, oversample_factor);
		smooth(fx_chorus_delay_filtered, fx_chorus_delay, oversample_factor);
		smooth(fx_chorus_rate_filtered, fx_chorus_rate, oversample_factor);
		smooth(fx_chorus_depth_filtered, fx_chorus_depth, oversample_factor);
		smooth(fx_chorus_feedback_filtered, fx_chorus_feedback, oversample_factor);
		smooth(fx_chorus_mix_filtered, fx_chorus_mix, oversample_factor);
		smooth(fx_chorus_spread_filtered, fx_chorus_spread, oversample_factor);
		smooth(fx_phaser_freq_with_mod_filtered, fx_phaser_freq_with_mod, oversample_factor);
		smooth(fx_phaser_feedback_with_mod_filtered, fx_phaser_feedback_with_mod, oversample_factor);
		smooth(fx_phaser_spread_with_mod_filtered, fx_phaser_spread_with_mod, oversample_factor);
		smooth(fx_phaser_mix_with_mod_filtered, fx_phaser_mix_with_mod, oversample_factor);
		smooth(fx_dist_amount_1_with_mod_filtered, fx_dist_amount_1_with_mod, oversample_factor);
		smooth(fx_dist_tone_1_with_mod_filtered, fx_dist_tone_1_with_mod, oversample_factor);
		smooth(fx_dist_balance_with_mod_filtered, fx_dist_balance_with_mod, oversample_factor);
		smooth(fx_dist_amount_2_with_mod_filtered, fx_dist_amount_2_with_mod, oversample_factor);
		smooth(fx_dist_tone_2_with_mod_filtered, fx_dist_tone_2_with_mod, oversample_factor);
		smooth(fx_dist_mix_with_mod_filtered, fx_dist_mix_with_mod, oversample_factor);
		smooth(fx_delay_feedback_with_mod_filtered, fx_delay_feedback_with_mod, oversample_factor);
		smooth(fx_delay_mod_amt_with_mod_filtered, fx_delay_mod_amt_with_mod, oversample_factor);
		smooth(fx_delay_tone_with_mod_filtered, fx_delay_tone_with_mod, oversample_factor);
		smooth(fx_delay_mod_rate_with_mod_filtered, fx_delay_mod_rate_with_mod, oversample_factor);
		smooth(fx_delay_mix_with_mod_filtered, fx_delay_mix_with_mod, oversample_factor);
		smooth(fx_reverb_low_time_with_mod_filtered, fx_reverb_low_time_with_mod, oversample_factor);
		smooth(fx_reverb_mid_time_with_mod_filtered, fx_reverb_mid_time_with_mod, oversample_factor);
		smooth(fx_reverb_crossover_with_mod_filtered, fx_reverb_crossover_with_mod, oversample_factor);
		smooth(fx_reverb_damping_with_mod_filtered, fx_reverb_damping_with_mod, oversample_factor);
		smooth(fx_reverb_mod_amt_with_mod_filtered, fx_reverb_mod_amt_with_mod, oversample_factor);
		smooth(fx_reverb_mod_rate_with_mod_filtered, fx_reverb_mod_rate_with_mod, oversample_factor);
		smooth(fx_reverb_mix_with_mod_filtered, fx_reverb_mix_with_mod, oversample_factor);
		convert();
	}

private:
	static void smooth(TJBox_Float32& filtered, TJBox_Float32 raw, int oversample_factor) {
		if (my_fabs(*(int*)&filtered - *(int*)&raw) > 300) {
			if (filtered < 1e-12f && raw == 0.0f)
				filtered = 0.0f;
			int os = oversample_factor < 1 ? 1 : oversample_factor;
			// 0.012 per sample at 44.1 kHz is an 83-sample time constant.
			float a = xfxSmooth(83.333333f * (float)os, (float)INTERNAL_SAMPLE_RATE);
			filtered = a * raw + (1.f - a) * filtered;
		}
	}

	void convert() {
		fx_comp_input_gain_with_mod_value = -12.f + 24.f * fx_comp_input_gain_with_mod_filtered;
		fx_comp_threshold_with_mod_value = -36.f + 36.f * fx_comp_threshold_with_mod_filtered;
		fx_comp_knee_with_mod_value = 36.f * fx_comp_knee_with_mod_filtered;
		if (fx_comp_ratio_with_mod_filtered != fx_comp_ratio_with_mod_filtered_prev) {
			fx_comp_ratio_with_mod_value = powf(2.f, 4.f * fx_comp_ratio_with_mod_filtered);
			fx_comp_ratio_with_mod_filtered_prev = fx_comp_ratio_with_mod_filtered;
		}
		fx_comp_attack_with_mod_value = 1.f + 99.f * fx_comp_attack_with_mod_filtered;
		fx_comp_release_with_mod_value = 50.f + 550.f * fx_comp_release_with_mod_filtered;
		fx_comp_output_gain_with_mod_value = -12.f + 24.f * fx_comp_output_gain_with_mod_filtered;
		fx_comp_mix_with_mod_value = 100.f * fx_comp_mix_with_mod_filtered;

		if (fx_eq_low_freq_with_mod_filtered != fx_eq_low_freq_with_mod_filtered_prev) {
			fx_eq_low_freq_with_mod_value = 2.f * powf(10.f, 1.f + fx_eq_low_freq_with_mod_filtered);
			fx_eq_low_freq_with_mod_filtered_prev = fx_eq_low_freq_with_mod_filtered;
		}
		if (fx_eq_mid_freq_with_mod_filtered != fx_eq_mid_freq_with_mod_filtered_prev) {
			fx_eq_mid_freq_with_mod_value = powf(10.f, 2.f + 2.f * fx_eq_mid_freq_with_mod_filtered);
			fx_eq_mid_freq_with_mod_filtered_prev = fx_eq_mid_freq_with_mod_filtered;
		}
		if (fx_eq_high_freq_with_mod_filtered != fx_eq_high_freq_with_mod_filtered_prev) {
			fx_eq_high_freq_with_mod_value = 2.f * powf(10.f, 3.f + fx_eq_high_freq_with_mod_filtered);
			fx_eq_high_freq_with_mod_filtered_prev = fx_eq_high_freq_with_mod_filtered;
		}
		fx_eq_mid_q_with_mod_value = 0.2f + 1.8f * fx_eq_mid_q_with_mod_filtered;
		fx_eq_low_gain_with_mod_value = -24.f + 48.f * fx_eq_low_gain_with_mod_filtered;
		fx_eq_mid_gain_with_mod_value = -24.f + 48.f * fx_eq_mid_gain_with_mod_filtered;
		fx_eq_high_gain_with_mod_value = -24.f + 48.f * fx_eq_high_gain_with_mod_filtered;
		fx_eq_mix_with_mod_value = 100.f * fx_eq_mix_with_mod_filtered;

		fx_chorus_delay_value = 30.f * fx_chorus_delay_filtered;
		if (fx_chorus_sync) {
			float target = 1.f / delay_time(tempo, fx_chorus_rate_div);
			if (!(fx_chorus_rate_value > 0.f))
				fx_chorus_rate_value = target;
			else
				fx_chorus_rate_value += (target - fx_chorus_rate_value) * xfxSmooth(20.f, (float)INTERNAL_SAMPLE_RATE);
			fx_chorus_rate_filtered_prev = -1.f;
		}
		else if (fx_chorus_rate_filtered != fx_chorus_rate_filtered_prev) {
			fx_chorus_rate_value = 2.f * powf(10.f, -1.f + 2.f * fx_chorus_rate_filtered);
			fx_chorus_rate_filtered_prev = fx_chorus_rate_filtered;
		}
		fx_chorus_depth_value = 100.f * fx_chorus_depth_filtered;
		fx_chorus_feedback_value = -90.f + 180.f * fx_chorus_feedback_filtered;
		fx_chorus_mix_value = 100.f * fx_chorus_mix_filtered;

		fx_phaser_num_stages_value = fx_phaser_num_stages;
		if (fx_phaser_freq_with_mod_filtered != fx_phaser_freq_with_mod_filtered_prev) {
			fx_phaser_freq_with_mod_value = 1.6f * powf(10.f, 1.f + 3.096910013008056f * fx_phaser_freq_with_mod_filtered);
			fx_phaser_freq_with_mod_filtered_prev = fx_phaser_freq_with_mod_filtered;
		}
		fx_phaser_feedback_with_mod_value = 98.f * fx_phaser_feedback_with_mod_filtered;
		fx_phaser_spread_with_mod_value = 100.f * fx_phaser_spread_with_mod_filtered;
		fx_phaser_mix_with_mod_value = 100.f * fx_phaser_mix_with_mod_filtered;

		fx_dist_amount_1_with_mod_value = 100.f * fx_dist_amount_1_with_mod_filtered;
		fx_dist_tone_1_with_mod_value = -100.f + 200.f * fx_dist_tone_1_with_mod_filtered;
		fx_dist_balance_with_mod_value = -100.f + 200.f * fx_dist_balance_with_mod_filtered;
		fx_dist_amount_2_with_mod_value = 100.f * fx_dist_amount_2_with_mod_filtered;
		fx_dist_tone_2_with_mod_value = -100.f + 200.f * fx_dist_tone_2_with_mod_filtered;
		fx_dist_mix_with_mod_value = 100.f * fx_dist_mix_with_mod_filtered;

		fx_delay_feedback_with_mod_value = 110.f * fx_delay_feedback_with_mod_filtered;
		fx_delay_mod_amt_with_mod_value = 100.f * fx_delay_mod_amt_with_mod_filtered;
		fx_delay_tone_with_mod_value = -100.f + 200.f * fx_delay_tone_with_mod_filtered;
		if (fx_delay_mod_sync) {
			// Glide to the division's rate so a CV step between divisions doesn't jump the LFO.
			float target = 1.f / delay_time(tempo, fx_delay_mod_rate_div);
			if (!(fx_delay_mod_rate_with_mod_value > 0.f))
				fx_delay_mod_rate_with_mod_value = target;
			else
				fx_delay_mod_rate_with_mod_value += (target - fx_delay_mod_rate_with_mod_value) * xfxSmooth(20.f, (float)INTERNAL_SAMPLE_RATE);
			fx_delay_mod_rate_with_mod_filtered_prev = -1.f;
		}
		else if (fx_delay_mod_rate_with_mod_filtered != fx_delay_mod_rate_with_mod_filtered_prev) {
			fx_delay_mod_rate_with_mod_value = 2.f * powf(10.f, -1.f + 2.f * fx_delay_mod_rate_with_mod_filtered);
			fx_delay_mod_rate_with_mod_filtered_prev = fx_delay_mod_rate_with_mod_filtered;
		}
		fx_delay_mix_with_mod_value = 100.f * fx_delay_mix_with_mod_filtered;

		if (fx_reverb_low_time_with_mod_filtered != fx_reverb_low_time_with_mod_filtered_prev) {
			fx_reverb_low_time_with_mod_value = 0.5f * powf(2.f, 6.f * fx_reverb_low_time_with_mod_filtered);
			fx_reverb_low_time_with_mod_filtered_prev = fx_reverb_low_time_with_mod_filtered;
		}
		if (fx_reverb_mid_time_with_mod_filtered != fx_reverb_mid_time_with_mod_filtered_prev) {
			fx_reverb_mid_time_with_mod_value = 0.5f * powf(2.f, 6.f * fx_reverb_mid_time_with_mod_filtered);
			fx_reverb_mid_time_with_mod_filtered_prev = fx_reverb_mid_time_with_mod_filtered;
		}
		if (fx_reverb_crossover_with_mod_filtered != fx_reverb_crossover_with_mod_filtered_prev) {
			fx_reverb_crossover_with_mod_value = 50.f * powf(10.f, 1.301029995663981f * fx_reverb_crossover_with_mod_filtered);
			fx_reverb_crossover_with_mod_filtered_prev = fx_reverb_crossover_with_mod_filtered;
		}
		if (fx_reverb_damping_with_mod_filtered != fx_reverb_damping_with_mod_filtered_prev) {
			fx_reverb_damping_with_mod_value = 1.5f * powf(10.f, 1.166331421766525f * fx_reverb_damping_with_mod_filtered);
			fx_reverb_damping_with_mod_filtered_prev = fx_reverb_damping_with_mod_filtered;
		}
		fx_reverb_delay_with_mod_value = 250.f * fx_reverb_delay_with_mod;
		fx_reverb_mod_amt_with_mod_value = 100.f * fx_reverb_mod_amt_with_mod_filtered;
		if (fx_reverb_mod_sync) {
			float target = 1.f / delay_time(tempo, fx_reverb_mod_rate_div);
			if (!(fx_reverb_mod_rate_with_mod_value > 0.f))
				fx_reverb_mod_rate_with_mod_value = target;
			else
				fx_reverb_mod_rate_with_mod_value += (target - fx_reverb_mod_rate_with_mod_value) * xfxSmooth(20.f, (float)INTERNAL_SAMPLE_RATE);
			fx_reverb_mod_rate_with_mod_filtered_prev = -1.f;
		}
		else if (fx_reverb_mod_rate_with_mod_filtered != fx_reverb_mod_rate_with_mod_filtered_prev) {
			fx_reverb_mod_rate_with_mod_value = 5.f * powf(10.f, -1.f + 1.602059991327963f * fx_reverb_mod_rate_with_mod_filtered);
			fx_reverb_mod_rate_with_mod_filtered_prev = fx_reverb_mod_rate_with_mod_filtered;
		}
		fx_reverb_mix_with_mod_value = 100.f * fx_reverb_mix_with_mod_filtered;
	}
};
