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
#include "compressor.h"

compressor_t::compressor_t(data_t const *const properties_init, routing_t *const routing_init) : properties(properties_init), routing(routing_init) {
    if (routing) {
    }
    input_gain_mult_vec = zeros;
    output_gain_mult_vec = zeros;
    fx_comp_input_gain_value_prev = -999.0;
    fx_comp_output_gain_value_prev = -999.0;
    fx_comp_threshold_value_prev = -999.0;
    fx_comp_knee_value_prev = -999.0;
    fx_comp_attack_value_prev = -999.0;
    fx_comp_release_value_prev = -999.0;
    
    m_fFiltstate = 1.0;
    
    // Select gain computer algorithm.
    m_pGetGain = &compressor_t::GainComputerHardKnee;
    //m_pGetGain = &compressor_t::GainComputerSoftKnee;
    //m_pGetGain = &compressor_t::GainComputerLimiter;
    
    // Select level detector algorithm.
    //m_pUpdateLvlEstimate = &compressor_t::LvlEstimateLeaky;
    //m_pUpdateLvlEstimate = &compressor_t::LvlEstimateAlwaysReleaseToZero;
    //m_pUpdateLvlEstimate = &compressor_t::LvlEstimateAlwaysReleaseToThreshold;
        m_pUpdateLvlEstimate = &compressor_t::LvlEstimatePirkle;
    //m_pUpdateLvlEstimate = &compressor_t::LvlEstimateFilter;
    
    m_fKneeWidthParam = 0.2f;
    low_knee_limit = 0.4f;
    high_knee_limit = 0.6f;
    m_fRMSState = 1.0;
    m_fAttackTimeParam = 0.01f;
    m_fThresholdParam = 1.f;
    m_fAttackAmount = 0.f;
    m_fReleaseTimeParam = 0.1f;
    m_fReleaseAmount = 0.f;
    m_fCompRatio = 1.f;
    low_knee_limit_param = 1.f;
    m_fRMS_Attack_a1Coeff = 0.f;
    m_fRMS_Release_a1Coeff = 0.f;
}

void compressor_t::reset(void) {
    fx_comp_attack_value_prev = -999.0;
    fx_comp_release_value_prev = -999.0;
    fx_comp_input_gain_value_prev = -999.0;
    fx_comp_output_gain_value_prev = -999.0;
    fx_comp_threshold_value_prev = -999.0;
    fx_comp_knee_value_prev = -999.0;
    m_fFiltstate = 1.f;
    m_fRMSState = 1.f;
    input_gain_mult_vec = zeros;
    output_gain_mult_vec = zeros;
}

