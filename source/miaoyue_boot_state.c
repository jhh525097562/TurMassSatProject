#include "miaoyue_boot_state.h"

#include <string.h>

#define BOOT_TO_APP_OFFSET_BOOT_REASON 0U
#define BOOT_TO_APP_OFFSET_BOOT_TARGET 1U
#define BOOT_TO_APP_OFFSET_BOOT_ACTION 2U
#define BOOT_TO_APP_OFFSET_FORCE_DEFAULT_FLAG 3U
#define BOOT_TO_APP_OFFSET_ROLLBACK_REASON 4U
#define BOOT_TO_APP_OFFSET_IMAGE_CRC_STATUS 6U
#define BOOT_TO_APP_OFFSET_TRIAL_BOOT_COUNT 8U
#define BOOT_TO_APP_OFFSET_BOOT_SEQUENCE 12U

#define APP_TO_BOOT_OFFSET_UPGRADE_STATE 0U
#define APP_TO_BOOT_OFFSET_CURRENT_SLOT 1U
#define APP_TO_BOOT_OFFSET_CONFIRMED_SLOT 2U
#define APP_TO_BOOT_OFFSET_PENDING_SLOT 3U
#define APP_TO_BOOT_OFFSET_PREVIOUS_SLOT 4U
#define APP_TO_BOOT_OFFSET_APP_CONFIRMED 5U
#define APP_TO_BOOT_OFFSET_APP_HEALTH 6U
#define APP_TO_BOOT_OFFSET_APP_REQUEST 7U
#define APP_TO_BOOT_OFFSET_NEW_IMAGE_VERSION 8U
#define APP_TO_BOOT_OFFSET_IMAGE_SIZE 12U
#define APP_TO_BOOT_OFFSET_IMAGE_CRC 16U
#define APP_TO_BOOT_OFFSET_IMAGE_CRC_COPY 20U
#define APP_TO_BOOT_OFFSET_LAST_FAULT_CODE 24U
#define APP_TO_BOOT_OFFSET_RESET_REQUEST_REASON 28U

static void WriteBe16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

static void WriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static uint16_t ReadBe16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
}

static uint32_t ReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}

static void EncodeBootToAppPayload(uint8_t *data, const MiaoyueBootToApp *payload)
{
    data[BOOT_TO_APP_OFFSET_BOOT_REASON] = payload->boot_reason;
    data[BOOT_TO_APP_OFFSET_BOOT_TARGET] = payload->boot_target;
    data[BOOT_TO_APP_OFFSET_BOOT_ACTION] = payload->boot_action;
    data[BOOT_TO_APP_OFFSET_FORCE_DEFAULT_FLAG] = payload->force_default_flag;
    WriteBe16(&data[BOOT_TO_APP_OFFSET_ROLLBACK_REASON], payload->rollback_reason);
    WriteBe16(&data[BOOT_TO_APP_OFFSET_IMAGE_CRC_STATUS], payload->image_crc_status);
    WriteBe32(&data[BOOT_TO_APP_OFFSET_TRIAL_BOOT_COUNT], payload->trial_boot_count);
    WriteBe32(&data[BOOT_TO_APP_OFFSET_BOOT_SEQUENCE], payload->boot_sequence);
}

static void DecodeBootToAppPayload(const uint8_t *data, MiaoyueBootToApp *payload)
{
    payload->boot_reason = data[BOOT_TO_APP_OFFSET_BOOT_REASON];
    payload->boot_target = data[BOOT_TO_APP_OFFSET_BOOT_TARGET];
    payload->boot_action = data[BOOT_TO_APP_OFFSET_BOOT_ACTION];
    payload->force_default_flag = data[BOOT_TO_APP_OFFSET_FORCE_DEFAULT_FLAG];
    payload->rollback_reason = ReadBe16(&data[BOOT_TO_APP_OFFSET_ROLLBACK_REASON]);
    payload->image_crc_status = ReadBe16(&data[BOOT_TO_APP_OFFSET_IMAGE_CRC_STATUS]);
    payload->trial_boot_count = ReadBe32(&data[BOOT_TO_APP_OFFSET_TRIAL_BOOT_COUNT]);
    payload->boot_sequence = ReadBe32(&data[BOOT_TO_APP_OFFSET_BOOT_SEQUENCE]);
}

