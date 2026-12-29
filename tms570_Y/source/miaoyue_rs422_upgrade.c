#include "miaoyue_rs422_upgrade.h"

#include <string.h>

static uint8_t g_uploadPayload[MIAOYUE_RS422_UPLOAD_PAYLOAD_SIZE];
volatile uint32_t g_miaoyueRs422UpgradeDebugStage;
volatile uint32_t g_miaoyueRs422UpgradeDebugMagic;
volatile uint32_t g_miaoyueRs422UpgradeDebugSize;
volatile uint32_t g_miaoyueRs422UpgradeDebugCrc;
volatile uint32_t g_miaoyueRs422UpgradeDebugEntry;
volatile uint32_t g_miaoyueRs422UpgradeDebugPayloadLength;
volatile uint32_t g_miaoyueRs422UpgradeDebugFrameCount;
volatile uint32_t g_miaoyueRs422UpgradeDebugType;
volatile uint32_t g_miaoyueRs422UpgradeDebugHeader0;
volatile uint32_t g_miaoyueRs422UpgradeDebugHeader1;
volatile uint32_t g_miaoyueRs422UpgradeDebugHeader2;
volatile uint32_t g_miaoyueRs422UpgradeDebugChecksum;
volatile uint32_t g_miaoyueRs422UpgradeDebugAcceptedFrames;
volatile uint32_t g_miaoyueRs422UpgradeDebugChecksumFailures;
volatile uint32_t g_miaoyueRs422UpgradeDebugIndexMismatches;
volatile uint32_t g_miaoyueRs422UpgradeDebugPumpBytes;

static uint32_t ReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}

static int EntryAddressInAppSlot(uint32_t entry_address)
{
    if ((entry_address >= MIAOYUE_APP_A_BASE) &&
        (entry_address < (MIAOYUE_APP_A_BASE + MIAOYUE_APP_A_SIZE))) {
        return 1;
    }
    if ((entry_address >= MIAOYUE_APP_B_BASE) &&
        (entry_address < (MIAOYUE_APP_B_BASE + MIAOYUE_APP_B_SIZE))) {
        return 1;
    }
    if ((entry_address >= MIAOYUE_DEFAULT_APP_BASE) &&
        (entry_address < (MIAOYUE_DEFAULT_APP_BASE + MIAOYUE_DEFAULT_APP_SIZE))) {
        return 1;
    }
    return 0;
}

static uint8_t Sum8(const uint8_t *data, uint32_t length)
{
    uint32_t sum = 0U;
    uint32_t i;

    for (i = 0U; i < length; i++) {
        sum += data[i];
    }
    return (uint8_t)sum;
}

void MiaoyueRs422FrameCollector_Init(MiaoyueRs422FrameCollector *collector)
{
    if (collector != 0) {
        memset(collector, 0, sizeof(*collector));
    }
}

int MiaoyueRs422FrameCollector_AcceptByte(MiaoyueRs422FrameCollector *collector,
                                          uint8_t byte_value,
                                          const uint8_t **frame_out)
{
    static const uint8_t sync[4] = {
        MIAOYUE_RS422_SYNC0,
        MIAOYUE_RS422_SYNC1,
        MIAOYUE_RS422_SYNC2,
        MIAOYUE_RS422_SYNC3
    };

    if ((collector == 0) || (frame_out == 0)) {
        return -1;
    }
    *frame_out = 0;

    if (collector->frame_index < sizeof(sync)) {
        if (byte_value != sync[collector->frame_index]) {
            collector->frame_index = (byte_value == MIAOYUE_RS422_SYNC0) ? 1U : 0U;
            if (collector->frame_index != 0U) {
                collector->frame[0] = byte_value;
            }
            return 0;
        }
    }

    collector->frame[collector->frame_index] = byte_value;
    collector->frame_index++;
    if (collector->frame_index == MIAOYUE_RS422_FRAME_SIZE) {
        *frame_out = collector->frame;
        collector->frame_index = 0U;
    }
    return 0;
}

int MiaoyueRs422Upgrade_Begin(MiaoyueRs422UpgradeContext *context,
                              const MiaoyueImageWriterOps *image_ops,
                              const MiaoyueBootRequestFlashOps *request_ops,
                              MiaoyueSlotId current_slot,
                              uint32_t image_size,
                              uint32_t image_crc,
                              uint32_t entry_address,
                              uint32_t app_version,
                              uint32_t *request_sequence)
{
    if ((context == 0) || (image_ops == 0) || (request_ops == 0) ||
        (request_sequence == 0) || (image_size == 0U) ||
        (image_size > (MIAOYUE_APP_A_SIZE - MIAOYUE_IMAGE_CRC_OFFSET))) {
        return -1;
    }

    memset(context, 0, sizeof(*context));
    context->image_ops = *image_ops;
    context->request_ops = *request_ops;
    context->current_slot = current_slot;
    context->request_sequence = request_sequence;
    context->image_size = image_size;
    context->image_crc = image_crc;
    context->entry_address = entry_address;
    context->app_version = app_version;
    return MiaoyueUpgradeSession_BeginWithVersion(&context->session,
                                                  &context->image_ops,
                                                  current_slot,
                                                  image_size,
                                                  image_crc,
                                                  entry_address,
                                                  app_version);
}