float4x32 compressor_t::tick(int enable, float4x32 input, float4x32 sidechain, bool sidechain_connected) {
    float4x32 output = input;
    if (enable) {
        // mode
        // Select gain computer algorithm.
        if (properties->fx_comp_ratio_with_mod == 1.0f && properties->fx_comp_knee_with_mod == 0.0) {
            m_pGetGain = &compressor_t::GainComputerLimiter;
        }
        else if (properties->fx_comp_knee_with_mod == 0.0) {
            m_pGetGain = &compressor_t::GainComputerHardKnee;
        }
        else {
            m_pGetGain = &compressor_t::GainComputerSoftKnee;
        }
        
        // input gain
        if (properties->fx_comp_input_gain_with_mod_value != fx_comp_input_gain_value_prev) {
            TJBox_Float32 input_gain_mult = powf(10, properties->fx_comp_input_gain_with_mod_value/20);
            float4x32 input_gain_mult_vec_tmp = {input_gain_mult, input_gain_mult, 0.0, 0.0};
            input_gain_mult_vec = input_gain_mult_vec_tmp;
            fx_comp_input_gain_value_prev = properties->fx_comp_input_gain_with_mod_value;
        }
        float4x32 input_comp = input*input_gain_mult_vec;
        sidechain *= input_gain_mult_vec;

        // threshold and knee
        if (properties->fx_comp_threshold_with_mod_value != fx_comp_threshold_value_prev || properties->fx_comp_knee_with_mod_value != fx_comp_knee_value_prev) {
            m_fThresholdParam = powf(10, properties->fx_comp_threshold_with_mod_value/20);
            
            high_knee_limit = properties->fx_comp_threshold_with_mod_value + properties->fx_comp_knee_with_mod_value/2;
            low_knee_limit = properties->fx_comp_threshold_with_mod_value  - properties->fx_comp_knee_with_mod_value/2;
            low_knee_limit_param = powf(10, low_knee_limit/20);
            
            fx_comp_threshold_value_prev = properties->fx_comp_threshold_with_mod_value;
            fx_comp_knee_value_prev = properties->fx_comp_knee_with_mod_value;
        }

        // attack time
        if (properties->fx_comp_attack_with_mod_value != fx_comp_attack_value_prev) {
            m_fAttackTimeParam = 0.001f*properties->fx_comp_attack_with_mod_value;
            if (m_fAttackTimeParam < 1e-12f) {
                m_fAttackTimeParam = 1e-12f;
            }
            {
                float sr = (float)INTERNAL_SAMPLE_RATE;
                if (!(sr > 1.f)) sr = 48000.f;
                m_fAttackAmount = expf(log(0.368f)/(m_fAttackTimeParam*sr));
                m_fRMS_Attack_a1Coeff = expf(-1.0f/(m_fAttackTimeParam*sr));
            }
            fx_comp_attack_value_prev = properties->fx_comp_attack_with_mod_value;
        }

        // release time
        if (properties->fx_comp_release_with_mod_value != fx_comp_release_value_prev) {
            m_fReleaseTimeParam = 0.001f*properties->fx_comp_release_with_mod_value;
            if (m_fReleaseTimeParam < 1e-12f) {
                m_fReleaseTimeParam = 1e-12f;
            }
            {
                float sr = (float)INTERNAL_SAMPLE_RATE;
                if (!(sr > 1.f)) sr = 48000.f;
                m_fReleaseAmount = expf(log(0.01f)/(m_fReleaseTimeParam*sr));
                m_fRMS_Release_a1Coeff = expf(-1.0f/(m_fReleaseTimeParam*sr));
            }
            fx_comp_release_value_prev = properties->fx_comp_release_with_mod_value;
        }
        
        m_fCompRatio = properties->fx_comp_ratio_with_mod_value;
        if (m_fCompRatio < 1.0f) {
            m_fCompRatio = 1.0f;
        }
        
        // Detector: update level estimate (m_fFiltstate).
        if (sidechain_connected) {
            (this->*m_pUpdateLvlEstimate)(sidechain[0], sidechain[1]);
        }
        else {
            (this->*m_pUpdateLvlEstimate)(input_comp[0], input_comp[1]);
        }

        // compute compressor gain based on estimate
        TJBox_Float32 gainval = (this->*m_pGetGain)();

        //////// Apply compressor gain and output gain to signal
        float4x32 gainval_vec = {gainval, gainval, 0.0, 0.0};
        output = input_comp*gainval_vec;
        
        // output gain
        if (properties->fx_comp_output_gain_with_mod_value != fx_comp_output_gain_value_prev) {
            TJBox_Float32 output_gain_mult = powf(10, properties->fx_comp_output_gain_with_mod_value/20);
            float4x32 output_gain_mult_vec_tmp = {output_gain_mult, output_gain_mult, 0.0, 0.0};
            output_gain_mult_vec = output_gain_mult_vec_tmp;
            fx_comp_output_gain_value_prev = properties->fx_comp_output_gain_with_mod_value;
        }
        output *= output_gain_mult_vec;
        
        float4x32 mix_vec = {properties->fx_comp_mix_with_mod_filtered, properties->fx_comp_mix_with_mod_filtered, 0.0, 0.0};
        output = (ones - mix_vec)*input + mix_vec*output;
    }
    return output;
}

TJBox_Float32 compressor_t::GainComputerHardKnee() {
    if (m_fFiltstate < m_fThresholdParam) {
        return 1.0; // signal is below threshold: make gain 1.0 (constant)
    }
    else {
        // compute gain for current ratio
        TJBox_Float32 level_db = 20*log10(m_fFiltstate);
        TJBox_Float32 gain_db = (1/m_fCompRatio - 1.0f)*(level_db - properties->fx_comp_threshold_with_mod_value);
        return powf(10, gain_db/20);
        //TJBox_Float32 gain = 1.0f + (1/m_fCompRatio - 1.0f)*(m_fFiltstate - m_fThresholdParam);
        //return gain;
    }
}

TJBox_Float32 compressor_t::GainComputerSoftKnee() {
    if (m_fFiltstate < low_knee_limit_param) {
        return 1.0f; // signal is below threshold: make gain 1.0 (constant)
    }
    TJBox_Float32 level_db = 20*log10(m_fFiltstate);
    if (level_db < high_knee_limit)
    {
        // soft-knee region.
        TJBox_Float32 yi0 = 0;
        TJBox_Float32 yi1 = (1/m_fCompRatio - 1.0f)*(high_knee_limit - properties->fx_comp_threshold_with_mod_value);
        TJBox_Float32 di0 = 0;
        TJBox_Float32 di1 = 2*(yi1 - yi0) - di0;
        TJBox_Float32 fader = (level_db - low_knee_limit)/(high_knee_limit - low_knee_limit);
        TJBox_Float32 gain_db = 0.5f*(di1 - di0)*fader*fader + di0*fader + yi0;
        return powf(10, gain_db/20);
    }
    else {
        // compute gain for current ratio
        TJBox_Float32 gain_db = (1/m_fCompRatio - 1.0f)*(level_db - properties->fx_comp_threshold_with_mod_value);
        return powf(10, gain_db/20);
    }
}

