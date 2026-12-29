#include "miaoyue_rs422_updater.h"

extern volatile uint32_t g_miaoyueRs422UpgradeDebugStage;

volatile uint32_t g_miaoyueRs422UpdaterStage;
volatile uint32_t g_miaoyueRs422UpdaterConsumed;
volatile uint32_t g_miaoyueRs422UpdaterTotalConsumed;
volatile uint32_t g_miaoyueRs422UpdaterLastByte;
volatile uint32_t g_miaoyueRs422UpdaterPumped;
volatile uint32_t g_miaoyueRs422UpdaterReceivingImage;
volatile uint32_t g_miaoyueRs422UpdaterReceivedBytes;
volatile uint32_t g_miaoyueRs422UpdaterTimeouts;
volatile int32_t g_miaoyueRs422UpdaterStatus;

static MiaoyueRs422FrameCollector g_collector;
static MiaoyueRs422UpgradeContext g_upgrade;
static uint8_t g_collectorInitialized;
static uint8_t g_upgradeActive;
static uint32_t g_observedErrorEpoch;
static uint32_t g_timeoutReceived;
static uint32_t g_timeoutLastProgressMs;
static uint8_t g_timeoutArmed;
static uint8_t g_timeoutUpgradeActive;

void MiaoyueRs422Updater_Reset(void)
{
    MiaoyueRs422FrameCollector_Init(&g_collector);
    g_collectorInitialized = 0U;
    g_upgradeActive = 0U;
    g_observedErrorEpoch = 0U;
    g_timeoutReceived = 0U;
    g_timeoutLastProgressMs = 0U;
    g_timeoutArmed = 0U;
    g_timeoutUpgradeActive = 0U;
    g_miaoyueRs422UpdaterReceivingImage = 0U;
    g_miaoyueRs422UpdaterReceivedBytes = 0U;
}

int MiaoyueRs422Updater_CheckReceiveTimeout(uint32_t now_ms,
                                            uint32_t timeout_ms)
{
    if (timeout_ms == 0U) {
        g_timeoutArmed = 0U;
        return 0;
    }
    if ((g_timeoutArmed == 0U) ||
        (g_upgradeActive != g_timeoutUpgradeActive) ||
        (g_upgrade.received != g_timeoutReceived)) {
        g_timeoutUpgradeActive = g_upgradeActive;
        g_timeoutReceived = g_upgrade.received;
        g_timeoutLastProgressMs = now_ms;
        g_timeoutArmed = 1U;
        return 0;
    }
    if ((now_ms - g_timeoutLastProgressMs) < timeout_ms) {
        return 0;
    }

    g_miaoyueRs422UpdaterTimeouts++;
    MiaoyueRs422Updater_Reset();
    g_miaoyueRs422UpdaterStage = 14U;
    return 1;
}

uint8_t MiaoyueRs422Updater_IsReceivingImage(void)
{
    return g_upgradeActive;
}

uint32_t MiaoyueRs422Updater_GetReceivedBytes(void)
{
    return (g_upgradeActive != 0U) ? g_upgrade.received : 0U;
}

