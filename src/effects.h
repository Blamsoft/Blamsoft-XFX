#pragma push_macro("min")
#pragma push_macro("max")
#pragma push_macro("fabs")
#undef min
#undef max
#undef fabs
#include <memory>
#pragma pop_macro("fabs")
#pragma pop_macro("max")
#pragma pop_macro("min")

class distortion_t;
class compressor_t;
class eq_t;
class phaser_t;
class delay_t;
class reverb_t;
class chorus_t;

class effects_t {
private:
    // data
    bool cur_effects_1;
    int silence_counter;
    // Each processor owns its delay lines. unique_ptr frees them when the module is deleted.
    std::unique_ptr<distortion_t> distortion_1;
    std::unique_ptr<compressor_t> compressor_1;
    std::unique_ptr<eq_t> eq_1;
    std::unique_ptr<phaser_t> phaser_1;
    std::unique_ptr<delay_t> delay_1;
    std::unique_ptr<reverb_t> reverb_1;
    std::unique_ptr<distortion_t> distortion_2;
    std::unique_ptr<compressor_t> compressor_2;
    std::unique_ptr<eq_t> eq_2;
    std::unique_ptr<phaser_t> phaser_2;
    std::unique_ptr<delay_t> delay_2;
    std::unique_ptr<reverb_t> reverb_2;
    std::unique_ptr<chorus_t> chorus_1;
    std::unique_ptr<chorus_t> chorus_2;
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
    ~effects_t();
    effects_t(const effects_t&) = delete;
    effects_t& operator=(const effects_t&) = delete;
    float4x32 tick(float4x32 input, float4x32 sidechain, bool sidechain_connected);
    void reset(void);
};
