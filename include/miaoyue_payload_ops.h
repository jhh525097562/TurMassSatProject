#ifndef MIAOYUE_PAYLOAD_OPS_H
#define MIAOYUE_PAYLOAD_OPS_H

#include <stdint.h>

#include "miaoyue_adp.h"
#include "miaoyue_boot_request_flash.h"
#include "miaoyue_boot_state.h"
#include "miaoyue_boot_request_store.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIAOYUE_PAYLOAD_SLOT_COUNT 4U
#define MIAOYUE_PAYLOAD_BOOT_REQUEST_STORE_SIZE (MIAOYUE_RECORD_SLOT_SIZE * 4U)

typedef struct {
    uint32_t center_freq_hz;
    uint8_t rate_count;
    uint8_t rate_mode;
    uint8_t slot_config;
    uint16_t slot_byte_len[MIAOYUE_PAYLOAD_SLOT_COUNT];
    uint32_t slot_da_m[MIAOYUE_PAYLOAD_SLOT_COUNT];
    uint8_t rx_gain;
    uint8_t tx_gain;
    uint8_t antenna_mask;
    uint8_t rf_mask;
    uint8_t bcn_bits;
    uint8_t tx_bcn_antenna_mask;
    uint32_t md_agc;
    uint32_t max_frame_count;
    uint8_t sweep_mode;
    uint32_t tone_freq;
    uint8_t tone_gain;
    uint8_t acm_calib_count;
    uint8_t acm_snr_threshold;
    uint8_t local_sync;
    uint8_t local_sync_valid;
} MiaoyuePayloadWorkParams;

typedef struct {
    int (*set_work_mode)(void *user, uint8_t mode);
    int (*set_work_params)(void *user, const MiaoyuePayloadWorkParams *params);
    int (*start_data_transfer)(void *user);
    int (*stop_data_transfer)(void *user);
    void (*set_utc_seconds)(void *user, uint32_t utc_seconds);
    int (*set_rf_tx_dc)(void *user, uint8_t antenna, int16_t i_dc, int16_t q_dc);
    int (*write_register)(void *user, uint16_t address, uint32_t value);
    int (*read_register)(void *user, uint16_t device, uint16_t address,
                         uint32_t *value);
    int (*request_reset)(void *user);
    int (*request_upgrade)(void *user);
    int (*request_rollback)(void *user);
    int (*confirm_trial)(void *user);
    int (*inspect_boot_request)(void *user,
                                MiaoyueAppToBoot *request,
                                uint32_t *sequence);
    int (*get_work_params)(void *user, MiaoyuePayloadWorkParams *params);
} MiaoyuePayloadBackend;

typedef enum {
    MIAOYUE_PAYLOAD_BOOT_REQUEST_UNKNOWN = 0,
    MIAOYUE_PAYLOAD_BOOT_REQUEST_BLANK,
    MIAOYUE_PAYLOAD_BOOT_REQUEST_VALID
} MiaoyuePayloadBootRequestState;

typedef struct {
    MiaoyuePayloadWorkParams params;
    MiaoyueBootToApp boot_report;
    uint8_t boot_report_valid;
    MiaoyueAppToBoot boot_request;
    uint8_t boot_request_store[MIAOYUE_PAYLOAD_BOOT_REQUEST_STORE_SIZE];
    uint32_t boot_request_sequence;
    MiaoyuePayloadBootRequestState boot_request_state;
    const MiaoyuePayloadBackend *backend;
    void *backend_user;
} MiaoyuePayloadOpsContext;

void MiaoyuePayloadOps_Init(MiaoyuePayloadOpsContext *context,
                            MiaoyueAdpOps *ops,
                            const MiaoyuePayloadBackend *backend,
                            void *backend_user);
void MiaoyuePayloadOps_SetBootSlots(MiaoyuePayloadOpsContext *context,
                                    uint8_t current_slot,
                                    uint8_t confirmed_slot,
                                    uint8_t previous_slot);
void MiaoyuePayloadOps_SetBootRequestSequence(MiaoyuePayloadOpsContext *context,
                                               uint32_t sequence);
int MiaoyuePayloadOps_LoadBootRequestWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops);
int MiaoyuePayloadOps_RequestUpgradeWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops);
int MiaoyuePayloadOps_ApplyConfirmedBootRequest(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueAppToBoot *request,
    uint32_t sequence);
int MiaoyuePayloadOps_ConfirmTrialWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops);
int MiaoyuePayloadOps_RequestRollbackWithFlash(
    MiaoyuePayloadOpsContext *context,
    const MiaoyueBootRequestFlashOps *flash_ops);
void MiaoyuePayloadOps_InitTarget(MiaoyuePayloadOpsContext *context,
                                  MiaoyueAdpOps *ops,
                                  const MiaoyueBootToApp *boot_report);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_PAYLOAD_OPS_H */
