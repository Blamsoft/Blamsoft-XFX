#include "dsp.h"

#define PHASER_UPDATE_DIVIDER 1

class apf_t {
private:
    TJBox_Float32 a0, a1, a2;
    TJBox_Float32 b1, b2;
    TJBox_Float32 y1, y2;
    TJBox_Float32 x1, x2;
    TJBox_Float32 fc_prev;
    TJBox_Float32 midi_num_prev;
public:
    apf_t() {
        x1 = x2 = 0.0;
        y1 = y2 = 0.0;
        a0 = a1 = a2 = 0.0;
        b1 = b2 = 0.0;
        midi_num_prev = -1.0;
        fc_prev = -1.0;
    }
    void reset(void) {
        x1 = x2 = 0.0;
        y1 = y2 = 0.0;
        a0 = a1 = a2 = 0.0;
        b1 = b2 = 0.0;
        midi_num_prev = -1.0;
        fc_prev = -1.0;
    }
    inline TJBox_Float32 tick(int fs, TJBox_Float32 fc, TJBox_Float32 x0) {
        if (!xfxFinite(x0)) {
            reset();
            return 0.f;
        }
        if (fc != fc_prev) {
            if (!xfxFinite(fc) || fs < 1) {
                reset();
                return 0.f;
            }
            TJBox_Float32 t = tan_lookup(PI*fc/fs);
            TJBox_Float32 alpha = (!xfxFinite(t) || t == -1.f) ? 0.f : (t - 1.f)/(t + 1.f);
            if (!xfxFinite(alpha)) {
                reset();
                return 0.f;
            }
            a0 = alpha;
            a1 = 1.0f;
            a2 = 0.0;
            b1 = alpha;
            b2 = 0.0;
            fc_prev = fc;
        }
        // Pirkle Effects page 157
        //TJBox_Float32 y0 = a0*x0 + a1*x1 + a2*x2 - b1*y1 - b2*y2;
        TJBox_Float32 y0 = a0*x0 + a1*x1 - b1*y1;
        if (!xfxFinite(y0)) {
            reset();
            return 0.f;
        }
        //y2 = y1;
        y1 = y0;
        //x2 = x1;
        x1 = x0;
        return y0;
    }
    inline TJBox_Float32 tick_midi(int fs, TJBox_Float32 midi_num, TJBox_Float32 x0) {
        if (!xfxFinite(x0)) {
            reset();
            return 0.f;
        }
        if (midi_num != midi_num_prev) {
            if (!xfxFinite(midi_num) || fs < 1) {
                reset();
                return 0.f;
            }
            TJBox_Float32 fc = 440*fastpow2((midi_num-69.0f)/12.0f);
            TJBox_Float32 t = tan_lookup(PI*fc/fs);
            TJBox_Float32 alpha = (!xfxFinite(t) || t == -1.f) ? 0.f : (t - 1.f)/(t + 1.f);
            if (!xfxFinite(alpha)) {
                reset();
                return 0.f;
            }
            a0 = alpha;
            a1 = 1.0f;
            a2 = 0.0;
            b1 = alpha;
            b2 = 0.0;
            midi_num_prev = midi_num;
        }
        // Pirkle Effects page 157
        //TJBox_Float32 y0 = a0*x0 + a1*x1 + a2*x2 - b1*y1 - b2*y2;
        TJBox_Float32 y0 = a0*x0 + a1*x1 - b1*y1;
        if (!xfxFinite(y0)) {
            reset();
            return 0.f;
        }
        y2 = y1;
        y1 = y0;
        x2 = x1;
        x1 = x0;
        return y0;
    }
};

class phaser_lfo_t {
private:
    TJBox_Float32 x;
    TJBox_Float32 x_prev;
    float4x32 my_rand_hold;
    my_rand_t *my_rand;
public:
    
    phaser_lfo_t() {
        x = 0.0;
        x_prev = 0.0;
        my_rand = new my_rand_t();
        my_rand_hold = zeros;
    }
    ~phaser_lfo_t();
    phaser_lfo_t(const phaser_lfo_t&) = delete;
    phaser_lfo_t& operator=(const phaser_lfo_t&) = delete;
    
