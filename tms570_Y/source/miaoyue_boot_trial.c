#include "miaoyue_boot_trial.h"

int MiaoyueBootTrial_MarkBeforeJump(const MiaoyueBootRequestFlashOps *ops,
                                    uint32_t sector_length,
                                    const MiaoyueBootDecision *decision,
                                    uint32_t *sequence)
{
    MiaoyueAppToBoot request;
    int save_status;

    if ((ops == 0) || (decision == 0) || (sequence == 0)) {
        return MIAOYUE_BOOT_TRIAL_ERR;
    }
    if (decision->boot_to_app.boot_action != (uint8_t)MIAOYUE_BOOT_ACTION_TRIAL) {
        return MIAOYUE_BOOT_TRIAL_SKIPPED;
    }
    if (MiaoyueBootRequestFlash_LoadLatest(ops, sector_length, &request, sequence) !=
        MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_BOOT_TRIAL_ERR;
    }
    if ((request.upgrade_state != (uint8_t)MIAOYUE_UPGRADE_READY) ||
        (request.pending_slot != decision->boot_to_app.boot_target)) {
        return MIAOYUE_BOOT_TRIAL_SKIPPED;
    }

    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_TRIAL;
    request.current_slot = decision->boot_to_app.boot_target;
    request.app_confirmed_flag = 0U;
    request.app_health_state = 0U;

    save_status = MiaoyueBootRequestFlash_Save(ops, sector_length, &request, sequence);
    return (save_status == MIAOYUE_BOOT_REQUEST_STORE_OK) ? MIAOYUE_BOOT_TRIAL_OK : MIAOYUE_BOOT_TRIAL_ERR;
}

int MiaoyueBootTrial_FinalizeRollbackBeforeJump(const MiaoyueBootRequestFlashOps *ops,
                                                uint32_t sector_length,
                                                const MiaoyueBootDecision *decision,
                                                uint32_t *sequence)
{
    MiaoyueAppToBoot request;
    uint8_t target;
    int save_status;

    if ((ops == 0) || (decision == 0) || (sequence == 0)) {
        return MIAOYUE_BOOT_TRIAL_ERR;
    }
    if ((decision->boot_to_app.boot_action != (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK) ||
        (decision->boot_to_app.rollback_reason != (uint16_t)MIAOYUE_ROLLBACK_APP_REQUEST)) {
        return MIAOYUE_BOOT_TRIAL_SKIPPED;
    }
    target = decision->boot_to_app.boot_target;
    if ((target != (uint8_t)MIAOYUE_SLOT_APP_A) &&
        (target != (uint8_t)MIAOYUE_SLOT_APP_B)) {
        return MIAOYUE_BOOT_TRIAL_ERR;
    }
    if (MiaoyueBootRequestFlash_LoadLatest(ops, sector_length, &request, sequence) !=
        MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_BOOT_TRIAL_ERR;
    }
    if (request.app_request != (uint8_t)MIAOYUE_APP_REQUEST_ROLLBACK) {
        return MIAOYUE_BOOT_TRIAL_SKIPPED;
    }

    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_CONFIRMED;
    request.current_slot = target;
    request.confirmed_slot = target;
    request.pending_slot = (uint8_t)MIAOYUE_SLOT_NONE;
    request.previous_slot = target;
    request.app_confirmed_flag = 1U;
    request.app_health_state = 1U;
    request.app_request = (uint8_t)MIAOYUE_APP_REQUEST_NONE;
    request.new_image_version = 0U;
    request.image_size = 0U;
    request.image_crc = 0U;
    request.image_crc_copy = 0U;
    request.reset_request_reason = 0U;

    save_status = MiaoyueBootRequestFlash_Save(ops, sector_length, &request, sequence);
    return (save_status == MIAOYUE_BOOT_REQUEST_STORE_OK) ? MIAOYUE_BOOT_TRIAL_OK : MIAOYUE_BOOT_TRIAL_ERR;
}
