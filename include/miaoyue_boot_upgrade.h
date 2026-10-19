#ifndef MIAOYUE_BOOT_UPGRADE_H
#define MIAOYUE_BOOT_UPGRADE_H

#include "miaoyue_boot_request_flash.h"
#include "miaoyue_upgrade_session.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    MiaoyueUpgradeSession session;
    const MiaoyueBootRequestFlashOps *request_ops;
} MiaoyueBootUpgradeContext;

int MiaoyueBootUpgrade_Begin(MiaoyueBootUpgradeContext *context,
                              const MiaoyueImageWriterOps *image_ops,
                              const MiaoyueBootRequestFlashOps *request_ops,
                              MiaoyueSlotId current_slot,
                              uint32_t image_size,
                              uint32_t image_crc,
                              uint32_t entry_address);
int MiaoyueBootUpgrade_BeginWithVersion(MiaoyueBootUpgradeContext *context,
                                        const MiaoyueImageWriterOps *image_ops,
                                        const MiaoyueBootRequestFlashOps *request_ops,
                                        MiaoyueSlotId current_slot,
                                        uint32_t image_size,
                                        uint32_t image_crc,
                                        uint32_t entry_address,
                                        uint32_t app_version);
int MiaoyueBootUpgrade_Write(MiaoyueBootUpgradeContext *context,
                             const uint8_t *data,
                             uint32_t length);
int MiaoyueBootUpgrade_Finish(MiaoyueBootUpgradeContext *context,
                              uint32_t *request_sequence);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_UPGRADE_H */
