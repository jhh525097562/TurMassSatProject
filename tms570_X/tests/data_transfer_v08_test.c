#include "data_transfer.h"
#include "spi_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static uint16_t R16(const uint8_t *p) { return (uint16_t)((p[0]<<8)|p[1]); }
static uint32_t sentLogCount;
static uint16_t lastLoggedPacket;
void DataTransfer_LogPacketSent(uint16_t packetSeq)
{
    ++sentLogCount;
    lastLoggedPacket = packetSeq;
}
static void Transfer(uint8_t *frame)
{
    uint32_t logsBefore = sentLogCount;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransfer_Process(); /* Also arms new data after an enabled idle period. */
    CHECK(DataTransfer_TestCopyArmedFrame(frame) == 1);
    DataTransfer_TestSetSpi2Status(512, 12, 0, 0, 0);
    DataTransfer_Process();
#else
    DataTransfer_Process();
    CHECK(DataTransfer_TestCopyLastFrame(frame) == 1);
#endif
    CHECK(sentLogCount == logsBefore + 1U);
    CHECK(lastLoggedPacket == R16(frame + 6));
}
static void RetryAndAppend(void)
{
    uint8_t data[1000], frame[512], retry[512];
    DataTransferSnapshot s;
    uint32_t logsBefore = sentLogCount;
    memset(data,0x37,sizeof(data));
    DataTransfer_TestReset();
    CHECK(!DataTransfer_StartTransmit());
    DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive); /* An empty queue retains the ON latch. */
    CHECK(sentLogCount == logsBefore);
    CHECK(!DataTransfer_AppendBytes(2,data,sizeof(data)));
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransfer_Process(); /* No second ON command. */
    CHECK(DataTransfer_TestCopyArmedFrame(frame) == 1);
    DataTransfer_TestSetSpi2Status(128,0,1,0,0);
    DataTransfer_Process();
    CHECK(DataTransfer_TestCopyArmedFrame(retry) == 1);
#else
    DataTransfer_TestSetSendResult(-1);
    DataTransfer_Process();
    CHECK(DataTransfer_TestCopyLastFrame(frame) == 1);
    DataTransfer_Process();
    CHECK(DataTransfer_TestCopyLastFrame(retry) == 1);
    DataTransfer_TestSetSendResult(0);
