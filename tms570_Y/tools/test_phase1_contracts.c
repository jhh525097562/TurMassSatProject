#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "miaoyue_can_link.h"
#include "miaoyue_telemetry.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1);} }while(0)
static unsigned calls,transmits;
static int failure;
static int Exit(void *p){(void)p;calls++;return failure;}
static int Tx(void *p,const MiaoyueCanFrame *f){(void)p;CHECK(f!=NULL);transmits++;return failure;}
static int Params(void *p,const MiaoyueAdpRuntimeParams *v){(void)p;CHECK(v->frequency_valid==1);calls++;return failure;}
static int ReadReg(void *p,uint16_t d,uint16_t a,uint32_t *v){(void)p;(void)d;(void)a;calls++;*v=123;return failure;}
static int Mode(void *p,uint8_t m){(void)p;(void)m;calls++;return failure;}
static int AnyParams(void *p,const MiaoyueAdpRuntimeParams *v){(void)p;CHECK(v!=NULL);calls++;return failure;}
static int WriteReg(void *p,uint16_t a,uint32_t v){(void)p;(void)a;(void)v;calls++;return failure;}
static int Dc(void *p,uint8_t a,int16_t i,int16_t q){(void)p;(void)a;(void)i;(void)q;calls++;return failure;}
static void Utc(void *p,uint32_t v){(void)p;(void)v;calls++;}
static void Tts(void)
{
    uint8_t raw[8]={0x76,0x10,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA},tm[200]={0};
    MiaoyueTtsCommand c; MiaoyueTtsCanRx rx;
    MiaoyueCanFrame frames[26],frame={0}; uint32_t count=0;
    MiaoyueTts_CanRxInit(NULL); MiaoyueTts_CanRxInit(&rx);
    CHECK(MiaoyueTts_ParseCanCommand(NULL,8,0,&c)<0);
    CHECK(MiaoyueTts_ParseCanCommand(raw,8,0,NULL)<0);
    CHECK(MiaoyueTts_ParseCanCommand(raw,0,0,&c)<0);
    CHECK(MiaoyueTts_ParseCanCommand(raw,7,0,&c)<0);
    CHECK(MiaoyueTts_ParseCanCommand(raw,9,0,&c)<0);
    CHECK(MiaoyueTts_ParseCanCommand(raw,8,1,&c)==0);
    raw[0]=0; CHECK(c.raw[0]==0x76 && c.command==0x10 && c.bus==1);
    CHECK(MiaoyueTts_ParseCanCommand(raw,8,0,&c)<0);
    CHECK(MiaoyueTts_CanRxAccept(NULL,&frame,&c)<0);
    CHECK(MiaoyueTts_CanRxAccept(&rx,NULL,&c)<0);
    CHECK(MiaoyueTts_CanRxAccept(&rx,&frame,NULL)<0);
    CHECK(MiaoyueTts_PackTelemetry(0,tm,199,frames,26,&count)<0);
    CHECK(MiaoyueTts_PackTelemetry(0,NULL,200,frames,26,&count)<0);
    CHECK(MiaoyueTts_PackTelemetry(0,tm,200,frames,25,&count)<0);
    CHECK(MiaoyueTts_PackTelemetry(0,tm,200,frames,26,&count)==0 && count==26);
    CHECK(MiaoyueTts_PackTelemetry(0,tm,200,NULL,26,&count)<0);
    CHECK(MiaoyueTts_PackTelemetry(0,tm,200,frames,26,NULL)<0);
    frame.id=MiaoyueCan_BuildId(1,0,0x15,1,0); frame.dlc=8;
    memcpy(frame.data,c.raw,8);
    CHECK(MiaoyueTts_CanRxAccept(&rx,&frame,&c)==MIAOYUE_TTS_RX_COMMAND);
    frame.data[1]=0; CHECK(c.command==0x10);
    frame.id=0xFFFF; CHECK(MiaoyueTts_CanRxAccept(&rx,&frame,&c)<0);
    frame.id=MiaoyueCan_BuildId(0,0,0x15,0,0); CHECK(MiaoyueTts_CanRxAccept(&rx,&frame,&c)<0);
    frame.id=MiaoyueCan_BuildId(1,0,0x15,0,1); CHECK(MiaoyueTts_CanRxAccept(&rx,&frame,&c)<0);
    puts("CONTRACT_TTS_PASS null,length,header,capacity,owned_copy");
}
static void AllActions(void)
{
    MiaoyueAdpContext c; MiaoyueAdpOps ops={0},empty={0}; MiaoyueAdpAction a={0};
    MiaoyueTtsCommand command={0}; unsigned type,code;
    ops.set_work_mode=Mode; ops.set_work_params=AnyParams;
    ops.start_data_transfer=Exit; ops.stop_data_transfer=Exit; ops.set_utc_seconds=Utc;
    ops.set_rf_tx_dc=Dc; ops.request_reset=Exit; ops.request_firmware_upgrade=Exit;
    ops.confirm_trial=Exit; ops.exit_upgrade=Exit; ops.request_rollback=Exit;
    ops.write_register=WriteReg; ops.read_register=ReadReg;
    MiaoyueAdp_InitContext(NULL); MiaoyueAdp_InitContext(&c);
    for(type=1;type<=MIAOYUE_ADP_ACTION_EXIT_UPGRADE;type++) {
        a.type=(MiaoyueAdpActionType)type;
        CHECK(MiaoyueAdp_ExecuteAction(&c,&empty,&a)==MIAOYUE_ADP_ERR_UNSUPPORTED);
        calls=0; failure=1;
        CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==
              (type==MIAOYUE_ADP_ACTION_SET_UTC?MIAOYUE_ADP_OK:MIAOYUE_ADP_ERR_BACKEND));
        CHECK(calls==1);
        calls=0; failure=0;
        CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==0 && calls==1);
    }
    a.type=MIAOYUE_ADP_ACTION_DATA_TRANSFER; a.value.data_transfer_enabled=1;
    failure=1; CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_BACKEND);
    failure=0; CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==0);
    for(code=0;code<256;code++) {
        int supported=(code>=1 && code<=9) || code==11 || code==14 || code==16;
        command.command=(uint8_t)code; memset(command.params,0xAA,6); command.params[0]=1;
        CHECK((MiaoyueAdp_TranslateCommand(&command,&a)==0)==supported);
    }
    command.command=1; command.params[0]=8; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.command=2; command.params[0]=3; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.command=3; command.params[0]=0; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.command=9; command.params[0]=2; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.command=14; command.params[0]=0; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.params[0]=9; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.command=8; command.params[0]=3; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    command.params[0]=2; command.params[5]=0; CHECK(MiaoyueAdp_TranslateCommand(&command,&a)<0);
    puts("CONTRACT_ADP_MATRIX_PASS actions16,backend_missing_error_success,commands256,range");
}
static char logCopy[128];
static void Log(void *p,const char *text){(void)p;CHECK(strlen(text)<sizeof(logCopy));strcpy(logCopy,text);}
static void RuntimeInterfaces(void)
{
    MiaoyueRuntimeContext r; MiaoyueAdpOps ops={0}; MiaoyueCanFrame f={0};
    uint8_t legacy[10]={0x76,0x25,0x0C,0,0,0,0,0,0,0x0C};
    MiaoyueRuntime_Init(NULL); MiaoyueRuntime_SetLog(NULL,Log,NULL);
    MiaoyueRuntime_Init(&r); MiaoyueRuntime_SetLog(&r,Log,NULL);
    CHECK(MiaoyueRuntime_ProcessCanFrame(NULL,&ops,&f)<0);
    CHECK(MiaoyueRuntime_ProcessCanFrame(&r,NULL,&f)<0);
    CHECK(MiaoyueRuntime_ProcessCanFrame(&r,&ops,NULL)<0);
    f.id=MiaoyueCan_BuildId(1,0,0x15,0,0); f.dlc=7;
    CHECK(MiaoyueRuntime_ProcessCanFrame(&r,&ops,&f)<0);
    f.dlc=8; f.data[0]=0x76; f.data[1]=0x10;
    CHECK(MiaoyueRuntime_ProcessCanFrame(&r,&ops,&f)<0 && strstr(logCopy,"unsupported"));
    ops.exit_upgrade=Exit; failure=1;
    CHECK(MiaoyueRuntime_ProcessCanFrame(&r,&ops,&f)<0 && strstr(logCopy,"backend"));
    failure=0; CHECK(MiaoyueRuntime_ProcessCanFrame(&r,&ops,&f)==MIAOYUE_RUNTIME_EXECUTED);
    CHECK(r.command_count==1 && strstr(logCopy,"RC OK CMD_10"));
    CHECK(MiaoyueRuntime_ProcessLegacyCommand(NULL,&ops,legacy,10,0)<0);
    CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,NULL,legacy,10,0)<0);
    CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,NULL,10,0)<0);
    CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,legacy,9,0)<0);
    legacy[9]^=1; CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,legacy,10,0)<0); legacy[9]^=1;
    CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,legacy,10,0)<0);
    ops.request_rollback=Exit; failure=1; CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,legacy,10,0)<0);
    failure=0; CHECK(MiaoyueRuntime_ProcessLegacyCommand(&r,&ops,legacy,10,0)==MIAOYUE_RUNTIME_EXECUTED);
    CHECK(r.command_count==2);
    MiaoyueRuntime_SetLog(&r,NULL,NULL);
    puts("CONTRACT_RUNTIME_PASS public4,null,length,checksum,backend,logs,counters,recovery");
}
static void Adp(void)
{
    MiaoyueAdpContext c={0}; MiaoyueAdpOps ops={0}; MiaoyueAdpAction a={0};
    MiaoyueTtsCommand cmd={0};
    CHECK(MiaoyueAdp_TranslateCommand(NULL,&a)<0);
    CHECK(MiaoyueAdp_TranslateCommand(&cmd,NULL)<0);
    cmd.command=255; CHECK(MiaoyueAdp_TranslateCommand(&cmd,&a)<0);
    CHECK(MiaoyueAdp_ExecuteAction(NULL,&ops,&a)<0);
    CHECK(MiaoyueAdp_ExecuteAction(&c,NULL,&a)<0);
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,NULL)<0);
    a.type=(MiaoyueAdpActionType)999; CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)<0);
    a.type=MIAOYUE_ADP_ACTION_EXIT_UPGRADE;
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_UNSUPPORTED);
    ops.exit_upgrade=Exit; failure=1;
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_BACKEND);
    failure=0; CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==0);
    a.type=MIAOYUE_ADP_ACTION_DATA_TRANSFER; a.value.data_transfer_enabled=0;
    ops.stop_data_transfer=Exit; failure=1;
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_BACKEND);
    a.type=MIAOYUE_ADP_ACTION_READ_REG; ops.read_register=ReadReg;
    c.last_read_register_value=456;
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_BACKEND);
    CHECK(c.last_read_register_value==456 && c.last_read_register_valid==0);
    a.type=MIAOYUE_ADP_ACTION_SET_FREQUENCY; a.value.frequency_hz=473200000; ops.set_work_params=Params;
    CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==MIAOYUE_ADP_ERR_BACKEND);
    CHECK(c.pending_params.frequency_valid==0);
    failure=0; CHECK(MiaoyueAdp_ExecuteAction(&c,&ops,&a)==0);
    CHECK(c.pending_params.frequency_valid==0);
    puts("CONTRACT_ADP_PASS null,enum,missing_backend,backend_error,no_failed_read_publish,pending_cleared");
}
static void QueueAndRuntime(void)
{
    MiaoyueRuntimeContext runtime; MiaoyueCanLinkContext link; MiaoyueAdpOps ops={0};
    uint8_t data[8]={0x76,0x10,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA};
    uint16_t id=MiaoyueCan_BuildId(1,0,0x15,0,0); unsigned i;
    MiaoyueRuntime_Init(&runtime); ops.exit_upgrade=Exit;
    MiaoyueCanLink_Init(&link,&runtime,&ops); MiaoyueCanLink_SetTransmit(&link,Tx,NULL);
    CHECK(MiaoyueCanLink_QueueFrame(NULL,id,8,data)<0);
    CHECK(MiaoyueCanLink_QueueFrame(&link,id,9,data)<0);
    CHECK(MiaoyueCanLink_QueueFrame(&link,id,8,NULL)<0);
    for(i=0;i<8;i++) CHECK(MiaoyueCanLink_QueueFrame(&link,id,8,data)==0);
    CHECK(MiaoyueCanLink_QueueFrame(&link,id,8,data)<0 && link.queue_overflow_count==1);
    memset(data,0,sizeof(data)); calls=0; transmits=0; failure=0;
    CHECK(MiaoyueCanLink_ProcessQueued(&link)==1);
    CHECK(calls==8 && transmits==8 && link.queue_count==0);
    CHECK(MiaoyueCanLink_ProcessQueued(&link)==0);
    data[0]=0x76;data[1]=0x10;memset(data+2,0xAA,6); failure=1;
    CHECK(MiaoyueCanLink_AcceptFrame(&link,id,8,data)<0);
    CHECK(runtime.command_count==8);
    failure=0; CHECK(MiaoyueCanLink_AcceptFrame(&link,id,8,data)==1);
    CHECK(runtime.command_count==9);
    puts("CONTRACT_QUEUE_PASS invalid_input,capacity8,reject9,owned_copy,drain,retry,backend_error");
}
static void DeferredControl(void)
{
    MiaoyueRuntimeContext runtime; MiaoyueCanLinkContext link; MiaoyueAdpOps ops={0};
    uint8_t data[8]={0x76,0x10,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA};
    uint16_t id=MiaoyueCan_BuildId(1,0,0x15,0,0); unsigned i;
    MiaoyueRuntime_Init(&runtime); ops.exit_upgrade=Exit;
    MiaoyueCanLink_Init(&link,&runtime,&ops); MiaoyueCanLink_SetTransmit(&link,Tx,NULL);
    failure=0; calls=0; transmits=0; MiaoyueCanLink_DeferControl(&link,1);
    for(i=0;i<8;i++) CHECK(MiaoyueCanLink_AcceptFrame(&link,id,8,data)==0);
    CHECK(calls==0 && transmits==8 && link.queue_count==8);
    CHECK(MiaoyueCanLink_AcceptFrame(&link,id,8,data)<0);
    CHECK(calls==0 && transmits==8 && link.queue_count==8);
    CHECK(MiaoyueCanLink_ProcessQueued(&link)==0 && calls==0);
    MiaoyueCanLink_DeferControl(&link,0);
    CHECK(MiaoyueCanLink_ProcessQueued(&link)==1);
    CHECK(calls==8 && transmits==8 && link.queue_count==0);
    CHECK(MiaoyueCanLink_AcceptFrame(&link,id,8,data)==1 && calls==9 && transmits==9);
    puts("CONTRACT_DEFERRED_PASS acknowledge_once,no_business_reentry,capacity,recover");
}
int main(void){Tts();Adp();AllActions();RuntimeInterfaces();QueueAndRuntime();DeferredControl();puts("PHASE1_CONTRACTS_PASS");return 0;}
