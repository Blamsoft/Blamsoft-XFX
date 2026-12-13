#include <math.h>
#include <stdlib.h>
#include "types.h"
#include "simd.h"
#include "properties.h"
#include "dsp.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "debug.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "eq.h"

eq_t::eq_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (routing) {
    }
    eq = new parametric_eq_t();
}

eq_t::~eq_t() {
    delete eq;
}

void eq_t::reset(void) {
    eq->reset();
}

float4x32 eq_t::tick(int enable, float4x32 input) {
    float4x32 output = input;
    if (enable) {
        output = eq->tick(INTERNAL_SAMPLE_RATE,
                          input,
                          properties->fx_eq_high_gain_with_mod_value,
                          properties->fx_eq_high_freq_with_mod_value,
                          properties->fx_eq_low_gain_with_mod_value,
                          properties->fx_eq_low_freq_with_mod_value,
                          properties->fx_eq_mid_gain_with_mod_value,
                          properties->fx_eq_mid_freq_with_mod_value,
                          properties->fx_eq_mid_q_with_mod_value);
        
        float4x32 mix_vec = {properties->fx_eq_mix_with_mod_filtered, properties->fx_eq_mix_with_mod_filtered, 0.0, 0.0};
        output = (ones - mix_vec)*input + mix_vec*output;
    }
    return output;
}
