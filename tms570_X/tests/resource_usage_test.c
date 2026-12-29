#include "resource_usage.h"
#include "data_transfer.h"
#include "spi_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static ResourceUsageSnapshot At(uint32_t ticks)
{
    ResourceUsageSnapshot s;
    ResourceUsage_TestSetTicks(ticks);
    ResourceUsage_GetSnapshot(&s);
    return s;
}
static void Cpu(void)
{
    ResourceUsage_TestSetTicks(0U);
    ResourceUsage_Init();
    CHECK(At(9999999U).cpuValid == 0U);
    CHECK(At(10000000U).cpuPercent == 0U);
    ResourceUsage_TestSetTicks(11000000U); ResourceUsage_BeginBusy();
    /* IRQ nested inside business work must not be counted twice. */
    ResourceUsage_TestSetTicks(12000000U); ResourceUsage_BeginBusy();
    ResourceUsage_TestSetTicks(13000000U); ResourceUsage_EndBusy();
    ResourceUsage_TestSetTicks(14000000U); ResourceUsage_EndBusy();
    /* An IRQ during idle DOES contribute. */
    ResourceUsage_TestSetTicks(15000000U); ResourceUsage_BeginBusy();
    ResourceUsage_TestSetTicks(16000000U); ResourceUsage_EndBusy();
    CHECK(At(20000000U).cpuPercent == 40U);
    CHECK(At(30000000U).cpuPercent == 0U);
    /* Blocking work crossing multiple windows: last complete second is full. */
    ResourceUsage_TestSetTicks(35000000U); ResourceUsage_BeginBusy();
    CHECK(At(40000000U).cpuPercent == 50U);
    CHECK(At(62500000U).cpuPercent == 99U);
    ResourceUsage_EndBusy();
    CHECK(At(70000000U).cpuPercent == 25U);
    CHECK(At(100000000U).cpuPercent == 0U);
    ResourceUsage_TestSetTicks(0xFFF00000U); ResourceUsage_Init();
    ResourceUsage_BeginBusy();
    ResourceUsage_TestSetTicks(0xFFF00000U + 2000000U); ResourceUsage_EndBusy();
    CHECK(At(0xFFF00000U + 10000000U).cpuPercent == 20U);
    puts("PASS CPU idle, busy, nested work/IRQ union, exact windows, long work and timer wrap");
}
static void Ram(void)
{
    ResourceUsageSnapshot s;
    ResourceUsage_TestSetRam(244526U,262144U); s=At(0U); CHECK(s.ramPercent==93U);
    ResourceUsage_TestSetRam(262144U,262144U); s=At(0U); CHECK(s.ramPercent==99U);
    ResourceUsage_TestSetRam(UINT32_MAX,UINT32_MAX); CHECK(At(0U).ramPercent==99U);
    ResourceUsage_TestSetRam(1U,0U); CHECK(At(0U).ramPercent==0U);
    ResourceUsage_TestSetRam(244526U,262144U);
    puts("PASS RAM allocation ratio, capacity bounds and integer-overflow safety");
}
static void Flash(void)
{
    uint8_t payload[DATA_TRANSFER_FLASH_SECTOR_SIZE-8U];
    ResourceUsageSnapshot s;
    DataTransferSnapshot dt;
    uint32_t i,expected;
    memset(payload,0xA7,sizeof(payload));
    DataTransfer_TestReset();
    CHECK(At(0U).flashValid == 0U); /* A telemetry read must not initialize Flash. */
    DataTransfer_Init();
    s=At(0U);CHECK(s.flashValid && !s.flashPendingBytes && !s.flashPercent);
    CHECK(s.flashCapacityBytes == DATA_TRANSFER_FLASH_TOTAL_SIZE -
          DATA_TRANSFER_FLASH_DATA_START - DATA_TRANSFER_FLASH_SECTOR_SIZE);
    CHECK(!DataTransfer_AppendBytes(1,payload,64U));
    CHECK(At(0U).flashPendingBytes==0U); /* RAM staging is excluded. */
    CHECK(!DataTransfer_ClearPending());
    for(i=0U;i<150U;i++) {
        CHECK(!DataTransfer_AppendBytes(1,payload,sizeof(payload)));
        DataTransfer_GetSnapshot(&dt);
        expected=(dt.head>=dt.tail) ? dt.head-dt.tail :
            DATA_TRANSFER_FLASH_TOTAL_SIZE-dt.tail+dt.head-DATA_TRANSFER_FLASH_DATA_START;
        s=At(0U); CHECK(s.flashValid && s.flashPendingBytes==expected);
        CHECK(s.flashPercent==(expected>=s.flashCapacityBytes ? 99U :
            (uint32_t)(((uint64_t)expected*100U)/s.flashCapacityBytes)));
    }
    CHECK(!DataTransfer_StartTransmit());
    for(i=0U;i<4000U && DataTransfer_GetPendingLength()!=0U;i++) DataTransfer_Process();
    CHECK(At(0U).flashPendingBytes==0U);
    CHECK(!DataTransfer_ClearPending());
    CHECK(At(0U).flashValid && At(0U).flashPercent==0U);
    SpiFlash_TestSetInitResult(-1); DataTransfer_TestResetRuntimeOnly(); DataTransfer_Init();
    s=At(0U);CHECK(!s.flashValid && !s.flashPercent);
    DataTransfer_TestReset();
    CHECK(SpiFlash_PageProgram(0U, payload, 24U)==0); /* Invalid metadata, not an empty queue. */
    DataTransfer_Init();
    s=At(0U);CHECK(!s.flashValid && !s.flashPercent);
    CHECK(!DataTransfer_ClearPending());
    CHECK(At(0U).flashValid);
    puts("PASS Flash RAM exclusion, 128 KiB write threshold, ring wrap, overwrite, drain, clear, unavailable and corrupt metadata");
}
int main(void) { Cpu();Ram();Flash();return 0; }
