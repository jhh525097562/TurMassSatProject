#ifndef MIAOYUE_RESET_REASON_H
#define MIAOYUE_RESET_REASON_H

#include <stdint.h>

#include "miaoyue_boot_state.h"

#ifdef __cplusplus
extern "C" {
#endif

uint8_t MiaoyueResetReason_FromStatus(uint32_t reset_status);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RESET_REASON_H */
