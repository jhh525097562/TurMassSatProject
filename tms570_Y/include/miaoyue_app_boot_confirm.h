#ifndef MIAOYUE_APP_BOOT_CONFIRM_H
#define MIAOYUE_APP_BOOT_CONFIRM_H

#include "miaoyue_boot_request_flash.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_APP_BOOT_CONFIRM_OK = 0,
    MIAOYUE_APP_BOOT_CONFIRM_SKIPPED = 1,
    MIAOYUE_APP_BOOT_CONFIRM_ERR = -1
} MiaoyueAppBootConfirmStatus;

int MiaoyueAppBootConfirm_ConfirmTrial(const MiaoyueBootRequestFlashOps *ops,
                                       uint32_t sector_length,
                                       const MiaoyueBootToApp *boot_report,
                                       MiaoyueAppToBoot *committed_request,
                                       uint32_t *committed_sequence);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_APP_BOOT_CONFIRM_H */
