#ifndef MIAOYUE_UPGRADE_SESSION_H
#define MIAOYUE_UPGRADE_SESSION_H

#include "miaoyue_boot_state.h"
#include "miaoyue_image_writer.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    MiaoyueImageWriterContext writer;
    MiaoyueSlotId current_slot;
    MiaoyueSlotId target_slot;
    uint32_t image_size;
    uint32_t image_crc;
    uint32_t app_version;
} MiaoyueUpgradeSession;

int MiaoyueUpgradeSession_Begin(MiaoyueUpgradeSession *session,
                                 const MiaoyueImageWriterOps *ops,
                                 MiaoyueSlotId current_slot,
                                 uint32_t image_size,
                                 uint32_t image_crc,
                                 uint32_t entry_address);
int MiaoyueUpgradeSession_BeginWithVersion(MiaoyueUpgradeSession *session,
                                           const MiaoyueImageWriterOps *ops,
                                           MiaoyueSlotId current_slot,
                                           uint32_t image_size,
                                           uint32_t image_crc,
                                           uint32_t entry_address,
                                           uint32_t app_version);
int MiaoyueUpgradeSession_Write(MiaoyueUpgradeSession *session,
                                const uint8_t *data,
                                uint32_t length);
int MiaoyueUpgradeSession_Finish(MiaoyueUpgradeSession *session,
                                 MiaoyueAppToBoot *request);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_UPGRADE_SESSION_H */
