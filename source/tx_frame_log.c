#include "tx_frame_log.h"
#include "fpga_protocol.h"
#include "data_transfer.h"
#include "resource_usage.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t enabled;
    uint8_t pending;
    uint16_t length;
    uint32_t sequence;
    uint32_t skipped;
    uint8_t *bytes;
} TxFrameLogSlot;

static uint8_t g_tmBytes[FPGA_PROTOCOL_TM_FRAME_LEN];
static uint8_t g_dtBytes[DATA_TRANSFER_FRAME_LEN];
static TxFrameLogSlot g_slots[2] = {{0,0,0,0,0,g_tmBytes},{0,0,0,0,0,g_dtBytes}};

#if defined(__TI_COMPILER_VERSION__)
#pragma WEAK(TxFrameLog_Write)
void TxFrameLog_Write(const char *text)
#elif defined(__GNUC__)
__attribute__((weak)) void TxFrameLog_Write(const char *text)
#else
void TxFrameLog_Write(const char *text)
#endif
{
    (void)text;
}

void TxFrameLog_Init(void)
{
    (void)memset(g_slots,0,sizeof(g_slots));
    g_slots[TX_FRAME_LOG_TM].bytes=g_tmBytes;
    g_slots[TX_FRAME_LOG_DT].bytes=g_dtBytes;
}

int TxFrameLog_HandleCommand(const char *line)
{
    static const char *const names[2]={"AT+TMTXLOG","AT+DTTXLOG"};
    unsigned i;
    char text[64];
    if (line==NULL) return 0;
    for(i=0;i<2U;++i) {
        const char *argument;
        size_t n=strlen(names[i]);
        if(strncmp(line,names[i],n)!=0) continue;
        argument=line+n;
        if(strcmp(argument,"=0")==0 || strcmp(argument,"=1")==0) {
            g_slots[i].enabled=(uint8_t)(argument[1]-'0');
            if(!g_slots[i].enabled) {
                g_slots[i].pending=0U;
                g_slots[i].skipped=0U;
            }
        } else if(strcmp(argument,"?")!=0) {
            (void)snprintf(text,sizeof(text),"ERROR %s use =0, =1 or ?\r\n",names[i]+3);
            TxFrameLog_Write(text);
            return -1;
        }
        (void)snprintf(text,sizeof(text),"%s=%u\r\nOK\r\n",names[i]+3,(unsigned)g_slots[i].enabled);
        TxFrameLog_Write(text);
        return 1;
    }
    return 0;
}

void TxFrameLog_Capture(TxFrameLogChannel channel, const uint8_t *frame,
                        uint16_t length, uint32_t sequence)
{
    TxFrameLogSlot *slot;
    if(channel!=TX_FRAME_LOG_TM && channel!=TX_FRAME_LOG_DT) return;
    slot=&g_slots[channel];
    if(!slot->enabled || frame==NULL ||
       length!=(channel==TX_FRAME_LOG_TM ? FPGA_PROTOCOL_TM_FRAME_LEN : DATA_TRANSFER_FRAME_LEN)) return;
    if(slot->pending) {
        /* Never silently overwrite an unprinted completed frame. Normally the
         * main loop prints both slots before processing another completion. */
        if(slot->skipped!=0xFFFFFFFFUL) slot->skipped++;
        return;
    }
    (void)memcpy(slot->bytes,frame,length);
    slot->length=length;
    slot->sequence=sequence;
    slot->pending=1U;
}

void TxFrameLog_Process(void)
{
    static const char hex[]="0123456789ABCDEF";
    unsigned channel;
    char text[80];
    for(channel=0U;channel<2U;++channel) {
        TxFrameLogSlot *slot=&g_slots[channel];
        const char *tag=channel==TX_FRAME_LOG_TM ? "TM" : "DT";
        uint16_t offset;
        if(!slot->enabled || !slot->pending) continue;
        ResourceUsage_BeginBusy();
        (void)snprintf(text,sizeof(text),"%s TX DATA %s=%lu len=%u\r\n",tag,
                       channel==TX_FRAME_LOG_TM ? "frame" : "seq",
                       (unsigned long)slot->sequence,(unsigned)slot->length);
        TxFrameLog_Write(text);
        for(offset=0U;offset<slot->length;offset+=16U) {
            uint16_t i;
            unsigned n=(unsigned)snprintf(text,sizeof(text),"%04X:",(unsigned)offset);
            for(i=offset;i<slot->length && i<offset+16U;++i) {
                uint8_t b=slot->bytes[i];
                text[n++]=' ';text[n++]=hex[b>>4U];text[n++]=hex[b&15U];
            }
            text[n++]='\r';text[n++]='\n';text[n]='\0';
            TxFrameLog_Write(text);
        }
        (void)snprintf(text,sizeof(text),"%s TX DATA END\r\n",tag);
        TxFrameLog_Write(text);
        if(slot->skipped) {
            (void)snprintf(text,sizeof(text),"%s TX DATA skipped=%lu (logger busy)\r\n",
                           tag,(unsigned long)slot->skipped);
            TxFrameLog_Write(text);
            slot->skipped=0U;
        }
        slot->pending=0U;
        ResourceUsage_EndBusy();
    }
}
