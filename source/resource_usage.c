#include "resource_usage.h"
#include "data_transfer.h"
#include <string.h>

/* RTI FRC0: 10 MHz with the current 160/80 MHz clock configuration. */
#define RESOURCE_WINDOW_TICKS 10000000UL

static volatile uint32_t g_lastTicks;
static volatile uint32_t g_windowTicks;
static volatile uint32_t g_busyTicks;
static volatile uint32_t g_completedBusyTicks;
static volatile uint32_t g_depth;
static volatile uint8_t g_initialized;
static volatile uint8_t g_cpuValid;

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint32_t g_testTicks;
static uint32_t g_testRamAllocated = 244526U;
static uint32_t g_testRamTotal = 262144U;
static uint32_t ResourceLock(void) { return 0U; }
static void ResourceUnlock(uint32_t mask) { (void)mask; }
static uint32_t ResourceTicks(void) { return g_testTicks; }
void ResourceUsage_TestSetTicks(uint32_t ticks) { g_testTicks = ticks; }
void ResourceUsage_TestSetRam(uint32_t allocated, uint32_t total)
{
    g_testRamAllocated = allocated;
    g_testRamTotal = total;
}
#else
#include "reg_rti.h"
#include "sys_core.h"
extern char ResourceUsage_BssBytes;
extern char ResourceUsage_DataBytes;
extern char ResourceUsage_SysmemBytes;
extern char ResourceUsage_StackBytes;
extern char ResourceUsage_RamBytes;
static uint32_t ResourceLock(void)
{
    uint32_t mask = _getCPSRValue_();
    __asm(" CPSID if");
    return mask;
}
static void ResourceUnlock(uint32_t mask)
{
    /* Preserve both masks, including when called from an IRQ or critical section. */
    __asm(" DMB");
    if ((mask & 0x40U) == 0U) { __asm(" CPSIE f"); }
    if ((mask & 0x80U) == 0U) { __asm(" CPSIE i"); }
}
static uint32_t ResourceTicks(void) { return rtiREG1->CNT[0U].FRCx; }
#endif

static uint8_t ResourcePercent(uint32_t used, uint32_t capacity)
{
    if (capacity == 0U) return 0U;
    if (used >= capacity) return 99U;
    return (uint8_t)(((uint64_t)used * 100U) / capacity);
}

/* Called with interrupts masked. Split at exact 1 s boundaries even if a
 * blocking transfer spans several windows. Constant work, no long IRQ loop.
 * Unsigned subtraction handles FRC wrap; sample at least once per 429 s. */
static void ResourceAccount(uint32_t now)
{
    uint32_t delta = now - g_lastTicks;
    uint32_t remaining = RESOURCE_WINDOW_TICKS - g_windowTicks;
    g_lastTicks = now;
    if (delta < remaining) {
        if (g_depth != 0U) g_busyTicks += delta;
        g_windowTicks += delta;
        return;
    }
    g_completedBusyTicks = g_busyTicks + ((g_depth != 0U) ? remaining : 0U);
    g_cpuValid = 1U;
    delta -= remaining;
    if (delta >= RESOURCE_WINDOW_TICKS) {
        g_completedBusyTicks = (g_depth != 0U) ? RESOURCE_WINDOW_TICKS : 0U;
        delta %= RESOURCE_WINDOW_TICKS;
    }
    g_windowTicks = delta;
    g_busyTicks = (g_depth != 0U) ? delta : 0U;
}

void ResourceUsage_Init(void)
{
    uint32_t mask = ResourceLock();
    g_lastTicks = ResourceTicks();
    g_windowTicks = 0U;
    g_busyTicks = 0U;
    g_completedBusyTicks = 0U;
    g_depth = 0U;
    g_cpuValid = 0U;
    g_initialized = 1U;
    ResourceUnlock(mask);
}

void ResourceUsage_BeginBusy(void)
{
    uint32_t mask = ResourceLock();
    if (g_initialized != 0U) {
        ResourceAccount(ResourceTicks());
        g_depth++;
    }
    ResourceUnlock(mask);
}

void ResourceUsage_EndBusy(void)
{
    uint32_t mask = ResourceLock();
    if (g_initialized != 0U) {
        ResourceAccount(ResourceTicks());
        if (g_depth != 0U) g_depth--;
    }
    ResourceUnlock(mask);
}

void ResourceUsage_GetSnapshot(ResourceUsageSnapshot *snapshot)
{
    uint32_t busy;
    uint32_t mask;
    if (snapshot == 0) return;
    (void)memset(snapshot, 0, sizeof(*snapshot));
    mask = ResourceLock();
    if (g_initialized != 0U) ResourceAccount(ResourceTicks());
    busy = g_completedBusyTicks;
    snapshot->cpuValid = g_cpuValid;
    ResourceUnlock(mask);
    snapshot->cpuPercent = ResourcePercent(busy, RESOURCE_WINDOW_TICKS);
#if defined(FPGA_PROTOCOL_HOST_TEST)
    snapshot->ramAllocatedBytes = g_testRamAllocated;
    snapshot->ramTotalBytes = g_testRamTotal;
#else
    /* Fixed pools (including the TK8710 heap) are already included in .bss.
     * Add reserved CPU-mode stacks once; exclude external SDRAM entirely. */
    snapshot->ramAllocatedBytes = (uint32_t)&ResourceUsage_BssBytes +
        (uint32_t)&ResourceUsage_DataBytes + (uint32_t)&ResourceUsage_SysmemBytes +
        (uint32_t)&ResourceUsage_StackBytes;
    snapshot->ramTotalBytes = (uint32_t)&ResourceUsage_RamBytes;
#endif
    snapshot->ramPercent = ResourcePercent(snapshot->ramAllocatedBytes,
                                           snapshot->ramTotalBytes);
    snapshot->flashValid = (uint8_t)(DataTransfer_GetFlashUsage(
        &snapshot->flashPendingBytes, &snapshot->flashCapacityBytes) == 0);
    if (snapshot->flashValid != 0U) {
        snapshot->flashPercent = ResourcePercent(snapshot->flashPendingBytes,
                                                 snapshot->flashCapacityBytes);
    }
}
