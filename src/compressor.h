#define RMS_TAU	(0.5f) // original 500 ms

class compressor_t {
private:
    float4x32 input_gain_mult_vec;
    float4x32 output_gain_mult_vec;
    TJBox_Float32 fx_comp_input_gain_value_prev;
    TJBox_Float32 fx_comp_output_gain_value_prev;
    TJBox_Float32 fx_comp_threshold_value_prev;
    TJBox_Float32 fx_comp_knee_value_prev;
    TJBox_Float32 fx_comp_attack_value_prev;
    TJBox_Float32 fx_comp_release_value_prev;
    // Compressor data
    TJBox_Float32 m_fAttackTimeParam;
    TJBox_Float32 m_fThresholdParam;
    TJBox_Float32 m_fAttackAmount;
    TJBox_Float32 m_fReleaseTimeParam;	// release time in seconds
    TJBox_Float32 m_fReleaseAmount;
    TJBox_Float32 m_fCompRatio;         // post-knee compression ratio
    TJBox_Float32 m_fFiltstate;			// level estimate filter state storage.
    TJBox_Float32 m_fKneeWidthParam;	// knee width (in logs)
    TJBox_Float32 low_knee_limit;
    TJBox_Float32 low_knee_limit_param;
    TJBox_Float32 high_knee_limit;
    // RMS
    TJBox_Float32 m_fRMSState;			// RMS level estimate filter storage.
    TJBox_Float32 m_fRMS_Attack_a1Coeff;
    TJBox_Float32 m_fRMS_Release_a1Coeff;
    // Return gain (in dB).
    TJBox_Float32 (compressor_t::*m_pGetGain)();
    // Updates level estimate m_fFiltstate.
    void (compressor_t::*m_pUpdateLvlEstimate)( TJBox_Float32 inp0, TJBox_Float32 inp1 );
    // functions
    // Gain Computers.
    // Return gain.
    TJBox_Float32 GainComputerHardKnee();
    TJBox_Float32 GainComputerSoftKnee();
    TJBox_Float32 GainComputerLimiter();
    // Level Detectors.
    // Update level estimate (m_fFiltstate).
    void LvlEstimateLeaky(TJBox_Float32 inp0, TJBox_Float32 inp1);
    void LvlEstimateAlwaysReleaseToZero(TJBox_Float32 inp0, TJBox_Float32 inp1);
    void LvlEstimateAlwaysReleaseToThreshold(TJBox_Float32 inp0, TJBox_Float32 inp1);
    void LvlEstimatePirkle( TJBox_Float32 inp0 ,TJBox_Float32 inp1);
    void LvlEstimateFilter( TJBox_Float32 inp0 ,TJBox_Float32 inp1);
    // GUI Interface
    class data_t const *const properties;
    class routing_t *const routing;
public:
    // Public Interface
    compressor_t(data_t const *const properties_init, routing_t *const routing_init);
    float4x32 tick(int enable, float4x32 input, float4x32 sidechain, bool sidechain_connected);
    void reset(void);
};
