#include "fpga_param_store.h"
#include "param_record.h"
#include "flash_txn.h"
#include <stdio.h>
#include <string.h>
#define A FPGA_PARAM_STORE_BANK7_SECTOR2_BASE
#define B FPGA_PARAM_STORE_BANK7_SECTOR3_BASE
#define CHECK(x) do { if(!(x)) { printf("FAIL line=%d %s\n",__LINE__,#x); return 1; } } while(0)
static void W16(uint8_t *p,unsigned v) { p[0]=(uint8_t)(v>>8); p[1]=(uint8_t)v; }
static void W32(uint8_t *p,uint32_t v) { p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v; }
static void SeedLegacy(const FpgaStoredParams *p,unsigned v)
{
    uint8_t encoded[256],*r=FlashTxn_TestBytes(A); unsigned i,len=(v==1)?32:((v==2)?64:128); uint32_t sum=0;
    (void)ParamRecord_Encode(p,100,encoded);
    memset(r,255,len); W32(r,0x46504750UL); W16(r+4,v); W16(r+6,(v==1)?12:((v==2)?44:108)); W32(r+8,100);
    if(v==3) {
        memcpy(r+12,encoded+32,89); memcpy(r+104,encoded+32+89,9); memcpy(r+116,encoded+32+98,4);
    } else {
        memcpy(r+12,encoded+32,10);
        if(v==2) { r[22]=p->dataTransferEnabled; memcpy(r+24,encoded+42,32); }
    }
    for(i=0;i<len-4;i++) sum=sum*31+r[i];
    W32(r+len-4,~sum);
}
int main(void)
{
    FpgaStoredParams old,p,q; ParamStoreStatus st; FlashTicket t;
    unsigned i,k,ops; int result;
    ParamRecord_Defaults(&old); p=old; p.centerFreqHz=473200000;
    FpgaParamStore_TestErase();
    CHECK(FpgaParamStore_Load(&q)!=0 && FlashTxn_TestOperations()==0);
    CHECK(FpgaParamStore_Save(&old)==0);
    FpgaParamStore_GetStatus(&st); CHECK(st.copies==3 && st.sequence==1);
    ops=FlashTxn_TestOperations();
    for(i=0;i<100;i++) CHECK(FpgaParamStore_Save(&old)==0);
    CHECK(FlashTxn_TestOperations()==ops);
    /* Every successful write granule and both commit windows. */
    for(k=0;k<=34;k++) {
        FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&old)==0);
        FlashTxn_TestFailAfter((int)k); result=FpgaParamStore_Save(&p);
        CHECK(FlashTxn_TestEnabledMask()==0);
        FpgaParamStore_TestReboot(); CHECK(FpgaParamStore_Load(&q)==0);
        CHECK(ParamRecord_Equal(&q,k>=17?&p:&old));
        FpgaParamStore_GetStatus(&st);
        if(k>=17 && k<34) {
            CHECK(result==PARAM_STORE_DEGRADED_COMMITTED && st.copies==1);
            CHECK(FpgaParamStore_Save(&old)==PARAM_STORE_NEEDS_REPAIR);
            CHECK(FpgaParamStore_Save(&p)==0);
            FpgaParamStore_GetStatus(&st); CHECK(st.sequence==2 && st.copies==3);
        }
    }
    FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&old)==0);
    for(i=0;i<130;i++) { p.centerFreqHz=473200000+i; CHECK(FpgaParamStore_Save(&p)==0); }
    CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&p,&q));
    /* A fully corrupt replica can be repaired, but unreadable is never erased. */
    FlashTxn_TestBytes(B)[32]^=1;
    FlashTxn_TestReadFailure(B);
    CHECK(FpgaParamStore_Save(&p)!=0);
    FpgaParamStore_TestReboot(); CHECK(FpgaParamStore_Load(&q)==0);
    CHECK(FlashTxn_Begin(FLASH_OWNER_PARAMS,&t)==0);
    CHECK(FlashTxn_Erase(&t,0xF0204000UL)!=0);
    CHECK(FlashTxn_Program(&t,A+1,(const uint8_t *)&old,8)!=0);
    CHECK(FlashTxn_Program(&t,A,(const uint8_t *)&old,0xFFFFFFFFUL)!=0);
    CHECK(FlashTxn_End(&t)==0 && FlashTxn_TestEnabledMask()==0);
    /* Power loss inside the first programming granule is not a future schema. */
    FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&old)==0);
    { uint8_t partial[256]; CHECK(ParamRecord_Encode(&old,2,partial)==0);
      memcpy(FlashTxn_TestBytes(A)+256,partial,8); }
    CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&q,&old));
    /* Payload bytes that resemble a legacy header are ordinary DC values. */
    FpgaParamStore_TestErase(); p=old; p.dcValidMask=255;
    p.dcQ[3]=0x4650; p.dcQ[4]=0x4750; p.dcQ[5]=-1;
    CHECK(FpgaParamStore_Save(&p)==0);
    CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&p,&q));
    /* A damaged magic must not expose DC bytes as a nested legacy header. */
    for(i=0;i<256;i++) {
        FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&p)==0);
        FlashTxn_TestBytes(A)[i]^=1;
        CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&p,&q));
        CHECK(FpgaParamStore_Save(&q)==0);
        FpgaParamStore_GetStatus(&st); CHECK(st.copies==3);
    }
    p.dcI[5]=0x4650; p.dcI[6]=0x4750; p.dcI[7]=-1;
    FpgaParamStore_TestErase(); SeedLegacy(&p,3);
    CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&p,&q));
    /* Same sequence / different content is never arbitrarily chosen. */
    FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&old)==0);
    p=old; p.centerFreqHz++;
    CHECK(ParamRecord_Encode(&p,1,FlashTxn_TestBytes(B))==0);
    CHECK(FpgaParamStore_Load(&q)!=0);
    CHECK(FpgaParamStore_Save(&old)==PARAM_STORE_CONFLICT);
    /* Unknown schema and all-corrupt media stay untouched. */
    FpgaParamStore_TestErase(); FlashTxn_TestBytes(A)[0]=0;
    CHECK(FpgaParamStore_Save(&old)==PARAM_STORE_CORRUPT);
    CHECK(FlashTxn_TestOperations()==0);
    FpgaParamStore_TestErase(); CHECK(ParamRecord_Encode(&old,1,FlashTxn_TestBytes(A))==0);
    FlashTxn_TestBytes(A)[13]=2;
    { uint8_t *r=FlashTxn_TestBytes(A); uint32_t crc=ParamRecord_Crc32(r,240); W32(r+240,crc); W32(r+244,~crc); }
    CHECK(FpgaParamStore_Save(&old)==PARAM_STORE_UNKNOWN_FORMAT);
    /* CRC-valid, semantically invalid records do not outrank a valid copy. */
    FpgaParamStore_TestErase(); CHECK(FpgaParamStore_Save(&old)==0);
    p=old; p.centerFreqHz=0;
    CHECK(FpgaParamStore_Save(&p)==PARAM_STORE_INVALID);
    /* 64-bit exhaustion allows repair and duplicate requests, never wrap. */
    FpgaParamStore_TestErase();
    CHECK(ParamRecord_Encode(&old,UINT64_MAX,FlashTxn_TestBytes(A))==0);
    CHECK(FpgaParamStore_Save(&old)==0);
    p=old; p.centerFreqHz++;
    CHECK(FpgaParamStore_Save(&p)==PARAM_STORE_SEQUENCE_EXHAUSTED);
    /* Exhaust both regions and cut at every erase/program boundary. */
    for(k=0;k<=36;k++) {
        FpgaParamStore_TestErase();
        for(i=0;i<64;i++) { old.centerFreqHz=500000000+i; CHECK(FpgaParamStore_Save(&old)==0); }
        p=old; p.centerFreqHz++;
        FlashTxn_TestFailAfter((int)k); (void)FpgaParamStore_Save(&p);
        CHECK(FlashTxn_TestEnabledMask()==0);
        FpgaParamStore_TestReboot(); CHECK(FpgaParamStore_Load(&q)==0);
        CHECK(ParamRecord_Equal(&q,k>=18?&p:&old));
        CHECK(FpgaParamStore_Save(&q)==0);
        FpgaParamStore_GetStatus(&st); CHECK(st.copies==3);
    }
    /* Legacy migration must commit B before erasing A, including all cuts. */
    for(i=1;i<=3;i++) {
        for(k=0;k<=35;k++) {
            unsigned version=i;
            ParamRecord_Defaults(&old); old.dcValidMask=255; old.dcI[0]=321; old.dcQ[7]=-123;
            if(version==1) { old.dcValidMask=0; old.dcI[0]=0; old.dcQ[7]=0; }
            FpgaParamStore_TestErase(); SeedLegacy(&old,version);
            CHECK(FpgaParamStore_Load(&q)==0 && ParamRecord_Equal(&q,&old));
            p=old; p.centerFreqHz=473200000;
            FlashTxn_TestFailAfter((int)k); (void)FpgaParamStore_Save(&p);
            FpgaParamStore_TestReboot(); CHECK(FpgaParamStore_Load(&q)==0);
            CHECK(ParamRecord_Equal(&q,k>=17?&p:&old));
            if(k>=17) { CHECK(FpgaParamStore_Save(&q)==0); FpgaParamStore_GetStatus(&st); CHECK(st.copies==3 && st.sequence==101); }
        }
    }
    puts("PARAM_STORE_V4_PASS empty,dedupe100,write-cut35,repair,reclaim130,read-failure,owner-bounds,conflict,unknown,seq64,reclaim-cut37,legacy-migration-cuts108,corrupt-replica256");
    return 0;
}
