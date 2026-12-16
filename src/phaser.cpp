#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"
#include "simd.h"
#include "properties.h"
#include "dsp.h"
#include "lfos.h"
#include "debug.h"
#include "routing.h"
#include "sin.h"
#include "circular.h"
#include "oversample.h"
#include "resample.h"
#include "vcf.h"
#include "circular_mono.h"
#include "phaser.h"

phaser_lfo_t::~phaser_lfo_t() {
    delete my_rand;
}

// Chorus mode (stage 7) crossfades the delay read across a jump.
// A 0.05 sample/sample cap at depth 0.5 moves 0.004*fs samples and
// takes 80 ms, at 1 Hz and at 10 Hz. This edge is 3 ms at either rate.
static void phaserDelayJump(float& from, float& to, float& fade, float target, float fadeStep) {
    float delta = target - to;
    if (delta > 1.f || delta < -1.f) {
        float w = fade;
        if (w < 0.f) w = 0.f;
        else if (w > 1.f) w = 1.f;
        from = from + w * (to - from);
        to = target;
        fade = 0.f;
    }
    else {
        to = target;
        if (fade < 1.f) {
            fade += fadeStep;
            if (fade > 1.f) fade = 1.f;
        }
        if (fade >= 1.f)
            from = to;
    }
}

static float phaserDelayRead(circular_buffer_mono_t* line, float from, float to, float fade) {
    if (fade >= 1.f)
        return line->delayed_cubic(to);
    float ang = fade * 1.5707963f;
    return cosf(ang) * line->delayed_cubic(from) + sinf(ang) * line->delayed_cubic(to);
}

static float phaserMidiHz(float hz) {
    if (!(hz > 1.f)) hz = 1.f;
    return 69.0f + 12.0f*log10f(hz/440.0f)/0.30102999566398119521373889472449f;
}

// Stage tops were chosen for 48 kHz (up to 16 kHz, and stage 6 at Nyquist).
// At 24 kHz those sit past the tan pole. Keep each sweep inside kMaxCutoffRatio*fs.
static void phaserApfRange(float fs, float* mn, float* mx) {
    if (!(fs > 1.f)) fs = 48000.f;
    float cap = kMaxCutoffRatio * fs;
    static const float kMin[6] = {16.f, 33.f, 48.f, 98.f, 160.f, 260.f};
    static const float kMax[6] = {1600.f, 3300.f, 4800.f, 9800.f, 16000.f, 1.0e9f};
    for (int i = 0; i < 6; i++) {
        float lo = kMin[i];
        float hi = kMax[i];
        if (lo > cap) lo = cap;
        if (hi > cap) hi = cap;
        if (hi < lo) hi = lo;
        mn[i] = phaserMidiHz(lo);
        mx[i] = phaserMidiHz(hi);
    }
}

phaser_t::phaser_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    my_counter = 0;
    lfo_sample_left = 0.0;
    lfo_sample_right = 0.0;
    lfo_sample_left_filtered = 0.0;
    lfo_sample_right_filtered = 0.0;
    lfo_freq_smooth = 0.0;
    dcFbX[0] = dcFbX[1] = dcFbY[0] = dcFbY[1] = 0.f;
    dcOutX[0] = dcOutX[1] = dcOutY[0] = dcOutY[1] = 0.f;
    spreadGain = 1.f;
    delayFromL = delayFromR = 0.f;
    delayToL = delayToR = 0.f;
    delayFadeL = delayFadeR = 1.f;
    delayFadeInit = false;
    for (int i = 0; i < 6; i++) {
        apfs_l[i] = new apf_t();
        apfs_r[i] = new apf_t();
    }
    lfo = new phaser_lfo_t();
    feedback_sample = zeros;
    phaserApfRange((float)INTERNAL_SAMPLE_RATE, apf_midi_nums_min, apf_midi_nums_max);
    // Oversampling
    //in_samples = new circular_buffer_t();
    //up_samples = new circular_buffer_t();
    //filt_samples = new circular_buffer_t();
    //out_samples = new circular_buffer_t();
    //oversampler = new oversample_t();
    // Chorus
    delay_line_l = new circular_buffer_mono_t(false);
    delay_line_r = new circular_buffer_mono_t(false);
    vcf = new vcf_t();
}

