#include "miaoyue_image_validation.h"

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

uint32_t MiaoyueImageValidation_Crc32(const uint8_t *data, uint32_t length)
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

uint32_t MiaoyueImageValidation_IsStatusBootable(MiaoyueSlotId slot,
                                                 const uint32_t *status_words,
                                                 uint32_t status_word_count,
                                                 const uint8_t *image_base)
{
    const uint32_t base = GetSlotBase(slot);
    const uint32_t slot_size = GetSlotSize(slot);
    const uint32_t entry_fallback = base + MIAOYUE_IMAGE_CRC_OFFSET;
    uint32_t entry;
    uint32_t image_size;
    uint32_t expected_crc;
    uint32_t expected_crc_copy;

    if ((status_words == 0) ||
        (status_word_count < MIAOYUE_APP_STATUS_WORD_COUNT) ||
        (status_words[0] != MIAOYUE_APP_STATUS_MAGIC)) {
        return 0U;
    }

    entry = status_words[MIAOYUE_APP_STATUS_OFFSET_ENTRY];
    if ((entry < entry_fallback) ||
        (entry >= (base + slot_size)) ||
        ((entry & 0x3U) != 0U)) {
        return 0U;
    }

    image_size = status_words[MIAOYUE_APP_STATUS_OFFSET_IMAGE_SIZE];
    expected_crc = status_words[MIAOYUE_APP_STATUS_OFFSET_IMAGE_CRC];
    expected_crc_copy = status_words[MIAOYUE_APP_STATUS_OFFSET_IMAGE_CRC_COPY];
    if ((image_base == 0) ||
        (image_size == 0U) ||
        (image_size > (slot_size - MIAOYUE_IMAGE_CRC_OFFSET)) ||
        ((expected_crc_copy != 0U) && (expected_crc_copy != expected_crc))) {
        return 0U;
    }
    if (entry >= (base + MIAOYUE_IMAGE_CRC_OFFSET + image_size)) {
        return 0U;
    }

    return (uint32_t)(MiaoyueImageValidation_Crc32(&image_base[MIAOYUE_IMAGE_CRC_OFFSET], image_size) == expected_crc);
}
