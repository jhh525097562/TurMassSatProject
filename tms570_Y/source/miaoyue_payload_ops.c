#include "miaoyue_payload_ops.h"
#include "miaoyue_app_boot_confirm.h"
#include "miaoyue_boot_request_flash.h"

#include <string.h>

#if defined(PLATFORM_TMS570)
#include "data_transfer.h"
#include "miaoyue_rs422_app_upgrade.h"
#include "system.h"
#include "tk8710_sat_payload_app.h"
#endif

#define MIAOYUE_DEFAULT_FREQ 506500000UL
#define MIAOYUE_DEFAULT_RATE_MODE 6U
#define MIAOYUE_DEFAULT_RX_GAIN 126U
#define MIAOYUE_DEFAULT_TX_GAIN 46U
#define MIAOYUE_DEFAULT_ANTENNA_MASK 0xFFU
#define MIAOYUE_DEFAULT_RF_MASK 0xFFU
#define MIAOYUE_DEFAULT_MD_AGC 1024UL
#define MIAOYUE_DEFAULT_MAX_FRAME_COUNT 1UL
#define MIAOYUE_DEFAULT_TONE_FREQ 335544UL
#define MIAOYUE_DEFAULT_TONE_GAIN 0x40U
#define MIAOYUE_DEFAULT_ACM_CALIB_COUNT 1U
#define MIAOYUE_DEFAULT_ACM_SNR_THRESHOLD 28U
#define MIAOYUE_PROTOCOL_RATE_TO_TK_BASE 6U

static void InitDefaultParams(MiaoyuePayloadWorkParams *params)
{
    memset(params, 0, sizeof(*params));
    params->center_freq_hz = MIAOYUE_DEFAULT_FREQ;
    params->rate_count = 1U;
    params->rate_mode = MIAOYUE_DEFAULT_RATE_MODE;
    params->slot_config = 0U;
    params->slot_byte_len[2] = 52U;
    params->slot_byte_len[3] = 52U;
    params->rx_gain = MIAOYUE_DEFAULT_RX_GAIN;
    params->tx_gain = MIAOYUE_DEFAULT_TX_GAIN;
    params->antenna_mask = MIAOYUE_DEFAULT_ANTENNA_MASK;
    params->rf_mask = MIAOYUE_DEFAULT_RF_MASK;
    params->bcn_bits = 0U;
    params->tx_bcn_antenna_mask = params->antenna_mask;
    params->md_agc = MIAOYUE_DEFAULT_MD_AGC;
    params->max_frame_count = MIAOYUE_DEFAULT_MAX_FRAME_COUNT;
    params->sweep_mode = 0U;
    params->tone_freq = MIAOYUE_DEFAULT_TONE_FREQ;
    params->tone_gain = MIAOYUE_DEFAULT_TONE_GAIN;
    params->acm_calib_count = MIAOYUE_DEFAULT_ACM_CALIB_COUNT;
    params->acm_snr_threshold = MIAOYUE_DEFAULT_ACM_SNR_THRESHOLD;
    params->local_sync = 1U; /* local sync */
    params->local_sync_valid = 1U;
}

static int OpsSetWorkMode(void *user, uint8_t mode)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->set_work_mode == 0)) {
        return -1;
    }
    return context->backend->set_work_mode(context->backend_user, mode);
}

