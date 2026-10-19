#ifndef MIAOYUE_RS422_UPDATER_H
#define MIAOYUE_RS422_UPDATER_H

#include "miaoyue_rs422_upgrade.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_RS422_UPDATER_OK = 0,
    MIAOYUE_RS422_UPDATER_WAIT = 1,
    MIAOYUE_RS422_UPDATER_ERR = -1
} MiaoyueRs422UpdaterStatus;

void MiaoyueRs422Updater_Reset(void);
int MiaoyueRs422Updater_CheckReceiveTimeout(uint32_t now_ms,
                                            uint32_t timeout_ms);
uint8_t MiaoyueRs422Updater_IsReceivingImage(void);
uint32_t MiaoyueRs422Updater_GetReceivedBytes(void);
int MiaoyueRs422Updater_Run(const MiaoyueRs422ByteSource *source,
                            const MiaoyueImageWriterOps *image_ops,
                            const MiaoyueBootRequestFlashOps *request_ops,
                            MiaoyueSlotId current_slot,
                            uint32_t *request_sequence,
                            uint32_t max_bytes);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_UPDATER_H */
