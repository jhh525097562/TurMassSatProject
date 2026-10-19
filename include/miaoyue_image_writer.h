#ifndef MIAOYUE_IMAGE_WRITER_H
#define MIAOYUE_IMAGE_WRITER_H

#include <stdint.h>

#include "miaoyue_image_validation.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_IMAGE_WRITER_OK = 0,
    MIAOYUE_IMAGE_WRITER_ERR = -1,
    MIAOYUE_IMAGE_WRITER_RANGE = -2,
    MIAOYUE_IMAGE_WRITER_CRC_MISMATCH = -3
} MiaoyueImageWriterStatus;

typedef struct {
    void *user;
    int (*erase)(void *user, uint32_t address, uint32_t length);
    int (*program)(void *user, uint32_t address, const uint8_t *data, uint32_t length);
    int (*read)(void *user, uint32_t address, uint8_t *data, uint32_t length);
} MiaoyueImageWriterOps;

typedef struct {
    const MiaoyueImageWriterOps *ops;
    MiaoyueSlotId slot;
    uint32_t base;
    uint32_t slot_size;
    uint32_t expected_size;
    uint32_t expected_crc;
    uint32_t entry_address;
    uint32_t app_version;
    uint32_t written;
    uint32_t programmed;
    uint32_t running_crc;
    uint8_t pending[16];
    uint8_t pending_length;
} MiaoyueImageWriterContext;

typedef void (*MiaoyueImageWriterServiceCallback)(void);

int MiaoyueImageWriter_Begin(MiaoyueImageWriterContext *context,
                             const MiaoyueImageWriterOps *ops,
                             MiaoyueSlotId slot,
                             uint32_t image_size,
                             uint32_t image_crc);
int MiaoyueImageWriter_BeginWithEntry(MiaoyueImageWriterContext *context,
                                       const MiaoyueImageWriterOps *ops,
                                       MiaoyueSlotId slot,
                                       uint32_t image_size,
                                       uint32_t image_crc,
                                       uint32_t entry_address);
int MiaoyueImageWriter_BeginWithEntryAndVersion(MiaoyueImageWriterContext *context,
                                                const MiaoyueImageWriterOps *ops,
                                                MiaoyueSlotId slot,
                                                uint32_t image_size,
                                                uint32_t image_crc,
                                                uint32_t entry_address,
                                                uint32_t app_version);
int MiaoyueImageWriter_Write(MiaoyueImageWriterContext *context,
                             const uint8_t *data,
                             uint32_t length);
int MiaoyueImageWriter_Finish(MiaoyueImageWriterContext *context);
void MiaoyueImageWriter_InitF021Ops(MiaoyueImageWriterOps *ops);
void MiaoyueImageWriter_SetServiceCallback(MiaoyueImageWriterServiceCallback callback);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_IMAGE_WRITER_H */