static int OpsSetWorkParams(void *user, const MiaoyueAdpRuntimeParams *params)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    MiaoyuePayloadWorkParams candidate;

    if ((context == 0) || (params == 0) || (context->backend == 0) ||
        (context->backend->set_work_params == 0)) {
        return -1;
    }

    if (params->local_sync_valid > 1U ||
        (params->local_sync_valid != 0U && params->local_sync > 1U)) {
        return -1;
    }

    candidate = context->params;
    if (context->backend->get_work_params != 0) {
        if (context->backend->get_work_params(context->backend_user,
                                              &candidate) != 0) {
            return -1;
        }
    }

    if (params->rate_valid != 0U) {
        candidate.rate_mode = (uint8_t)(params->rate + MIAOYUE_PROTOCOL_RATE_TO_TK_BASE);
    }
    if (params->slot_valid != 0U) {
        candidate.slot_config = params->slot;
    }
    if (params->tx_power_valid != 0U) {
        candidate.tx_gain = params->tx_power;
    }
    if (params->frequency_valid != 0U) {
        candidate.center_freq_hz = params->frequency_hz;
    }
    if (params->rf_mask_valid != 0U) {
        candidate.rf_mask = params->rf_mask;
    }
    if (params->local_sync_valid != 0U) {
        candidate.local_sync = params->local_sync;
        candidate.local_sync_valid = 1U;
    } else if (candidate.local_sync_valid == 0U) {
        candidate.local_sync = 1U;
        candidate.local_sync_valid = 1U;
    }

    if (context->backend->set_work_params(context->backend_user, &candidate) != 0) {
        /* A failed read may partially fill its output; only publish success. */
        if ((context->backend->get_work_params != 0) &&
            (context->backend->get_work_params(context->backend_user,
                                               &candidate) == 0)) {
            context->params = candidate;
        }
        return -1;
    }
    context->params = candidate;
    return 0;
}

static int OpsStartDataTransfer(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->start_data_transfer == 0)) {
        return -1;
    }
    return context->backend->start_data_transfer(context->backend_user);
}

static int OpsStopDataTransfer(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context != 0) && (context->backend != 0) &&
        (context->backend->stop_data_transfer != 0)) {
        return context->backend->stop_data_transfer(context->backend_user);
    }
    return -1;
}

static void OpsSetUtcSeconds(void *user, uint32_t utc_seconds)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context != 0) && (context->backend != 0) &&
        (context->backend->set_utc_seconds != 0)) {
        context->backend->set_utc_seconds(context->backend_user, utc_seconds);
    }
}

static int OpsSetRfTxDc(void *user, uint8_t antenna, int16_t i_dc, int16_t q_dc)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->set_rf_tx_dc == 0)) {
        return -1;
    }
    return context->backend->set_rf_tx_dc(context->backend_user, antenna, i_dc, q_dc);
}

static int OpsWriteRegister(void *user, uint16_t address, uint32_t value)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->write_register == 0)) {
        return -1;
    }
    return context->backend->write_register(context->backend_user, address, value);
}

static int OpsReadRegister(void *user, uint16_t device, uint16_t address,
                           uint32_t *value)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (value == 0) || (context->backend == 0) ||
        (context->backend->read_register == 0)) {
        return -1;
    }
    return context->backend->read_register(context->backend_user,
                                           device,
                                           address,
                                           value);
}

static int OpsRequestReset(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->request_reset == 0)) {
        return -1;
    }
    return context->backend->request_reset(context->backend_user);
}

static uint8_t SelectUpgradeTarget(uint8_t current_slot)
{
    if (current_slot == (uint8_t)MIAOYUE_SLOT_APP_A) {
        return (uint8_t)MIAOYUE_SLOT_APP_B;
    }
    return (uint8_t)MIAOYUE_SLOT_APP_A;
}

static int IsAppSlot(uint8_t slot)
{
    return (slot == (uint8_t)MIAOYUE_SLOT_APP_A) ||
           (slot == (uint8_t)MIAOYUE_SLOT_APP_B);
}

static int IsBootSlot(uint8_t slot)
{
    return IsAppSlot(slot) || (slot == (uint8_t)MIAOYUE_SLOT_DEFAULT);
}