#endif
    CHECK(!memcmp(frame,retry,512));
    CHECK(sentLogCount == logsBefore); /* no success log for a failed/partial frame */
    CHECK(DataTransfer_GetPendingLength() == 1008);
    Transfer(frame);
    CHECK(R16(frame+6) == 0);
    CHECK(!DataTransfer_AppendBytes(2,data,1)); /* appended while a window is active */
    Transfer(frame); CHECK(R16(frame+6) == 1);
    Transfer(frame); CHECK(R16(frame+6) == 2);
    if (DataTransfer_GetPendingLength()) {
        Transfer(frame); CHECK(R16(frame+6) == 3);
    }
    DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && !DataTransfer_GetPendingLength());
    CHECK(!DataTransfer_AppendBytes(2,data,20));
    CHECK(!DataTransfer_StartTransmit());
    DataTransfer_StopTransmit();
    CHECK(DataTransfer_GetPendingLength() == 28);
    CHECK(!DataTransfer_StartTransmit());
    Transfer(frame); CHECK(R16(frame+6) == 0 && R16(frame+4) == 28);
    DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && !DataTransfer_GetPendingLength());
    logsBefore = sentLogCount;
    DataTransfer_Process();
    CHECK(sentLogCount == logsBefore); /* idle calls never repeat the last log */
    puts("PASS packet log once per completed frame, matching wire sequence, no failed/idle logs");
    puts("PASS empty start, identical error retry, append during TX, stop/restart sequence");
}
static void ReadEquals(const uint8_t *expected, uint32_t length)
{
    uint8_t actual[509];
    uint32_t offset = 0;
    while (offset < length) {
        uint32_t n = length-offset;
        if (n > sizeof(actual)) n = sizeof(actual);
        CHECK(DataTransfer_ReadPending(offset, actual, n) == n);
        CHECK(!memcmp(actual, expected+offset, n));
        offset += n;
    }
}
static void SendEquals(const uint8_t *expected, uint32_t length)
{
    uint8_t frame[512];
    uint32_t offset = 0, seq = 0;
    DataTransfer_StopTransmit(); /* This helper explicitly starts a new session. */
    CHECK(!DataTransfer_StartTransmit());
    while (offset < length) {
        uint16_t n;
        Transfer(frame);
        n = R16(frame+4);
        CHECK(n && n <= 502 && offset+n <= length);
        CHECK(R16(frame+6) == seq++);
        CHECK(!memcmp(frame+8, expected+offset, n));
        offset += n;
    }
    DataTransfer_Process();
    CHECK(!DataTransfer_GetPendingLength());
}
static void EnabledIdleAndStorage(void)
{
    static uint8_t payload[8184], expected[8192];
    uint8_t frame[512], small[] = {0xFF, 0xFE, 0xFD};
    DataTransferSnapshot s;
    uint32_t beforeLogs, programs, erases, i;
    DataTransfer_TestReset();
    CHECK(!DataTransfer_StartTransmit());
    programs=SpiFlash_TestGetProgramCount(); erases=SpiFlash_TestGetEraseCount();
    beforeLogs=sentLogCount;
    for(i=0;i<100;++i) DataTransfer_Process();
    DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && s.txStartCount==1 && !s.txFramesBuilt && !s.txFramePending);
    CHECK(sentLogCount==beforeLogs && !DataTransfer_GetPendingLength());
    CHECK(SpiFlash_TestGetProgramCount()==programs && SpiFlash_TestGetEraseCount()==erases);
    for(i=0;i<3;++i) {
        CHECK(!DataTransfer_AppendBytes(0x7D,small,sizeof(small)));
        CHECK(!DataTransfer_StartTransmit()); /* Repeated ON preserves the session. */
        Transfer(frame);
        CHECK(R16(frame+4)==11 && R16(frame+6)==i);
        CHECK(!memcmp(frame+16,small,sizeof(small)));
        DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
        CHECK(s.transmitActive && s.txStartCount==1 && !s.txFramePending);
        beforeLogs=sentLogCount;
        for(unsigned j=0;j<10;++j) DataTransfer_Process();
        CHECK(sentLogCount==beforeLogs && !DataTransfer_GetPendingLength());
    }
    /* Enabled but idle must not prevent an 8 KiB commit before the next poll. */
    memset(payload,0x39,sizeof(payload)); memset(expected,0,8);
    expected[4]=2; expected[5]=2; expected[6]=0x1F; expected[7]=0xF8;
    memcpy(expected+8,payload,sizeof(payload));
    CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && s.ramLength==0 && s.head==DATA_TRANSFER_FLASH_DATA_START+8192);
    ReadEquals(expected,sizeof(expected));
    { uint32_t offset=0, seq=3;
      while(offset<sizeof(expected)) {
        Transfer(frame); uint16_t n=R16(frame+4);
        CHECK(n && n<=502 && offset+n<=sizeof(expected));
        CHECK(R16(frame+6)==seq++ && !memcmp(frame+8,expected+offset,n));
        offset+=n;
      }
    }
    DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && !DataTransfer_GetPendingLength());
    DataTransfer_StopTransmit();
    CHECK(!DataTransfer_AppendBytes(0x7D,small,sizeof(small)));
    beforeLogs=sentLogCount;
    for(i=0;i<10;++i) DataTransfer_Process();
    DataTransfer_GetSnapshot(&s);
    CHECK(!s.transmitActive && DataTransfer_GetPendingLength()==11 && sentLogCount==beforeLogs);
    CHECK(!DataTransfer_StartTransmit()); Transfer(frame);
    CHECK(R16(frame+6)==0 && !memcmp(frame+16,small,sizeof(small)));
    puts("PASS ON latch survives empty queues; late data sends, sequence continues, idle allows 8 KiB commit; OFF gates transmission");
}

