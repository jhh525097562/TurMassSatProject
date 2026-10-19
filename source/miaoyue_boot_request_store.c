#include "miaoyue_boot_request_store.h"

#include <string.h>

static uint32_t ReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}

static int IsErasedSlot(const uint8_t *slot)
{
    uint32_t i;

    for (i = 0U; i < MIAOYUE_RECORD_SLOT_SIZE; i++) {
        if (slot[i] != 0xFFU) {
            return 0;
        }
    }
    return 1;
}

int MiaoyueBootRequestStore_LoadLatest(const uint8_t *sector,
                                       uint32_t sector_length,
                                       MiaoyueAppToBoot *request,
                                       uint32_t *sequence)
{
    uint32_t offset;
    uint32_t best_sequence = 0U;
    uint8_t found = 0U;
    MiaoyueAppToBoot candidate;

    if ((sector == 0) || (request == 0) || (sequence == 0)) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    for (offset = 0U; (offset + MIAOYUE_RECORD_SLOT_SIZE) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (MiaoyueBootState_DecodeAppToBoot(&sector[offset], MIAOYUE_RECORD_SLOT_SIZE, &candidate) == 0) {
            uint32_t candidate_sequence = ReadBe32(&sector[offset + 8U]);
            if ((found == 0U) || (candidate_sequence > best_sequence)) {
                best_sequence = candidate_sequence;
                *request = candidate;
                found = 1U;
            }
        }
    }

    if (found == 0U) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }
    *sequence = best_sequence;
    return MIAOYUE_BOOT_REQUEST_STORE_OK;
}

static int IsUncommittedSlot(const uint8_t *slot)
{
    uint32_t i;

    for (i = 0U; i < MIAOYUE_RECORD_COMMIT_LEN; i++) {
        if (slot[i] != 0xFFU) {
            return 0;
        }
    }
    return 1;
}

int MiaoyueBootRequestStore_InspectLatest(const uint8_t *sector,
                                          uint32_t sector_length,
                                          MiaoyueAppToBoot *request,
                                          uint32_t *sequence)
{
    MiaoyueAppToBoot candidate;
    MiaoyueAppToBoot latest;
    uint32_t best_sequence = 0U;
    uint32_t offset;
    uint8_t found = 0U;
    uint8_t corrupt = 0U;

    if ((sector == 0) || (request == 0) || (sequence == 0)) {
        return MIAOYUE_BOOT_REQUEST_STORE_CORRUPT;
    }

    for (offset = 0U;
         (offset + MIAOYUE_RECORD_SLOT_SIZE) <= sector_length;
         offset += MIAOYUE_RECORD_SLOT_SIZE) {
        uint32_t candidate_sequence;

        if (IsErasedSlot(&sector[offset]) != 0) {
            continue;
        }
        if (IsUncommittedSlot(&sector[offset]) != 0) {
            continue;
        }
        if (MiaoyueBootState_DecodeAppToBoot(&sector[offset],
                                             MIAOYUE_RECORD_SLOT_SIZE,
                                             &candidate) != 0) {
            corrupt = 1U;
            continue;
        }
        candidate_sequence = ReadBe32(&sector[offset + 8U]);
        if ((found == 0U) || (candidate_sequence > best_sequence)) {
            latest = candidate;
            best_sequence = candidate_sequence;
            found = 1U;
        }
    }

    if (corrupt != 0U) {
        return MIAOYUE_BOOT_REQUEST_STORE_CORRUPT;
    }
    if (found == 0U) {
        return MIAOYUE_BOOT_REQUEST_STORE_BLANK;
    }
    *request = latest;
    *sequence = best_sequence;
    return MIAOYUE_BOOT_REQUEST_STORE_VALID;
}

int MiaoyueBootRequestStore_Append(uint8_t *sector,
                                   uint32_t sector_length,
                                   const MiaoyueAppToBoot *request,
                                   uint32_t *sequence)
{
    uint8_t record[MIAOYUE_RECORD_SLOT_SIZE];
    MiaoyueAppToBoot latest;
    uint32_t latest_sequence = 0U;
    uint32_t offset;
    uint32_t used = 0U;

    if ((sector == 0) || (request == 0) || (sequence == 0)) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    if (MiaoyueBootRequestStore_LoadLatest(sector, sector_length, &latest, &latest_sequence) != 0) {
        latest_sequence = 0U;
    }
    if (*sequence > latest_sequence) {
        latest_sequence = *sequence;
    }

    for (offset = 0U; (offset + MIAOYUE_RECORD_SLOT_SIZE) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (IsErasedSlot(&sector[offset]) != 0) {
            *sequence = latest_sequence + 1U;
            (void)memset(record, 0xFF, sizeof(record));
            if (MiaoyueBootState_EncodeAppToBoot(record,
                                                sizeof(record),
                                                *sequence,
                                                request,
                                                &used) != 0) {
                return MIAOYUE_BOOT_REQUEST_STORE_ERR;
            }
            (void)memcpy(&sector[offset], record, used);
            return MIAOYUE_BOOT_REQUEST_STORE_OK;
        }
    }

    return MIAOYUE_BOOT_REQUEST_STORE_FULL;
}
