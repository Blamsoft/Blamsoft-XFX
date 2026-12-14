#include "dsp.h"

#define DELAY_UPDATE_DIVIDER 64

// 100 samples at 44.1 kHz, scaled so the reverse crossfade stays about 2.3 ms.
inline int delayRevFadeSamples() {
	int sr = INTERNAL_SAMPLE_RATE > 1 ? INTERNAL_SAMPLE_RATE : 48000;
	int n = (int)(100.0 * (double)sr / 44100.0 + 0.5);
	if (n < 1) n = 1;
	return n;
}

// Feedback-loop saturator. Identity through ±1.6 (8 V). Above that, an odd
// soft knee k + (c-k)*(1-exp(-(x-k)/(c-k))) with k = 1.6 and c = 2.0 (10 V),
// matching value and slope at the knee. Levels inside ±1.6 never touch a transcendental.
float delay_feedback_saturate(float x);

class delay_t {
private:
	// data
    bool rev_time_match;
    TJBox_Float32 l_rev_delay_offset;
    TJBox_Float32 r_rev_delay_offset;
    TJBox_Float32 l_rev_delay_offset_cf;
    TJBox_Float32 r_rev_delay_offset_cf;
    TJBox_Float32 l_rev_crossfade_counter;
    TJBox_Float32 r_rev_crossfade_counter;
	int update_counter;
	TJBox_Float32 iir_new;
	TJBox_Float32 iir_old;
	TJBox_Float32 iir_new_time;
	TJBox_Float32 iir_old_time;
	TJBox_Float32 new_l_delay_time;
	TJBox_Float32 new_r_delay_time;
	TJBox_Float32 delay_feedback_value;
    TJBox_Float32 delay_feedback_value_filtered;
	TJBox_Float32 delay_width_value;
	TJBox_Float32 delay_fb_tone_value;
	TJBox_Float32 delay_fb_pan_value;
	TJBox_Float32 delay_mix_value;
	TJBox_Float32 delay_mix_value_filtered;
    TJBox_Float32 l_delay_time_filtered;
	TJBox_Float32 r_delay_time_filtered;
	TJBox_Float32 lfo_x;
	float dcFbX[2];
	float dcFbY[2];
	float dcOutX[2];
	float dcOutY[2];
	class circular_buffer_mono_t *delay_line_l;
	class circular_buffer_mono_t *delay_line_r;
	class vcf_t *vcf_hp;
	class vcf_t *vcf_hp2;
	class vcf_t *vcf_lp;
	class vcf_t *vcf_lp2;
	TJBox_Float32 filt_frequency;
	TJBox_Float32 delay_fb_tone_value_prev;
    TJBox_Float32 delay_mod_amt_with_mod_filtered_prev;
	bool delay_enable_prev;
	// functions
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
	// Public Interface
	delay_t(data_t const *const properties_init, routing_t *const routing_init);
	~delay_t();
	delay_t(const delay_t&) = delete;
	delay_t& operator=(const delay_t&) = delete;
	float4x32 tick(int enable, float4x32 input);
	void reset(void);
};