static int CanPrepareBootRequest(const MiaoyuePayloadOpsContext *context,
                                 const MiaoyueAppToBoot *request)
{
    if (request->upgrade_state != (uint8_t)MIAOYUE_UPGRADE_TRIAL) {
        return 1;
    }

    /* Only a matching authoritative rollback retires an unconfirmed trial. */
    return (context->boot_report_valid != 0U) &&
           (context->boot_report.boot_action == (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK) &&
           (context->boot_report.rollback_reason == MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED) &&
            IsBootSlot(context->boot_report.boot_target) &&
           (context->boot_report.boot_target == request->confirmed_slot) &&
           (context->boot_report.boot_target == request->previous_slot) &&
           (context->boot_report.boot_target != request->current_slot) &&
           (context->boot_report.boot_target != request->pending_slot) &&
           IsAppSlot(request->current_slot) &&
           (request->current_slot == request->pending_slot) &&
           (request->app_confirmed_flag == 0U);
}

static int BuildUpgradeRequest(const MiaoyuePayloadOpsContext *context,
                                 MiaoyueAppToBoot *candidate)
{
    uint8_t current_slot;

    if (!CanPrepareBootRequest(context, &context->boot_request) ||
        !CanPrepareBootRequest(context, candidate)) {
        return -1;
    }
    current_slot = context->boot_report.boot_target;
    if ((context->boot_report_valid == 0U) ||
        (!IsAppSlot(current_slot) &&
         (current_slot != (uint8_t)MIAOYUE_SLOT_DEFAULT))) {
        return -1;
    }
    candidate->current_slot = current_slot;
    candidate->confirmed_slot = current_slot;
    candidate->previous_slot = current_slot;
    candidate->upgrade_state = (uint8_t)MIAOYUE_UPGRADE_RECEIVING;
    candidate->pending_slot = SelectUpgradeTarget(candidate->current_slot);
    candidate->app_request = (uint8_t)MIAOYUE_APP_REQUEST_UPGRADE;
    candidate->app_confirmed_flag = 0U;
    candidate->app_health_state = 0U;
    candidate->reset_request_reason = 0U;
    return 0;
}

static int OpsRequestUpgrade(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
#if defined(PLATFORM_TMS570)
    MiaoyueBootRequestFlashOps flash_ops;

    if (MiaoyueRs422AppUpgrade_IsActive() != 0U) {
        return -1;
    }
#else
    MiaoyueAppToBoot candidate;
    uint32_t committed_sequence;
    int inspect_status;
#endif
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->request_upgrade == 0) ||
        !CanPrepareBootRequest(context, &context->boot_request)) {
        return -1;
    }
#if defined(PLATFORM_TMS570)
    MiaoyueBootRequestFlash_InitDataFlashOps(&flash_ops);
    if (MiaoyuePayloadOps_RequestUpgradeWithFlash(context, &flash_ops) != 0) {
        return -1;
    }
#else
    candidate = context->boot_request;
    committed_sequence = context->boot_request_sequence;
    if (context->backend->inspect_boot_request != 0) {
        inspect_status = context->backend->inspect_boot_request(
            context->backend_user, &candidate, &committed_sequence);
    } else {
        inspect_status = MiaoyueBootRequestStore_InspectLatest(
            context->boot_request_store,
            MIAOYUE_PAYLOAD_BOOT_REQUEST_STORE_SIZE,
            &candidate,
            &committed_sequence);
        if ((inspect_status == MIAOYUE_BOOT_REQUEST_STORE_BLANK) &&
            (context->boot_request_state != MIAOYUE_PAYLOAD_BOOT_REQUEST_BLANK)) {
            return -1;
        }
    }
    if (((inspect_status != MIAOYUE_BOOT_REQUEST_FLASH_VALID) &&
         (inspect_status != MIAOYUE_BOOT_REQUEST_FLASH_BLANK)) ||
        ((inspect_status == MIAOYUE_BOOT_REQUEST_FLASH_BLANK) &&
         (context->boot_report_valid != 0U) &&
         (context->boot_report.boot_action == (uint8_t)MIAOYUE_BOOT_ACTION_TRIAL)) ||
        (BuildUpgradeRequest(context, &candidate) != 0)) {
        return -1;
    }
    if (MiaoyueBootRequestStore_Append(context->boot_request_store,
                                       MIAOYUE_PAYLOAD_BOOT_REQUEST_STORE_SIZE,
                                       &candidate,
                                       &committed_sequence) != 0) {
        return -1;
    }
    context->boot_request = candidate;
    context->boot_request_sequence = committed_sequence;
    context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID;
#endif
    return context->backend->request_upgrade(context->backend_user);
}

