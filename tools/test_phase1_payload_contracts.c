#include <stdio.h>
#include <string.h>
#include <assert.h>
#include "miaoyue_payload_ops.h"

static unsigned sets;
static int readFailure,writeFailure;
static MiaoyuePayloadWorkParams stored;
static int Read(void *u,MiaoyuePayloadWorkParams *p)
{
    (void)u;
    if(readFailure){p->center_freq_hz=1;return -1;}
    *p=stored;return 0;
}
static int Write(void *u,const MiaoyuePayloadWorkParams *p)
{
    (void)u;sets++;
    if(writeFailure)return -1;
    stored=*p;return 0;
}
int main(void)
{
    MiaoyuePayloadOpsContext ctx;
    MiaoyueAdpOps ops;
    MiaoyuePayloadBackend backend={0};
    MiaoyueAdpRuntimeParams update={0};
    MiaoyueAppToBoot request={0};
    MiaoyueBootRequestFlashOps flash={0};
    MiaoyuePayloadOps_Init(NULL,&ops,NULL,NULL);
    MiaoyuePayloadOps_Init(&ctx,NULL,NULL,NULL);
    MiaoyuePayloadOps_InitTarget(&ctx,&ops,NULL);
    MiaoyuePayloadOps_SetBootSlots(NULL,1,1,1);
    MiaoyuePayloadOps_SetBootSlots(&ctx,1,1,1);
    MiaoyuePayloadOps_SetBootRequestSequence(NULL,1);
    MiaoyuePayloadOps_SetBootRequestSequence(&ctx,7);
    assert(ctx.boot_request_sequence==7 && ctx.boot_request.pending_slot==2);
    assert(MiaoyuePayloadOps_LoadBootRequestWithFlash(NULL,&flash)<0);
    assert(MiaoyuePayloadOps_LoadBootRequestWithFlash(&ctx,NULL)<0);
    assert(MiaoyuePayloadOps_LoadBootRequestWithFlash(&ctx,&flash)<0);
    assert(MiaoyuePayloadOps_RequestUpgradeWithFlash(NULL,&flash)<0);
    assert(MiaoyuePayloadOps_RequestUpgradeWithFlash(&ctx,NULL)<0);
    assert(MiaoyuePayloadOps_RequestUpgradeWithFlash(&ctx,&flash)<0);
    assert(MiaoyuePayloadOps_ConfirmTrialWithFlash(NULL,&flash)<0);
    assert(MiaoyuePayloadOps_ConfirmTrialWithFlash(&ctx,NULL)<0);
    assert(MiaoyuePayloadOps_ConfirmTrialWithFlash(&ctx,&flash)<0);
    assert(MiaoyuePayloadOps_RequestRollbackWithFlash(NULL,&flash)<0);
    assert(MiaoyuePayloadOps_RequestRollbackWithFlash(&ctx,NULL)<0);
    assert(MiaoyuePayloadOps_RequestRollbackWithFlash(&ctx,&flash)<0);
    assert(MiaoyuePayloadOps_ApplyConfirmedBootRequest(NULL,&request,1)<0);
    assert(MiaoyuePayloadOps_ApplyConfirmedBootRequest(&ctx,NULL,1)<0);
    assert(MiaoyuePayloadOps_ApplyConfirmedBootRequest(&ctx,&request,1)<0);
    request.upgrade_state=MIAOYUE_UPGRADE_CONFIRMED;
    request.app_request=MIAOYUE_APP_REQUEST_CONFIRM;request.app_confirmed_flag=1;
    assert(MiaoyuePayloadOps_ApplyConfirmedBootRequest(&ctx,&request,9)==0);
    request.upgrade_state=255;
    assert(ctx.boot_request.upgrade_state==MIAOYUE_UPGRADE_CONFIRMED);
    assert(ops.set_work_params(NULL,&update)<0);
    assert(ops.set_work_params(&ctx,NULL)<0);
    assert(ops.set_work_params(&ctx,&update)<0);
    backend.get_work_params=Read;backend.set_work_params=Write;
    MiaoyuePayloadOps_Init(&ctx,&ops,&backend,NULL);stored=ctx.params;
    update.frequency_valid=1;update.frequency_hz=473200000;
    readFailure=1;
    assert(ops.set_work_params(&ctx,&update)<0 && sets==0);
    assert(ctx.params.center_freq_hz==stored.center_freq_hz);
    readFailure=0;writeFailure=1;
    assert(ops.set_work_params(&ctx,&update)<0 && sets==1);
    assert(ctx.params.center_freq_hz==stored.center_freq_hz);
    writeFailure=0;
    assert(ops.set_work_params(&ctx,&update)==0 && sets==2);
    assert(stored.center_freq_hz==473200000 && ctx.params.center_freq_hz==473200000);
    puts("PAYLOAD_CONTRACTS_PASS public9,null,missing_flash,confirmed_owned_copy,read_failure_no_write,write_failure_recovery");
    return 0;
}