static void ExternalRamStorage(void)
{
    static uint8_t payload[8184], expected[8192];
    static uint8_t full[128U * 1024U];
    DataTransferSnapshot s;
    unsigned i;
    for (i=0; i<sizeof(payload); ++i) payload[i]=(uint8_t)(i*17U);
    memset(expected,0,8);
    expected[4]=2; expected[5]=0x7E; expected[6]=0x1F; expected[7]=0xF8;
    memcpy(expected+8,payload,sizeof(payload));
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendBytes(0x7E,payload,sizeof(payload)));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.ramLength == 0 && s.head == DATA_TRANSFER_FLASH_DATA_START+8192);
    CHECK(DataTransfer_GetPendingLength() == 8192);
    ReadEquals(expected,sizeof(expected));
    DataTransfer_TestResetRuntimeOnly();
    CHECK(DataTransfer_GetPendingLength() == 8192);
    ReadEquals(expected,sizeof(expected));
    SendEquals(expected,sizeof(expected));
    DataTransfer_TestWarmReset();
    CHECK(!DataTransfer_GetPendingLength());
    puts("PASS 8 KiB flush, flash readback, reset recovery, SPI2 drain, consumed metadata");

    DataTransfer_TestReset();
    SpiFlash_TestSetInitResult(-1);
    for (i = 0U; i < sizeof(full) / sizeof(expected); ++i) {
        unsigned j;
        for (j = 0U; j < sizeof(payload); ++j) payload[j] = (uint8_t)(j * 17U + i * 23U);
        memcpy(expected + 8, payload, sizeof(payload));
        CHECK(!DataTransfer_AppendBytes(0x7E,payload,sizeof(payload)));
        memcpy(full + i * sizeof(expected), expected, sizeof(expected));
    }
    CHECK(DataTransfer_AppendBytes(1,payload,1) == -1);
    CHECK(DataTransfer_GetPendingLength() == sizeof(full));
    CHECK(!SpiFlash_TestGetEraseCount() && !SpiFlash_TestGetProgramCount());
    ReadEquals(full,sizeof(full));
    SendEquals(full,sizeof(full));
    CHECK(!DataTransfer_AppendBytes(1,payload,1));
    puts("PASS unavailable flash: exact 128 KiB RAM limit, atomic overflow rejection, full snapshot/drain/reuse");
}