static int OpsRequestRollback(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
#if defined(PLATFORM_TMS570)
    MiaoyueBootRequestFlashOps flash_ops;
#endif
    if ((context == 0) || (context->backend == 0) ||
        (context->backend->request_rollback == 0)) {
        return -1;
    }
#if defined(PLATFORM_TMS570)
    MiaoyueBootRequestFlash_InitDataFlashOps(&flash_ops);
    if (MiaoyuePayloadOps_RequestRollbackWithFlash(context, &flash_ops) != 0) {
        return -1;
    }
#else
    context->boot_request.app_request = MIAOYUE_APP_REQUEST_ROLLBACK;
    context->boot_request.reset_request_reason = MIAOYUE_ROLLBACK_APP_REQUEST;
    if (MiaoyueBootRequestStore_Append(context->boot_request_store,
                                       MIAOYUE_PAYLOAD_BOOT_REQUEST_STORE_SIZE,
                                       &context->boot_request,
                                       &context->boot_request_sequence) != 0) {
        return -1;
    }
#endif
    return context->backend->request_rollback(context->backend_user);
}

static int OpsConfirmTrial(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;

    if ((context == 0) || (context->backend == 0) ||
        (context->backend->confirm_trial == 0)) {
        return -1;
    }
    return context->backend->confirm_trial(context->backend_user);
}

static int OpsExitUpgrade(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;

    if (context == 0) {
        return -1;
    }
#if defined(PLATFORM_TMS570)
    return MiaoyueRs422AppUpgrade_Cancel();
#else
    return 0;
#endif
}

void MiaoyuePayloadOps_Init(MiaoyuePayloadOpsContext *context,
                            MiaoyueAdpOps *ops,
                            const MiaoyuePayloadBackend *backend,
                            void *backend_user)
{
    if ((context == 0) || (ops == 0)) {
        return;
    }

    memset(ops, 0, sizeof(*ops));
    InitDefaultParams(&context->params);
    (void)memset(&context->boot_report, 0, sizeof(context->boot_report));
    context->boot_report_valid = 0U;
    (void)memset(&context->boot_request, 0, sizeof(context->boot_request));
    (void)memset(context->boot_request_store, 0xFF, sizeof(context->boot_request_store));
    context->boot_request_sequence = 0U;
    context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_BLANK;
    context->backend = backend;
    context->backend_user = backend_user;

    ops->user = context;
    ops->set_work_mode = OpsSetWorkMode;
    ops->set_work_params = OpsSetWorkParams;
    ops->start_data_transfer = OpsStartDataTransfer;
    ops->stop_data_transfer = OpsStopDataTransfer;
    ops->set_utc_seconds = OpsSetUtcSeconds;
    ops->exit_upgrade = OpsExitUpgrade;
    ops->set_rf_tx_dc = OpsSetRfTxDc;
    ops->write_register = OpsWriteRegister;
    ops->read_register = OpsReadRegister;
    ops->request_reset = OpsRequestReset;
    ops->request_firmware_upgrade = OpsRequestUpgrade;
    ops->confirm_trial = OpsConfirmTrial;
    ops->request_rollback = OpsRequestRollback;
}

void MiaoyuePayloadOps_SetBootSlots(MiaoyuePayloadOpsContext *context,
                                    uint8_t current_slot,
                                    uint8_t confirmed_slot,
                                    uint8_t previous_slot)
{
    if (context == 0) {
        return;
    }
    context->boot_request.current_slot = current_slot;
    context->boot_request.confirmed_slot = confirmed_slot;
    context->boot_request.previous_slot = previous_slot;
    context->boot_request.pending_slot = SelectUpgradeTarget(current_slot);
}

void MiaoyuePayloadOps_SetBootRequestSequence(MiaoyuePayloadOpsContext *context,
                                               uint32_t sequence)
{
    if (context == 0) {
        return;
    }
    context->boot_request_sequence = sequence;
}

static int InitBlankBootRequest(const MiaoyuePayloadOpsContext *context,
                                MiaoyueAppToBoot *request)
{
    uint8_t target = context->boot_report.boot_target;
    uint8_t action = context->boot_report.boot_action;

    if ((context->boot_report_valid == 0U) ||
        (!IsAppSlot(target) && (target != (uint8_t)MIAOYUE_SLOT_DEFAULT)) ||
        ((action != (uint8_t)MIAOYUE_BOOT_ACTION_NORMAL) &&
         (action != (uint8_t)MIAOYUE_BOOT_ACTION_ROLLBACK) &&
         (action != (uint8_t)MIAOYUE_BOOT_ACTION_DEFAULT) &&
         (action != (uint8_t)MIAOYUE_BOOT_ACTION_FORCE_DEFAULT))) {
        return -1;
    }

    (void)memset(request, 0, sizeof(*request));
    request->current_slot = target;
    request->confirmed_slot = target;
    request->previous_slot = target;
    request->pending_slot = SelectUpgradeTarget(target);
    return 0;
}

