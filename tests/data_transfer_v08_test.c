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
    CHECK(!s.transmitActive); /* starting an empty queue stops */
    CHECK(sentLogCount == logsBefore);
    CHECK(!DataTransfer_AppendBytes(2,data,sizeof(data)));
    CHECK(!DataTransfer_StartTransmit());
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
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
    CHECK(!s.transmitActive && !DataTransfer_GetPendingLength());
    CHECK(!DataTransfer_AppendBytes(2,data,20));
    CHECK(!DataTransfer_StartTransmit());
    DataTransfer_StopTransmit();
    CHECK(DataTransfer_GetPendingLength() == 28);
    CHECK(!DataTransfer_StartTransmit());
    Transfer(frame); CHECK(R16(frame+6) == 0 && R16(frame+4) == 28);
    DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
    CHECK(!s.transmitActive && !DataTransfer_GetPendingLength());
    logsBefore = sentLogCount;
    DataTransfer_Process();
    CHECK(sentLogCount == logsBefore); /* idle calls never repeat the last log */
    puts("PASS packet log once per completed frame, matching wire sequence, no failed/idle logs");
    puts("PASS empty start, identical error retry, append during TX, stop/restart sequence");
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
        CHECK(offset==lengths[k]+8 && !DataTransfer_GetPendingLength() && !s.transmitActive);
        CHECK(!memcmp(received,"\x01\x02\x03\x06\x02\x02",6));
        CHECK(R16(received+6)==lengths[k] && !memcmp(received+8,payload,lengths[k]));
        CHECK(!DataTransfer_AppendBytes(2,payload,1));
        DataTransfer_Process(); DataTransfer_GetSnapshot(&s);
        CHECK(!s.transmitActive && DataTransfer_GetPendingLength()==9); /* requires another CMD09 */
    }
    RetryAndAppend();
    puts("DATA_TRANSFER_V08 PASS boundaries, padding, sequence, UTC, auto-stop and restart isolation");
    return 0;
}
