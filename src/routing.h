#pragma once
#include "types.h"

// The Reason modulation matrix is not ported. Assignable CV is applied to
// parameters in the module, before they are written into data_t. These stubs
// keep the effect sources' routing calls at zero (no extra modulation).
class routing_t {
public:
	int cur_voice;
	routing_t() : cur_voice(0) {}

	TJBox_Float32 destination_phaser_rate_value(int) const { return 0.f; }
	bool destination_phaser_rate_connected() const { return false; }
	TJBox_Float32 destination_phaser_offset_value(int) const { return 0.f; }
	TJBox_Float32 destination_delay_l_time_value(int) const { return 0.f; }
	TJBox_Float32 destination_delay_r_time_value(int) const { return 0.f; }
	TJBox_Float32 destination_delay_spread_value(int) const { return 0.f; }
};
