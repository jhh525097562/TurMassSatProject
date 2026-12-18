/* Production 128 KiB write threshold, using the real queue and Flash model. */
#include "data_transfer.h"
#include "spi_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define BATCH (128UL * 1024UL)
static uint8_t payload[8184];
static uint8_t expected[3U * BATCH + 8192U];

static void Record(uint32_t index)
{
    uint32_t i;
    uint8_t *p = expected + index * 8192U;
    memset(p, 0, 8U);
    p[4]=2; p[5]=0x7E; p[6]=0x1F; p[7]=0xF8;
    for (i=0; i<sizeof(payload); ++i) payload[i]=(uint8_t)(i*17U+index*29U);
    memcpy(p+8, payload, sizeof(payload));
}
static int Append(uint32_t index)
{
    Record(index);
    return DataTransfer_AppendBytes(0x7E, payload, sizeof(payload));
}
static void ReadEquals(const uint8_t *data, uint32_t length)
{
    uint8_t read[509];
    uint32_t offset=0, n;
    CHECK(DataTransfer_GetPendingLength()==length);
    while (offset<length) {
        n=length-offset; if(n>sizeof(read)) n=sizeof(read);
        CHECK(DataTransfer_ReadPending(offset, read, n)==n);
        CHECK(!memcmp(read, data+offset, n));
        offset+=n;
    }
}
static void Drain(const uint8_t *data, uint32_t length)
{
    uint8_t frame[512];
    uint32_t offset=0, seq=0, n, i, sum;
    CHECK(!DataTransfer_StartTransmit());
    while (offset<length) {
        DataTransfer_Process();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
        CHECK(DataTransfer_TestCopyArmedFrame(frame)==1);
        DataTransfer_TestSetSpi2Status(512,12,0,0,0);
        DataTransfer_Process();
#else
        CHECK(DataTransfer_TestCopyLastFrame(frame)==1);
#endif
        n=(uint32_t)frame[4]*256U+frame[5];
        CHECK(n && n<=502U && offset+n<=length);
        CHECK((uint32_t)frame[6]*256U+frame[7]==seq++);
        CHECK(!memcmp(frame+8,data+offset,n));
        sum=0; for(i=0;i<510;i+=2) sum+=(uint32_t)frame[i]*256U+frame[i+1];
        CHECK((sum&65535U)==(uint32_t)frame[510]*256U+frame[511]);
        offset+=n;
    }
    DataTransfer_Process();
    CHECK(!DataTransfer_GetPendingLength());
    DataTransfer_StopTransmit();
}
static void ThresholdAndErase(void)
{
    uint32_t i, before;
    DataTransferSnapshot s;
    DataTransfer_TestReset();
    DataTransfer_Init();
    before=SpiFlash_TestGetProgramCount();
    for(i=0;i<48;++i) {
        CHECK(!Append(i));
        DataTransfer_GetSnapshot(&s);
        CHECK(s.ramLength==((i+1U)*8192U)%BATCH);
        CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START+((i+1U)/16U)*BATCH);
        CHECK(SpiFlash_TestGetEraseCount()==(i<15U ? 0U : (i<47U ? 1U : 2U)));
        if(i<15U) CHECK(SpiFlash_TestGetProgramCount()==before);
    }
    ReadEquals(expected,3U*BATCH);
    DataTransfer_TestWarmReset();
    ReadEquals(expected,3U*BATCH);
    Drain(expected,3U*BATCH);
    puts("PASS 128 KiB threshold, no early writes, two batches per erase extent, readback/reboot/SPI2");
}
static void AtFills(void)
{
    const uint32_t complete = 252U * 520U;
    const uint8_t extra[] = {0xFF, 0xFE, 0xFD};
    uint32_t i;
    DataTransferSnapshot s;
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START && s.ramLength==66560U);
    CHECK(!SpiFlash_TestGetProgramCount());
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START+BATCH && s.ramLength==2048U);
    CHECK(DataTransfer_GetPendingLength()==133120U);
    CHECK(DataTransfer_ReadPending(0,expected,133120U)==133120U);
    DataTransfer_TestWarmReset();
    ReadEquals(expected,complete);
    /* Append another two fills, committing new data beyond the discarded
     * fragment. A second reboot must still omit the earlier 32 bytes. */
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    for(i=0;i<complete;i+=520U) memcpy(expected+complete+i,expected+i,520U);
    DataTransfer_TestWarmReset();
    ReadEquals(expected,2U*complete);
    CHECK(!DataTransfer_AppendBytes(0x7D,extra,sizeof(extra)));
    memset(expected+2U*complete,0,8U);
    expected[2U*complete+4U]=2;
    expected[2U*complete+5U]=0x7D;
    expected[2U*complete+7U]=sizeof(extra);
    memcpy(expected+2U*complete+8U,extra,sizeof(extra));
    Drain(expected,2U*complete+8U+sizeof(extra));
    puts("PASS reboot drops only split records across two batches; new records send without partial bytes");
}
static void ActiveSnapshot(void)
{
    uint32_t i;
    DataTransferSnapshot before, after;
    DataTransfer_TestReset();
    CHECK(!Append(0));
    CHECK(!DataTransfer_StartTransmit());
    for(i=1;i<15;++i) CHECK(!Append(i));
    DataTransfer_GetSnapshot(&before);
    CHECK(Append(15)==-1); /* Full staging must not flush underneath this window. */
    DataTransfer_GetSnapshot(&after);
    CHECK(after.ramLength==120U*1024U && after.ramLength==before.ramLength);
    CHECK(!SpiFlash_TestGetProgramCount());
    Drain(expected,120U*1024U);
    puts("PASS active snapshot permits >8 KiB append, refuses full-buffer flush, drains subsequent data");
}
static void WrapAtRecordBoundary(void)
{
    const uint32_t first = (DATA_TRANSFER_FLASH_ERASE_SIZE + 519U) / 520U;
    const uint32_t end = 7U * BATCH / 520U;
    uint8_t record[520];
    uint32_t i, n;
    DataTransferSnapshot s;

    DataTransfer_TestReset();
    for (i = 0U; i < 14U; ++i) CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.tail == DATA_TRANSFER_FLASH_DATA_START + DATA_TRANSFER_FLASH_ERASE_SIZE);
    CHECK(DataTransfer_GetPendingLength() == (14U * 128U - first) * sizeof(record));
    DataTransfer_TestWarmReset();
    CHECK(DataTransfer_GetPendingLength() == (end - first) * sizeof(record));
    for (n = first; n < end; ++n) {
        uint32_t offset = (n % 128U) * 512U;
        CHECK(DataTransfer_ReadPending((n - first) * sizeof(record), record, sizeof(record)) == sizeof(record));
        CHECK(record[4] == 2U && record[5] == 0x7EU && record[6] == 2U && record[7] == 0U);
        for (i = 0U; i < 512U; ++i) CHECK(record[8U + i] == (uint8_t)('A' + (offset + i) % 26U));
    }
    puts("PASS Flash ring eviction and reboot omit partial records at both ends");
}
static void PartialBatchFailure(void)
{
    DataTransferSnapshot s;
    uint32_t i;
    DataTransfer_TestReset();
    for(i=0;i<15;++i) CHECK(!Append(i));
    /* Each 8 KiB durable unit: 32 blank reads, 32 verifies, 1 metadata verify.
     * Fail verifying page two of unit three, after two durable units. */
    SpiFlash_TestFailReadAfter(2*65+32+1);
    CHECK(Append(15)==-1);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.flashLastError==4U && s.head==DATA_TRANSFER_FLASH_DATA_START+16384U);
    CHECK(s.ramLength==BATCH-16384U);
    ReadEquals(expected,BATCH); /* Committed prefix plus retained suffix, no duplication. */
    DataTransfer_TestWarmReset();
    ReadEquals(expected,16384U);
    for(i=0;i<15;++i) CHECK(!Append(i));
    CHECK(Append(15)==-1); /* Detect orphan programmed page; do not overwrite it. */
    DataTransfer_GetSnapshot(&s);
    CHECK(s.flashLastError==7U && s.head==DATA_TRANSFER_FLASH_DATA_START+16384U);
    CHECK(DataTransfer_StartTransmit()==-1);
    CHECK(!DataTransfer_ClearPending());
    for(i=0;i<16;++i) CHECK(!Append(i));
    Drain(expected,BATCH);
    puts("PASS interrupted batch keeps exact suffix; reboot bounds pointers; orphan write blocks until clear");
}
static void W32(uint8_t *p,uint32_t value)
{
    p[0]=(uint8_t)(value>>24);p[1]=(uint8_t)(value>>16);p[2]=(uint8_t)(value>>8);p[3]=(uint8_t)value;
}
static void LegacyAndWrap(void)
{
    uint8_t meta[24];
    uint32_t i,sum=0;
    DataTransferSnapshot s;
    /* Existing 8 KiB queue ends 8 KiB before the end of the Flash. A batch
     * must cross both the ring wrap and erase boundary without losing FIFO. */
    DataTransfer_TestReset();
    Record(0);
    for(i=0;i<8192;i+=256)
        CHECK(!SpiFlash_PageProgram(DATA_TRANSFER_FLASH_TOTAL_SIZE-16384U+i,expected+i,256));
    memset(meta,0,sizeof(meta));
    W32(meta,0x44545846UL);meta[5]=1;meta[7]=24;W32(meta+8,1);
    W32(meta+12,DATA_TRANSFER_FLASH_TOTAL_SIZE-8192U);
    W32(meta+16,DATA_TRANSFER_FLASH_TOTAL_SIZE-16384U);
    for(i=0;i<20;++i) sum=sum*31U+meta[i];
    W32(meta+20,~sum);
    CHECK(!SpiFlash_PageProgram(0,meta,sizeof(meta)));
    CHECK(DataTransfer_GetPendingLength()==8192U);
    for(i=1;i<=16;++i) CHECK(!Append(i));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START+BATCH-8192U);
    CHECK(s.tail==DATA_TRANSFER_FLASH_TOTAL_SIZE-16384U);
    CHECK(SpiFlash_TestGetEraseCount()==1U);
    ReadEquals(expected,BATCH+8192U);
    DataTransfer_TestWarmReset();
    ReadEquals(expected,BATCH+8192U);
    Drain(expected,BATCH+8192U);
    puts("PASS legacy 8 KiB pointer alignment, batch crossing Flash end and erase boundary, FIFO/reboot");
}
int main(void)
{
    ThresholdAndErase();AtFills();ActiveSnapshot();WrapAtRecordBoundary();PartialBatchFailure();LegacyAndWrap();
    puts("DATA_TRANSFER_BATCH PASS");
    return 0;
}