int MiaoyueRs422Upgrade_BeginFromMetadataFrame(MiaoyueRs422UpgradeContext *context,
                                               const MiaoyueImageWriterOps *image_ops,
                                               const MiaoyueBootRequestFlashOps *request_ops,
                                               MiaoyueSlotId current_slot,
                                               const uint8_t *frame,
                                               uint32_t *request_sequence)
{
    uint32_t payload_length = 0U;
    uint32_t frame_count = 0U;
    uint8_t data_type = 0U;
    uint32_t image_size;
    uint32_t image_crc;
    uint32_t entry_address;
    uint32_t app_version;

    if ((context == 0) || (frame == 0)) {
        return -1;
    }
    if (MiaoyueRs422_ParseUploadFrame(frame,
                                      g_uploadPayload,
                                      sizeof(g_uploadPayload),
                                      &payload_length,
                                      &frame_count,
                                      &data_type) != 0) {
        g_miaoyueRs422UpgradeDebugStage = 1U;
        g_miaoyueRs422UpgradeDebugHeader0 = ReadBe32(&frame[0]);
        g_miaoyueRs422UpgradeDebugHeader1 = ReadBe32(&frame[4]);
        g_miaoyueRs422UpgradeDebugHeader2 = ReadBe32(&frame[8]);
        g_miaoyueRs422UpgradeDebugChecksum = ((uint32_t)Sum8(&frame[4], 891U) << 8U) | frame[895];
        return -1;
    }
    g_miaoyueRs422UpgradeDebugPayloadLength = payload_length;
    g_miaoyueRs422UpgradeDebugFrameCount = frame_count;
    g_miaoyueRs422UpgradeDebugType = data_type;
    g_miaoyueRs422UpgradeDebugMagic = ReadBe32(&g_uploadPayload[0]);
    if ((data_type != MIAOYUE_RS422_TYPE_UPLOAD_VALID) ||
        (payload_length < 20U) ||
        (ReadBe32(&g_uploadPayload[0]) != MIAOYUE_RS422_UPGRADE_METADATA_MAGIC)) {
        g_miaoyueRs422UpgradeDebugStage = 2U;
        return -1;
    }

    image_size = ReadBe32(&g_uploadPayload[4]);
    image_crc = ReadBe32(&g_uploadPayload[8]);
    entry_address = ReadBe32(&g_uploadPayload[12]);
    app_version = ReadBe32(&g_uploadPayload[16]);
    g_miaoyueRs422UpgradeDebugSize = image_size;
    g_miaoyueRs422UpgradeDebugCrc = image_crc;
    g_miaoyueRs422UpgradeDebugEntry = entry_address;
    if ((image_size == 0U) ||
        (image_size > MIAOYUE_APP_A_SIZE) ||
        (EntryAddressInAppSlot(entry_address) == 0)) {
        g_miaoyueRs422UpgradeDebugStage = 2U;
        return -1;
    }
    if (MiaoyueRs422Upgrade_Begin(context,
                                  image_ops,
                                  request_ops,
                                  current_slot,
                                   image_size,
                                   image_crc,
                                   entry_address,
                                   app_version,
                                   request_sequence) != 0) {
        g_miaoyueRs422UpgradeDebugStage = 3U;
        return -1;
    }
    g_miaoyueRs422UpgradeDebugStage = 4U;
    context->expected_frame_count = frame_count + 1U;
    return 0;
}

