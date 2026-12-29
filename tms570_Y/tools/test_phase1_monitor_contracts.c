#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "app_faults.h"
#include "external_watchdog.h"
#include "miaoyue_boot_state.h"

int main(void)
{
    unsigned bit;
    uint8_t record[128];
    uint32_t used;
    MiaoyueAppToBoot input={0}, output={0};
    MiaoyueBootToApp report={0}, reportOut={0};
    AppFaults_Init();
    assert(AppFaults_GetBitmap()==0);
    for(bit=0;bit<32;bit++) {
        AppFaults_Init(); AppFaults_Set(bit); AppFaults_Set(bit);
        assert(AppFaults_GetBitmap()==((uint32_t)1U<<bit));
        AppFaults_Set(32); AppFaults_Set(UINT32_MAX);
        assert(AppFaults_GetBitmap()==((uint32_t)1U<<bit));
    }
    AppFaults_Init();
    for(bit=0;bit<14;bit++) AppFaults_Set(bit);
    assert(AppFaults_GetBitmap()==0x3FFFU);
    puts("FAULT_BITMAP_PASS bits32,idempotence,invalid_indices,latch,reset");
    ExternalWatchdog_TestReset();
    ExternalWatchdog_Process(0);
    assert(ExternalWatchdog_TestGetDirectionMask()==1U);
    assert(ExternalWatchdog_TestGetOutputLevel()==1U);
    for(bit=1;bit<100;bit++) {
        ExternalWatchdog_Process(UINT32_MAX-bit);
        assert(ExternalWatchdog_TestGetOutputLevel()==((bit+1U)&1U));
    }
    assert(ExternalWatchdog_TestGetFeedCount()==100U);
    puts("WATCHDOG_FEED_PASS lazy_init,100_toggles,tick_wrap; no_health_gate_implemented");
    input.last_fault_code=0x12345678;
    input.reset_request_reason=0x89ABCDEF;
    input.app_health_state=3;
    assert(MiaoyueBootState_EncodeAppToBoot(record,sizeof(record),1,&input,&used)==0);
    assert(MiaoyueBootState_DecodeAppToBoot(record,used,&output)==0);
    assert(output.last_fault_code==input.last_fault_code);
    assert(output.reset_request_reason==input.reset_request_reason);
    assert(output.app_health_state==input.app_health_state);
    record[20]^=1;
    assert(MiaoyueBootState_DecodeAppToBoot(record,used,&output)!=0);
    puts("FAULT_RECORD_FORMAT_PASS fields,crc; no_runtime_fault_policy_implemented");
    assert(MiaoyueBootState_Crc32(NULL,0)==0);
    assert(MiaoyueBootState_Crc32((const uint8_t *)"123456789",9)==0xCBF43926U);
    assert(MiaoyueBootState_EncodeAppToBoot(NULL,sizeof(record),1,&input,&used)<0);
    assert(MiaoyueBootState_EncodeAppToBoot(record,sizeof(record),1,NULL,&used)<0);
    assert(MiaoyueBootState_EncodeAppToBoot(record,sizeof(record),1,&input,NULL)<0);
    assert(MiaoyueBootState_EncodeAppToBoot(record,15,1,&input,&used)<0);
    assert(MiaoyueBootState_DecodeAppToBoot(NULL,128,&output)<0);
    assert(MiaoyueBootState_DecodeAppToBoot(record,128,NULL)<0);
    assert(MiaoyueBootState_DecodeAppToBoot(record,15,&output)<0);
    assert(MiaoyueBootState_FindLatestAppToBoot(NULL,128,&output)<0);
    assert(MiaoyueBootState_FindLatestAppToBoot(record,128,NULL)<0);
    assert(MiaoyueBootState_FindLatestAppToBoot(record,0,&output)<0);
    assert(MiaoyueBootState_EncodeBootToApp(NULL,sizeof(record),1,&report,&used)<0);
    assert(MiaoyueBootState_EncodeBootToApp(record,sizeof(record),1,NULL,&used)<0);
    assert(MiaoyueBootState_EncodeBootToApp(record,sizeof(record),1,&report,NULL)<0);
    assert(MiaoyueBootState_EncodeBootToApp(record,15,1,&report,&used)<0);
    assert(MiaoyueBootState_DecodeBootToApp(NULL,128,&reportOut)<0);
    assert(MiaoyueBootState_DecodeBootToApp(record,128,NULL)<0);
    assert(MiaoyueBootState_DecodeBootToApp(record,15,&reportOut)<0);
    assert(MiaoyueBootState_FindLatestBootToApp(NULL,128,&reportOut)<0);
    assert(MiaoyueBootState_FindLatestBootToApp(record,128,NULL)<0);
    assert(MiaoyueBootState_FindLatestBootToApp(record,0,&reportOut)<0);
    report.boot_reason=MIAOYUE_BOOT_REASON_SOFTWARE_RESET;
    assert(MiaoyueBootState_EncodeBootToApp(record,sizeof(record),1,&report,&used)==0);
    assert(MiaoyueBootState_DecodeBootToApp(record,used,&reportOut)==0);
    record[0]=0; assert(reportOut.boot_reason==MIAOYUE_BOOT_REASON_SOFTWARE_RESET);
    assert(MiaoyueBootState_DecodeBootToApp(record,used,&reportOut)<0);
    puts("BOOT_STATE_CONTRACT_PASS public7,null,length,crc,owned_copy");
    puts("PHASE1_MONITOR_CONTRACTS_PASS");
    return 0;
}
