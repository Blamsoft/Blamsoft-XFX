class parametric_eq_t {
private:
    float4x32 hi_x_n_2, hi_x_n_1;
    float4x32 hi_y_n_2, hi_y_n_1;
    float4x32 lo_x_n_2, lo_x_n_1;
    float4x32 lo_y_n_2, lo_y_n_1;
    float4x32 mid_x_n_2, mid_x_n_1;
    float4x32 mid_y_n_2, mid_y_n_1;
    TJBox_Float32 high_gain_prev, high_freq_prev;
    TJBox_Float32 mid_gain_prev, mid_freq_prev, mid_q_prev;
    TJBox_Float32 low_gain_prev, low_freq_prev;
    TJBox_Float32 ghi;
    TJBox_Float32 ghi_1_2;
    TJBox_Float32 ghi_3_4;
    TJBox_Float32 ghi_1_4;
    TJBox_Float32 hi_cot_opt;
    TJBox_Float32 hi_cot_opt_2;
    TJBox_Float32 glo;
    TJBox_Float32 glo_1_2;
    TJBox_Float32 inv_glo_1_2;
    TJBox_Float32 inv_glo_1_4;
    TJBox_Float32 lo_cot_opt;
    TJBox_Float32 lo_cot_opt_2;
    TJBox_Float32 gamma;
    TJBox_Float32 mid_cot_opt;
    TJBox_Float32 mid_cot_opt_2;
    float4x32 hi_b2_vec;
    float4x32 hi_b1_vec;
    float4x32 hi_b0_vec;
    float4x32 hi_a2_vec;
    float4x32 hi_a1_vec;
    float4x32 hi_a0_vec;
    float4x32 lo_b2_vec;
    float4x32 lo_b1_vec;
    float4x32 lo_b0_vec;
    float4x32 lo_a2_vec;
    float4x32 lo_a1_vec;
    float4x32 lo_a0_vec;
    float4x32 mid_pos_b2_vec;
    float4x32 mid_pos_b1_vec;
    float4x32 mid_pos_b0_vec;
    float4x32 mid_pos_a2_vec;
    float4x32 mid_pos_a1_vec;
    float4x32 mid_pos_a0_vec;
    float4x32 mid_neg_b2_vec;
    float4x32 mid_neg_b1_vec;
    float4x32 mid_neg_b0_vec;
    float4x32 mid_neg_a2_vec;
    float4x32 mid_neg_a1_vec;
    float4x32 mid_neg_a0_vec;
    
public:
    parametric_eq_t(void) {
        hi_x_n_1 = zeros;
        hi_x_n_2 = zeros;
        hi_y_n_1 = zeros;
        hi_y_n_2 = zeros;
        lo_x_n_1 = zeros;
        lo_x_n_2 = zeros;
        lo_y_n_1 = zeros;
        lo_y_n_2 = zeros;
        mid_x_n_1 = zeros;
        mid_x_n_2 = zeros;
        mid_y_n_1 = zeros;
        mid_y_n_2 = zeros;
        high_gain_prev = 0.0;
        high_freq_prev = -1.0;
        mid_gain_prev = 0.0;
        mid_freq_prev = -1.0;
        mid_q_prev = -1.0;
        low_gain_prev = 0.0;
        low_freq_prev = -1.0;
        ghi = 0.0;
        ghi_1_2 = 0.0;
        ghi_3_4 = 0.0;
        ghi_1_4 = 0.0;
        hi_cot_opt = 0.0;
        hi_cot_opt_2 = 0.0;
        glo = 0.0;
        glo_1_2 = 0.0;
        inv_glo_1_2 = 0.0;
        inv_glo_1_4 = 0.0;
        lo_cot_opt = 0.0;
        lo_cot_opt_2 = 0.0;
        gamma = 0.0;
        mid_cot_opt = 0.0;
        mid_cot_opt_2 = 0.0;
        hi_b2_vec = zeros;
        hi_b1_vec = zeros;
        hi_b0_vec = zeros;
        hi_a2_vec = zeros;
        hi_a1_vec = zeros;
        hi_a0_vec = zeros;
        lo_b2_vec = zeros;
        lo_b1_vec = zeros;
        lo_b0_vec = zeros;
        lo_a2_vec = zeros;
        lo_a1_vec = zeros;
        lo_a0_vec = zeros;
        mid_pos_b2_vec = zeros;
        mid_pos_b1_vec = zeros;
        mid_pos_b0_vec = zeros;
        mid_pos_a2_vec = zeros;
        mid_pos_a1_vec = zeros;
        mid_pos_a0_vec = zeros;
        mid_neg_b2_vec = zeros;
        mid_neg_b1_vec = zeros;
        mid_neg_b0_vec = zeros;
        mid_neg_a2_vec = zeros;
        mid_neg_a1_vec = zeros;
        mid_neg_a0_vec = zeros;
    }

    void reset(void) {
        hi_x_n_1 = hi_x_n_2 = hi_y_n_1 = hi_y_n_2 = zeros;
        lo_x_n_1 = lo_x_n_2 = lo_y_n_1 = lo_y_n_2 = zeros;
        mid_x_n_1 = mid_x_n_2 = mid_y_n_1 = mid_y_n_2 = zeros;
        high_gain_prev = 0.f;
        high_freq_prev = -1.f;
        mid_gain_prev = 0.f;
        mid_freq_prev = -1.f;
        mid_q_prev = -1.f;
        low_gain_prev = 0.f;
        low_freq_prev = -1.f;
    }
    
    float4x32 tick(int system_sample_rate, float4x32 input,
                       TJBox_Float32 high_gain, TJBox_Float32 high_freq,
                       TJBox_Float32 low_gain, TJBox_Float32 low_freq,
                       TJBox_Float32 mid_gain, TJBox_Float32 mid_freq,
                       TJBox_Float32 mid_q) {
        int fs = system_sample_rate;
        if (fs < 1) fs = 48000;
        high_freq = xfxCutoffHz(high_freq, (float)fs);
        low_freq = xfxCutoffHz(low_freq, (float)fs);
        mid_freq = xfxCutoffHz(mid_freq, (float)fs);
        TJBox_Float32 pi = PI;
        float4x32 hi_shelf_output;
        float4x32 lo_shelf_output;
        float4x32 mid_output;
        {
            // High Shelf
            if (high_gain != high_gain_prev || high_freq != high_freq_prev) {
                ghi = powf(10, (high_gain/20));
                ghi_1_2 = powf(ghi, 0.5);
                ghi_3_4 = powf(ghi, 0.75);
                ghi_1_4 = powf(ghi, 0.25);
                hi_cot_opt = tan_lookup(pi/2 - (pi*high_freq)/fs);
                hi_cot_opt_2 = powf(hi_cot_opt, 2);
                TJBox_Float32 hi_b2 = ghi*hi_cot_opt_2 - 2*ghi_3_4*hi_cot_opt + ghi_1_2;
                float4x32 hi_b2_vec_tmp = {hi_b2, hi_b2, hi_b2, hi_b2};
                TJBox_Float32 hi_b1 = 2*ghi_1_2 - 2*ghi*hi_cot_opt_2;
                float4x32 hi_b1_vec_tmp = {hi_b1, hi_b1, hi_b1, hi_b1};
                TJBox_Float32 hi_b0 = ghi*hi_cot_opt_2 + 2*ghi_3_4*hi_cot_opt + ghi_1_2;
                float4x32 hi_b0_vec_tmp  = {hi_b0, hi_b0, hi_b0, hi_b0};
                TJBox_Float32 hi_a2 = ghi_1_2 - 2*ghi_1_4*hi_cot_opt + hi_cot_opt_2;
                float4x32 hi_a2_vec_tmp  = {hi_a2, hi_a2, hi_a2, hi_a2};
                TJBox_Float32 hi_a1 = 2*ghi_1_2- 2*hi_cot_opt_2;
                float4x32 hi_a1_vec_tmp  = {hi_a1, hi_a1, hi_a1, hi_a1};
                TJBox_Float32 hi_a0 = 2*ghi_1_4*hi_cot_opt + ghi_1_2 + hi_cot_opt_2;
                float4x32 hi_a0_vec_tmp = {hi_a0, hi_a0, hi_a0, hi_a0};
                hi_b2_vec = hi_b2_vec_tmp;
                hi_b1_vec = hi_b1_vec_tmp;
                hi_b0_vec = hi_b0_vec_tmp;
                hi_a2_vec = hi_a2_vec_tmp;
                hi_a1_vec = hi_a1_vec_tmp;
                hi_a0_vec = hi_a0_vec_tmp;
                high_gain_prev = high_gain;
                high_freq_prev = high_freq;
            }
            float4x32 middle = hi_b0_vec*input/hi_a0_vec + hi_b1_vec*hi_x_n_1/hi_a0_vec + hi_b2_vec*hi_x_n_2/hi_a0_vec;
            hi_shelf_output = middle - hi_a1_vec*hi_y_n_1/hi_a0_vec - hi_a2_vec*hi_y_n_2/hi_a0_vec;
            hi_x_n_2 = hi_x_n_1;
            hi_x_n_1 = input;
            hi_y_n_2 = hi_y_n_1;
            hi_y_n_1 = hi_shelf_output;
        }
        {
            // Low Shelf
            if (low_gain != low_gain_prev || low_freq != low_freq_prev) {
                glo = powf(10, (low_gain/20));
                glo_1_2 = powf(glo, 0.5);
                inv_glo_1_2 = powf(1.0f/glo, 0.5);
                inv_glo_1_4 = powf(1.0f/glo, 0.25);
                lo_cot_opt = tan_lookup(pi/2 - (pi*low_freq)/fs);
                lo_cot_opt_2 = powf(lo_cot_opt, 2);
                TJBox_Float32 lo_b2 = glo_1_2/inv_glo_1_2 + glo_1_2*lo_cot_opt_2 - (2*glo_1_2*lo_cot_opt)/inv_glo_1_4;
                float4x32 lo_b2_vec_tmp = {lo_b2, lo_b2, lo_b2, lo_b2};
                TJBox_Float32 lo_b1 = (2*glo_1_2)/inv_glo_1_2 - 2*glo_1_2*lo_cot_opt_2;
                float4x32 lo_b1_vec_tmp = {lo_b1, lo_b1, lo_b1, lo_b1};
                TJBox_Float32 lo_b0 = glo_1_2/inv_glo_1_2 + glo_1_2*lo_cot_opt_2 + (2*glo_1_2*lo_cot_opt)/inv_glo_1_4;
                float4x32 lo_b0_vec_tmp = {lo_b0, lo_b0, lo_b0, lo_b0};
                TJBox_Float32 lo_a2 = lo_cot_opt_2/inv_glo_1_2 - (2*lo_cot_opt)/inv_glo_1_4 + 1;
                float4x32 lo_a2_vec_tmp = {lo_a2, lo_a2, lo_a2, lo_a2};
                TJBox_Float32 lo_a1 = 2 - (2*lo_cot_opt_2)/inv_glo_1_2;
                float4x32 lo_a1_vec_tmp = {lo_a1, lo_a1, lo_a1, lo_a1};
                TJBox_Float32 lo_a0 = lo_cot_opt_2/inv_glo_1_2 + (2*lo_cot_opt)/inv_glo_1_4 + 1;
                float4x32 lo_a0_vec_tmp = {lo_a0, lo_a0, lo_a0, lo_a0};
                lo_b2_vec = lo_b2_vec_tmp;
                lo_b1_vec = lo_b1_vec_tmp;
                lo_b0_vec = lo_b0_vec_tmp;
                lo_a2_vec = lo_a2_vec_tmp;
                lo_a1_vec = lo_a1_vec_tmp;
                lo_a0_vec = lo_a0_vec_tmp;
                low_gain_prev = low_gain;
                low_freq_prev = low_freq;
            }
            float4x32 middle = lo_b0_vec*hi_shelf_output/lo_a0_vec + lo_b1_vec*lo_x_n_1/lo_a0_vec + lo_b2_vec*lo_x_n_2/lo_a0_vec;
            lo_shelf_output = middle - lo_a1_vec*lo_y_n_1/lo_a0_vec - lo_a2_vec*lo_y_n_2/lo_a0_vec;
            lo_x_n_2 = lo_x_n_1;
            lo_x_n_1 = hi_shelf_output;
            lo_y_n_2 = lo_y_n_1;
            lo_y_n_1 = lo_shelf_output;
        }
        if (mid_gain > 0) {
            // Mid - Positive
            if (mid_gain != mid_gain_prev || mid_freq != mid_freq_prev || mid_q != mid_q_prev) {
                gamma = powf(10, (mid_gain/20));
                mid_cot_opt = tan_lookup(pi/2 - (pi*mid_freq)/fs);
                mid_cot_opt_2 = powf(mid_cot_opt, 2);
                TJBox_Float32 Q = mid_q;
                TJBox_Float32 mid_pos_b2 = Q*mid_cot_opt_2 - gamma*mid_cot_opt + Q;
                float4x32 mid_pos_b2_vec_tmp = {mid_pos_b2, mid_pos_b2, mid_pos_b2, mid_pos_b2};
                TJBox_Float32 mid_pos_b1 = -2*Q*mid_cot_opt_2 + 2*Q;
                float4x32 mid_pos_b1_vec_tmp = {mid_pos_b1, mid_pos_b1, mid_pos_b1, mid_pos_b1};
                TJBox_Float32 mid_pos_b0 = Q*mid_cot_opt_2 + gamma*mid_cot_opt + Q;
                float4x32 mid_pos_b0_vec_tmp = {mid_pos_b0, mid_pos_b0, mid_pos_b0, mid_pos_b0};
                TJBox_Float32 mid_pos_a2 = Q*mid_cot_opt_2 - mid_cot_opt + Q;
                float4x32 mid_pos_a2_vec_tmp = {mid_pos_a2, mid_pos_a2, mid_pos_a2, mid_pos_a2};
                TJBox_Float32 mid_pos_a1 = -2*Q*mid_cot_opt_2 + 2*Q;
                float4x32 mid_pos_a1_vec_tmp = {mid_pos_a1, mid_pos_a1, mid_pos_a1, mid_pos_a1};
                TJBox_Float32 mid_pos_a0 = Q*mid_cot_opt_2 + mid_cot_opt + Q;
                float4x32 mid_pos_a0_vec_tmp = {mid_pos_a0, mid_pos_a0, mid_pos_a0, mid_pos_a0};
                mid_pos_b2_vec = mid_pos_b2_vec_tmp;
                mid_pos_b1_vec = mid_pos_b1_vec_tmp;
                mid_pos_b0_vec = mid_pos_b0_vec_tmp;
                mid_pos_a2_vec = mid_pos_a2_vec_tmp;
                mid_pos_a1_vec = mid_pos_a1_vec_tmp;
                mid_pos_a0_vec = mid_pos_a0_vec_tmp;
                mid_gain_prev = mid_gain;
                mid_freq_prev = mid_freq;
                mid_q_prev = mid_q;
            }
            float4x32 middle = mid_pos_b0_vec*lo_shelf_output/mid_pos_a0_vec + mid_pos_b1_vec*mid_x_n_1/mid_pos_a0_vec + mid_pos_b2_vec*mid_x_n_2/mid_pos_a0_vec;
            mid_output = middle - mid_pos_a1_vec*mid_y_n_1/mid_pos_a0_vec - mid_pos_a2_vec*mid_y_n_2/mid_pos_a0_vec;
            mid_x_n_2 = mid_x_n_1;
            mid_x_n_1 = lo_shelf_output;
            mid_y_n_2 = mid_y_n_1;
            mid_y_n_1 = mid_output;
        }
        else {
            // Mid - Negative
            if (mid_gain != mid_gain_prev || mid_freq != mid_freq_prev || mid_q != mid_q_prev) {
                gamma = powf(10, (mid_gain/20));
                mid_cot_opt = tan_lookup(pi/2 - (pi*mid_freq)/fs);
                mid_cot_opt_2 = powf(mid_cot_opt, 2);
                TJBox_Float32 Q = mid_q;
                TJBox_Float32 mid_neg_b2 = Q*gamma*mid_cot_opt_2 - gamma*mid_cot_opt + Q*gamma;
                float4x32 mid_neg_b2_vec_tmp = {mid_neg_b2, mid_neg_b2, mid_neg_b2, mid_neg_b2};
                TJBox_Float32 mid_neg_b1 = - 2*Q*gamma*mid_cot_opt_2 + 2*Q*gamma;
                float4x32 mid_neg_b1_vec_tmp = {mid_neg_b1, mid_neg_b1, mid_neg_b1, mid_neg_b1};
                TJBox_Float32 mid_neg_b0 = Q*gamma*mid_cot_opt_2 + gamma*mid_cot_opt + Q*gamma;
                float4x32 mid_neg_b0_vec_tmp = {mid_neg_b0, mid_neg_b0, mid_neg_b0, mid_neg_b0};
                TJBox_Float32 mid_neg_a2 = Q*gamma*mid_cot_opt_2 - mid_cot_opt + Q*gamma;
                float4x32 mid_neg_a2_vec_tmp = {mid_neg_a2, mid_neg_a2, mid_neg_a2, mid_neg_a2};
                TJBox_Float32 mid_neg_a1 = -2*Q*gamma*mid_cot_opt_2 + 2*Q*gamma;
                float4x32 mid_neg_a1_vec_tmp = {mid_neg_a1, mid_neg_a1, mid_neg_a1, mid_neg_a1};
                TJBox_Float32 mid_neg_a0 = Q*gamma*mid_cot_opt_2 + mid_cot_opt + Q*gamma;
                float4x32 mid_neg_a0_vec_tmp = {mid_neg_a0, mid_neg_a0, mid_neg_a0, mid_neg_a0};
                mid_neg_b2_vec = mid_neg_b2_vec_tmp;
                mid_neg_b1_vec = mid_neg_b1_vec_tmp;
                mid_neg_b0_vec = mid_neg_b0_vec_tmp;
                mid_neg_a2_vec = mid_neg_a2_vec_tmp;
                mid_neg_a1_vec = mid_neg_a1_vec_tmp;
                mid_neg_a0_vec = mid_neg_a0_vec_tmp;
                mid_gain_prev = mid_gain;
                mid_freq_prev = mid_freq;
                mid_q_prev = mid_q;

            }
            float4x32 middle = mid_neg_b0_vec*lo_shelf_output/mid_neg_a0_vec + mid_neg_b1_vec*mid_x_n_1/mid_neg_a0_vec + mid_neg_b2_vec*mid_x_n_2/mid_neg_a0_vec;
            mid_output = middle - mid_neg_a1_vec*mid_y_n_1/mid_neg_a0_vec - mid_neg_a2_vec*mid_y_n_2/mid_neg_a0_vec;
            mid_x_n_2 = mid_x_n_1;
            mid_x_n_1 = lo_shelf_output;
            mid_y_n_2 = mid_y_n_1;
            mid_y_n_1 = mid_output;
        }
        return mid_output;
    }
};

class eq_t {
private:
    parametric_eq_t *eq;
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
    // Public Interface
    eq_t(data_t const *const properties_init, routing_t *const routing_init);
    ~eq_t();
    eq_t(const eq_t&) = delete;
    eq_t& operator=(const eq_t&) = delete;
    float4x32 tick(int enable, float4x32 input);
    void reset(void);
};