static void EncodeAppToBootPayload(uint8_t *data, const MiaoyueAppToBoot *payload)
{
    data[APP_TO_BOOT_OFFSET_UPGRADE_STATE] = payload->upgrade_state;
    data[APP_TO_BOOT_OFFSET_CURRENT_SLOT] = payload->current_slot;
    data[APP_TO_BOOT_OFFSET_CONFIRMED_SLOT] = payload->confirmed_slot;
    data[APP_TO_BOOT_OFFSET_PENDING_SLOT] = payload->pending_slot;
    data[APP_TO_BOOT_OFFSET_PREVIOUS_SLOT] = payload->previous_slot;
    data[APP_TO_BOOT_OFFSET_APP_CONFIRMED] = payload->app_confirmed_flag;
    data[APP_TO_BOOT_OFFSET_APP_HEALTH] = payload->app_health_state;
    data[APP_TO_BOOT_OFFSET_APP_REQUEST] = payload->app_request;
    WriteBe32(&data[APP_TO_BOOT_OFFSET_NEW_IMAGE_VERSION], payload->new_image_version);
    WriteBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_SIZE], payload->image_size);
    WriteBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_CRC], payload->image_crc);
    WriteBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_CRC_COPY], payload->image_crc_copy);
    WriteBe32(&data[APP_TO_BOOT_OFFSET_LAST_FAULT_CODE], payload->last_fault_code);
    WriteBe32(&data[APP_TO_BOOT_OFFSET_RESET_REQUEST_REASON], payload->reset_request_reason);
}

static void DecodeAppToBootPayload(const uint8_t *data, MiaoyueAppToBoot *payload)
{
    payload->upgrade_state = data[APP_TO_BOOT_OFFSET_UPGRADE_STATE];
    payload->current_slot = data[APP_TO_BOOT_OFFSET_CURRENT_SLOT];
    payload->confirmed_slot = data[APP_TO_BOOT_OFFSET_CONFIRMED_SLOT];
    payload->pending_slot = data[APP_TO_BOOT_OFFSET_PENDING_SLOT];
    payload->previous_slot = data[APP_TO_BOOT_OFFSET_PREVIOUS_SLOT];
    payload->app_confirmed_flag = data[APP_TO_BOOT_OFFSET_APP_CONFIRMED];
    payload->app_health_state = data[APP_TO_BOOT_OFFSET_APP_HEALTH];
    payload->app_request = data[APP_TO_BOOT_OFFSET_APP_REQUEST];
    payload->new_image_version = ReadBe32(&data[APP_TO_BOOT_OFFSET_NEW_IMAGE_VERSION]);
    payload->image_size = ReadBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_SIZE]);
    payload->image_crc = ReadBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_CRC]);
    payload->image_crc_copy = ReadBe32(&data[APP_TO_BOOT_OFFSET_IMAGE_CRC_COPY]);
    payload->last_fault_code = ReadBe32(&data[APP_TO_BOOT_OFFSET_LAST_FAULT_CODE]);
    payload->reset_request_reason = ReadBe32(&data[APP_TO_BOOT_OFFSET_RESET_REQUEST_REASON]);
}

static void EncodeAppToBootPayloadGeneric(uint8_t *data, const void *payload)
{
    EncodeAppToBootPayload(data, (const MiaoyueAppToBoot *)payload);
}