int MiaoyuePayloadOps_LoadBootRequestWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops)
{
    MiaoyueAppToBoot request;
    uint32_t sequence = 0U;
    MiaoyuePayloadBootRequestState state;
    int inspect_status;

    if ((context == 0) || (flash_ops == 0)) {
        return -1;
    }
    inspect_status = MiaoyueBootRequestFlash_InspectLatest(
        flash_ops, MIAOYUE_DATA_FLASH_SECTOR_SIZE, &request, &sequence);
    if (inspect_status == MIAOYUE_BOOT_REQUEST_FLASH_VALID) {
        state = MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID;
    } else if ((inspect_status == MIAOYUE_BOOT_REQUEST_FLASH_BLANK) &&
               (InitBlankBootRequest(context, &request) == 0)) {
        state = MIAOYUE_PAYLOAD_BOOT_REQUEST_BLANK;
    } else {
        return -1;
    }

    context->boot_request = request;
    context->boot_request_sequence = sequence;
    context->boot_request_state = state;
    return 0;
}

int MiaoyuePayloadOps_RequestUpgradeWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops)
{
    MiaoyueAppToBoot candidate;
    uint32_t committed_sequence = 0U;
    int inspect_status;

    if ((context == 0) || (flash_ops == 0) ||
        !CanPrepareBootRequest(context, &context->boot_request)) {
        return -1;
    }
    inspect_status = MiaoyueBootRequestFlash_InspectLatest(
        flash_ops, MIAOYUE_DATA_FLASH_SECTOR_SIZE, &candidate,
        &committed_sequence);
    if (inspect_status == MIAOYUE_BOOT_REQUEST_FLASH_BLANK) {
        if (InitBlankBootRequest(context, &candidate) != 0) {
            return -1;
        }
    } else if (inspect_status != MIAOYUE_BOOT_REQUEST_FLASH_VALID) {
        return -1;
    }
    if ((BuildUpgradeRequest(context, &candidate) != 0) ||
        (MiaoyueBootRequestFlash_Save(flash_ops,
                                     MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                     &candidate,
                                     &committed_sequence) != 0)) {
        return -1;
    }

    context->boot_request = candidate;
    context->boot_request_sequence = committed_sequence;
    context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID;
    return 0;
}

int MiaoyuePayloadOps_ApplyConfirmedBootRequest(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueAppToBoot *request,
    uint32_t sequence)
{
    if ((context == 0) || (request == 0) ||
        (request->upgrade_state != (uint8_t)MIAOYUE_UPGRADE_CONFIRMED) ||
        (request->app_request != (uint8_t)MIAOYUE_APP_REQUEST_CONFIRM) ||
        (request->app_confirmed_flag == 0U)) {
        return -1;
    }

    context->boot_request = *request;
    context->boot_request_sequence = sequence;
    context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID;
    return 0;
}

int MiaoyuePayloadOps_ConfirmTrialWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops)
{
    MiaoyueAppToBoot committed_request;
    uint32_t committed_sequence;

    if ((context == 0) || (flash_ops == 0) ||
        (context->boot_report_valid == 0U)) {
        return -1;
    }
    if (MiaoyueAppBootConfirm_ConfirmTrial(flash_ops,
                                           MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                           &context->boot_report,
                                           &committed_request,
                                           &committed_sequence) !=
        MIAOYUE_APP_BOOT_CONFIRM_OK) {
        return -1;
    }
    return MiaoyuePayloadOps_ApplyConfirmedBootRequest(context,
                                                        &committed_request,
                                                        committed_sequence);
}

int MiaoyuePayloadOps_RequestRollbackWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops)
{
    MiaoyueAppToBoot rollback_request;
    uint32_t committed_sequence;

    if ((context == 0) || (flash_ops == 0)) {
        return -1;
    }

    rollback_request = context->boot_request;
    rollback_request.app_request = MIAOYUE_APP_REQUEST_ROLLBACK;
    rollback_request.reset_request_reason = MIAOYUE_ROLLBACK_APP_REQUEST;
    committed_sequence = context->boot_request_sequence;
    if (MiaoyueBootRequestFlash_Save(flash_ops,
                                     MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                     &rollback_request,
                                     &committed_sequence) != 0) {
        return -1;
    }

    context->boot_request = rollback_request;
    context->boot_request_sequence = committed_sequence;
    context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID;
    return 0;
}