static void SramProtectionAndOverlap(void)
{
    static uint8_t payload[65535], expected[65543U + 50008U];
    uint8_t frame[512];
    uint32_t i, offset, n;
    DataTransferSnapshot s;
    DataTransfer_TestReset();
    CHECK(DataTransfer_CanTestSram());
    CHECK(!SpiFlash_TestGetProgramCount()); /* Guard does not initialize Flash. */
    DataTransfer_TestSetSramAvailable(0U);
    CHECK(DataTransfer_AppendBytes(1, payload, 1) == -1);
    CHECK(DataTransfer_StartTransmit() == -1);
    DataTransfer_Process();
    DataTransfer_GetSnapshot(&s);
    CHECK(!s.ramAvailable && s.flashLastError == 9U && s.ramLength == 0U);
    CHECK(!DataTransfer_ReadPending(0U, frame, sizeof(frame)));
    CHECK(DataTransfer_CanTestSram());
    DataTransfer_TestSetSramAvailable(1U);
    CHECK(!DataTransfer_AppendBytes(1, payload, 1));
    CHECK(!DataTransfer_CanTestSram());
    DataTransfer_StopTransmit();
    CHECK(!DataTransfer_CanTestSram()); /* Stopping does not discard RAM data. */
    CHECK(!DataTransfer_ClearPending());
    CHECK(DataTransfer_CanTestSram());
    CHECK(!DataTransfer_StartTransmit());
    CHECK(!DataTransfer_CanTestSram()); /* Even an enabled empty queue must stop. */
    DataTransfer_StopTransmit();
    CHECK(DataTransfer_CanTestSram());

    DataTransfer_TestReset();
    SpiFlash_TestSetInitResult(-1);
    for (i = 0U; i < sizeof(payload); ++i) payload[i] = (uint8_t)(i * 31U + i / 256U);
    CHECK(!DataTransfer_AppendBytes(0x7E, payload, sizeof(payload)));
    CHECK(!DataTransfer_StartTransmit()); /* Snapshot length is odd, >64 KiB. */
    for (i = 0U; i < 50000U; ++i) payload[i] = (uint8_t)(i * 19U + 7U);
    CHECK(!DataTransfer_AppendBytes(0x7F, payload, 50000U));
    CHECK(DataTransfer_ReadPending(0U, expected, sizeof(expected)) == sizeof(expected));
    CHECK(R16(expected + 6) == 65535U && R16(expected + 65543U + 6U) == 50000U);
    for (i = 0U; i < 65535U; ++i) CHECK(expected[8U + i] == (uint8_t)(i * 31U + i / 256U));
    CHECK(!memcmp(expected + 65543U + 8U, payload, 50000U));
    offset = 0U;
    while (offset < sizeof(expected)) {
        Transfer(frame);
        n = R16(frame + 4);
        CHECK(n && offset + n <= sizeof(expected));
        CHECK(!memcmp(frame + 8, expected + offset, n));
        offset += n;
    }
    DataTransfer_Process();
    CHECK(!DataTransfer_GetPendingLength());
    DataTransfer_StopTransmit();
    CHECK(DataTransfer_CanTestSram());

    /* A short first window forces actual source/destination overlap when
     * the larger appended record is shifted down after transmission. */
    DataTransfer_TestReset();
    SpiFlash_TestSetInitResult(-1);
    CHECK(!DataTransfer_AppendBytes(0x7E, payload, 1U));
    CHECK(!DataTransfer_StartTransmit());
    CHECK(!DataTransfer_AppendBytes(0x7F, payload, sizeof(payload)));
    CHECK(DataTransfer_ReadPending(0U, expected, 9U + 65543U) == 9U + 65543U);
    offset = 0U;
    while (offset < 9U + 65543U) {
        Transfer(frame);
        n = R16(frame + 4);
        CHECK(n && offset + n <= 9U + 65543U);
        CHECK(!memcmp(frame + 8, expected + offset, n));
        offset += n;
    }
    DataTransfer_Process();
    CHECK(!DataTransfer_GetPendingLength());
    DataTransfer_StopTransmit();
    CHECK(DataTransfer_CanTestSram());
    puts("PASS SRAM unavailable rejection, destructive-test guard, >64 KiB odd snapshot, append and overlapping compaction");
}
static void Pattern64K(void)
{
    static uint8_t expected[128*520];
    DataTransferSnapshot s;
    unsigned r,i;
    for (r=0; r<128; ++r) {
        uint8_t *p=expected+r*520;
        memset(p,0,8); p[4]=2; p[5]=0x7E; p[6]=2;
        for (i=0;i<512;++i) p[8+i]=(uint8_t)('A'+((r*512+i)%26));
    }
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    DataTransfer_GetSnapshot(&s);
    CHECK(s.head == DATA_TRANSFER_FLASH_DATA_START+65536 && s.ramLength == 1024);
    CHECK(DataTransfer_GetPendingLength() == sizeof(expected));
    ReadEquals(expected,sizeof(expected));
    SendEquals(expected,sizeof(expected));
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendAlphabetPattern64K(0x7E));
    DataTransfer_TestResetRuntimeOnly();
    CHECK(DataTransfer_GetPendingLength() == 126U * 520U);
    ReadEquals(expected,126U * 520U); /* Omit the 16-byte trailing fragment. */
    puts("PASS AT 64 KiB payload: record boundaries, multi-block flash/RAM read and send, reset");
}
static void AppendWhileSendingLimit(void)
{
    static uint8_t payload[8184], expected[8191];
    DataTransferSnapshot before,after;
    memset(payload,0x57,sizeof(payload));
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendBytes(2,payload,1));
    CHECK(!DataTransfer_StartTransmit());
    DataTransfer_GetSnapshot(&before);
    CHECK(DataTransfer_AppendBytes(2,payload,8175) == -1); /* Would exactly fill 8192. */
    DataTransfer_GetSnapshot(&after);
    CHECK(after.ramLength == before.ramLength && after.head == before.head);
    CHECK(!DataTransfer_AppendBytes(2,payload,8174)); /* One byte below flush boundary. */
    CHECK(DataTransfer_ReadPending(0,expected,sizeof(expected)) == sizeof(expected));
    DataTransfer_StopTransmit();
    SendEquals(expected,sizeof(expected));
    puts("PASS active TX rejects flush/overflow before appending a record; snapshot remains intact");
}
static void FlashWrap(void)
{
    static uint8_t payload[8184], expected[65*8192];
    DataTransferSnapshot s;
    unsigned record;
    CHECK(DATA_TRANSFER_FLASH_TOTAL_SIZE == 4*DATA_TRANSFER_FLASH_ERASE_SIZE);
    DataTransfer_TestReset();
    for (record=0;record<97;++record) {
        memset(payload,(uint8_t)record,sizeof(payload));
        CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
        CHECK(SpiFlash_TestGetEraseCount() == 1U+record/32U);
        if (record >= 32) {
            uint8_t *p=expected+(record-32)*8192;
            memset(p,0,8); p[4]=2;p[5]=2;p[6]=0x1F;p[7]=0xF8;
            memcpy(p+8,payload,sizeof(payload));
        }
    }
    DataTransfer_GetSnapshot(&s);
    CHECK(s.tail == DATA_TRANSFER_FLASH_DATA_START+DATA_TRANSFER_FLASH_ERASE_SIZE);
    CHECK(DataTransfer_GetPendingLength() == sizeof(expected));
    ReadEquals(expected,sizeof(expected));
    DataTransfer_TestResetRuntimeOnly();
    CHECK(DataTransfer_GetPendingLength() == sizeof(expected));
    ReadEquals(expected,sizeof(expected));
#if !defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    {
        uint8_t frame[512];
        uint32_t offset=0,seq=0;
        CHECK(!DataTransfer_StartTransmit());
        while(offset<sizeof(expected)) {
            uint16_t n;
            if(seq==1044U) { /* First 200 bytes precede ring wrap, next read fails. */
                uint32_t sent=DataTransfer_TestGetSendCount();
                SpiFlash_TestFailReadAfter(1);
                DataTransfer_Process();
                DataTransfer_GetSnapshot(&s);
                CHECK(s.transmitActive && s.lastBuildResult==-1 && s.flashLastError==4);
                CHECK(s.flashLastOffset==DATA_TRANSFER_FLASH_DATA_START);
                CHECK(DataTransfer_TestGetSendCount()==sent);
            }
            Transfer(frame); n=R16(frame+4);
            CHECK(n && n<=502 && offset+n<=sizeof(expected));
            CHECK(R16(frame+6)==seq++ && !memcmp(frame+8,expected+offset,n));
            offset+=n;
        }
        CHECK(!DataTransfer_GetPendingLength());
        puts("PASS Flash read failure across ring wrap retries complete frame without skipped bytes or lost ON");
    }
