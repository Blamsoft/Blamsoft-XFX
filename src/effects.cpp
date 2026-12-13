#include <math.h>
#include <stdlib.h>
#include "types.h"
#include "simd.h"
#include "properties.h"
#include "dsp.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "distortion.h"
#include "compressor.h"
#include "eq.h"
#include "sin.h"
#include "phaser.h"
#include "delay.h"
#include "reverb.h"
#include "chorus.h"
#include "effects.h"

effects_t::effects_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (properties) {
    }
    if (routing) {
    }
    silence_counter = INTERNAL_SAMPLE_RATE;
    // effects 1
    distortion_1.reset(new distortion_t(properties_init, routing_init));
    compressor_1.reset(new compressor_t(properties_init, routing_init));
    eq_1.reset(new eq_t(properties_init, routing_init));
    phaser_1.reset(new phaser_t(properties_init, routing_init));
    delay_1.reset(new delay_t(properties_init, routing_init));
    reverb_1.reset(new reverb_t(properties_init, routing_init));
    chorus_1.reset(new chorus_t(properties_init));
    // effects 2
    distortion_2.reset(new distortion_t(properties_init, routing_init));
    compressor_2.reset(new compressor_t(properties_init, routing_init));
    eq_2.reset(new eq_t(properties_init, routing_init));
    phaser_2.reset(new phaser_t(properties_init, routing_init));
    delay_2.reset(new delay_t(properties_init, routing_init));
    reverb_2.reset(new reverb_t(properties_init, routing_init));
    chorus_2.reset(new chorus_t(properties_init));
    cur_effects_1 = true;
    crossfade_counter = INTERNAL_SAMPLE_RATE/10;
    // slots prev
    fx_dist_slot_prev = properties->fx_dist_slot;
    fx_phaser_slot_prev = properties->fx_phaser_slot;
    fx_delay_slot_prev = properties->fx_delay_slot;
    fx_eq_slot_prev = properties->fx_eq_slot;
    fx_comp_slot_prev = properties->fx_comp_slot;
    fx_reverb_slot_prev = properties->fx_reverb_slot;
    fx_chorus_slot_prev = properties->fx_chorus_slot;
    // enable prev
    fx_dist_enable_prev = properties->fx_dist_enable;
    fx_phaser_enable_prev = properties->fx_phaser_enable;
    fx_delay_enable_prev = properties->fx_delay_enable;
    fx_eq_enable_prev = properties->fx_eq_enable;
    fx_comp_enable_prev = properties->fx_comp_enable;
    fx_reverb_enable_prev = properties->fx_reverb_enable;
    fx_chorus_enable_prev = properties->fx_chorus_enable;
}

effects_t::~effects_t() = default;

template <typename Fx>
static float4x32 guardEffect(float4x32 y, Fx* fx) {
    if (!xfxFinite(y[0]) || !xfxFinite(y[1])) {
        fx->reset();
        return zeros;
    }
    return y;
}

void effects_t::reset(void) {
    delay_1->reset();
    reverb_1->reset();
    delay_2->reset();
    reverb_2->reset();
    phaser_1->reset();
    phaser_2->reset();
    chorus_1->reset();
    chorus_2->reset();
    distortion_1->reset();
    distortion_2->reset();
    compressor_1->reset();
    compressor_2->reset();
    eq_1->reset();
    eq_2->reset();
}