#if defined(PLATFORM_TMS570)
static void CopyTargetParams(const MiaoyuePayloadWorkParams *src,
                             SatPayloadWorkParams *dest)
{
    uint32_t slot;

    dest->centerFreqHz = src->center_freq_hz;
    dest->rateCount = src->rate_count;
    dest->slotConfig = src->slot_config;
    dest->rates[0].rateMode = src->rate_mode;
    for (slot = 0U; slot < MIAOYUE_PAYLOAD_SLOT_COUNT; slot++) {
        dest->rates[0].slots[slot].byteLen = src->slot_byte_len[slot];
        dest->rates[0].slots[slot].daM = src->slot_da_m[slot];
    }
    dest->rxGain = src->rx_gain;
    dest->txGain = src->tx_gain;
    dest->antennaMask = src->antenna_mask;
    dest->rfMask = src->rf_mask;
    dest->bcnBits = src->bcn_bits;
    dest->txBcnAntennaMask = src->tx_bcn_antenna_mask;
    dest->mdAgc = src->md_agc;
    dest->maxFrameCount = src->max_frame_count;
    dest->sweepMode = src->sweep_mode;
    dest->toneFreq = src->tone_freq;
    dest->toneGain = src->tone_gain;
    dest->acmCalibCount = src->acm_calib_count;
    dest->acmSnrThreshold = src->acm_snr_threshold;
    dest->localSync = src->local_sync;
    dest->localSyncValid = src->local_sync_valid;
}

static void CopyPayloadParams(const SatPayloadWorkParams *src,
                              MiaoyuePayloadWorkParams *dest)
{
    uint32_t slot;

    (void)memset(dest, 0, sizeof(*dest));
    dest->center_freq_hz = src->centerFreqHz;
    dest->rate_count = src->rateCount;
    dest->rate_mode = src->rates[0].rateMode;
    dest->slot_config = src->slotConfig;
    for (slot = 0U; slot < MIAOYUE_PAYLOAD_SLOT_COUNT; slot++) {
        dest->slot_byte_len[slot] = src->rates[0].slots[slot].byteLen;
        dest->slot_da_m[slot] = src->rates[0].slots[slot].daM;
    }
    dest->rx_gain = src->rxGain;
    dest->tx_gain = src->txGain;
    dest->antenna_mask = src->antennaMask;
    dest->rf_mask = src->rfMask;
    dest->bcn_bits = src->bcnBits;
    dest->tx_bcn_antenna_mask = src->txBcnAntennaMask;
    dest->md_agc = src->mdAgc;
    dest->max_frame_count = src->maxFrameCount;
    dest->sweep_mode = src->sweepMode;
    dest->tone_freq = src->toneFreq;
    dest->tone_gain = src->toneGain;
    dest->acm_calib_count = src->acmCalibCount;
    dest->acm_snr_threshold = src->acmSnrThreshold;
    dest->local_sync = src->localSync;
    dest->local_sync_valid = src->localSyncValid;
}

static int TargetSetWorkMode(void *user, uint8_t mode)
{
    (void)user;
    return (SatPayloadApp_SetWorkMode(mode) == SAT_PAYLOAD_OK) ? 0 : -1;
}

static int TargetSetWorkParams(void *user, const MiaoyuePayloadWorkParams *params)
{
    SatPayloadWorkParams target_params;

    (void)user;
    SatPayloadApp_GetConfiguredParams(&target_params);
    CopyTargetParams(params, &target_params);
    return (SatPayloadApp_SetWorkParams(&target_params) == SAT_PAYLOAD_OK) ? 0 : -1;
}

static int TargetGetWorkParams(void *user, MiaoyuePayloadWorkParams *params)
{
    SatPayloadWorkParams target_params;

    (void)user;
    if (params == 0) {
        return -1;
    }
    SatPayloadApp_GetConfiguredParams(&target_params);
    CopyPayloadParams(&target_params, params);
    return 0;
}

