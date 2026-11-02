#include "fpga_param_store.h"
#include "param_record.h"
#include "flash_txn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define A 0xF0208000UL
#define B 0xF020C000UL
#define S 0xF0204000UL
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static void W16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)(v>>8); p[1]=(uint8_t)v; }
static void W32(uint8_t *p, uint32_t v) { p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v; }
static ParamSnapshot Sample(void)
{
    ParamSnapshot s;
    memset(&s, 0, sizeof(s)); ParamRecord_Defaults(&s.params);
    s.params.dcValidMask=255; s.params.dcI[0]=-32768; s.params.dcQ[7]=32767;
    s.resetCount=71; s.hasParams=1; return s;
}
static void Seed(uint32_t a, const ParamSnapshot *p, uint64_t sequence)
{ CHECK(!ParamRecord_Encode(p,sequence,FlashTxn_TestBytes(a))); }
static ParamStoreStatus Status(void)
{ ParamStoreStatus s; FpgaParamStore_GetStatus(&s); return s; }
static void AssertStored(const ParamSnapshot *p)
{
    FpgaStoredParams got; uint32_t count;
    CHECK(!FpgaParamStore_Load(&got)); CHECK(ParamRecord_Equal(&got,&p->params));
    CHECK(!FpgaParamStore_LoadResetCount(&count)); CHECK(count==p->resetCount);
}
static void LegacyRecord(uint32_t address, unsigned kind, const ParamSnapshot *p, uint32_t seq)
{
    uint8_t *r=FlashTxn_TestBytes(address); uint32_t n=(kind==2)?16:64,sum=0,i;
    const uint32_t magic[]={0x46504750UL,0x43414C42UL,0x52534554UL};
    memset(r,0,n); W32(r,magic[kind]);
    if(kind==2) { W32(r+4,seq); W32(r+8,p->resetCount); }
    else {
        W16(r+4,3); W16(r+6,(kind==0)?44:36); W32(r+8,seq);
        if(!kind) {
            r[12]=p->params.workMode; r[13]=p->params.rateMode; r[14]=p->params.slotConfig; r[15]=p->params.txPower;
            W32(r+16,p->params.centerFreqHz); r[20]=p->params.rfMask;
        } else {
            r[12]=p->params.dcValidMask;
            for(i=0;i<8;i++) { W16(r+16+2*i,(uint16_t)p->params.dcI[i]); W16(r+32+2*i,(uint16_t)p->params.dcQ[i]); }
        }
    }
    n = (kind == 0) ? 60 : n;
    for(i=0;i<n-4;i++) sum=sum*31+r[i];
    W32(r+n-4,~sum);
}
static void SeedLegacy(const ParamSnapshot *p)
{
    uint32_t i;
    FpgaParamStore_TestErase();
    for(i=0;i<192;i++) LegacyRecord(A+64*i,0,p,i+1);
    for(i=0;i<256;i++) { LegacyRecord(B+64*i,1,p,i+1); LegacyRecord(A+0x3000+16*i,2,p,i+1); }
}
static void Codec(void)
{
    ParamSnapshot s=Sample(),got; uint8_t r[256],bad[256]; uint64_t seq; unsigned i;
    CHECK(ParamRecord_Crc32((const uint8_t*)"123456789",9)==0xCBF43926UL);
    CHECK(!ParamRecord_Encode(&s,0x100000002ULL,r)); CHECK(!ParamRecord_Decode(r,&got,&seq));
    CHECK(seq==0x100000002ULL && ParamRecord_SnapshotEqual(&s,&got));
    for(i=0;i<256;i++) { memcpy(bad,r,256); bad[i]^=1; CHECK(ParamRecord_Decode(bad,&got,&seq)); }
    s.params.workMode=8; CHECK(ParamRecord_Encode(&s,1,r)); s.params.workMode=7;
    s.params.rateMode=18; CHECK(!ParamRecord_Encode(&s,1,r)); s.params.rateMode=3; CHECK(ParamRecord_Encode(&s,1,r));
    puts("CODEC PASS CRC vector, endian, all 256 byte corruptions, semantic bounds");
}
static void Basic(void)
{
    ParamSnapshot s=Sample(); FpgaStoredParams got; uint32_t ops,count; unsigned i;
    FpgaParamStore_TestErase();
    CHECK(FpgaParamStore_Load(&got)==PARAM_STORE_EMPTY); CHECK(!FpgaParamStore_LoadResetCount(&count)&&!count);
    CHECK(!FpgaParamStore_SaveResetCount(1)); CHECK(FpgaParamStore_Load(&got)==PARAM_STORE_EMPTY);
    CHECK(!FpgaParamStore_Save(&s.params)); CHECK(!FpgaParamStore_SaveResetCount(s.resetCount));
    AssertStored(&s); CHECK(Status().copies==3); ops=FlashTxn_TestOperations();
    for(i=0;i<100;i++) CHECK(!FpgaParamStore_Save(&s.params));
    CHECK(FlashTxn_TestOperations()==ops); CHECK(!FlashTxn_TestEnabledMask());
    CHECK(!FpgaParamStore_SaveDc(3,0,0)); s.params.dcI[3]=0;s.params.dcQ[3]=0;AssertStored(&s);
    CHECK(FpgaParamStore_SaveDc(8,0,0)==PARAM_STORE_INVALID);
    CHECK(FpgaParamStore_SaveResetCount(70)==PARAM_STORE_INVALID);
    CHECK(!FpgaParamStore_EraseParams()); CHECK(FpgaParamStore_Load(&got)==PARAM_STORE_EMPTY);
    CHECK(!FpgaParamStore_LoadCalibration(&got)); CHECK(got.dcValidMask==255&&got.dcI[0]==-32768);
    CHECK(!FpgaParamStore_LoadResetCount(&count)&&count==71);
    puts("BASIC PASS defaults, 100 identical saves zero writes, DC bounds, reset count, work-only reset");
}
static void CutTests(int reclaim)
{
    int cut,torn; uint32_t i,count; ParamSnapshot old=Sample(),next; FpgaStoredParams got;
    next=old;next.params.txPower=90;
    for(torn=0;torn<2;torn++) for(cut=0;cut<=(reclaim?36:34);cut++) {
        FpgaParamStore_TestErase();
        for(i=0;i<(reclaim?64U:1U);i++) { Seed(A+i*256,&old,i+1);Seed(B+i*256,&old,i+1); }
        FlashTxn_TestFailAfter(cut); FlashTxn_TestTornOperation(torn?7:0);
        (void)FpgaParamStore_Save(&next.params); CHECK(!FlashTxn_TestEnabledMask());
        FpgaParamStore_TestReboot();
        CHECK(!FpgaParamStore_Load(&got));
        CHECK(ParamRecord_Equal(&got,&old.params)||ParamRecord_Equal(&got,&next.params));
        CHECK(!FpgaParamStore_LoadResetCount(&count)&&count==old.resetCount);
        if(Status().copies!=3) {
            FpgaStoredParams other=got; other.slotConfig++;
            CHECK(FpgaParamStore_Save(&other)==PARAM_STORE_NEEDS_REPAIR);
        }
        CHECK(!FpgaParamStore_Save(&got)); CHECK(Status().copies==3);
        CHECK(!FpgaParamStore_Save(&next.params)); AssertStored(&next);
    }
    printf("%s PASS %d boundaries x 2 (stop/partial), repair and counter preservation\n",reclaim?"RECLAIM":"APPEND",reclaim?37:35);
}
static void Migration(void)
{
    int cut,torn; ParamSnapshot old=Sample(); FpgaStoredParams got; uint32_t count,ops; uint8_t flag;
    for(torn=0;torn<2;torn++) for(cut=0;cut<=54;cut++) {
        SeedLegacy(&old); AssertStored(&old);
        FlashTxn_TestFailAfter(cut); FlashTxn_TestTornOperation(torn?7:0);
        (void)FpgaParamStore_Repair(); CHECK(!FlashTxn_TestEnabledMask());
        FpgaParamStore_TestReboot(); AssertStored(&old);
        CHECK(!FpgaParamStore_Repair()); AssertStored(&old); CHECK(Status().copies==3&&Status().version==4);
        CHECK(FlashTxn_IsBlank(S,0x4000)==1);
        ops=FlashTxn_TestOperations(); CHECK(!FpgaParamStore_Save(&old.params)); CHECK(FlashTxn_TestOperations()==ops);
        CHECK(!FpgaParamStore_LoadResetCount(&count)&&count==71);
    }
    SeedLegacy(&old); *FlashTxn_TestBytes(S)=1;
    ops=FlashTxn_TestOperations(); CHECK(FpgaParamStore_Repair()==PARAM_STORE_BUSY); CHECK(FlashTxn_TestOperations()==ops);
    CHECK(!FpgaParamStore_LoadBootFlag(&flag)&&flag==1); AssertStored(&old);
    FpgaParamStore_TestErase(); LegacyRecord(B,1,&old,1);
    CHECK(!FpgaParamStore_Repair()); CHECK(FpgaParamStore_Load(&got)==PARAM_STORE_EMPTY);
    CHECK(!FpgaParamStore_LoadCalibration(&got)); CHECK(got.dcI[0]==-32768);
    puts("MIGRATION PASS full X V3 sectors, 55 boundaries x 2, DC-only, pending boot request");
}
static void Protection(void)
{
    ParamSnapshot s=Sample(); FpgaStoredParams p; FlashTicket t,stale; uint8_t bytes[16]={0}; uint32_t ops; uint8_t flag;
    FpgaParamStore_TestErase();
    CHECK(!FlashTxn_Begin(FLASH_OWNER_PARAMS,&t));stale=t;
    CHECK(FlashTxn_Begin(FLASH_OWNER_PARAMS,&stale));
    CHECK(FlashTxn_Program(&t,S,bytes,8)); CHECK(FlashTxn_Erase(&t,S)); CHECK(FlashTxn_Erase(&t,0xF0200000UL));
    CHECK(FlashTxn_Program(&t,0x00180000UL,bytes,8)); CHECK(FlashTxn_Program(&t,A+1,bytes,8));
    CHECK(FlashTxn_Program(&t,A+8,bytes,16)); CHECK(!FlashTxn_End(&t));
    CHECK(FlashTxn_Program(&stale,A,bytes,8)); CHECK(!FlashTxn_TestEnabledMask());
    Seed(A,&s,UINT64_MAX);Seed(B,&s,UINT64_MAX);
    CHECK(!FpgaParamStore_Save(&s.params));s.params.slotConfig++;
    CHECK(FpgaParamStore_Save(&s.params)==PARAM_STORE_SEQUENCE_EXHAUSTED);
    s=Sample(); FpgaParamStore_TestErase();Seed(A,&s,1);Seed(B,&s,1);
    FlashTxn_TestReadFailure(A); CHECK(!FpgaParamStore_Load(&p));ops=FlashTxn_TestOperations();
    CHECK(FpgaParamStore_Save(&p)==PARAM_STORE_IO_ERROR);CHECK(FlashTxn_TestOperations()==ops);
    FpgaParamStore_TestReboot();s.params.slotConfig++;Seed(A,&s,1);
    CHECK(FpgaParamStore_Load(&p)==PARAM_STORE_CONFLICT);
    FpgaParamStore_TestErase();s=Sample();Seed(A,&s,1);Seed(B,&s,1);
    FlashTxn_TestBytes(A)[5]=5;
    W32(FlashTxn_TestBytes(A)+240,ParamRecord_Crc32(FlashTxn_TestBytes(A),240));
    W32(FlashTxn_TestBytes(A)+244,~ParamRecord_Crc32(FlashTxn_TestBytes(A),240));
    CHECK(FpgaParamStore_Load(&p)==PARAM_STORE_UNKNOWN_FORMAT);
    FpgaParamStore_TestErase();CHECK(!FpgaParamStore_SaveBootFlag(1));CHECK(!FpgaParamStore_LoadBootFlag(&flag)&&flag==1);
    CHECK(!FpgaParamStore_SaveBootFlag(255));CHECK(!FpgaParamStore_LoadBootFlag(&flag)&&flag==255);
    puts("PROTECTION PASS ownership, bounds, stale ticket, sequence limit, ECC read error, conflict, unknown schema, boot flag");
}
static void CorruptReplica(void)
{
    unsigned i;ParamSnapshot s=Sample();
    for(i=0;i<256;i++) {
        FpgaParamStore_TestErase();Seed(A,&s,1);Seed(B,&s,1);
        FlashTxn_TestBytes(A)[i]^=1; AssertStored(&s);CHECK(Status().copies==2);
        CHECK(!FpgaParamStore_Save(&s.params));AssertStored(&s);CHECK(Status().copies==3);
    }
    puts("REPLICA PASS 256 individual byte corruptions recovered");
}
static void BoardBackup(const char *path)
{
    FILE *f=fopen(path,"rb");ParamSnapshot original;FpgaStoredParams p;uint32_t count;
    CHECK(f);FpgaParamStore_TestErase();CHECK(fread(FlashTxn_TestBytes(0xF0200000UL),1,65536,f)==65536);fclose(f);
    CHECK(!FpgaParamStore_Load(&p));CHECK(!FpgaParamStore_LoadResetCount(&count));
    memset(&original,0,sizeof(original));original.params=p;original.hasParams=1;original.resetCount=count;
    CHECK(!FpgaParamStore_Repair());AssertStored(&original);CHECK(Status().copies==3);
    printf("BOARD_BACKUP PASS X V3 -> V4 mode=%u rate=%u freq=%lu resets=%lu DCmask=%u\n",
           p.workMode,p.rateMode,(unsigned long)p.centerFreqHz,(unsigned long)count,p.dcValidMask);
}
int main(int argc,char **argv)
{
    Codec();Basic();CutTests(0);CutTests(1);Migration();Protection();CorruptReplica();
    if(argc>1)BoardBackup(argv[1]);
    puts("PARAM_STORE_V4 PASS");return 0;
}
