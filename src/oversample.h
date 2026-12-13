#define PI 3.14159265358979323846f
#define NUM_SYNC_POINTS 16
#define HALF_NUM_SYNC_POINTS (NUM_SYNC_POINTS/2)
#define OVERSAMPLE_KAISER_BETA 8

// kaiser
static unsigned int factorial(unsigned int x) {
    unsigned int accumulator;
    if (x <= 1) {
        return 1;
    }
    accumulator = x*factorial(x-1);
    return accumulator;
}

static float bessel(float x) {
    float y = 0;
    for (int k = 0; k < 10; k++) {
        y += pow(pow(x/2, k)/factorial((unsigned int)k), 2);
    }
    return y;
}

static float kaiser(float x, float beta) {
    // see sasp/Kaiser_Window.html
    return bessel(beta*sqrt(1 - pow(fabs(x), 2)))/bessel((float)beta);
}

static TJBox_Float32 window(int i, int M) {
    return kaiser(2.0f*(i-M/2+0.5f)/(M-1), OVERSAMPLE_KAISER_BETA);
}

// sinc
static TJBox_Float32 sinc(TJBox_Float32 x) {
    if (x == 0) {
        return 1;
    }
    else {
        return sin(PI*x)/(PI*x);
    }
}

class circular_buffer_t;