static int TargetStartDataTransfer(void *user)
{
    (void)user;
    return DataTransfer_StartTransmit();
}

static int TargetStopDataTransfer(void *user)
{
    (void)user;
    return DataTransfer_StopTransmit();
}

static void TargetSetUtcSeconds(void *user, uint32_t utc_seconds)
{
    (void)user;
    DataTransfer_SetUtcSeconds(utc_seconds);
}

static int TargetSetRfTxDc(void *user, uint8_t antenna, int16_t i_dc, int16_t q_dc)
{
    (void)user;
    return (SatPayloadApp_SetRfTxDc(antenna, i_dc, q_dc) == SAT_PAYLOAD_OK) ? 0 : -1;
}

static int TargetWriteRegister(void *user, uint16_t address, uint32_t value)
{
    (void)user;
    return (SatPayloadApp_WriteRegister(address, value) == SAT_PAYLOAD_OK) ? 0 : -1;
}

static int TargetReadRegister(void *user, uint16_t device, uint16_t address,
                              uint32_t *value)
{
    (void)user;
    (void)device;
    return (SatPayloadApp_ReadRegister(address, value) == SAT_PAYLOAD_OK) ? 0 : -1;
}

static void TargetSystemReset(void)
{
    systemREG1->SYSECR = (uint32_t)(0x10U << 14U);
    while (1) {
    }
}

static int TargetRequestReset(void *user)
{
    (void)user;
    TargetSystemReset();
    return 0;
}

static int TargetRequestUpgrade(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;

    if ((context == 0) || (context->boot_report_valid == 0U)) {
        return -1;
    }
    if (DataTransfer_StopTransmit() != 0) return -1;
    return MiaoyueRs422AppUpgrade_Start(
        (MiaoyueSlotId)context->boot_report.boot_target,
        &context->boot_request_sequence);
}

static int TargetRequestRollback(void *user)
{
    (void)user;
    TargetSystemReset();
    return 0;
}

static int TargetConfirmTrial(void *user)
{
    MiaoyuePayloadOpsContext *context = (MiaoyuePayloadOpsContext *)user;
    MiaoyueBootRequestFlashOps flash_ops;

    MiaoyueBootRequestFlash_InitDataFlashOps(&flash_ops);
    return MiaoyuePayloadOps_ConfirmTrialWithFlash(context, &flash_ops);
}

static int TargetInspectBootRequest(void *user,
                                    MiaoyueAppToBoot *request,
                                    uint32_t *sequence)
{
    MiaoyueBootRequestFlashOps flash_ops;

    (void)user;
    MiaoyueBootRequestFlash_InitDataFlashOps(&flash_ops);
    return MiaoyueBootRequestFlash_InspectLatest(&flash_ops,
                                                 MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                                 request,
                                                 sequence);
}

static const MiaoyuePayloadBackend g_targetBackend = {
    TargetSetWorkMode,
    TargetSetWorkParams,
    TargetStartDataTransfer,
    TargetStopDataTransfer,
    TargetSetUtcSeconds,
    TargetSetRfTxDc,
    TargetWriteRegister,
    TargetReadRegister,
    TargetRequestReset,
    TargetRequestUpgrade,
    TargetRequestRollback,
    TargetConfirmTrial,
    TargetInspectBootRequest,
    TargetGetWorkParams
};
#endif

void MiaoyuePayloadOps_InitTarget(MiaoyuePayloadOpsContext *context,
                                  MiaoyueAdpOps *ops,
                                  const MiaoyueBootToApp *boot_report)
{
#if defined(PLATFORM_TMS570)
    MiaoyuePayloadOps_Init(context, ops, &g_targetBackend, context);
    if (context != 0) {
        context->boot_request_state = MIAOYUE_PAYLOAD_BOOT_REQUEST_UNKNOWN;
        if (boot_report != 0) {
            context->boot_report = *boot_report;
            context->boot_report_valid = 1U;
        }
    }
#else
    MiaoyuePayloadOps_Init(context, ops, 0, 0);
    if ((context != 0) && (boot_report != 0)) {
        context->boot_report = *boot_report;
        context->boot_report_valid = 1U;
    }
#endif
}
