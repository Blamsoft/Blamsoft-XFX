#define CHORUS_UPDATE_DIVIDER 64

class chorus_t {
private:
	// data
	int silence_counter;
	int update_counter;
	TJBox_Float32 lfo_x;
	class circular_buffer_mono_t *delay_line_l;
	class circular_buffer_mono_t *delay_line_r;
	class vcf_t *vcf;
	bool chorus_enable_prev;
	float4x32 iir_new_vec;
	float4x32 iir_old_vec;
	float4x32 values;
	float4x32 values_filtered;
	TJBox_Float32 chorus_rate_value;
	float dcFbX[2];
	float dcFbY[2];
	float dcOutX[2];
	float dcOutY[2];
	float spreadGain;
	float delayHoldL;
	float delayHoldR;
	bool delayHoldInit;
	// functions
	TJBox_Float32 triangle_sample(TJBox_Float32 x);
	// GUI Interface
	class data_t const *const properties;
public:
	// data
	int velocity;
	TJBox_Float32 random;
	TJBox_Float32 *note_number;
	int voice;
	// Public Interface
	chorus_t(data_t const *const properties_init);
	~chorus_t();
	chorus_t(const chorus_t&) = delete;
	chorus_t& operator=(const chorus_t&) = delete;
	float4x32 tick(int enable, float4x32 input);
	void reset(void);
};
