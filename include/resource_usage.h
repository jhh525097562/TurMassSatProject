#ifndef RESOURCE_USAGE_H
#define RESOURCE_USAGE_H

#include <stdint.h>

typedef struct {
    uint32_t ramAllocatedBytes;
    uint32_t ramTotalBytes;
    uint32_t flashPendingBytes;
    uint32_t flashCapacityBytes;
    uint8_t ramPercent;
    uint8_t flashPercent;
    uint8_t cpuPercent;
    uint8_t flashValid;
    uint8_t cpuValid;
} ResourceUsageSnapshot;

/* Start after startup completes. Nested work and IRQ scopes form a UNION of
 * busy time; do not open a scope around empty polling or asynchronous DMA waits.
 * All scopes must be balanced, including error/early-return paths. */
void ResourceUsage_Init(void);
void ResourceUsage_BeginBusy(void);
void ResourceUsage_EndBusy(void);
void ResourceUsage_GetSnapshot(ResourceUsageSnapshot *snapshot);

#if defined(FPGA_PROTOCOL_HOST_TEST)
void ResourceUsage_TestSetTicks(uint32_t ticks);
void ResourceUsage_TestSetRam(uint32_t allocated, uint32_t total);
#endif
#endif
