#include "miaoyue_boot_decision.h"

#include <string.h>

static uint32_t IsAppSlot(uint8_t slot)
{
    return (uint32_t)((slot == (uint8_t)MIAOYUE_SLOT_APP_A) ||
                      (slot == (uint8_t)MIAOYUE_SLOT_APP_B));
}

static uint32_t SlotIsBootable(MiaoyueSlotId slot,
                               uint32_t app_a_bootable,
                               uint32_t app_b_bootable,
                               uint32_t default_bootable)
{
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return app_a_bootable;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return app_b_bootable;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT) {
        return default_bootable;
    }
    return 0U;
}

static uint32_t GetSlotBase(MiaoyueSlotId slot)
{
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return MIAOYUE_APP_A_BASE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return MIAOYUE_APP_B_BASE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT) {
        return MIAOYUE_DEFAULT_APP_BASE;
    }
    return MIAOYUE_DEFAULT_APP_BASE;
}

static uint32_t GetSlotSize(MiaoyueSlotId slot)
{
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return MIAOYUE_APP_A_SIZE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return MIAOYUE_APP_B_SIZE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT) {
        return MIAOYUE_DEFAULT_APP_SIZE;
    }
    return MIAOYUE_DEFAULT_APP_SIZE;
}

static void SetDefaultDecision(MiaoyueBootDecision *decision)
{
    (void)memset(decision, 0, sizeof(*decision));
    decision->slot = (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT;
    decision->boot_to_app.boot_reason = (uint8_t)MIAOYUE_BOOT_REASON_POWER_ON;
    decision->boot_to_app.boot_target = (uint8_t)MIAOYUE_SLOT_DEFAULT;
    decision->boot_to_app.boot_action = (uint8_t)MIAOYUE_BOOT_ACTION_DEFAULT;
    decision->boot_to_app.image_crc_status =
        (uint16_t)MIAOYUE_IMAGE_CRC_STATUS_OK;
}

static void SetNoSlotDecision(MiaoyueBootDecision *decision)
{
    (void)memset(decision, 0, sizeof(*decision));
    decision->slot = (MiaoyueSlotId)MIAOYUE_SLOT_NONE;
    decision->boot_to_app.boot_reason = (uint8_t)MIAOYUE_BOOT_REASON_POWER_ON;
    decision->boot_to_app.boot_target = (uint8_t)MIAOYUE_SLOT_NONE;
    decision->boot_to_app.boot_action =
        (uint8_t)MIAOYUE_BOOT_ACTION_RECOVERY_WAIT;
    decision->boot_to_app.image_crc_status =
        (uint16_t)MIAOYUE_IMAGE_CRC_STATUS_ERROR;
}

static void SetSlotDecision(MiaoyueBootDecision *decision,
                            MiaoyueSlotId slot,
                            uint8_t action,
                            uint16_t rollback_reason)
{
    decision->slot = slot;
    decision->boot_to_app.boot_target = (uint8_t)slot;
    decision->boot_to_app.boot_action = action;
    decision->boot_to_app.rollback_reason = rollback_reason;
    decision->boot_to_app.image_crc_status =
        (uint16_t)MIAOYUE_IMAGE_CRC_STATUS_OK;
}

int MiaoyueBootDecision_Select(const MiaoyueAppToBoot *request,
                               uint32_t request_valid,
                               MiaoyueBootDecision *decision)
{
    return MiaoyueBootDecision_SelectWithAvailability(request,
                                                      request_valid,
                                                      1U,
                                                      1U,
                                                      1U,
                                                      decision);
}

int MiaoyueBootDecision_SelectWithAvailability(const MiaoyueAppToBoot *request,
                                               uint32_t request_valid,
                                               uint32_t app_a_bootable,
                                               uint32_t app_b_bootable,
                                               uint32_t default_bootable,
                                               MiaoyueBootDecision *decision)
{
    uint16_t invalid_reason = (uint16_t)MIAOYUE_ROLLBACK_NONE;

    if (decision == 0) {
        return -1;
    }

    SetNoSlotDecision(decision);

    if ((request == 0) || (request_valid == 0U)) {
        if (app_a_bootable != 0U) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)MIAOYUE_SLOT_APP_A,
                            (uint8_t)MIAOYUE_BOOT_ACTION_NORMAL,
                            (uint16_t)MIAOYUE_ROLLBACK_NONE);
        } else if (app_b_bootable != 0U) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)MIAOYUE_SLOT_APP_B,
                            (uint8_t)MIAOYUE_BOOT_ACTION_NORMAL,
                            (uint16_t)MIAOYUE_ROLLBACK_NONE);
        } else if (default_bootable != 0U) {
            SetDefaultDecision(decision);
        }
        return 0;
    }

    if ((request->upgrade_state == (uint8_t)MIAOYUE_UPGRADE_TRIAL) &&
        (request->app_confirmed_flag == 0U)) {
        if (IsAppSlot(request->previous_slot) != 0U) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)request->previous_slot,
                             (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                             (uint16_t)MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED);
        } else if (request->previous_slot == (uint8_t)MIAOYUE_SLOT_DEFAULT) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT,
                            (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                            (uint16_t)MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED);
        } else if (IsAppSlot(request->confirmed_slot) != 0U) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)request->confirmed_slot,
                            (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                            (uint16_t)MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED);
        } else if (request->confirmed_slot == (uint8_t)MIAOYUE_SLOT_DEFAULT) {
            SetSlotDecision(decision,
                            (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT,
                            (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                            (uint16_t)MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED);
        }
        invalid_reason = (uint16_t)MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED;
    } else if ((request->app_request == (uint8_t)MIAOYUE_APP_REQUEST_UPGRADE) &&
        (request->upgrade_state == (uint8_t)MIAOYUE_UPGRADE_READY) &&
        (IsAppSlot(request->pending_slot) != 0U)) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)request->pending_slot,
                        (uint8_t)MIAOYUE_BOOT_ACTION_TRIAL,
                        (uint16_t)MIAOYUE_ROLLBACK_NONE);
        invalid_reason = (uint16_t)MIAOYUE_ROLLBACK_PENDING_CRC_FAIL;
    } else if ((request->app_request == (uint8_t)MIAOYUE_APP_REQUEST_ROLLBACK) &&
               (IsAppSlot(request->previous_slot) != 0U)) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)request->previous_slot,
                        (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                        (uint16_t)MIAOYUE_ROLLBACK_APP_REQUEST);
        invalid_reason = (uint16_t)MIAOYUE_ROLLBACK_APP_REQUEST;
    } else if (IsAppSlot(request->confirmed_slot) != 0U) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)request->confirmed_slot,
                        (uint8_t)MIAOYUE_BOOT_ACTION_NORMAL,
                        (uint16_t)MIAOYUE_ROLLBACK_NONE);
        invalid_reason = (uint16_t)MIAOYUE_ROLLBACK_CONFIRMED_SLOT_INVALID;
    }

    if (SlotIsBootable(decision->slot, app_a_bootable, app_b_bootable, default_bootable) != 0U) {
        return 0;
    }
    SetNoSlotDecision(decision);

    if ((IsAppSlot(request->confirmed_slot) != 0U) &&
        (SlotIsBootable((MiaoyueSlotId)request->confirmed_slot,
                        app_a_bootable,
                        app_b_bootable,
                        default_bootable) != 0U)) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)request->confirmed_slot,
                        (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                        invalid_reason);
    } else if ((IsAppSlot(request->previous_slot) != 0U) &&
               (SlotIsBootable((MiaoyueSlotId)request->previous_slot,
                               app_a_bootable,
                               app_b_bootable,
                               default_bootable) != 0U)) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)request->previous_slot,
                        (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK,
                        invalid_reason);
    } else if (default_bootable != 0U) {
        SetSlotDecision(decision,
                        (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT,
                        (uint8_t)MIAOYUE_BOOT_ACTION_DEFAULT,
                        invalid_reason);
    }

    return 0;
}

