#include "data_transfer_pattern/pattern.h"
#include "data_transfer.h"
#include "spi_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static uint8_t expected[DATA_TRANSFER_RAM_CAPACITY + 520U];
static uint8_t actual[sizeof(expected)];

static void MakeExpected(void)
{
    uint32_t n, i;
    memset(expected, 0, sizeof(expected));
    for (n = 0; n < sizeof(expected) / 520U; ++n) {
        uint8_t *r = expected + n * 520U;
        r[4] = 2; r[5] = 0x7D; r[6] = 2; r[7] = 0;
        for (i = 0; i < 512; ++i) r[8+i] = (uint8_t)(255U - (i % 256U));
    }
}
static void CheckQueue(uint32_t length)
{
    CHECK(DataTransfer_GetPendingLength() == length);
    CHECK(DataTransfer_ReadPending(0, actual, length) == length);
    CHECK(memcmp(expected, actual, length) == 0);
}
static void Drain(uint32_t length, uint32_t firstSeq)
{
    uint8_t frame[512];
    uint32_t offset = 0, seq = firstSeq, i;
    DataTransferSnapshot snapshot;
    while (offset < length) {
        uint32_t sum = 0;
        uint16_t count;
        DataTransfer_Process();
        CHECK(DataTransfer_TestCopyLastFrame(frame) == 1);
        CHECK(memcmp(frame,"\x1A\xCF\xFC\x1D",4) == 0);
        count = (uint16_t)((frame[4]<<8)|frame[5]);
        CHECK(count && count <= 502 && offset + count <= length);
        CHECK(((uint32_t)frame[6]*256U+frame[7]) == seq++);
        CHECK(memcmp(frame+8,expected+offset,count) == 0);
        for (i=0; i<510; i+=2) sum += (uint32_t)frame[i]*256U+frame[i+1];
        CHECK((sum&65535U) == ((uint32_t)frame[510]*256U+frame[511]));
        for (i=8+count; i<510; ++i) CHECK(frame[i] == 0x5A);
        offset += count;
    }
    DataTransfer_Process();
    DataTransfer_GetSnapshot(&snapshot);
    CHECK(snapshot.transmitActive && !DataTransfer_GetPendingLength());
}
static void Timing(void)
{
    DataTransfer_TestReset();
    DataTransferPatternTest_Init(100);
    CHECK(DataTransferPatternTest_Process(100) == 0);
    CHECK(DataTransferPatternTest_Process(5099) == 0);
    CHECK(!DataTransfer_GetPendingLength());
    CHECK(DataTransferPatternTest_Process(5100) == 1);
    CheckQueue(520);
    CHECK(DataTransferPatternTest_Process(5100) == 0);
    CHECK(DataTransferPatternTest_Process(10099) == 0);
    CHECK(DataTransferPatternTest_Process(10100) == 1);
    CheckQueue(1040);
    CHECK(DataTransferPatternTest_Process(62000) == 1);
    CHECK(DataTransferPatternTest_Process(62000) == 0);
    CHECK(DataTransferPatternTest_Process(66999) == 0);
    CHECK(DataTransferPatternTest_Process(67000) == 1);
    CheckQueue(2080);
    puts("PASS first batch after 5 seconds, exact cadence, no catch-up burst, descending FF..00 twice");

    DataTransfer_TestReset();
    DataTransferPatternTest_Init(0xFFFFFF00U);
    CHECK(DataTransferPatternTest_Process(4743U) == 0);
    CHECK(DataTransferPatternTest_Process(4744U) == 1);
    CHECK(DataTransferPatternTest_Process(9743U) == 0);
    CHECK(DataTransferPatternTest_Process(9744U) == 1);
    CheckQueue(1040);
    puts("PASS 32-bit millisecond clock rollover");
}
static void StorageAndSend(void)
{
    uint32_t n;
    const uint32_t records = DATA_TRANSFER_FLASH_COMMIT_SIZE / 520U + 1U;
    const uint32_t queued = records * 520U;
    DataTransferSnapshot s;
    DataTransfer_TestReset();
    DataTransferPatternTest_Init(0);
    for (n=1; n<=records; ++n) CHECK(DataTransferPatternTest_Process(n*5000U) == 1);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.head == DATA_TRANSFER_FLASH_DATA_START+DATA_TRANSFER_FLASH_COMMIT_SIZE &&
          s.ramLength == queued - DATA_TRANSFER_FLASH_COMMIT_SIZE);
    CHECK(!s.transmitActive);
    CheckQueue(queued);
    CHECK(DataTransfer_StartTransmit() == 0);
    Drain(queued, 0);
    CHECK(DataTransferPatternTest_Process((records+1U)*5000U) == 1);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive);
    CheckQueue(520);
    Drain(520, (queued+501U)/502U); /* The next 5-second batch sends without another ON. */
    DataTransfer_StopTransmit();
    CHECK(DataTransferPatternTest_Process((records+2U)*5000U) == 1);
    DataTransfer_Process();
    CheckQueue(520);
    DataTransfer_GetSnapshot(&s);
    CHECK(!s.transmitActive);
    CHECK(DataTransfer_StartTransmit() == 0);
    Drain(520, 0);
    puts("PASS periodic data crosses 128 KiB Flash threshold; exact SPI2 bytes/checksum; one ON sends later 5-second batches; OFF keeps new records queued");
}
static void UnavailableFlash(void)
{
    uint32_t n;
    const uint32_t records = DATA_TRANSFER_RAM_CAPACITY / 520U;
    const uint32_t queued = records * 520U;
    const uint32_t fullTime = (records + 1U) * 5000U;
    DataTransfer_TestReset();
    SpiFlash_TestSetInitResult(-1);
    DataTransferPatternTest_Init(0);
    for (n=1; n<=records; ++n) CHECK(DataTransferPatternTest_Process(n*5000U) == 1);
    CheckQueue(queued);
    CHECK(DataTransferPatternTest_Process(fullTime) == -1);
    CHECK(DataTransferPatternTest_Process(fullTime) == 0);
    CHECK(DataTransferPatternTest_Process(fullTime + 4999U) == 0);
    CHECK(DataTransferPatternTest_Process(fullTime + 5000U) == -1);
    CheckQueue(queued);
    CHECK(!SpiFlash_TestGetProgramCount() && !SpiFlash_TestGetEraseCount());
    CHECK(DataTransfer_StartTransmit() == 0);
    Drain(queued, 0);
    CHECK(DataTransferPatternTest_Process(fullTime + 10000U) == 1);
    CheckQueue(520);
    Drain(520, (queued + 501U) / 502U);
    puts("PASS no-Flash RAM full: bounded rejection, retry every 5 seconds, resume after drain");
}
int main(void)
{
    MakeExpected();
    Timing();
    StorageAndSend();
    UnavailableFlash();
    return 0;
}
