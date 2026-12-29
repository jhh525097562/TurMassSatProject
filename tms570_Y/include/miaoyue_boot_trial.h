#ifndef MIAOYUE_BOOT_TRIAL_H
#define MIAOYUE_BOOT_TRIAL_H

#include "miaoyue_boot_decision.h"
#include "miaoyue_boot_request_flash.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_BOOT_TRIAL_OK = 0,
    MIAOYUE_BOOT_TRIAL_SKIPPED = 1,
    MIAOYUE_BOOT_TRIAL_ERR = -1
} MiaoyueBootTrialStatus;

int MiaoyueBootTrial_MarkBeforeJump(const MiaoyueBootRequestFlashOps *ops,
                                    uint32_t sector_length,
                                    const MiaoyueBootDecision *decision,
                                    uint32_t *sequence);
int MiaoyueBootTrial_FinalizeRollbackBeforeJump(const MiaoyueBootRequestFlashOps *ops,
                                                uint32_t sector_length,
                                                const MiaoyueBootDecision *decision,
                                                uint32_t *sequence);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_TRIAL_H */
