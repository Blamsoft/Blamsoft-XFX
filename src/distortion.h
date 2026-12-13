class distortion_t {
private:
    TJBox_Float32 amount_1;
    TJBox_Float32 amount_2;
    // Oversampling
    circular_buffer_t *in_samples;
    circular_buffer_t *up_samples;
    circular_buffer_t *dist_samples;
    circular_buffer_t *out_samples;
    oversample_t *oversampler;
    TJBox_Float32 dec_counter_1;
    TJBox_Float32 dec_counter_2;
    float4x32 dec_output_1;
    float4x32 dec_output_2;
    TJBox_Float32 tone_frequency_1;
    TJBox_Float32 tone_frequency_2;
    TJBox_Float32 fx_dist_tone_1_value_prev;
    TJBox_Float32 fx_dist_tone_2_value_prev;
    float dcX[2];
    float dcY[2];
    vcf_t *vcf_hp_1;
    vcf_t *vcf_hp_2;
    vcf_t *vcf_lp_1;
    vcf_t *vcf_lp_2;
    // functions
    float4x32 saturate(float4x32 input);
    float4x32 soft_clip(float4x32 input);
    float4x32 hard_clip(float4x32 input);
    float4x32 sine(float4x32 input);
    float4x32 fold_back(float4x32 input);
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
    // Public Interface
    distortion_t(data_t const *const properties_init, routing_t *const routing_init);
    ~distortion_t();
    distortion_t(const distortion_t&) = delete;
    distortion_t& operator=(const distortion_t&) = delete;
    float4x32 tick(int enable, float4x32 input);
    void reset(void);
};