static int EncodeRecord(uint8_t *record, uint32_t capacity,
                        uint32_t sequence, uint32_t payload_len,
                        void (*encode_payload)(uint8_t *data, const void *payload),
                        const void *payload, uint32_t *used)
{
    uint32_t total = MIAOYUE_RECORD_HEADER_LEN + payload_len + MIAOYUE_RECORD_CRC_LEN;
    uint32_t crc;

    if ((record == 0) || (payload == 0) || (used == 0) ||
        (encode_payload == 0) || (capacity < total)) {
        return -1;
    }

    memset(record, 0xFF, total);
    WriteBe32(&record[0], MIAOYUE_RECORD_MAGIC);
    WriteBe16(&record[4], MIAOYUE_RECORD_VERSION);
    WriteBe16(&record[6], (uint16_t)payload_len);
    WriteBe32(&record[8], sequence);
    encode_payload(&record[MIAOYUE_RECORD_HEADER_LEN], payload);
    crc = MiaoyueBootState_Crc32(record, MIAOYUE_RECORD_HEADER_LEN + payload_len);
    WriteBe32(&record[MIAOYUE_RECORD_HEADER_LEN + payload_len], crc);
    *used = total;
    return 0;
}

uint32_t MiaoyueBootState_Crc32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;
    uint8_t bit;

    if (data == 0) {
        return 0U;
    }
    for (i = 0U; i < length; i++) {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1U) ^ 0xEDB88320UL;
            } else {
                crc >>= 1U;
            }
        }
    }
    return ~crc;
}

int MiaoyueBootState_EncodeBootToApp(uint8_t *record, uint32_t capacity,
                                     uint32_t sequence,
                                     const MiaoyueBootToApp *payload,
                                     uint32_t *used)
{
    uint32_t payload_len = MIAOYUE_BOOT_TO_APP_PAYLOAD_LEN;
    uint32_t total = MIAOYUE_RECORD_HEADER_LEN + payload_len + MIAOYUE_RECORD_CRC_LEN;
    uint32_t crc;

    if ((record == 0) || (payload == 0) || (used == 0) || (capacity < total)) {
        return -1;
    }

    memset(record, 0xFF, total);
    WriteBe32(&record[0], MIAOYUE_RECORD_MAGIC);
    WriteBe16(&record[4], MIAOYUE_RECORD_VERSION);
    WriteBe16(&record[6], (uint16_t)payload_len);
    WriteBe32(&record[8], sequence);
    EncodeBootToAppPayload(&record[MIAOYUE_RECORD_HEADER_LEN], payload);
    crc = MiaoyueBootState_Crc32(record, MIAOYUE_RECORD_HEADER_LEN + payload_len);
    WriteBe32(&record[MIAOYUE_RECORD_HEADER_LEN + payload_len], crc);
    *used = total;
    return 0;
}

int MiaoyueBootState_DecodeBootToApp(const uint8_t *record, uint32_t length,
                                     MiaoyueBootToApp *payload)
{
    uint32_t payload_len;
    uint32_t total;
    uint32_t expected_crc;
    uint32_t actual_crc;

    if ((record == 0) || (payload == 0) || (length < MIAOYUE_RECORD_MIN_LEN)) {
        return -1;
    }
    if ((ReadBe32(&record[0]) != MIAOYUE_RECORD_MAGIC) ||
        (ReadBe16(&record[4]) != MIAOYUE_RECORD_VERSION)) {
        return -1;
    }
    payload_len = ReadBe16(&record[6]);
    if (payload_len != MIAOYUE_BOOT_TO_APP_PAYLOAD_LEN) {
        return -1;
    }
    total = MIAOYUE_RECORD_HEADER_LEN + payload_len + MIAOYUE_RECORD_CRC_LEN;
    if (length < total) {
        return -1;
    }
    expected_crc = ReadBe32(&record[MIAOYUE_RECORD_HEADER_LEN + payload_len]);
    actual_crc = MiaoyueBootState_Crc32(record, MIAOYUE_RECORD_HEADER_LEN + payload_len);
    if (expected_crc != actual_crc) {
        return -1;
    }
    DecodeBootToAppPayload(&record[MIAOYUE_RECORD_HEADER_LEN], payload);
    return 0;
}