    void set_x(TJBox_Float32 x_new) {
        if (!xfxFinite(x_new)) x = 0.f;
        else x = x_new - floorf(x_new);
    }
    
    TJBox_Float32 sin_sample(TJBox_Float32 offset) {
        TJBox_Float32 x_offset = x + offset;
        x_offset -= (int)x_offset;
        TJBox_Float32 output = sin_lookup(x_offset);
        return output;
    }
    
    TJBox_Float32 tri_sample(TJBox_Float32 offset) {
        TJBox_Float32 x_offset = x + offset;
        x_offset -= (int)x_offset;
        TJBox_Float32 output = 0.0;
        TJBox_Float32 duty = 0.5f;
        if (x_offset < 0.5*duty) {
            // going up
            TJBox_Float32 t = x_offset/(0.5f*duty);
            output = t;
        }
        else if (x_offset < 0.5) {
            // going down
            TJBox_Float32 t = (x_offset - 0.5f*duty)/(0.5f - 0.5f*duty);
            output = 1.0f - t;
        }
        else if (x_offset < 1.0f - 0.5f*duty) {
            // going down
            TJBox_Float32 t = (x_offset - 0.5f)/(1.0f - 0.5f*duty - 0.5f);
            output = -t;
        }
        else {
            // going up
            TJBox_Float32 t = (x_offset - (1.0f - 0.5f*duty))/(1.0f - (1.0f - 0.5f*duty));
            output = -1.0f + t;
        }
        return output;
    }
    
    TJBox_Float32 saw_sample(TJBox_Float32 offset) {
        TJBox_Float32 x_offset = x + offset;
        x_offset -= (int)x_offset;
        TJBox_Float32 output = -1.0f + 2.0f*x_offset;
        return output;
    }
    
    TJBox_Float32 square_sample(TJBox_Float32 offset) {
        TJBox_Float32 x_offset = x + offset;
        x_offset -= (int)x_offset;
        TJBox_Float32 output = -1.0f;
        if (x_offset > 0.5f) {
            output = 1.0f;
        }
        return output;
    }
    
    float4x32 rand_sample(void) {
        if (x < x_prev) {
            my_rand_hold[0] = -1.0f + 2.0f*my_rand->tick();
            my_rand_hold[1] = -1.0f + 2.0f*my_rand->tick();
        }
        x_prev = x;
        return my_rand_hold;
    }
    
    void tick(int system_sample_rate, TJBox_Float32 freq) {
        x = xfxAdvancePhase(x, freq, (float)system_sample_rate);
    }
    
    void reset(void) {
        my_rand->reset();
        x = 0.f;
        x_prev = 0.f;
        my_rand_hold = zeros;
    }
};

class phaser_t {
private:
    int my_counter;
    TJBox_Float32 lfo_sample_left;
    TJBox_Float32 lfo_sample_right;
    phaser_lfo_t *lfo;
    apf_t *apfs_l[6];
    apf_t *apfs_r[6];
    float4x32 feedback_sample;
    TJBox_Float32 apf_midi_nums_min[6];
    TJBox_Float32 apf_midi_nums_max[6];
    TJBox_Float32 lfo_sample_left_filtered;
    TJBox_Float32 lfo_sample_right_filtered;
    TJBox_Float32 lfo_freq_smooth;
    float dcFbX[2];
    float dcFbY[2];
    float dcOutX[2];
    float dcOutY[2];
    float spreadGain;
    // Oversampling
    //circular_buffer_t *in_samples;
    //circular_buffer_t *up_samples;
    //circular_buffer_t *filt_samples;
    //circular_buffer_t *out_samples;
    //oversample_t *oversampler;
    // Chorus
    class circular_buffer_mono_t *delay_line_l;
    class circular_buffer_mono_t *delay_line_r;
    class vcf_t *vcf;
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
    // Public Interface
    phaser_t(data_t const *const properties_init, routing_t *const routing_init);
    ~phaser_t();
    phaser_t(const phaser_t&) = delete;
    phaser_t& operator=(const phaser_t&) = delete;
    float4x32 tick(int enable, float4x32 input);
    void reset(void);
};