int MiaoyueRs422Updater_Run(const MiaoyueRs422ByteSource *source,
                            const MiaoyueImageWriterOps *image_ops,
                            const MiaoyueBootRequestFlashOps *request_ops,
                            MiaoyueSlotId current_slot,
                            uint32_t *request_sequence,
                            uint32_t max_bytes)
{
    const uint8_t *frame = 0;
    uint32_t consumed = 0U;
    uint32_t pumped = 0U;
    uint32_t current_error_epoch = 0U;
    uint8_t byte_value = 0U;
    int read_status;

    if ((source == 0) || (source->read_byte == 0) ||
        (image_ops == 0) || (request_ops == 0) || (max_bytes == 0U)) {
        g_miaoyueRs422UpdaterStage = 1U;
        return MIAOYUE_RS422_UPDATER_ERR;
    }

    g_miaoyueRs422UpdaterStage = 2U;
    g_miaoyueRs422UpdaterConsumed = 0U;
    g_miaoyueRs422UpdaterPumped = 0U;
    g_miaoyueRs422UpdaterStatus = 0;
    if (g_collectorInitialized == 0U) {
        MiaoyueRs422FrameCollector_Init(&g_collector);
        g_observedErrorEpoch = (source->get_error_epoch != 0) ? source->get_error_epoch(source->user) : 0U;
        g_collectorInitialized = 1U;
    }
    if (source->get_error_epoch != 0) {
        current_error_epoch = source->get_error_epoch(source->user);
        if (current_error_epoch != g_observedErrorEpoch) {
            g_observedErrorEpoch = current_error_epoch;
            MiaoyueRs422FrameCollector_Init(&g_collector);
            g_upgrade.frame_index = 0U;
        }
    }

    if (g_upgradeActive == 0U) {
        while ((consumed < max_bytes) && (frame == 0)) {
            read_status = source->read_byte(source->user, &byte_value);
            if (read_status < 0) {
                g_miaoyueRs422UpdaterStage = 3U;
                g_miaoyueRs422UpdaterStatus = read_status;
                MiaoyueRs422FrameCollector_Init(&g_collector);
                return MIAOYUE_RS422_UPDATER_ERR;
            }
            if (read_status == 0) {
                g_miaoyueRs422UpdaterStage = 4U;
                g_miaoyueRs422UpdaterConsumed = consumed;
                return MIAOYUE_RS422_UPDATER_WAIT;
            }
            if (MiaoyueRs422FrameCollector_AcceptByte(&g_collector, byte_value, &frame) != 0) {
                g_miaoyueRs422UpdaterStage = 5U;
                g_miaoyueRs422UpdaterConsumed = consumed;
                MiaoyueRs422FrameCollector_Init(&g_collector);
                return MIAOYUE_RS422_UPDATER_ERR;
            }
            consumed++;
            g_miaoyueRs422UpdaterConsumed = consumed;
            g_miaoyueRs422UpdaterTotalConsumed++;
            g_miaoyueRs422UpdaterLastByte = byte_value;
        }

        if (frame == 0) {
            g_miaoyueRs422UpdaterStage = 6U;
            return MIAOYUE_RS422_UPDATER_WAIT;
        }
        g_miaoyueRs422UpdaterStage = 7U;
        if (MiaoyueRs422Upgrade_BeginFromMetadataFrame(&g_upgrade,
                                                       image_ops,
                                                       request_ops,
                                                       current_slot,
                                                       frame,
                                                       request_sequence) != 0) {
            g_miaoyueRs422UpdaterStage = 8U;
            MiaoyueRs422FrameCollector_Init(&g_collector);
            if ((g_miaoyueRs422UpgradeDebugStage == 1U) ||
                (g_miaoyueRs422UpgradeDebugStage == 2U)) {
                return MIAOYUE_RS422_UPDATER_WAIT;
            }
            return MIAOYUE_RS422_UPDATER_ERR;
        }
        g_upgradeActive = 1U;
        g_miaoyueRs422UpdaterReceivingImage = 1U;
        g_miaoyueRs422UpdaterReceivedBytes = 0U;
    }

    g_miaoyueRs422UpdaterStage = 9U;
    if (MiaoyueRs422Upgrade_Pump(&g_upgrade,
                                 source,
                                 max_bytes - consumed,
                                 &pumped) != 0) {
        g_miaoyueRs422UpdaterStage = 10U;
        g_miaoyueRs422UpdaterPumped = pumped;
        g_miaoyueRs422UpdaterConsumed = consumed;
        g_upgradeActive = 0U;
        g_miaoyueRs422UpdaterReceivingImage = 0U;
        g_miaoyueRs422UpdaterReceivedBytes = 0U;
        MiaoyueRs422FrameCollector_Init(&g_collector);
        return MIAOYUE_RS422_UPDATER_ERR;
    }
    consumed += pumped;
    g_miaoyueRs422UpdaterReceivedBytes = g_upgrade.received;
    g_miaoyueRs422UpdaterPumped = pumped;
    g_miaoyueRs422UpdaterConsumed = consumed;
    if ((pumped == 0U) && (g_upgrade.completed == 0U)) {
        g_miaoyueRs422UpdaterStage = 11U;
        return MIAOYUE_RS422_UPDATER_WAIT;
    }

    g_miaoyueRs422UpdaterStage = (g_upgrade.completed != 0U) ? 12U : 13U;
    if (g_upgrade.completed != 0U) {
        g_upgradeActive = 0U;
        g_miaoyueRs422UpdaterReceivingImage = 0U;
        MiaoyueRs422FrameCollector_Init(&g_collector);
    }
    return (g_upgrade.completed != 0U) ? MIAOYUE_RS422_UPDATER_OK : MIAOYUE_RS422_UPDATER_WAIT;
}
