class effects_t {
private:
    // data
    bool cur_effects_1;
    int silence_counter;
    class distortion_t *distortion_1;
    class compressor_t *compressor_1;
    class eq_t *eq_1;
    class phaser_t *phaser_1;
    class delay_t *delay_1;
    class reverb_t *reverb_1;
    class distortion_t *distortion_2;
    class compressor_t *compressor_2;
    class eq_t *eq_2;
    class phaser_t *phaser_2;
    class delay_t *delay_2;
    class reverb_t *reverb_2;
    class chorus_t *chorus_1;
    class chorus_t *chorus_2;
    int crossfade_counter;
    // slots prev
    int fx_dist_slot_prev;
    int fx_phaser_slot_prev;
    int fx_delay_slot_prev;
    int fx_eq_slot_prev;
    int fx_comp_slot_prev;
    int fx_reverb_slot_prev;
    int fx_chorus_slot_prev;
    // enable prev
    int fx_dist_enable_prev;
    int fx_phaser_enable_prev;
    int fx_delay_enable_prev;
    int fx_eq_enable_prev;
    int fx_comp_enable_prev;
    int fx_reverb_enable_prev;
    int fx_chorus_enable_prev;
    // slots fade
    int fx_dist_slot_fade;
    int fx_phaser_slot_fade;
    int fx_delay_slot_fade;
    int fx_eq_slot_fade;
    int fx_comp_slot_fade;
    int fx_reverb_slot_fade;
    int fx_chorus_slot_fade;
    // enable fade
    int fx_dist_enable_fade;
    int fx_phaser_enable_fade;
    int fx_delay_enable_fade;
    int fx_eq_enable_fade;
    int fx_comp_enable_fade;
    int fx_reverb_enable_fade;
    int fx_chorus_enable_fade;
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
    // Public Interface
    effects_t(data_t const *const properties_init, routing_t *const routing_init);
    float4x32 tick(float4x32 input, float4x32 sidechain, bool sidechain_connected);
    void reset(void);
};