int MiaoyueRs422Upgrade_AcceptFrame(MiaoyueRs422UpgradeContext *context,
                                    const uint8_t *frame)
{
    uint32_t payload_length = 0U;
    uint32_t frame_count = 0U;
    uint32_t chunk;
    uint8_t data_type = 0U;

    if ((context == 0) || (frame == 0) || (context->completed != 0U) || (context->failed != 0U)) {
        return -1;
    }
    if (MiaoyueRs422_ParseUploadFrame(frame,
                                      g_uploadPayload,
                                      sizeof(g_uploadPayload),
                                      &payload_length,
                                      &frame_count,
                                      &data_type) != 0) {
        g_miaoyueRs422UpgradeDebugStage = 5U;
        g_miaoyueRs422UpgradeDebugChecksumFailures++;
        g_miaoyueRs422UpgradeDebugHeader0 = ReadBe32(&frame[0]);
        g_miaoyueRs422UpgradeDebugHeader1 = ReadBe32(&frame[4]);
        g_miaoyueRs422UpgradeDebugHeader2 = ReadBe32(&frame[8]);
        g_miaoyueRs422UpgradeDebugChecksum = ((uint32_t)Sum8(&frame[4], 891U) << 8U) | frame[895];
        context->failed = 1U;
        return -1;
    }
    g_miaoyueRs422UpgradeDebugPayloadLength = payload_length;
    g_miaoyueRs422UpgradeDebugFrameCount = frame_count;
    g_miaoyueRs422UpgradeDebugType = data_type;
    if (data_type == MIAOYUE_RS422_TYPE_UPLOAD_EMPTY) {
        return 0;
    }
    if (data_type != MIAOYUE_RS422_TYPE_UPLOAD_VALID) {
        g_miaoyueRs422UpgradeDebugStage = 6U;
        return 0;
    }
    if (frame_count < context->expected_frame_count) {
        g_miaoyueRs422UpgradeDebugStage = 6U;
        g_miaoyueRs422UpgradeDebugIndexMismatches++;
        return 0;
    }
    if (frame_count > context->expected_frame_count) {
        g_miaoyueRs422UpgradeDebugStage = 6U;
        g_miaoyueRs422UpgradeDebugIndexMismatches++;
        context->failed = 1U;
        return -1;
    }

    chunk = context->image_size - context->received;
    if (chunk > payload_length) {
        chunk = payload_length;
    }
    if ((chunk == 0U) || ((context->received + chunk) > context->image_size)) {
        g_miaoyueRs422UpgradeDebugStage = 7U;
        context->failed = 1U;
        return -1;
    }

    if (MiaoyueUpgradeSession_Write(&context->session, g_uploadPayload, chunk) != 0) {
        g_miaoyueRs422UpgradeDebugStage = 7U;
        context->failed = 1U;
        return -1;
    }
    context->received += chunk;
    context->expected_frame_count++;
    g_miaoyueRs422UpgradeDebugAcceptedFrames++;
    if (context->received == context->image_size) {
        MiaoyueAppToBoot request;

        if (MiaoyueUpgradeSession_Finish(&context->session, &request) != 0) {
            g_miaoyueRs422UpgradeDebugStage = 8U;
            context->failed = 1U;
            return -1;
        }
        if (MiaoyueBootRequestFlash_Save(&context->request_ops,
                                         MIAOYUE_DATA_FLASH_SECTOR_SIZE,
                                         &request,
                                         context->request_sequence) != 0) {
            g_miaoyueRs422UpgradeDebugStage = 9U;
            context->failed = 1U;
            return -1;
        }
        context->completed = 1U;
    }
    return 0;
}

int MiaoyueRs422Upgrade_AcceptByte(MiaoyueRs422UpgradeContext *context,
                                   uint8_t byte_value)
{
    static const uint8_t sync[4] = {
        MIAOYUE_RS422_SYNC0,
        MIAOYUE_RS422_SYNC1,
        MIAOYUE_RS422_SYNC2,
        MIAOYUE_RS422_SYNC3
    };
    int status;

    if (context == 0) {
        return -1;
    }

    if (context->frame_index < sizeof(sync)) {
        if (byte_value != sync[context->frame_index]) {
            context->frame_index = (byte_value == MIAOYUE_RS422_SYNC0) ? 1U : 0U;
            if (context->frame_index != 0U) {
                context->frame[0] = byte_value;
            }
            return 0;
        }
    }

    context->frame[context->frame_index] = byte_value;
    context->frame_index++;
    if (context->frame_index < MIAOYUE_RS422_FRAME_SIZE) {
        return 0;
    }

    status = MiaoyueRs422Upgrade_AcceptFrame(context, context->frame);
    context->frame_index = 0U;
    return status;
}

int MiaoyueRs422Upgrade_Pump(MiaoyueRs422UpgradeContext *context,
                             const MiaoyueRs422ByteSource *source,
                             uint32_t max_bytes,
                             uint32_t *bytes_read)
{
    uint32_t count = 0U;
    uint8_t byte_value = 0U;
    int read_status;

    if ((context == 0) || (source == 0) || (source->read_byte == 0)) {
        return -1;
    }
    if (bytes_read != 0) {
        *bytes_read = 0U;
    }

    while ((count < max_bytes) && (context->completed == 0U)) {
        read_status = source->read_byte(source->user, &byte_value);
        if (read_status < 0) {
            return -1;
        }
        if (read_status == 0) {
            break;
        }
        if (MiaoyueRs422Upgrade_AcceptByte(context, byte_value) != 0) {
            return -1;
        }
        count++;
        g_miaoyueRs422UpgradeDebugPumpBytes++;
    }

    if (bytes_read != 0) {
        *bytes_read = count;
    }
    return 0;
}