phaser_t::~phaser_t() {
    for (int i = 0; i < 6; i++) {
        delete apfs_l[i];
        delete apfs_r[i];
    }
    delete lfo;
    delete delay_line_l;
    delete delay_line_r;
    delete vcf;
}

void phaser_t::reset(void) {
    lfo->reset();
    for (int i = 0; i < 6; i++) {
        apfs_l[i]->reset();
        apfs_r[i]->reset();
    }
    delay_line_l->clear();
    delay_line_r->clear();
    vcf->reset();
    my_counter = 0;
    lfo_sample_left = 0.f;
    lfo_sample_right = 0.f;
    lfo_sample_left_filtered = 0.f;
    lfo_sample_right_filtered = 0.f;
    lfo_freq_smooth = 0.f;
    dcFbX[0] = dcFbX[1] = dcFbY[0] = dcFbY[1] = 0.f;
    dcOutX[0] = dcOutX[1] = dcOutY[0] = dcOutY[1] = 0.f;
    spreadGain = 1.f;
    delayFromL = delayFromR = 0.f;
    delayToL = delayToR = 0.f;
    delayFadeL = delayFadeR = 1.f;
    delayFadeInit = false;
    feedback_sample = zeros;
}

float4x32 phaser_t::tick(int enable, float4x32 input) {
    float4x32 output = input;
    if (enable) {
        // A non-finite input or feedback sample latches in the allpasses. Drop it and clear.
        //int oversample_factor = 1;
        if (my_counter % PHASER_UPDATE_DIVIDER == 0) {
            my_counter = 0;
            phaserApfRange((float)INTERNAL_SAMPLE_RATE, apf_midi_nums_min, apf_midi_nums_max);
            TJBox_Float32 lfo_freq;
            if (properties->fx_phaser_free) {
                lfo_freq = properties->fx_phaser_rate_hz;
            }
            else {
            float tempo = properties->tempo;
            if (!(tempo > 1e-3f)) tempo = 1e-3f;
            lfo_freq = tempo/60.f/4.f;
            switch (properties->fx_phaser_rate) {
                case FX_PHASER_RATE_32_4 :
                    lfo_freq /= 32.0f/4;
                    break;
                case FX_PHASER_RATE_16_4 :
                    lfo_freq /= 16.0f/4;
                    break;
                case FX_PHASER_RATE_12_4 :
                    lfo_freq /= 12.0f/4;
                    break;
                case FX_PHASER_RATE_8_4 :
                    lfo_freq /= 8.0f/4;
                    break;
                case FX_PHASER_RATE_7_4 :
                    lfo_freq /= 7.0f/4;
                    break;
                case FX_PHASER_RATE_3_2 :
                    lfo_freq /= 3.0f/2;
                    break;
                case FX_PHASER_RATE_5_4 :
                    lfo_freq /= 5.0f/4;
                    break;
                case FX_PHASER_RATE_4_4 :
                    lfo_freq /= 4.0f/4;
                    break;
                case FX_PHASER_RATE_3_4 :
                    lfo_freq /= 3.0f/4;
                    break;
                case FX_PHASER_RATE_1_2 :
                    lfo_freq /= 1.0f/2;
                    break;
                case FX_PHASER_RATE_3_8 :
                    lfo_freq /= 3.0f/8;
                    break;
                case FX_PHASER_RATE_1_4 :
                    lfo_freq /= 1.0f/4;
                    break;
                case FX_PHASER_RATE_3_16 :
                    lfo_freq /= 3.0f/16;
                    break;
                case FX_PHASER_RATE_1_4T :
                    lfo_freq /= 1.0f/6;
                    break;
                case FX_PHASER_RATE_1_8 :
                    lfo_freq /= 1.0f/8;
                    break;
                case FX_PHASER_RATE_3_32 :
                    lfo_freq /= 3.0f/32;
                    break;
                case FX_PHASER_RATE_1_8T :
                    lfo_freq /= 1.0f/12;
                    break;
                case FX_PHASER_RATE_1_16 :
                    lfo_freq /= 1.0f/16;
                    break;
                case FX_PHASER_RATE_1_16T :
                    lfo_freq /= 1.0f/24;
                    break;
                case FX_PHASER_RATE_1_32 :
                    lfo_freq /= 1.0f/32;
                    break;
                case FX_PHASER_RATE_1_64 :
                    lfo_freq /= 1.0f/64;
                    break;
                case FX_PHASER_RATE_1_128 :
                    lfo_freq /= 1.0f/128;
                    break;
            }
            }
            lfo_freq *= fastpow2((127.0f/24)*routing->destination_phaser_rate_value(routing->cur_voice));
            if (!(lfo_freq > 1e-4f)) lfo_freq = 1e-4f;
            // Glide between division (or free) rates. A hard jump clicks the sweep.
            if (!(lfo_freq_smooth > 0.f))
                lfo_freq_smooth = lfo_freq;
            else {
                float a = 1.f - expf(-1.f / (0.025f * (float)INTERNAL_SAMPLE_RATE));
                lfo_freq_smooth += (lfo_freq - lfo_freq_smooth) * a;
            }
            bool gliding = fabsf(lfo_freq_smooth - lfo_freq) > 0.02f * lfo_freq;
            TJBox_Float32 beat = properties->play_pos/4/240/16;
            float tempoPhase = properties->tempo;
            if (!(tempoPhase > 1e-3f)) tempoPhase = 1e-3f;
            float lfoPhase = lfo_freq;
            if (!(lfoPhase > 1e-4f)) lfoPhase = 1e-4f;
            TJBox_Float32 divider = tempoPhase/60.f/lfoPhase;
            if (!(divider > 1e-6f)) divider = 1.f;
            TJBox_Float32 x = fmodf(beat, divider)/divider;
            if (!(x >= 0.f) || !(x <= 1.f)) x = 0.f;
            if (properties->fx_phaser_free || gliding || routing->destination_phaser_rate_connected() || properties->fx_phaser_num_stages_value > 6) {
                lfo->tick(INTERNAL_SAMPLE_RATE, PHASER_UPDATE_DIVIDER*lfo_freq_smooth);
            }
            else {
                lfo->set_x(x);
            }
            if (properties->fx_phaser_shape == FX_PHASER_SHAPE_SINE) {
                lfo_sample_left  = lfo->sin_sample(0.0);
                TJBox_Float32 offset = 0.0;
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    offset = 0.00;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_90_DEGREES) {
                    offset = 0.25;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_180_DEGREES) {
                    offset = 0.50;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_270_DEGREES) {
                    offset = 0.75;
                }
                offset += routing->destination_phaser_offset_value(routing->cur_voice);
                if (offset < 0.0) {
                    offset = 0.0;
                }
                else if (offset > 1.0) {
                    offset = 1.0;
                }
                lfo_sample_right = lfo->sin_sample(offset);
            }
            else if (properties->fx_phaser_shape == FX_PHASER_SHAPE_TRI) {
                lfo_sample_left = lfo->tri_sample(0.0);
                TJBox_Float32 offset = 0.0;
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    offset = 0.00;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_90_DEGREES) {
                    offset = 0.25;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_180_DEGREES) {
                    offset = 0.50;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_270_DEGREES) {
                    offset = 0.75;
                }
                offset += routing->destination_phaser_offset_value(routing->cur_voice);
                if (offset < 0.0) {
                    offset = 0.0;
                }
                else if (offset > 1.0) {
                    offset = 1.0;
                }
                lfo_sample_right = lfo->tri_sample(offset);
            }
            else if (properties->fx_phaser_shape == FX_PHASER_SHAPE_SAW) {
                lfo_sample_left = lfo->saw_sample(0.0);
                TJBox_Float32 offset = 0.0;
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    offset = 0.00;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_90_DEGREES) {
                    offset = 0.25;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_180_DEGREES) {
                    offset = 0.50;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_270_DEGREES) {
                    offset = 0.75;
                }
                offset += routing->destination_phaser_offset_value(routing->cur_voice);
                if (offset < 0.0) {
                    offset = 0.0;
                }
                else if (offset > 1.0) {
                    offset = 1.0;
                }
                lfo_sample_right = lfo->saw_sample(offset);
            }
            else if (properties->fx_phaser_shape == FX_PHASER_SHAPE_SQUARE) {
                lfo_sample_left = lfo->square_sample(0.0);
                TJBox_Float32 offset = 0.0;
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    offset = 0.00;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_90_DEGREES) {
                    offset = 0.25;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_180_DEGREES) {
                    offset = 0.50;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_270_DEGREES) {
                    offset = 0.75;
                }
                offset += routing->destination_phaser_offset_value(routing->cur_voice);
                if (offset < 0.0) {
                    offset = 0.0;
                }
                else if (offset > 1.0) {
                    offset = 1.0;
                }
                lfo_sample_right = lfo->square_sample(offset);
            }
            else if (properties->fx_phaser_shape == FX_PHASER_SHAPE_RANDOM) {
                float4x32 lfo_samples = lfo->rand_sample();
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    lfo_sample_left = lfo_samples[0];
                    lfo_sample_right = lfo_samples[0];
                }
                else {
                    lfo_sample_left = lfo_samples[0];
                    lfo_sample_right = lfo_samples[1];
                }
            }
            if (properties->fx_phaser_shape == FX_PHASER_SHAPE_OFF) {
                TJBox_Float32 offset = 0.0;
                if (properties->fx_phaser_offset == FX_PHASER_OFFSET_0_DEGREES) {
                    offset = 0.00;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_90_DEGREES) {
                    offset = 0.25;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_180_DEGREES) {
                    offset = 0.50;
                }
                else if (properties->fx_phaser_offset == FX_PHASER_OFFSET_270_DEGREES) {
                    offset = -0.25;
                }
                offset += routing->destination_phaser_offset_value(routing->cur_voice);
                lfo_sample_left = properties->fx_phaser_freq_with_mod_filtered;
                lfo_sample_right = properties->fx_phaser_freq_with_mod_filtered + offset;
                if (lfo_sample_right > 1.0) {
                    lfo_sample_right = 1.0;
                }
                else if (lfo_sample_right < 0.0) {
                    lfo_sample_right = 0.0;
                }
            }
            else if (properties->fx_phaser_num_stages_value != FX_PHASER_NUM_STAGES_MAX) {
                lfo_sample_left = properties->fx_phaser_freq_with_mod_filtered + (1 - properties->fx_phaser_freq_with_mod_filtered)*(0.5f + 0.5f*lfo_sample_left);
                lfo_sample_right = properties->fx_phaser_freq_with_mod_filtered + (1 - properties->fx_phaser_freq_with_mod_filtered)*(0.5f + 0.5f*lfo_sample_right);
            }
            // Spread scales the left/right sweep difference. At 0% both sides use one sweep.
            {
                float spread01 = properties->fx_phaser_spread_with_mod_value * 0.01f;
                if (spread01 < 0.f) spread01 = 0.f;
                else if (spread01 > 1.f) spread01 = 1.f;
                lfo_sample_right = lfo_sample_left + spread01 * (lfo_sample_right - lfo_sample_left);
            }
            //TJBox_Float32 apf_fcs[6];
            //apf_fcs[0] = 16  + (1600  - 16 )*lfo_sample_left_filtered;
            //apf_fcs[1] = 33  + (3300  - 33 )*lfo_sample_left_filtered;
            //apf_fcs[2] = 48  + (4800  - 48 )*lfo_sample_left_filtered;
            //apf_fcs[3] = 98  + (9800  - 98 )*lfo_sample_left_filtered;
            //apf_fcs[4] = 160 + (16000 - 160)*lfo_sample_left_filtered;
            //apf_fcs[5] = 260 + (26000  - 260)*lfo_sample;
            //apf_fcs[5] = 260 + (INTERNAL_SAMPLE_RATE/2 - 260)*lfo_sample_left_filtered;
            //TJBox_Float32 apf_fcs_quad[6];
            //apf_fcs_quad[0] = 16  + (1600  - 16 )*lfo_sample_right_filtered;
            //apf_fcs_quad[1] = 33  + (3300  - 33 )*lfo_sample_right_filtered;
            //apf_fcs_quad[2] = 48  + (4800  - 48 )*lfo_sample_right_filtered;
            //apf_fcs_quad[3] = 98  + (9800  - 98 )*lfo_sample_right_filtered;
            //apf_fcs_quad[4] = 160 + (16000 - 160)*lfo_sample_right_filtered;
            //apf_fcs_quad[5] = 260 + (26000  - 260)*lfo_sample_quad;
            //apf_fcs_quad[5] = 260 + (INTERNAL_SAMPLE_RATE/2 - 260)*lfo_sample_right_filtered;
        }
        my_counter++;
        // SAW, SQUARE and RANDOM jump a full cycle. A slower glide keeps that edge from ticking.
        float lfo_keep = (properties->fx_phaser_shape == FX_PHASER_SHAPE_SAW
            || properties->fx_phaser_shape == FX_PHASER_SHAPE_SQUARE
            || properties->fx_phaser_shape == FX_PHASER_SHAPE_RANDOM) ? 0.99f : 0.9f;
        lfo_sample_left_filtered = lfo_keep*lfo_sample_left_filtered + (1.f - lfo_keep)*lfo_sample_left;
        lfo_sample_right_filtered = lfo_keep*lfo_sample_right_filtered + (1.f - lfo_keep)*lfo_sample_right;
        float4x32 feedback_amount_vec = {0.01f*properties->fx_phaser_feedback_with_mod_value, 0.01f*properties->fx_phaser_feedback_with_mod_value, 0.0, 0.0};
        if (properties->fx_phaser_num_stages_value <= 6) {
            // Phaser
            //in_samples->pushSample(input);
            //oversampler->upsample(in_samples, up_samples, oversample_factor);
            //while (up_samples->offset() > 0) {
            float4x32 input_up = input; //up_samples->popSample();
            float4x32 output_up = input_up + feedback_amount_vec*feedback_sample;
            for (int i = 0; i < properties->fx_phaser_num_stages_value; i++) {
                //output_up[0] = apfs_l[i]->tick(oversample_factor*INTERNAL_SAMPLE_RATE, apf_fcs[i], output_up[0]);
                //output_up[1] = apfs_r[i]->tick(oversample_factor*INTERNAL_SAMPLE_RATE, apf_fcs_quad[i], output_up[1]);
                TJBox_Float32 midi_num = apf_midi_nums_min[i] + lfo_sample_left_filtered*(apf_midi_nums_max[i] - apf_midi_nums_min[i]);
                TJBox_Float32 midi_num_quad = apf_midi_nums_min[i] + lfo_sample_right_filtered*(apf_midi_nums_max[i] - apf_midi_nums_min[i]);
                output_up[0] = apfs_l[i]->tick_midi(INTERNAL_SAMPLE_RATE, midi_num, output_up[0]);
                output_up[1] = apfs_r[i]->tick_midi(INTERNAL_SAMPLE_RATE, midi_num_quad, output_up[1]);
            }
            //filt_samples->pushSample(output_up);
            feedback_sample = output_up;
            feedback_sample[0] = dcBlock(feedback_sample[0], dcFbX[0], dcFbY[0], (float)INTERNAL_SAMPLE_RATE);
            feedback_sample[1] = dcBlock(feedback_sample[1], dcFbX[1], dcFbY[1], (float)INTERNAL_SAMPLE_RATE);
            //}
            //oversampler->downsample(filt_samples, out_samples, oversample_factor);
            output = output_up; //out_samples->popSample();
        }
        else {
            // Chorus. The raw square, not the 0.99 smoother: that smoother
            // is what keeps the allpass stages from stepping, and on this
            // path it would already smear the edge for about 10 ms.
            TJBox_Float32 base_delay_samples = 0.008f*INTERNAL_SAMPLE_RATE;
            TJBox_Float32 samples_mod_left = 0.5f*properties->fx_phaser_freq_with_mod_filtered*lfo_sample_left*base_delay_samples;
            TJBox_Float32 samples_mod_right = 0.5f*properties->fx_phaser_freq_with_mod_filtered*lfo_sample_right*base_delay_samples;
            TJBox_Float32 delay_l = base_delay_samples + samples_mod_left;
            if (delay_l < 2.0) {
                delay_l = 2.0;
            }
            TJBox_Float32 delay_r = base_delay_samples + samples_mod_right;
            if (delay_r < 2.0) {
                delay_r = 2.0;
            }
            float fadeStep = 1.f / (0.003f * (float)INTERNAL_SAMPLE_RATE);
            if (fadeStep > 1.f)
                fadeStep = 1.f;
            if (!delayFadeInit) {
                delayFromL = delayToL = delay_l;
                delayFromR = delayToR = delay_r;
                delayFadeL = delayFadeR = 1.f;
                delayFadeInit = true;
            }
            else {
                phaserDelayJump(delayFromL, delayToL, delayFadeL, delay_l, fadeStep);
                phaserDelayJump(delayFromR, delayToR, delayFadeR, delay_r, fadeStep);
            }
            TJBox_Float32 l_delayed = phaserDelayRead(delay_line_l, delayFromL, delayToL, delayFadeL);
            TJBox_Float32 r_delayed = phaserDelayRead(delay_line_r, delayFromR, delayToR, delayFadeR);
            l_delayed = dcBlock(l_delayed, dcFbX[0], dcFbY[0], (float)INTERNAL_SAMPLE_RATE);
            r_delayed = dcBlock(r_delayed, dcFbX[1], dcFbY[1], (float)INTERNAL_SAMPLE_RATE);
            delay_line_l->pushSample(input[0] + feedback_amount_vec[0]*l_delayed);
            delay_line_r->pushSample(input[1] + feedback_amount_vec[1]*r_delayed);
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
            output[0] = chorus_out_l;
            output[1] = chorus_out_r;
        }
        {
            float wetL = output[0];
            float wetR = output[1];
            wetL = dcBlock(wetL, dcOutX[0], dcOutY[0], (float)INTERNAL_SAMPLE_RATE);
            wetR = dcBlock(wetR, dcOutX[1], dcOutY[1], (float)INTERNAL_SAMPLE_RATE);
            float spread01 = properties->fx_phaser_spread_with_mod_value * 0.01f;
            stereoSpread(spread01, wetL, wetR, spreadGain);
            output[0] = wetL;
            output[1] = wetR;
        }
        float4x32 wet = output;
        if (properties->fx_phaser_num_stages_value <= 6) {
            float4x32 mix_vec = {0.5f*0.01f*properties->fx_phaser_mix_with_mod_value, 0.5f*0.01f*properties->fx_phaser_mix_with_mod_value, 0.0, 0.0};
            output = (ones - mix_vec)*input + mix_vec*wet;
        }
        else {
            float4x32 mix_vec = {0.01f*properties->fx_phaser_mix_with_mod_value, 0.01f*properties->fx_phaser_mix_with_mod_value, 0.0, 0.0};
            output = (ones - mix_vec)*input + mix_vec*wet;
        }
    }
    return output;
}
