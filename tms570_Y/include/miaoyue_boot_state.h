#ifndef MIAOYUE_BOOT_STATE_H
#define MIAOYUE_BOOT_STATE_H

#include <stdint.h>
#include "miaoyue_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIAOYUE_RECORD_HEADER_LEN 12U
#define MIAOYUE_RECORD_CRC_LEN 4U
#define MIAOYUE_BOOT_TO_APP_PAYLOAD_LEN 16U
#define MIAOYUE_APP_TO_BOOT_PAYLOAD_LEN 32U
#define MIAOYUE_RECORD_SLOT_SIZE 128U
#define MIAOYUE_RECORD_COMMIT_LEN 8U
#define MIAOYUE_RECORD_MIN_LEN (MIAOYUE_RECORD_HEADER_LEN + MIAOYUE_RECORD_CRC_LEN)

typedef enum {
    MIAOYUE_BOOT_REASON_POWER_ON = 1U,
    MIAOYUE_BOOT_REASON_SOFTWARE_RESET = 2U,
    MIAOYUE_BOOT_REASON_WATCHDOG = 3U,
    MIAOYUE_BOOT_REASON_FAULT_RESET = 4U
} MiaoyueBootReason;

typedef enum {
    MIAOYUE_BOOT_ACTION_NORMAL = 1U,
    MIAOYUE_BOOT_ACTION_TRIAL = 2U,
    MIAOYUE_BOOT_ACTION_ROLLBACK = 3U,
    MIAOYUE_BOOT_ACTION_DEFAULT = 4U,
    MIAOYUE_BOOT_ACTION_FORCE_DEFAULT = 5U,
    MIAOYUE_BOOT_ACTION_RECOVERY_WAIT = 6U
} MiaoyueBootAction;

typedef enum {
    MIAOYUE_IMAGE_CRC_STATUS_UNKNOWN = 0U,
    MIAOYUE_IMAGE_CRC_STATUS_OK = 1U,
    MIAOYUE_IMAGE_CRC_STATUS_ERROR = 2U
} MiaoyueImageCrcStatus;

typedef enum {
    MIAOYUE_ROLLBACK_NONE = 0U,
    MIAOYUE_ROLLBACK_PENDING_CRC_FAIL = 1U,
    MIAOYUE_ROLLBACK_TRIAL_NOT_CONFIRMED = 2U,
    MIAOYUE_ROLLBACK_APP_REQUEST = 3U,
    MIAOYUE_ROLLBACK_CONFIRMED_SLOT_INVALID = 4U
} MiaoyueRollbackReason;

typedef enum {
    MIAOYUE_UPGRADE_IDLE = 0U,
    MIAOYUE_UPGRADE_RECEIVING = 1U,
    MIAOYUE_UPGRADE_READY = 2U,
    MIAOYUE_UPGRADE_TRIAL = 3U,
    MIAOYUE_UPGRADE_CONFIRMED = 4U
} MiaoyueUpgradeState;

typedef enum {
    MIAOYUE_APP_REQUEST_NONE = 0U,
    MIAOYUE_APP_REQUEST_UPGRADE = 1U,
    MIAOYUE_APP_REQUEST_ROLLBACK = 2U,
    MIAOYUE_APP_REQUEST_CONFIRM = 3U,
    MIAOYUE_APP_REQUEST_RESET = 4U
} MiaoyueAppRequest;

typedef struct {
    uint8_t boot_reason;
    uint8_t boot_target;
    uint8_t boot_action;
    uint8_t force_default_flag;
    uint16_t rollback_reason;
    uint16_t image_crc_status;
    uint32_t trial_boot_count;
    uint32_t boot_sequence;
} MiaoyueBootToApp;

typedef struct {
    uint8_t upgrade_state;
    uint8_t current_slot;
    uint8_t confirmed_slot;
    uint8_t pending_slot;
    uint8_t previous_slot;
    uint8_t app_confirmed_flag;
    uint8_t app_health_state;
    uint8_t app_request;
    uint32_t new_image_version;
    uint32_t image_size;
    uint32_t image_crc;
    uint32_t image_crc_copy;
    uint32_t last_fault_code;
    uint32_t reset_request_reason;
} MiaoyueAppToBoot;

uint32_t MiaoyueBootState_Crc32(const uint8_t *data, uint32_t length);
int MiaoyueBootState_EncodeBootToApp(uint8_t *record, uint32_t capacity,
                                     uint32_t sequence,
                                     const MiaoyueBootToApp *payload,
                                     uint32_t *used);
int MiaoyueBootState_DecodeBootToApp(const uint8_t *record, uint32_t length,
                                     MiaoyueBootToApp *payload);
int MiaoyueBootState_FindLatestBootToApp(const uint8_t *sector,
                                          uint32_t sector_length,
                                          MiaoyueBootToApp *payload);
int MiaoyueBootState_EncodeAppToBoot(uint8_t *record, uint32_t capacity,
                                     uint32_t sequence,
                                     const MiaoyueAppToBoot *payload,
                                     uint32_t *used);
int MiaoyueBootState_DecodeAppToBoot(const uint8_t *record, uint32_t length,
                                     MiaoyueAppToBoot *payload);
int MiaoyueBootState_FindLatestAppToBoot(const uint8_t *sector,
                                         uint32_t sector_length,
                                         MiaoyueAppToBoot *payload);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_STATE_H */
