#include "miaoyue_boot_upgrade.h"

#include <string.h>

int MiaoyueBootUpgrade_Begin(MiaoyueBootUpgradeContext *context,
                              const MiaoyueImageWriterOps *image_ops,
                              const MiaoyueBootRequestFlashOps *request_ops,
                              MiaoyueSlotId current_slot,
                              uint32_t image_size,
                              uint32_t image_crc,
                              uint32_t entry_address)
{
    return MiaoyueBootUpgrade_BeginWithVersion(context,
                                               image_ops,
                                               request_ops,
                                               current_slot,
                                               image_size,
                                               image_crc,
                                               entry_address,
                                               0U);
}

int MiaoyueBootUpgrade_BeginWithVersion(MiaoyueBootUpgradeContext *context,
                                        const MiaoyueImageWriterOps *image_ops,
                                        const MiaoyueBootRequestFlashOps *request_ops,
                                        MiaoyueSlotId current_slot,
                                        uint32_t image_size,
                                        uint32_t image_crc,
                                        uint32_t entry_address,
                                        uint32_t app_version)
{
    if ((context == 0) || (request_ops == 0)) {
        return -1;
    }

    memset(context, 0, sizeof(*context));
    context->request_ops = request_ops;
    return MiaoyueUpgradeSession_BeginWithVersion(&context->session,
                                                  image_ops,
                                                  current_slot,
                                                  image_size,
                                                  image_crc,
                                                  entry_address,
                                                  app_version);
}

int MiaoyueBootUpgrade_Write(MiaoyueBootUpgradeContext *context,
                             const uint8_t *data,
                             uint32_t length)
{
    if (context == 0) {
        return -1;
    }
    return MiaoyueUpgradeSession_Write(&context->session, data, length);
}

int MiaoyueBootUpgrade_Finish(MiaoyueBootUpgradeContext *context,
                              uint32_t *request_sequence)
{
    MiaoyueAppToBoot request;

    if ((context == 0) || (context->request_ops == 0)) {
        return -1;
    }
    if (MiaoyueUpgradeSession_Finish(&context->session, &request) != 0) {
        return -1;
    }
    return MiaoyueBootRequestFlash_Save(context->request_ops,
                                        MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                        &request,
                                        request_sequence);
}
