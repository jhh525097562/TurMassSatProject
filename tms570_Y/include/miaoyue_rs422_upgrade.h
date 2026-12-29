#ifndef MIAOYUE_RS422_UPGRADE_H
#define MIAOYUE_RS422_UPGRADE_H

#include "miaoyue_boot_request_flash.h"
#include "miaoyue_protocol.h"
#include "miaoyue_upgrade_session.h"

#define MIAOYUE_RS422_UPGRADE_METADATA_MAGIC 0x4D595550UL /* MYUP */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    MiaoyueImageWriterOps image_ops;
    MiaoyueBootRequestFlashOps request_ops;
    MiaoyueUpgradeSession session;
    MiaoyueSlotId current_slot;
    uint32_t *request_sequence;
    uint32_t expected_frame_count;
    uint32_t image_size;
    uint32_t image_crc;
    uint32_t entry_address;
    uint32_t app_version;
    uint32_t received;
    uint32_t frame_index;
    uint8_t frame[MIAOYUE_RS422_FRAME_SIZE];
    uint8_t completed;
    uint8_t failed;
} MiaoyueRs422UpgradeContext;

typedef struct {
    void *user;
    int (*read_byte)(void *user, uint8_t *byte_value);
    uint32_t (*get_error_epoch)(void *user);
} MiaoyueRs422ByteSource;

typedef struct {
    uint32_t frame_index;
    uint8_t frame[MIAOYUE_RS422_FRAME_SIZE];
} MiaoyueRs422FrameCollector;

void MiaoyueRs422FrameCollector_Init(MiaoyueRs422FrameCollector *collector);
int MiaoyueRs422FrameCollector_AcceptByte(MiaoyueRs422FrameCollector *collector,
                                          uint8_t byte_value,
                                          const uint8_t **frame_out);

int MiaoyueRs422Upgrade_Begin(MiaoyueRs422UpgradeContext *context,
                               const MiaoyueImageWriterOps *image_ops,
                               const MiaoyueBootRequestFlashOps *request_ops,
                               MiaoyueSlotId current_slot,
                               uint32_t image_size,
                               uint32_t image_crc,
                               uint32_t entry_address,
                               uint32_t app_version,
                               uint32_t *request_sequence);
int MiaoyueRs422Upgrade_BeginFromMetadataFrame(MiaoyueRs422UpgradeContext *context,
                                               const MiaoyueImageWriterOps *image_ops,
                                               const MiaoyueBootRequestFlashOps *request_ops,
                                               MiaoyueSlotId current_slot,
                                               const uint8_t *frame,
                                               uint32_t *request_sequence);
int MiaoyueRs422Upgrade_AcceptFrame(MiaoyueRs422UpgradeContext *context,
                                    const uint8_t *frame);
int MiaoyueRs422Upgrade_AcceptByte(MiaoyueRs422UpgradeContext *context,
                                   uint8_t byte_value);
int MiaoyueRs422Upgrade_Pump(MiaoyueRs422UpgradeContext *context,
                             const MiaoyueRs422ByteSource *source,
                             uint32_t max_bytes,
                             uint32_t *bytes_read);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_UPGRADE_H */