#else
    SendEquals(expected,sizeof(expected));
#endif
    puts("PASS flash wrap discards the entire erased physical block; remaining FIFO survives reset");
}
static void W32(uint8_t *p, uint32_t value)
{
    p[0]=(uint8_t)(value>>24); p[1]=(uint8_t)(value>>16);
    p[2]=(uint8_t)(value>>8); p[3]=(uint8_t)value;
}
static void LegacyMetadata(void)
{
    uint8_t record[24], page[256], actual[256];
    uint32_t i,slot,sum;
    DataTransferSnapshot s;
    DataTransfer_TestReset();
    memset(page,0xA9,sizeof(page));
    page[4]=2; page[5]=2; page[6]=0; page[7]=248;
    for(i=0;i<65536;i+=256)
        CHECK(!SpiFlash_PageProgram(DATA_TRANSFER_FLASH_DATA_START+i,page,sizeof(page)));
    /* Old firmware used 64 KiB data blocks AND a 64 KiB metadata journal.
       The latest valid entry is beyond the first 8 KiB of that journal. */
    for(slot=0;slot<=40;++slot) {
        memset(record,0,sizeof(record));
        W32(record,0x44545846UL); record[5]=1; record[7]=24;
        W32(record+8,slot+1);
        W32(record+12,DATA_TRANSFER_FLASH_DATA_START+(slot==40 ? 65536:0));
        W32(record+16,DATA_TRANSFER_FLASH_DATA_START);
        sum=0;
        for(i=0;i<20;++i) sum=sum*31U+record[i];
        W32(record+20,~sum);
        CHECK(!SpiFlash_PageProgram(slot*256,record,sizeof(record)));
    }
    CHECK(DataTransfer_GetPendingLength()==65536);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.metadataSequence==41);
    for(i=0;i<65536;i+=sizeof(page)) {
        CHECK(DataTransfer_ReadPending(i,actual,sizeof(actual))==sizeof(actual));
        CHECK(!memcmp(actual,page,sizeof(actual)));
    }
    CHECK(!DataTransfer_AppendBytes(2,page,1));
    CHECK(DataTransfer_GetPendingLength()==65545);
    DataTransfer_TestWarmReset();
    CHECK(DataTransfer_GetPendingLength()==65536);
    puts("PASS legacy 64 KiB blocks and metadata beyond 8 KiB remain readable after upgrade");
}
static void MetadataRolloverAndWriteFailure(void)
{
    static uint8_t payload[8184], expected[8192];
    DataTransferSnapshot s;
    unsigned i;
    memset(payload,0x6D,sizeof(payload));
    memset(expected,0,8);expected[4]=2;expected[5]=2;expected[6]=0x1F;expected[7]=0xF8;
    memcpy(expected+8,payload,sizeof(payload));
    DataTransfer_TestReset();
    for(i=0;i<300;++i) {
        CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
        if(i<299) SendEquals(expected,sizeof(expected));
    }
    DataTransfer_TestResetRuntimeOnly();
    CHECK(DataTransfer_GetPendingLength()==8192);
    ReadEquals(expected,sizeof(expected));
    puts("PASS metadata journal rollover and reboot recovery after 599 updates");

    DataTransfer_TestReset();
    SpiFlash_TestSetProgramPersists(0);
    CHECK(DataTransfer_AppendBytes(2,payload,sizeof(payload))==-1);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.flashLastError==5 && s.flashLastOffset==0);
    CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START && s.ramLength==8192);
    CHECK(DataTransfer_AppendBytes(2,payload,1)==-1);
    CHECK(DataTransfer_GetPendingLength()==8192);
    ReadEquals(expected,sizeof(expected));
    SpiFlash_TestSetProgramPersists(1);
    SendEquals(expected,sizeof(expected));
    puts("PASS failed flash verification retains full RAM buffer, rejects overflow, can still send");
}
static void CleanupFailureKeepsEnable(void)
{
    static uint8_t payload[8184];
    uint8_t frame[512];
    DataTransferSnapshot s;
    uint32_t i,programs,logs;
    DataTransfer_TestReset(); memset(payload,0x5B,sizeof(payload));
    CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
    CHECK(!DataTransfer_StartTransmit());
    /* All data frames finish, but consuming the Flash window cannot commit. */
    SpiFlash_TestSetProgramPersists(0);
    for(i=0;i<17;++i) Transfer(frame);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.transmitActive && s.flashLastError==6 && !s.txFramePending);
    CHECK(DataTransfer_GetPendingLength()==8192);
    programs=SpiFlash_TestGetProgramCount(); logs=sentLogCount;
    for(i=0;i<100;++i) DataTransfer_Process();
    CHECK(SpiFlash_TestGetProgramCount()==programs && sentLogCount==logs);
    CHECK(DataTransfer_AppendBytes(2,payload,1)==-1);
    DataTransfer_StopTransmit(); DataTransfer_GetSnapshot(&s); CHECK(!s.transmitActive);
    SpiFlash_TestSetProgramPersists(1);
    CHECK(!DataTransfer_ClearPending());
    CHECK(!DataTransfer_StartTransmit());
    CHECK(!DataTransfer_AppendBytes(2,payload,1)); Transfer(frame);
    CHECK(R16(frame+6)==0 && !DataTransfer_GetPendingLength());
    puts("PASS metadata cleanup fault retains ON, blocks repeated writes/sends, accepts OFF and explicit clear");
}
static void PowerLossSafety(void)
{
    static uint8_t payload[8184];
    uint8_t record[24], existing[256];
    DataTransferSnapshot s;
    uint32_t writes,erases,i,sum;
    memset(payload,0x6D,sizeof(payload));
    DataTransfer_TestReset();
    CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
    /* Data at head was programmed, but head's metadata was not committed. */
    memset(existing,0x93,sizeof(existing));
    CHECK(!SpiFlash_PageProgram(DATA_TRANSFER_FLASH_DATA_START+8192,existing,sizeof(existing)));
    DataTransfer_TestWarmReset();
    CHECK(DataTransfer_GetPendingLength()==8192);
    writes=SpiFlash_TestGetProgramCount(); erases=SpiFlash_TestGetEraseCount();
    CHECK(DataTransfer_AppendBytes(2,payload,sizeof(payload))==-1);
    DataTransfer_GetSnapshot(&s);
    CHECK(s.flashLastError==7 && s.head==DATA_TRANSFER_FLASH_DATA_START+8192);
    CHECK(SpiFlash_TestGetProgramCount()==writes && SpiFlash_TestGetEraseCount()==erases);
    CHECK(DataTransfer_StartTransmit()==-1);
    CHECK(!DataTransfer_ClearPending());
    CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
    CHECK(DataTransfer_GetPendingLength()==8192);

    for(i=0;i<3;++i) {
        DataTransfer_TestReset();
        memset(record,0,sizeof(record));
        W32(record,0x44545846UL); record[5]=1; record[7]=24;
        W32(record+12,i==0 ? 0xFFFFFFFFUL:DATA_TRANSFER_FLASH_DATA_START+1);
        W32(record+16,DATA_TRANSFER_FLASH_DATA_START);
        sum=0;
        { unsigned j; for(j=0;j<20;++j) sum=sum*31U+record[j]; }
        W32(record+20,~sum);
        if(i==2) record[20]^=1; /* torn/corrupt record checksum */
        CHECK(!SpiFlash_PageProgram(0,record,sizeof(record)));
        CHECK(!DataTransfer_GetPendingLength());
        DataTransfer_GetSnapshot(&s);
        CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START && s.tail==s.head);
        CHECK(s.flashLastError==8);
        writes=SpiFlash_TestGetProgramCount();
        CHECK(DataTransfer_AppendBytes(2,payload,1)==-1);
        CHECK(SpiFlash_TestGetProgramCount()==writes);
        CHECK(!DataTransfer_ReadPending(0xFFFFFFFFUL,existing,sizeof(existing)));
        CHECK(!DataTransfer_ClearPending());
        DataTransfer_TestWarmReset();
        CHECK(!DataTransfer_GetPendingLength());
        CHECK(!DataTransfer_AppendBytes(2,payload,1));
    }
    puts("PASS torn metadata, invalid/alignment pointers and orphan programmed block are bounded; clear resumes");
}
static void TornMetadataPrefixes(void)
{
    static uint8_t payload[8184];
    uint8_t record[224];
    DataTransferSnapshot s;
    uint32_t cut,i,sum;
    memset(payload,0x42,sizeof(payload));
    memset(record,0,sizeof(record));
    W32(record,0x44545846UL);record[5]=2;record[7]=sizeof(record);
    W32(record+8,2);W32(record+12,DATA_TRANSFER_FLASH_DATA_START+16384);
    W32(record+16,DATA_TRANSFER_FLASH_DATA_START);
    sum=0;for(i=0;i<sizeof(record)-4U;++i)sum=sum*31U+record[i];W32(record+sizeof(record)-4U,~sum);
    for(cut=0;cut<=sizeof(record);++cut) {
        DataTransfer_TestReset();
        CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
        if(cut) CHECK(!SpiFlash_PageProgram(256,record,cut));
        DataTransfer_TestWarmReset();
        CHECK(DataTransfer_GetPendingLength()<DATA_TRANSFER_FLASH_TOTAL_SIZE);
        DataTransfer_GetSnapshot(&s);
        CHECK(s.head==DATA_TRANSFER_FLASH_DATA_START+(cut==sizeof(record) ? 16384:8192));
        CHECK(s.tail==DATA_TRANSFER_FLASH_DATA_START && !s.ramLength);
        if(cut>0 && cut<sizeof(record)) {
            CHECK(s.flashLastError==8);
            CHECK(DataTransfer_AppendBytes(2,payload,1)==-1);
            CHECK(DataTransfer_StartTransmit()==-1);
        }
        CHECK(!DataTransfer_ClearPending());
        CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
        DataTransfer_TestWarmReset();
        CHECK(DataTransfer_GetPendingLength()==8192);
    }
    /* Last metadata slot torn: clear must roll over, not reprogram that slot. */
    DataTransfer_TestReset();
    for(i=0;i<DATA_TRANSFER_FLASH_METADATA_SIZE;i+=256)
        CHECK(!SpiFlash_PageProgram(i,record,i+256==DATA_TRANSFER_FLASH_METADATA_SIZE ? 12:sizeof(record)));
    CHECK(DataTransfer_GetPendingLength()==16384);
    DataTransfer_GetSnapshot(&s);CHECK(s.flashLastError==8);
    CHECK(!DataTransfer_ClearPending());
    DataTransfer_TestWarmReset();CHECK(!DataTransfer_GetPendingLength());
    /* Erase interrupted after clearing the first journal page: old records
       later in the sector must not be interpreted as RAM lengths/pointers. */
    DataTransfer_TestReset();
    CHECK(!SpiFlash_PageProgram(256,record,sizeof(record)));
    CHECK(!DataTransfer_GetPendingLength());
    CHECK(!DataTransfer_ClearPending());
    CHECK(!DataTransfer_AppendBytes(2,payload,sizeof(payload)));
    DataTransfer_TestWarmReset();
    CHECK(DataTransfer_GetPendingLength()==8192);
    puts("PASS metadata prefix cuts, torn last slot and partial journal erase remain bounded");
}
int main(void)
{
    const unsigned lengths[] = {1,2,493,494,502,503,1024};
    uint8_t payload[1024], frame[512], received[1100];
    unsigned k,i,offset,sequence;
    DataTransferSnapshot s;
    memset(payload,0xA3,sizeof(payload));
    for (k=0;k<sizeof(lengths)/sizeof(lengths[0]);++k) {
        DataTransfer_TestReset();
        DataTransfer_TestSetTimestamp(10);
        DataTransfer_SetUtcSeconds(0x01020304);
        DataTransfer_TestSetTimestamp(12);
        CHECK(!DataTransfer_AppendBytes(2,payload,(uint16_t)lengths[k]));
        CHECK(!DataTransfer_StartTransmit());
        offset=0; sequence=0;
        do {
            uint32_t sum=0; uint16_t n;
            Transfer(frame);
            CHECK(!memcmp(frame,"\x1A\xCF\xFC\x1D",4));
            n=R16(frame+4); CHECK(n>0 && n<=502 && R16(frame+6)==sequence++);
            for(i=0;i<510;i+=2) sum+=R16(frame+i);
            CHECK((uint16_t)sum==R16(frame+510));
            for(i=8+n;i<510;++i) CHECK(frame[i]==0x5A);
            CHECK(offset+n<=sizeof(received)); memcpy(received+offset,frame+8,n); offset+=n;
            DataTransfer_GetSnapshot(&s);
        } while (DataTransfer_GetPendingLength() && sequence<5);
        DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
        CHECK(offset==lengths[k]+8 && !DataTransfer_GetPendingLength() && s.transmitActive);
        CHECK(!memcmp(received,"\x01\x02\x03\x06\x02\x02",6));
        CHECK(R16(received+6)==lengths[k] && !memcmp(received+8,payload,lengths[k]));
        CHECK(!DataTransfer_AppendBytes(2,payload,1));
        Transfer(frame); /* New data sends without another CMD09. */
        CHECK(R16(frame+4)==9 && R16(frame+6)==sequence);
        DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
        CHECK(s.transmitActive && !DataTransfer_GetPendingLength());
        DataTransfer_StopTransmit();
        CHECK(!DataTransfer_AppendBytes(2,payload,1));
        DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
        CHECK(!s.transmitActive && DataTransfer_GetPendingLength()==9);
    }
    RetryAndAppend();
    EnabledIdleAndStorage();
    ExternalRamStorage();
    SramProtectionAndOverlap();
    Pattern64K();
    AppendWhileSendingLimit();
    FlashWrap();
    LegacyMetadata();
    MetadataRolloverAndWriteFailure();
    CleanupFailureKeepsEnable();
    PowerLossSafety();
    TornMetadataPrefixes();
    puts("DATA_TRANSFER_V08 PASS boundaries, padding, sequence, UTC, persistent ON and explicit OFF/restart");
    return 0;
}
