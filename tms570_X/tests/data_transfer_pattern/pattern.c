#include "pattern.h"
#include "data_transfer.h"
#include "resource_usage.h"

static uint32_t g_lastAttemptMs;

void DataTransferPatternTest_Init(uint32_t nowMs)
{
    g_lastAttemptMs = nowMs;
}

int DataTransferPatternTest_Process(uint32_t nowMs)
{
    uint8_t payload[DATA_TRANSFER_PATTERN_BYTES];
    uint32_t i;
    int result;

    if ((uint32_t)(nowMs - g_lastAttemptMs) < DATA_TRANSFER_PATTERN_PERIOD_MS)
    {
        return 0;
    }
    /* Advance on failures too: no busy retry or catch-up burst after a stall. */
    ResourceUsage_BeginBusy();
    g_lastAttemptMs = nowMs;
    for (i = 0U; i < DATA_TRANSFER_PATTERN_BYTES; ++i)
    {
        payload[i] = (uint8_t)(0xFFU - (i & 0xFFU));
    }
    result = (DataTransfer_AppendBytes(DATA_TRANSFER_PATTERN_TYPE, payload,
                                      DATA_TRANSFER_PATTERN_BYTES) == 0) ? 1 : -1;
    ResourceUsage_EndBusy();
    return result;
}