class oversample_t {
private:
    float4x32 upsample_cache[HALF_NUM_SYNC_POINTS+1][HALF_NUM_SYNC_POINTS+1];
    float4x32 downsample_cache[HALF_NUM_SYNC_POINTS+1][HALF_NUM_SYNC_POINTS+1];
    // ************ 2x ************
    float4x32 sinc_table_2x_1[NUM_SYNC_POINTS];
    float4x32 sinc_table_2x_d[2*NUM_SYNC_POINTS];
    // ************ 4x ************
    float4x32 sinc_table_4x_1[NUM_SYNC_POINTS];
    float4x32 sinc_table_4x_2[NUM_SYNC_POINTS];
    float4x32 sinc_table_4x_3[NUM_SYNC_POINTS];
    float4x32 sinc_table_4x_d[4*NUM_SYNC_POINTS];
    // ************ 8x ************
    float4x32 sinc_table_8x_1[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_2[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_3[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_4[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_5[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_6[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_7[NUM_SYNC_POINTS];
    float4x32 sinc_table_8x_d[8*NUM_SYNC_POINTS];
public:
   
    void reset(void) {
        for (int i = 0; i < HALF_NUM_SYNC_POINTS+1; i++) {
            for (int j = 0; j < HALF_NUM_SYNC_POINTS+1; j++) {
                upsample_cache[i][j] = zeros;
                downsample_cache[i][j] = zeros;
            }
        }
    }

    oversample_t(void) {
        reset();
        for (int i = 0; i < NUM_SYNC_POINTS; i++) {
            TJBox_Float32 val;
            TJBox_Float32 x;
            TJBox_Float32 w = window(i, NUM_SYNC_POINTS);
            // ************ 2x ************
            // 2x - 0.5
            x = -HALF_NUM_SYNC_POINTS+i + 0.50f;
            val = w*sinc(x);
            float4x32 val_vec_2x_1 = {val, val, val, val};
            sinc_table_2x_1[i] = val_vec_2x_1;
            // ************ 4x ************
            // 4x - 0.25
            x = -HALF_NUM_SYNC_POINTS+i + 0.25f;
            val = w*sinc(x);
            float4x32 val_vec_4x_1 = {val, val, val, val};
            sinc_table_4x_1[i] = val_vec_4x_1;
            // 4x - 0.50
            x = -HALF_NUM_SYNC_POINTS+i + 0.50f;
            val = w*sinc(x);
            float4x32 val_vec_4x_2 = {val, val, val, val};
            sinc_table_4x_2[i] = val_vec_4x_2;
            // 4x - 0.75
            x = -HALF_NUM_SYNC_POINTS+i + 0.75f;
            val = w*sinc(x);
            float4x32 val_vec_4x_3 = {val, val, val, val};
            sinc_table_4x_3[i] = val_vec_4x_3;
            // ************ 8x ************
            // 8x - 0.125
            x = -HALF_NUM_SYNC_POINTS+i + 0.125f;
            val = w*sinc(x);
            float4x32 val_vec_8x_1 = {val, val, val, val};
            sinc_table_8x_1[i] = val_vec_8x_1;
            // 8x - 0.250
            x = -HALF_NUM_SYNC_POINTS+i + 0.250f;
            val = w*sinc(x);
            float4x32 val_vec_8x_2 = {val, val, val, val};
            sinc_table_8x_2[i] = val_vec_8x_2;
            // 8x - 0.375
            x = -HALF_NUM_SYNC_POINTS+i + 0.375f;
            val = w*sinc(x);
            float4x32 val_vec_8x_3 = {val, val, val, val};
            sinc_table_8x_3[i] = val_vec_8x_3;
            // 8x - 0.500
            x = -HALF_NUM_SYNC_POINTS+i + 0.500f;
            val = w*sinc(x);
            float4x32 val_vec_8x_4 = {val, val, val, val};
            sinc_table_8x_4[i] = val_vec_8x_4;
            // 8x - 0.625
            x = -HALF_NUM_SYNC_POINTS+i + 0.625f;
            val = w*sinc(x);
            float4x32 val_vec_8x_5 = {val, val, val, val};
            sinc_table_8x_5[i] = val_vec_8x_5;
            // 8x - 0.750
            x = -HALF_NUM_SYNC_POINTS+i + 0.750f;
            val = w*sinc(x);
            float4x32 val_vec_8x_6 = {val, val, val, val};
            sinc_table_8x_6[i] = val_vec_8x_6;
            // 8x - 0.875
            x = -HALF_NUM_SYNC_POINTS+i + 0.875f;
            val = w*sinc(x);
            float4x32 val_vec_8x_7 = {val, val, val, val};
            sinc_table_8x_7[i] = val_vec_8x_7;
        }
        for (int i = 0; i < 2*NUM_SYNC_POINTS; i++) {
            TJBox_Float32 val;
            TJBox_Float32 x;
            TJBox_Float32 w = window(i, 2*NUM_SYNC_POINTS);
            // ************ 2x ************
            // 2x - down
            x = -NUM_SYNC_POINTS+i + 0.50f;
            val = w*sinc(x/2);
            float4x32 val_vec_2x_d = {val, val, val, val};
            sinc_table_2x_d[i] = val_vec_2x_d;
        }
        for (int i = 0; i < 4*NUM_SYNC_POINTS; i++) {
            TJBox_Float32 val;
            TJBox_Float32 x;
            TJBox_Float32 w = window(i, 4*NUM_SYNC_POINTS);
            // ************ 4x ************
            // 4x - down
            x = -2*NUM_SYNC_POINTS+i + 0.50f;
            val = w*sinc(x/4);
            float4x32 val_vec_4x_d = {val, val, val, val};
            sinc_table_4x_d[i] = val_vec_4x_d;
        }
        for (int i = 0; i < 8*NUM_SYNC_POINTS; i++) {
            TJBox_Float32 val;
            TJBox_Float32 x;
            TJBox_Float32 w = window(i, 8*NUM_SYNC_POINTS);
            // ************ 8x ************
            // 8x - down
            x = -4*NUM_SYNC_POINTS+i + 0.50f;
            val = w*sinc(x/8);
            float4x32 val_vec_8x_d = {val, val, val, val};
            sinc_table_8x_d[i] = val_vec_8x_d;
        }
    }
    
    void upsample(circular_buffer_t *input,  circular_buffer_t *output, int factor) {
        while (input->offset() > 0) {
            if (factor == 1) {
                output->pushSample(input->readSample(0));
            }
            else if (factor == 2) {
                float4x32 sample = input->readSample(-HALF_NUM_SYNC_POINTS); // current is 0 and negative
                output->pushSample(sample);
                // 0.50
                float4x32 sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_2x_1[i];
                }
                output->pushSample(sum);
                /*
                float4x32 sum = input->readSample(-NUM_SYNC_POINTS/2) + input->readSample(-NUM_SYNC_POINTS/2+1);
                const float4x32 half = {0.5f, 0.5f, 0.5f, 0.5f};
                output->pushSample(half*sum);
                */
            }
            else if (factor == 2 && (false)) {
                float4x32 sample = input->readSample(-HALF_NUM_SYNC_POINTS); // current is 0 and negative
                output->pushSample(sample);
                // 0.50
                float4x32 sum = zeros;
                for (int i = 0; i < HALF_NUM_SYNC_POINTS; i++) {
                    sample = input->readSample(-i);
                    float4x32 additional = sample*sinc_table_2x_1[i];
                    upsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i] = upsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i+1];
                    upsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i+1] = additional;
                    sum += additional;
                }
                for (int i = 0; i < HALF_NUM_SYNC_POINTS; i++) {
                    sum += upsample_cache[i][0];
                }
                output->pushSample(sum);
            }
            else if (factor == 4) {
                float4x32 sample = input->readSample(-HALF_NUM_SYNC_POINTS); // current is 0 and negative
                output->pushSample(sample);
                /*
                float4x32 sum;
                // 0.25
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_4x_1[i];
                }
                output->pushSample(sum);
                // 0.50
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_4x_2[i];
                }
                output->pushSample(sum);
                // 0.75
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_4x_3[i];
                }
                output->pushSample(sum);
                */
                float4x32 sum1, sum2, sum3;
                // 0.25
                sum1 = zeros;
                sum2 = zeros;
                sum3 = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    float4x32 read_sample = input->readSample(-i);
                    // 0.25
                    sum1 += read_sample*sinc_table_4x_1[i];
                    // 0.50
                    sum2 += read_sample*sinc_table_4x_2[i];
                    // 0.75
                    sum3 += read_sample*sinc_table_4x_3[i];
                }
                output->pushSample(sum1);
                output->pushSample(sum2);
                output->pushSample(sum3);
                /*
                const float4x32 one_quarter = {0.25f, 0.25f, 0.25f, 0.25f};
                const float4x32 half = {0.5f, 0.5f, 0.5f, 0.5f};
                const float4x32 three_quarters = {0.75f, 0.75f, 0.75f, 0.75f};
                float4x32 sum;
                sum = three_quarters*input->readSample(-NUM_SYNC_POINTS/2) + one_quarter*input->readSample(-NUM_SYNC_POINTS/2+1);
                output->pushSample(sum);
                sum = half*input->readSample(-NUM_SYNC_POINTS/2) + half*input->readSample(-NUM_SYNC_POINTS/2+1);
                output->pushSample(sum);
                sum = one_quarter*input->readSample(-NUM_SYNC_POINTS/2) + three_quarters*input->readSample(-NUM_SYNC_POINTS/2+1);
                output->pushSample(sum);
                */
            }
            else if (factor == 8) {
                float4x32 sample = input->readSample(-HALF_NUM_SYNC_POINTS); // current is 0 and negative
                output->pushSample(sample);
                float4x32 sum;
                // 0.125
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_1[i];
                }
                output->pushSample(sum);
                // 0.250
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_2[i];
                }
                output->pushSample(sum);
                // 0.375
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_3[i];
                }
                output->pushSample(sum);
                // 0.500
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_4[i];
                }
                output->pushSample(sum);
                // 0.625
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_5[i];
                }
                output->pushSample(sum);
                // 0.750
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_6[i];
                }
                output->pushSample(sum);
                // 0.875
                sum = zeros;
                for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                    sum += input->readSample(-i)*sinc_table_8x_7[i];
                }
                output->pushSample(sum);
            }
            input->popSample();
        }
    }

    void downsample(circular_buffer_t *input,  circular_buffer_t *output, int factor) {
        //output->pushSample(input->readSample(0));
        //input->moveTail(factor);
        //return;
        if (factor == 1) {
            output->pushSample(input->popSample());
        }
        else {
            while (input->offset() >= factor) {
                float4x32 sum = zeros;
                if (factor == 2) {
                    /*
                    for (int i = 0; i < 2*NUM_SYNC_POINTS; i++) {
                        if (sinc_table_2x_d[i][0] != 0.0) {
                            sum += input->readSample(-i)*sinc_table_2x_d[i];
                        }
                    }
                    */
                    for (int i = 0; i < NUM_SYNC_POINTS; i++) {
                        sum += input->readSample(-2*i)*sinc_table_2x_1[i];
                    }
                    sum += input->readSample(-NUM_SYNC_POINTS+1);
                    sum *= half;
                }
                else if (factor == 2 && (false)) {
                    for (int i = 0; i < HALF_NUM_SYNC_POINTS; i++) {
                        float4x32 sample = input->readSample(-2*i);
                        float4x32 additional = sample*sinc_table_2x_1[i];
                        downsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i] = downsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i+1];
                        downsample_cache[HALF_NUM_SYNC_POINTS-1-i][HALF_NUM_SYNC_POINTS-1-i+1] = additional;
                        sum += additional;
                    }
                    for (int i = 0; i < HALF_NUM_SYNC_POINTS; i++) {
                        sum += downsample_cache[i][0];
                    }
                    sum += input->readSample(-NUM_SYNC_POINTS+1);
                    sum *= half;
                }
                else if (factor == 4) {
                    for (int i = 0; i < 4*NUM_SYNC_POINTS; i++) {
                        //if (sinc_table_4x_d[i][0] != 0.0) {
                            sum += input->readSample(-i)*sinc_table_4x_d[i];
                        //}
                    }
                    sum *= quarter;
                }
                else if (factor == 8) {
                    for (int i = 0; i < 8*NUM_SYNC_POINTS; i++) {
                        //if (sinc_table_8x_d[i][0] != 0.0) {
                            sum += input->readSample(-i)*sinc_table_8x_d[i];
                        //}
                    }
                    sum *= eighth;
                }
                output->pushSample(sum);
                input->moveTail(factor);
            }
        }
    }
    
    void test(circular_buffer_t *input,  circular_buffer_t *output) {
        while (input->offset() > 0) {
            float4x32 sample = input->readSample(-NUM_SYNC_POINTS); // current is 0 and negative
            output->pushSample(sample);
            input->popSample();
        }
    }
};