float4x32 effects_t::tick(float4x32 input, float4x32 sidechain, bool sidechain_connected) {
    if (!xfxFinite(input[0]) || !xfxFinite(input[1]) || my_fabs(input[0]) > 2e-8 || my_fabs(input[1]) > 2e-8) {
        silence_counter = 0;
    }
    float4x32 output = input;
    if (silence_counter < INTERNAL_SAMPLE_RATE) {
        // A change that arrives while a fade is running is held until this one finishes,
        // then it gets its own fade. Restarting mid-fade jumps the output.
        int fade_len = (int)(0.1f * INTERNAL_SAMPLE_RATE);
        if (crossfade_counter >= fade_len && (
            // slots prev
            fx_dist_slot_prev != properties->fx_dist_slot ||
            fx_phaser_slot_prev != properties->fx_phaser_slot ||
            fx_delay_slot_prev != properties->fx_delay_slot ||
            fx_eq_slot_prev != properties->fx_eq_slot ||
            fx_comp_slot_prev != properties->fx_comp_slot ||
            fx_reverb_slot_prev != properties->fx_reverb_slot ||
            fx_chorus_slot_prev != properties->fx_chorus_slot ||
            // enable prev
            fx_dist_enable_prev != properties->fx_dist_enable ||
            fx_phaser_enable_prev != properties->fx_phaser_enable ||
            fx_delay_enable_prev != properties->fx_delay_enable ||
            fx_eq_enable_prev != properties->fx_eq_enable ||
            fx_comp_enable_prev != properties->fx_comp_enable ||
            fx_reverb_enable_prev != properties->fx_reverb_enable ||
            fx_chorus_enable_prev != properties->fx_chorus_enable)) {
            
            crossfade_counter = 0;
            cur_effects_1 = !cur_effects_1;
            // slots fade: the config the main path was running
            fx_dist_slot_fade = fx_dist_slot_prev;
            fx_phaser_slot_fade = fx_phaser_slot_prev;
            fx_delay_slot_fade = fx_delay_slot_prev;
            fx_eq_slot_fade = fx_eq_slot_prev;
            fx_comp_slot_fade = fx_comp_slot_prev;
            fx_reverb_slot_fade = fx_reverb_slot_prev;
            fx_chorus_slot_fade = fx_chorus_slot_prev;
            // enable fade
            fx_dist_enable_fade = fx_dist_enable_prev;
            fx_phaser_enable_fade = fx_phaser_enable_prev;
            fx_delay_enable_fade = fx_delay_enable_prev;
            fx_eq_enable_fade = fx_eq_enable_prev;
            fx_comp_enable_fade = fx_comp_enable_prev;
            fx_reverb_enable_fade = fx_reverb_enable_prev;
            fx_chorus_enable_fade = fx_chorus_enable_prev;
            
            // clear delay and reverb of the copy that is about to go live
            if (cur_effects_1 == true) {
                delay_1->reset();
                reverb_1->reset();
            }
            else {
                delay_2->reset();
                reverb_2->reset();
            }
            // The incoming Distortion copy is cold. Reset it whenever the new config uses it.
            distortion_t* dist_new = cur_effects_1 ? distortion_1.get() : distortion_2.get();
            if (properties->fx_dist_enable) dist_new->reset();

            // prev is the config the main path runs, and it changes only when a fade starts.
            fx_dist_slot_prev = properties->fx_dist_slot;
            fx_phaser_slot_prev = properties->fx_phaser_slot;
            fx_delay_slot_prev = properties->fx_delay_slot;
            fx_eq_slot_prev = properties->fx_eq_slot;
            fx_comp_slot_prev = properties->fx_comp_slot;
            fx_reverb_slot_prev = properties->fx_reverb_slot;
            fx_chorus_slot_prev = properties->fx_chorus_slot;
            fx_dist_enable_prev = properties->fx_dist_enable;
            fx_phaser_enable_prev = properties->fx_phaser_enable;
            fx_delay_enable_prev = properties->fx_delay_enable;
            fx_eq_enable_prev = properties->fx_eq_enable;
            fx_comp_enable_prev = properties->fx_comp_enable;
            fx_reverb_enable_prev = properties->fx_reverb_enable;
            fx_chorus_enable_prev = properties->fx_chorus_enable;
        }
        
        // main signal
        if (cur_effects_1 == true) {
            for (int slot = 0; slot < 7; slot++) {
                if (fx_dist_slot_prev == slot) {
                    output = guardEffect(distortion_1->tick(fx_dist_enable_prev, output), distortion_1.get());
                }
                if (fx_phaser_slot_prev == slot) {
                    output = guardEffect(phaser_1->tick(fx_phaser_enable_prev, output), phaser_1.get());
                }
                if (fx_delay_slot_prev == slot) {
                    output = guardEffect(delay_1->tick(fx_delay_enable_prev, output), delay_1.get());
                }
                if (fx_eq_slot_prev == slot) {
                    output = guardEffect(eq_1->tick(fx_eq_enable_prev, output), eq_1.get());
                }
                if (fx_comp_slot_prev == slot) {
                    output = guardEffect(compressor_1->tick(fx_comp_enable_prev, output, sidechain, sidechain_connected), compressor_1.get());
                }
                if (fx_reverb_slot_prev == slot) {
                    output = guardEffect(reverb_1->tick(fx_reverb_enable_prev, output), reverb_1.get());
                }
                    if (fx_chorus_slot_prev == slot) {
                        output = guardEffect(chorus_1->tick(fx_chorus_enable_prev, output), chorus_1.get());
                    }
            }
        }
        else {
           for (int slot = 0; slot < 7; slot++) {
                if (fx_dist_slot_prev == slot) {
                    output = guardEffect(distortion_2->tick(fx_dist_enable_prev, output), distortion_2.get());
                }
                if (fx_phaser_slot_prev == slot) {
                    output = guardEffect(phaser_2->tick(fx_phaser_enable_prev, output), phaser_2.get());
                }
                if (fx_delay_slot_prev == slot) {
                    output = guardEffect(delay_2->tick(fx_delay_enable_prev, output), delay_2.get());
                }
                if (fx_eq_slot_prev == slot) {
                    output = guardEffect(eq_2->tick(fx_eq_enable_prev, output), eq_2.get());
                }
                if (fx_comp_slot_prev == slot) {
                    output = guardEffect(compressor_2->tick(fx_comp_enable_prev, output, sidechain, sidechain_connected), compressor_2.get());
                }
                if (fx_reverb_slot_prev == slot) {
                    output = guardEffect(reverb_2->tick(fx_reverb_enable_prev, output), reverb_2.get());
                }
                    if (fx_chorus_slot_prev == slot) {
                        output = guardEffect(chorus_2->tick(fx_chorus_enable_prev, output), chorus_2.get());
                    }
            }
        }
        
        // crossfade signal
        if (crossfade_counter < fade_len) {
            float4x32 output_fade = input;
            if (cur_effects_1 == false) {
                for (int slot = 0; slot < 7; slot++) {
                    if (fx_dist_slot_fade == slot) {
                        output_fade = guardEffect(distortion_1->tick(fx_dist_enable_fade, output_fade), distortion_1.get());
                    }
                    if (fx_phaser_slot_fade == slot) {
                        output_fade = guardEffect(phaser_1->tick(fx_phaser_enable_fade, output_fade), phaser_1.get());
                    }
                    if (fx_delay_slot_fade == slot) {
                        output_fade = guardEffect(delay_1->tick(fx_delay_enable_fade, output_fade), delay_1.get());
                    }
                    if (fx_eq_slot_fade == slot) {
                        output_fade = guardEffect(eq_1->tick(fx_eq_enable_fade, output_fade), eq_1.get());
                    }
                    if (fx_comp_slot_fade == slot) {
                        output_fade = guardEffect(compressor_1->tick(fx_comp_enable_fade, output_fade, sidechain, sidechain_connected), compressor_1.get());
                    }
                    if (fx_reverb_slot_fade == slot) {
                        output_fade = guardEffect(reverb_1->tick(fx_reverb_enable_fade, output_fade), reverb_1.get());
                    }
                        if (fx_chorus_slot_fade == slot) {
                            output_fade = guardEffect(chorus_1->tick(fx_chorus_enable_fade, output_fade), chorus_1.get());
                        }
                }
            }
            else {
                for (int slot = 0; slot < 7; slot++) {
                    if (fx_dist_slot_fade == slot) {
                        output_fade = guardEffect(distortion_2->tick(fx_dist_enable_fade, output_fade), distortion_2.get());
                    }
                    if (fx_phaser_slot_fade == slot) {
                        output_fade = guardEffect(phaser_2->tick(fx_phaser_enable_fade, output_fade), phaser_2.get());
                    }
                    if (fx_delay_slot_fade == slot) {
                        output_fade = guardEffect(delay_2->tick(fx_delay_enable_fade, output_fade), delay_2.get());
                    }
                    if (fx_eq_slot_fade == slot) {
                        output_fade = guardEffect(eq_2->tick(fx_eq_enable_fade, output_fade), eq_2.get());
                    }
                    if (fx_comp_slot_fade  == slot) {
                        output_fade = guardEffect(compressor_2->tick(fx_comp_enable_fade, output_fade, sidechain, sidechain_connected), compressor_2.get());
                    }
                    if (fx_reverb_slot_fade == slot) {
                        output_fade = guardEffect(reverb_2->tick(fx_reverb_enable_fade, output_fade), reverb_2.get());
                    }
                        if (fx_chorus_slot_fade == slot) {
                            output_fade = guardEffect(chorus_2->tick(fx_chorus_enable_fade, output_fade), chorus_2.get());
                        }
                }
            }
            TJBox_Float32 fader = crossfade_counter/(0.1f*INTERNAL_SAMPLE_RATE);
            float4x32 fader_vec = {fader, fader, fader, fader};
            output = (ones - fader_vec)*output_fade + fader_vec*output;
            crossfade_counter++;
        }
        
        silence_counter++;
        if (my_fabs(output[0]) > 2e-8 || my_fabs(output[1]) > 2e-8) {
            silence_counter = 0;
        }
    }
    if (output[0] != 0.f && my_fabs(output[0]) < 1e-15f) output[0] = 0.f;
    if (output[1] != 0.f && my_fabs(output[1]) < 1e-15f) output[1] = 0.f;
    if (!xfxFinite(output[0]) || !xfxFinite(output[1])) {
        reset();
        output = zeros;
    }
    return output;
}
