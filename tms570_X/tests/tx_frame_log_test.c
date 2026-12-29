/* Exercise AT logging controls and actual SPI completion paths on the host. */
#include "../source/fpga_protocol.c"
#include "tx_frame_log.h"
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static char output[8192];
static unsigned outputLength, writes;
void TxFrameLog_Write(const char *text)
{
    size_t n = strlen(text);
    CHECK(outputLength+n < sizeof(output));
    memcpy(output+outputLength,text,n+1);
    outputLength+=(unsigned)n; ++writes;
}
static void ClearOutput(void) { output[0]=0; outputLength=writes=0; }
static void CheckBytes(const uint8_t *frame, unsigned length)
{
    char text[128]; unsigned offset,i,n;
    for(offset=0;offset<length;offset+=16) {
        n=(unsigned)snprintf(text,sizeof(text),"%04X:",offset);
        for(i=offset;i<length && i<offset+16;++i)
            n+=(unsigned)snprintf(text+n,sizeof(text)-n," %02X",frame[i]);
        snprintf(text+n,sizeof(text)-n,"\r\n");
        CHECK(strstr(output,text)!=NULL);
    }
}
static void Controls(void)
{
    uint8_t tm[122]={0xEB,0x90},dt[512]={0x1A,0xCF,0xFC,0x1D};
    const char *bad[]={"AT+TMTXLOG=2","AT+TMTXLOG=-1","AT+TMTXLOG=1,0",
        "AT+DTTXLOG=01","AT+DTTXLOG=","AT+DTTXLOG=1x","AT+TMTXLOG"};
    unsigned i;
    TxFrameLog_Init();ClearOutput();
    TxFrameLog_Capture(TX_FRAME_LOG_TM,tm,sizeof(tm),1);
    TxFrameLog_Capture(TX_FRAME_LOG_DT,dt,sizeof(dt),2);
    TxFrameLog_Process();CHECK(!writes);
    CHECK(TxFrameLog_HandleCommand("AT+TMTXLOG?")==1);
    CHECK(!strcmp(output,"TMTXLOG=0\r\nOK\r\n"));ClearOutput();
    CHECK(TxFrameLog_HandleCommand("AT+DTTXLOG=1")==1);
    CHECK(!strcmp(output,"DTTXLOG=1\r\nOK\r\n"));ClearOutput();
    TxFrameLog_Capture(TX_FRAME_LOG_TM,tm,sizeof(tm),1);
    TxFrameLog_Capture(TX_FRAME_LOG_DT,dt,sizeof(dt),2);
    memset(dt,0xCC,sizeof(dt)); /* Capture must own immutable sent bytes. */
    TxFrameLog_Process();
    CHECK(strstr(output,"DT TX DATA seq=2 len=512\r\n") && !strstr(output,"TM TX DATA"));
    CHECK(strstr(output,"0000: 1A CF FC 1D 00") && strstr(output,"DT TX DATA END\r\n"));
    ClearOutput();TxFrameLog_Process();CHECK(!writes);
    for(i=0;i<sizeof(bad)/sizeof(bad[0]);++i) {
        CHECK(TxFrameLog_HandleCommand(bad[i])==-1);CHECK(strstr(output,"ERROR "));
        ClearOutput();
    }
    CHECK(TxFrameLog_HandleCommand("AT+DTTXLOG?")==1);
    CHECK(!strcmp(output,"DTTXLOG=1\r\nOK\r\n"));ClearOutput();
    CHECK(TxFrameLog_HandleCommand("AT+TMTXLOG=1")==1);ClearOutput();
    TxFrameLog_Capture(TX_FRAME_LOG_DT,dt,sizeof(dt),3);
    CHECK(TxFrameLog_HandleCommand("AT+DTTXLOG=0")==1);ClearOutput();
    TxFrameLog_Capture(TX_FRAME_LOG_TM,tm,sizeof(tm),4);
    TxFrameLog_Process();CHECK(strstr(output,"TM TX DATA frame=4 len=122") && !strstr(output,"DT TX DATA"));
    ClearOutput();CHECK(TxFrameLog_HandleCommand("AT+DTWRITE=H,1,AB")==0 && !writes);
    TxFrameLog_Init();ClearOutput();
    CHECK(TxFrameLog_HandleCommand("AT+TMTXLOG?")==1 && strstr(output,"TMTXLOG=0"));
    puts("PASS log AT: default OFF, independent switches/query, invalid inputs, immutable copy, OFF cancels pending, reset clears");
}
static void TelemetryCompletion(void)
{
    uint8_t poll[122]={0x76,0x25},wire[122];uint16_t words[61];
    FpgaProtocol_TestReset();TxFrameLog_Init();
    CHECK(TxFrameLog_HandleCommand("AT+TMTXLOG=1")==1);ClearOutput();
    FpgaProtocol_Init();FpgaProtocol_Process();TxFrameLog_Process();CHECK(!writes);
    memcpy(wire,g_fpga.txFrame,sizeof(wire));
    g_fpga.txPower=37; /* Next snapshot differs from the transmitted snapshot. */
    FpgaProtocol_TestPackSpiWords(poll,words);
    FpgaProtocol_TestReceiveSpiWords(words);g_fpga.spiTransferNeedsRearm=1;
    CHECK(!writes); /* ISR path must never print. */
    FpgaProtocol_Process();CHECK(!writes && !g_fpga.spiTransferNeedsRearm);
    CHECK(g_fpga.txFrame[23]==37 && wire[23]!=37);
    TxFrameLog_Process();CHECK(strstr(output,"TM TX DATA frame=1 len=122"));CheckBytes(wire,122);
    ClearOutput();FpgaProtocol_Process();TxFrameLog_Process();CHECK(!writes);
    puts("PASS TM log: no startup/unsent prints, ISR only latches, next frame rearmed before dump, sent snapshot matches all bytes");
}
static void DataCompletion(void)
{
    uint8_t payload[1000],wire[512];unsigned i;
    DataTransfer_TestReset();TxFrameLog_Init();
    CHECK(TxFrameLog_HandleCommand("AT+DTTXLOG=1")==1);ClearOutput();
    for(i=0;i<sizeof(payload);++i)payload[i]=(uint8_t)(255-i);
    CHECK(!DataTransfer_AppendBytes(0x7D,payload,sizeof(payload)));
    CHECK(!DataTransfer_StartTransmit());
    TxFrameLog_Process();CHECK(!writes);
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    CHECK(DataTransfer_TestCopyArmedFrame(wire)==1);
    DataTransfer_TestSetSpi2Status(100,0,1,0,0);DataTransfer_Process();
#else
    DataTransfer_TestSetSendResult(-2);DataTransfer_Process();
#endif
    TxFrameLog_Process();CHECK(!writes); /* Failed / partial frames are not sent logs. */
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    CHECK(DataTransfer_TestCopyArmedFrame(wire)==1);
    DataTransfer_TestSetSpi2Status(512,12,0,0,0);DataTransfer_Process();
#else
    DataTransfer_TestSetSendResult(0);DataTransfer_Process();
    CHECK(DataTransfer_TestCopyLastFrame(wire)==1);
#endif
    CHECK(!writes);TxFrameLog_Process();
    CHECK(strstr(output,"DT TX DATA seq=0 len=512"));CheckBytes(wire,512);
    ClearOutput();TxFrameLog_Process();CHECK(!writes);
    CHECK(TxFrameLog_HandleCommand("AT+DTTXLOG=0")==1);ClearOutput();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransfer_TestSetSpi2Status(512,12,0,0,0);
#endif
    DataTransfer_Process();TxFrameLog_Process();CHECK(!writes);
    puts("PASS DT log: no queued/failed/partial prints, completed frame preserved across rearm, all 512 bytes, OFF suppresses next send");
}
int main(void) { Controls();TelemetryCompletion();DataCompletion();return 0; }
