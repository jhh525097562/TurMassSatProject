#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "miaoyue_rs422_updater.h"

volatile uint32_t g_miaoyueRs422UpgradeDebugStage;
static int emit_metadata;
static int emitted;

void MiaoyueRs422FrameCollector_Init(MiaoyueRs422FrameCollector *collector)
{
    memset(collector, 0, sizeof(*collector));
}

int MiaoyueRs422FrameCollector_AcceptByte(MiaoyueRs422FrameCollector *collector,
                                          uint8_t byte_value,
                                          const uint8_t **frame_out)
{
    (void)byte_value;
    *frame_out = emit_metadata ? collector->frame : NULL;
    return 0;
}

int MiaoyueRs422Upgrade_BeginFromMetadataFrame(MiaoyueRs422UpgradeContext *context,
                                               const MiaoyueImageWriterOps *image_ops,
                                               const MiaoyueBootRequestFlashOps *request_ops,
                                               MiaoyueSlotId current_slot,
                                               const uint8_t *frame,
                                               uint32_t *request_sequence)
{
    (void)context;
    (void)image_ops;
    (void)request_ops;
    (void)current_slot;
    (void)frame;
    (void)request_sequence;
    return emit_metadata ? 0 : -1;
}

int MiaoyueRs422Upgrade_Pump(MiaoyueRs422UpgradeContext *context,
                             const MiaoyueRs422ByteSource *source,
                             uint32_t max_bytes,
                             uint32_t *bytes_read)
{
    (void)context;
    (void)source;
    (void)max_bytes;
    *bytes_read = 0;
    return 0;
}

static int ReadOneByte(void *user, uint8_t *byte_value)
{
    (void)user;
    if (emitted != 0) { return 0; }
    *byte_value = 0x1AU;
    emitted = 1;
    return 1;
}

int main(void)
{
    MiaoyueRs422ByteSource source = {0};
    MiaoyueImageWriterOps image_ops = {0};
    MiaoyueBootRequestFlashOps request_ops = {0};
    uint32_t sequence = 0U;

    MiaoyueRs422Updater_Reset();
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(100U, 10000U) == 0);
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(10099U, 10000U) == 0);
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(10100U, 10000U) == 1);
    puts("UPGRADE_PRE_METADATA_TIMEOUT_PASS elapsed=10000ms");

    MiaoyueRs422Updater_Reset();
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(100U, 10000U) == 0);
    emit_metadata = 1;
    emitted = 0;
    source.read_byte = ReadOneByte;
    assert(MiaoyueRs422Updater_Run(&source, &image_ops, &request_ops,
                                    MIAOYUE_SLOT_APP_A, &sequence, 1U) ==
           MIAOYUE_RS422_UPDATER_WAIT);
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(5000U, 10000U) == 0);
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(14999U, 10000U) == 0);
    assert(MiaoyueRs422Updater_CheckReceiveTimeout(15000U, 10000U) == 1);
    puts("UPGRADE_METADATA_PROGRESS_TIMEOUT_PASS elapsed=10000ms");
    return 0;
}
