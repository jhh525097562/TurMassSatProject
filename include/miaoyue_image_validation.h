#ifndef MIAOYUE_IMAGE_VALIDATION_H
#define MIAOYUE_IMAGE_VALIDATION_H

#include <stdint.h>

#include "miaoyue_platform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIAOYUE_APP_STATUS_MAGIC 0x5A5A5A5AUL
#define MIAOYUE_APP_STATUS_WORD_COUNT 8U
#define MIAOYUE_APP_STATUS_OFFSET_ENTRY 1U
#define MIAOYUE_APP_STATUS_OFFSET_IMAGE_SIZE 2U
#define MIAOYUE_APP_STATUS_OFFSET_IMAGE_CRC 4U
#define MIAOYUE_APP_STATUS_OFFSET_IMAGE_CRC_COPY 5U
#define MIAOYUE_IMAGE_CRC_OFFSET 0x20U

uint32_t MiaoyueImageValidation_Crc32(const uint8_t *data, uint32_t length);
uint32_t MiaoyueImageValidation_IsStatusBootable(MiaoyueSlotId slot,
                                                 const uint32_t *status_words,
                                                 uint32_t status_word_count,
                                                 const uint8_t *image_base);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_IMAGE_VALIDATION_H */
