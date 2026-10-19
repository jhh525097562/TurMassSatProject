#include "tk8710_sat_payload_mode_sim.h"

static SatPayloadState StateForMode(uint8_t mode)
{
    switch (mode) {
        case SAT_PAYLOAD_MODE_SWEEP:
            return SAT_PAYLOAD_STATE_SWEEP;
        case SAT_PAYLOAD_MODE_A:
        case SAT_PAYLOAD_MODE_B:
        case SAT_PAYLOAD_MODE_C:
        case SAT_PAYLOAD_MODE_RX_SENSITIVITY:
            return SAT_PAYLOAD_STATE_RUNNING;
        case SAT_PAYLOAD_MODE_TONE:
            return SAT_PAYLOAD_STATE_TONE;
        case SAT_PAYLOAD_MODE_ANT_CAL:
            return SAT_PAYLOAD_STATE_CALIBRATING;
        case SAT_PAYLOAD_MODE_CAPTURE:
            return SAT_PAYLOAD_STATE_CAPTURING;
        default:
            return SAT_PAYLOAD_STATE_CONTROL_READY;
    }
}

SatPayloadResult SatPayloadModeSim_Start(uint8_t mode,
                                         uint8_t pending_valid,
                                         SatPayloadState *state,
                                         uint8_t *active_mode,
                                         uint8_t *active_valid)
{
    if ((state == 0) || (active_mode == 0) || (active_valid == 0)) {
        return SAT_PAYLOAD_ERR_PARAM;
    }
    if ((pending_valid == 0U) || (mode > SAT_PAYLOAD_MODE_RX_SENSITIVITY)) {
        return SAT_PAYLOAD_ERR_STATE;
    }

    *state = StateForMode(mode);
    *active_mode = mode;
    *active_valid = 1U;
    return SAT_PAYLOAD_OK;
}

void SatPayloadModeSim_Stop(SatPayloadState *state,
                            uint8_t *active_mode,
                            uint8_t *active_valid)
{
    if ((state == 0) || (active_mode == 0) || (active_valid == 0)) {
        return;
    }

    *state = SAT_PAYLOAD_STATE_CONTROL_READY;
    *active_mode = SAT_PAYLOAD_MODE_NONE;
    *active_valid = 0U;
}
