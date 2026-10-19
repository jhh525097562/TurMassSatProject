#ifndef TK8710_SAT_PAYLOAD_MODE_SIM_H
#define TK8710_SAT_PAYLOAD_MODE_SIM_H

#include <stdint.h>

#include "tk8710_sat_payload_app.h"

#ifdef __cplusplus
extern "C" {
#endif

SatPayloadResult SatPayloadModeSim_Start(uint8_t mode,
                                         uint8_t pending_valid,
                                         SatPayloadState *state,
                                         uint8_t *active_mode,
                                         uint8_t *active_valid);
void SatPayloadModeSim_Stop(SatPayloadState *state,
                            uint8_t *active_mode,
                            uint8_t *active_valid);

#ifdef __cplusplus
}
#endif

#endif /* TK8710_SAT_PAYLOAD_MODE_SIM_H */