TJBox_Float32 compressor_t::GainComputerLimiter()
{
    if (m_fFiltstate < m_fThresholdParam) {
        return 1.0f; // signal is below threshold: make gain 1.0 (constant)
    }
    else {
        TJBox_Float32 level_db = 20*log10(m_fFiltstate);
        TJBox_Float32 gain_db = - 1.0f*(level_db - properties->fx_comp_threshold_with_mod_value);
        return powf(10, gain_db/20);
    }
}

void compressor_t::LvlEstimateLeaky(TJBox_Float32 inp0, TJBox_Float32 inp1) {
    // Find Highest level of current sample of the stereo signal
    TJBox_Float32 maxval=my_fabs(inp0);
    if (my_fabs(inp1) > maxval) {
        maxval = my_fabs(inp1);
    }
    // Detector dynamics: perform attack if peak level is above current estimate
    if(maxval > m_fFiltstate) {
        m_fFiltstate += (maxval-m_fFiltstate)*m_fAttackAmount;	// let m_fFiltstate approach maxval with exponential relaxation according to attack time
    }
    else {
        // Detector dynamics: release
        m_fFiltstate += (maxval-m_fFiltstate)*m_fReleaseAmount;  // let m_fFiltstate decay exponentially according to release time
    }
}

void compressor_t::LvlEstimateAlwaysReleaseToZero(TJBox_Float32 inp0, TJBox_Float32 inp1) {
    // Find Highest level of current sample of the stereo signal
    TJBox_Float32 maxval=my_fabs(inp0);
    if (my_fabs(inp1) > maxval) {
        maxval = my_fabs(inp1);
    }
    // Detector dynamics: perform attack if peak level is above current estimate
    if (maxval > m_fFiltstate) {
        m_fFiltstate += (maxval-m_fFiltstate)*m_fAttackAmount;	// let m_fFiltstate approach maxval with exponential relaxation according to attack time
    }
    else if (m_fFiltstate > 0.0) {
        m_fFiltstate += -m_fFiltstate*m_fReleaseAmount;	  // let m_fFiltstate decay exponentially according to release time
    }
}

void compressor_t::LvlEstimateAlwaysReleaseToThreshold(TJBox_Float32 inp0, TJBox_Float32 inp1) {
    // Find Highest level of current sample of the stereo signal
    TJBox_Float32 maxval=my_fabs(inp0);
    if (my_fabs(inp1)>maxval) {
        maxval=my_fabs(inp1);
    }
    // Detector dynamics: perform attack if peak level is above current estimate
    if (maxval > m_fFiltstate) {
        m_fFiltstate += (maxval-m_fFiltstate)*m_fAttackAmount;	// let m_fFiltstate approach maxval with  exponential relaxation according to attack time
    }
    else {
        m_fFiltstate += (m_fThresholdParam-m_fFiltstate)*m_fReleaseAmount;  // let m_fFiltstate decay exponentially
    }
	if (m_fFiltstate < 0.00001f) {
		m_fFiltstate = 0.00001f;
	}
}

void compressor_t::LvlEstimatePirkle(TJBox_Float32 inp0, TJBox_Float32 inp1) {
    // Find Highest level of current sample of the stereo signal
    TJBox_Float32 maxval=my_fabs(inp0);
    if (my_fabs(inp1)>maxval) {
        maxval=my_fabs(inp1);
    }
    // Detector dynamics: perform attack if peak level is above current estimate
    if (maxval > m_fFiltstate) {
        m_fFiltstate = m_fAttackAmount*(m_fFiltstate - maxval) + maxval;	// let m_fFiltstate approach maxval with  exponential relaxation according to attack time
    }
    else {
        //m_fFiltstate = m_fReleaseAmount*(m_fFiltstate - low_knee_limit_param) + low_knee_limit_param;  // let m_fFiltstate decay exponentially
        m_fFiltstate = m_fReleaseAmount*(m_fFiltstate - maxval) + maxval;  // let m_fFiltstate decay exponentially
    }
    if (m_fFiltstate < 0.00001f) {
        m_fFiltstate = 0.00001f;
    }
}

void compressor_t::LvlEstimateFilter(TJBox_Float32 inp0, TJBox_Float32 inp1) {
    TJBox_Float32 maxval=my_fabs(inp0);
    if (my_fabs(inp1) > maxval) {
        maxval = my_fabs(inp1);
    }
    // Filter.
    //m_fRMSState = m_fRMS_a1Coeff*m_fRMSState + (1-m_fRMS_a1Coeff)*inrms;
    if (maxval > m_fRMSState) {
        m_fRMSState = m_fRMS_Attack_a1Coeff*m_fRMSState + (1-m_fRMS_Attack_a1Coeff)*maxval;
    }
    else if (m_fRMSState > m_fThresholdParam) {
        m_fRMSState = m_fRMS_Release_a1Coeff*m_fRMSState + (1-m_fRMS_Release_a1Coeff)*maxval;
    }
    
    // Use it as the "real" filter state.
    m_fFiltstate = m_fRMSState;
}
