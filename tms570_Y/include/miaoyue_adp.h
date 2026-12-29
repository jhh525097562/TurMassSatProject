#ifndef MIAOYUE_ADP_H
#define MIAOYUE_ADP_H

#include <stdint.h>
#include "miaoyue_tts.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_ADP_OK = 0,
    MIAOYUE_ADP_ERR_ARG = -1,
    MIAOYUE_ADP_ERR_RANGE = -2,
    MIAOYUE_ADP_ERR_UNSUPPORTED = -3,
    MIAOYUE_ADP_ERR_BACKEND = -4
} MiaoyueAdpStatus;

typedef enum {
    MIAOYUE_ADP_ACTION_NONE = 0,
    MIAOYUE_ADP_ACTION_SET_WORK_MODE,
    MIAOYUE_ADP_ACTION_SET_RATE,
    MIAOYUE_ADP_ACTION_SET_SLOT,
    MIAOYUE_ADP_ACTION_SET_TX_POWER,
    MIAOYUE_ADP_ACTION_SET_FREQUENCY,
    MIAOYUE_ADP_ACTION_SET_RF_MASK,
    MIAOYUE_ADP_ACTION_RESET,
    MIAOYUE_ADP_ACTION_FIRMWARE_UPGRADE,
    MIAOYUE_ADP_ACTION_DATA_TRANSFER,
    MIAOYUE_ADP_ACTION_WRITE_REG,
    MIAOYUE_ADP_ACTION_READ_REG,
    MIAOYUE_ADP_ACTION_ROLLBACK,
    MIAOYUE_ADP_ACTION_SET_UTC,
    MIAOYUE_ADP_ACTION_SET_RF_TX_DC,
    MIAOYUE_ADP_ACTION_CONFIRM_TRIAL,
    MIAOYUE_ADP_ACTION_EXIT_UPGRADE,
    MIAOYUE_ADP_ACTION_SET_SYNC_MODE
} MiaoyueAdpActionType;

typedef struct {
    uint16_t address;
    uint32_t value;
} MiaoyueAdpRegisterAction;

typedef struct {
    uint16_t device;
    uint16_t address;
} MiaoyueAdpReadRegisterAction;

typedef struct {
    uint8_t antenna;
    int16_t i_dc;
    int16_t q_dc;
} MiaoyueAdpRfTxDcAction;

typedef struct {
    MiaoyueAdpActionType type;
    union {
        uint8_t work_mode;
        uint8_t rate;
        uint8_t slot;
        uint8_t tx_power;
        uint32_t frequency_hz;
        uint8_t rf_mask;
        uint8_t local_sync; /* 0 external, 1 local */
        uint8_t data_transfer_enabled;
        uint32_t utc_seconds;
        MiaoyueAdpRegisterAction write_reg;
        MiaoyueAdpReadRegisterAction read_reg;
        MiaoyueAdpRfTxDcAction rf_tx_dc;
    } value;
} MiaoyueAdpAction;

typedef struct {
    uint8_t rate;
    uint8_t slot;
    uint8_t tx_power;
    uint8_t rf_mask;
    uint8_t rate_valid;
    uint8_t slot_valid;
    uint8_t tx_power_valid;
    uint8_t rf_mask_valid;
    uint8_t frequency_valid;
    uint32_t frequency_hz;
    uint8_t local_sync;
    uint8_t local_sync_valid; /* partial configuration: 0 means unspecified */
} MiaoyueAdpRuntimeParams;

typedef struct {
    MiaoyueAdpRuntimeParams pending_params;
    uint16_t last_read_register_device;
    uint16_t last_read_register_address;
    uint32_t last_read_register_value;
    uint8_t last_read_register_valid;
} MiaoyueAdpContext;

typedef struct {
    void *user;
    int (*set_work_mode)(void *user, uint8_t mode);
    int (*set_work_params)(void *user,
                           const MiaoyueAdpRuntimeParams *params);
    int (*start_data_transfer)(void *user);
    int (*stop_data_transfer)(void *user);
    void (*set_utc_seconds)(void *user, uint32_t utc_seconds);
    int (*set_rf_tx_dc)(void *user, uint8_t antenna,
                        int16_t i_dc, int16_t q_dc);
    int (*request_reset)(void *user);
    int (*request_firmware_upgrade)(void *user);
    int (*confirm_trial)(void *user);
    int (*exit_upgrade)(void *user);
    int (*request_rollback)(void *user);
    int (*write_register)(void *user, uint16_t address, uint32_t value);
    int (*read_register)(void *user, uint16_t device, uint16_t address,
                         uint32_t *value);
} MiaoyueAdpOps;

int MiaoyueAdp_TranslateCommand(const MiaoyueTtsCommand *command,
                                MiaoyueAdpAction *action);
void MiaoyueAdp_InitContext(MiaoyueAdpContext *context);
int MiaoyueAdp_ExecuteAction(MiaoyueAdpContext *context,
                             const MiaoyueAdpOps *ops,
                             const MiaoyueAdpAction *action);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_ADP_H */
