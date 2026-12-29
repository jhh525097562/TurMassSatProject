#include "miaoyue_app_boot_confirm.h"

static uint32_t IsAppSlot(uint8_t slot)
{
    return (uint32_t)((slot == (uint8_t)MIAOYUE_SLOT_APP_A) ||
                      (slot == (uint8_t)MIAOYUE_SLOT_APP_B));
}

int MiaoyueAppBootConfirm_ConfirmTrial(const MiaoyueBootRequestFlashOps *ops,
                                       uint32_t sector_length,
                                       const MiaoyueBootToApp *boot_report,
                                       MiaoyueAppToBoot *committed_request,
                                       uint32_t *committed_sequence)
{
    MiaoyueAppToBoot request;
    uint8_t target;
    uint32_t loaded_sequence = 0U;
    int save_status;

    if ((ops == 0) || (boot_report == 0) || (committed_request == 0) ||
        (committed_sequence == 0)) {
        return MIAOYUE_APP_BOOT_CONFIRM_ERR;
    }
    if (boot_report->boot_action != (uint8_t)MIAOYUE_BOOT_ACTION_TRIAL) {
        return MIAOYUE_APP_BOOT_CONFIRM_SKIPPED;
    }
    target = boot_report->boot_target;
    if (IsAppSlot(target) == 0U) {
        return MIAOYUE_APP_BOOT_CONFIRM_ERR;
    }
    if (MiaoyueBootRequestFlash_LoadLatest(ops, sector_length, &request,
                                           &loaded_sequence) !=
        MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_APP_BOOT_CONFIRM_ERR;
    }
    if ((request.upgrade_state != (uint8_t)MIAOYUE_UPGRADE_TRIAL) ||
        (request.pending_slot != target) ||
        (request.current_slot != target) ||
        (request.app_confirmed_flag != 0U)) {
        return MIAOYUE_APP_BOOT_CONFIRM_ERR;
    }

    request.app_request = (uint8_t)MIAOYUE_APP_REQUEST_CONFIRM;
    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_CONFIRMED;
    request.current_slot = target;
    request.confirmed_slot = target;
    request.pending_slot = (uint8_t)MIAOYUE_SLOT_NONE;
    request.app_confirmed_flag = 1U;
    request.app_health_state = 1U;

    save_status = MiaoyueBootRequestFlash_AppendWithoutErase(ops,
                                                             sector_length,
                                                             &request,
                                                             &loaded_sequence);
    if (save_status != MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_APP_BOOT_CONFIRM_ERR;
    }
    *committed_request = request;
    *committed_sequence = loaded_sequence;
    return MIAOYUE_APP_BOOT_CONFIRM_OK;
}