uint32_t MiaoyueBootDecision_IsSlotStatusBootable(MiaoyueSlotId slot,
                                                   const uint32_t *status_words,
                                                   uint32_t status_word_count)
{
    const uint32_t entry_fallback = MiaoyueBootDecision_GetSlotEntryFallback(slot);
    const uint32_t limit = GetSlotBase(slot) + GetSlotSize(slot);
    uint32_t entry;

    if ((status_words == 0) || (status_word_count < 2U) ||
        (status_words[0] != 0x5A5A5A5AU)) {
        return 0U;
    }
    entry = status_words[1];
    return (uint32_t)((entry >= entry_fallback) &&
                      (entry < limit) &&
                      ((entry & 0x3U) == 0U));
}

uint32_t MiaoyueBootDecision_GetSlotStatusAddress(MiaoyueSlotId slot)
{
    return GetSlotBase(slot);
}

uint32_t MiaoyueBootDecision_GetSlotEntryFallback(MiaoyueSlotId slot)
{
    return GetSlotBase(slot) + 0x20U;
}

uint32_t MiaoyueBootDecision_GetSlotEntryAddress(MiaoyueSlotId slot,
                                                 const uint32_t *status_words,
                                                 uint32_t status_word_count)
{
    const uint32_t base = GetSlotBase(slot);
    const uint32_t limit = base + GetSlotSize(slot);
    uint32_t entry;

    if ((status_words == 0) || (status_word_count < 2U) || (status_words[0] != 0x5A5A5A5AU)) {
        return MiaoyueBootDecision_GetSlotEntryFallback(slot);
    }

    entry = status_words[1];
    if ((entry >= MiaoyueBootDecision_GetSlotEntryFallback(slot)) &&
        (entry < limit) &&
        ((entry & 0x3U) == 0U)) {
        return entry;
    }

    return MiaoyueBootDecision_GetSlotEntryFallback(slot);
}