int MiaoyueBootState_FindLatestBootToApp(const uint8_t *sector,
                                         uint32_t sector_length,
                                         MiaoyueBootToApp *payload)
{
    uint32_t offset;
    uint32_t best_sequence = 0U;
    uint8_t found = 0U;
    MiaoyueBootToApp candidate;

    if ((sector == 0) || (payload == 0)) {
        return -1;
    }
    /* Sequence wraparound is intentionally left for a later boot-policy phase. */
    for (offset = 0U; (offset + MIAOYUE_RECORD_MIN_LEN) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (MiaoyueBootState_DecodeBootToApp(&sector[offset], sector_length - offset, &candidate) == 0) {
            uint32_t sequence = ReadBe32(&sector[offset + 8U]);
            if ((found == 0U) || (sequence > best_sequence)) {
                best_sequence = sequence;
                *payload = candidate;
                found = 1U;
            }
        }
    }
    return (found != 0U) ? 0 : -1;
}

int MiaoyueBootState_EncodeAppToBoot(uint8_t *record, uint32_t capacity,
                                     uint32_t sequence,
                                     const MiaoyueAppToBoot *payload,
                                     uint32_t *used)
{
    return EncodeRecord(record, capacity, sequence,
                        MIAOYUE_APP_TO_BOOT_PAYLOAD_LEN,
                        EncodeAppToBootPayloadGeneric,
                        payload,
                        used);
}

int MiaoyueBootState_DecodeAppToBoot(const uint8_t *record, uint32_t length,
                                     MiaoyueAppToBoot *payload)
{
    uint32_t payload_len;
    uint32_t total;
    uint32_t expected_crc;
    uint32_t actual_crc;

    if ((record == 0) || (payload == 0) || (length < MIAOYUE_RECORD_MIN_LEN)) {
        return -1;
    }
    if ((ReadBe32(&record[0]) != MIAOYUE_RECORD_MAGIC) ||
        (ReadBe16(&record[4]) != MIAOYUE_RECORD_VERSION)) {
        return -1;
    }
    payload_len = ReadBe16(&record[6]);
    if (payload_len != MIAOYUE_APP_TO_BOOT_PAYLOAD_LEN) {
        return -1;
    }
    total = MIAOYUE_RECORD_HEADER_LEN + payload_len + MIAOYUE_RECORD_CRC_LEN;
    if (length < total) {
        return -1;
    }
    expected_crc = ReadBe32(&record[MIAOYUE_RECORD_HEADER_LEN + payload_len]);
    actual_crc = MiaoyueBootState_Crc32(record, MIAOYUE_RECORD_HEADER_LEN + payload_len);
    if (expected_crc != actual_crc) {
        return -1;
    }
    DecodeAppToBootPayload(&record[MIAOYUE_RECORD_HEADER_LEN], payload);
    return 0;
}

int MiaoyueBootState_FindLatestAppToBoot(const uint8_t *sector,
                                         uint32_t sector_length,
                                         MiaoyueAppToBoot *payload)
{
    uint32_t offset;
    uint32_t best_sequence = 0U;
    uint8_t found = 0U;
    MiaoyueAppToBoot candidate;

    if ((sector == 0) || (payload == 0)) {
        return -1;
    }
    for (offset = 0U; (offset + MIAOYUE_RECORD_MIN_LEN) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (MiaoyueBootState_DecodeAppToBoot(&sector[offset], sector_length - offset, &candidate) == 0) {
            uint32_t sequence = ReadBe32(&sector[offset + 8U]);
            if ((found == 0U) || (sequence > best_sequence)) {
                best_sequence = sequence;
                *payload = candidate;
                found = 1U;
            }
        }
    }
    return (found != 0U) ? 0 : -1;
}
