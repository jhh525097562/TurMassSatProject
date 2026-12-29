#ifndef MIAOYUE_RS422_APP_UPGRADE_H
#define MIAOYUE_RS422_APP_UPGRADE_H

#include <stdint.h>

#include "miaoyue_image_validation.h"

#ifdef __cplusplus
extern "C" {
#endif

int MiaoyueRs422AppUpgrade_Start(MiaoyueSlotId current_slot,
                                 uint32_t *request_sequence);
int MiaoyueRs422AppUpgrade_Process(uint32_t now_ms);
uint8_t MiaoyueRs422AppUpgrade_IsActive(void);
int MiaoyueRs422AppUpgrade_Cancel(void);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_APP_UPGRADE_H */
