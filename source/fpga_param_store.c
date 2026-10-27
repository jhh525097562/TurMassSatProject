#include "fpga_param_store.h"
#include "param_record.h"
#include "flash_txn.h"
#include <string.h>

#define SECTOR_SIZE 0x4000U
#define NO_SLOT 0xFFFFFFFFUL
static const uint32_t g_base[2]={FPGA_PARAM_STORE_BANK7_SECTOR2_BASE,FPGA_PARAM_STORE_BANK7_SECTOR3_BASE};
typedef struct {
    ParamStoreStatus status;
    FpgaStoredParams latest;
    uint32_t next[2];
    uint8_t nonblank;
    uint8_t legacy;
    uint8_t unknown;
    uint8_t conflict;
} ScanResult;
static ScanResult g_scan;
static ParamStoreStatus g_status;
static FlashTicket g_ticket;
static uint8_t g_updateActive;
static uint8_t g_encoded[256];
static uint64_t g_seenSequence[128];
static uint32_t g_seenAddress[128];

static int Blank(const uint8_t *p,uint32_t n)
{ uint32_t i; for(i=0;i<n;i++) if(p[i]!=255) return 0; return 1; }
static uint32_t Read32(const uint8_t *p)
{ return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }

static void Scan(ScanResult *s)
{
    uint32_t side,off,k,oldSeq,seen=0,h; uint8_t r[256],previous[256]; FpgaStoredParams p;
    uint64_t seq; int version;
    memset(s,0,sizeof(*s)); s->next[0]=NO_SLOT; s->next[1]=NO_SLOT;
    for(side=0;side<2;side++) {
        for(off=0;off<SECTOR_SIZE;off+=256) {
            if(FlashTxn_Read(g_base[side]+off,r,sizeof(r))) { s->status.readErrorMask|=(uint8_t)(1U<<side); continue; }
            if(Blank(r,sizeof(r))) {
                int blank=FlashTxn_IsBlank(g_base[side]+off,256);
                if(blank==1) { if(s->next[side]==NO_SLOT) s->next[side]=off; continue; }
                if(blank<0) s->status.readErrorMask|=(uint8_t)(1U<<side);
            }
            s->nonblank|=(uint8_t)(1U<<side);
            /* A torn/uncommitted header cannot override the surviving copy. */
            if(Read32(r)==PARAM_RECORD_MAGIC && Read32(r+248)==PARAM_COMMIT_MAGIC &&
               Read32(r+252)==(uint32_t)~PARAM_COMMIT_MAGIC &&
               Read32(r+240)==ParamRecord_Crc32(r,240) && Read32(r+244)==~Read32(r+240) &&
               (r[4]!=0 || r[5]!=4 || r[12]!=0 || r[13]!=1)) s->unknown=1;
            if(!ParamRecord_Decode(r,&p,&seq)) {
                for(h=0;h<seen;h++) {
                    if(g_seenSequence[h]==seq) {
                        if(FlashTxn_Read(g_seenAddress[h],previous,256)) s->status.readErrorMask|=3U;
                        else if(memcmp(previous,r,256)) s->conflict=1;
                    }
                }
                g_seenSequence[seen]=seq; g_seenAddress[seen++]=g_base[side]+off;
                if(s->status.version<4 || seq>s->status.sequence) {
                    s->latest=p; s->status.sequence=seq; s->status.version=4; s->status.copies=(uint8_t)(1U<<side);
                } else if(seq==s->status.sequence) {
                    if(!ParamRecord_Equal(&p,&s->latest)) s->conflict=1;
                    else s->status.copies|=(uint8_t)(1U<<side);
                }
            }
            /* Header OR footer identifies a V4 envelope. A damaged magic
             * must not turn valid DC bytes into a nested legacy header. */
            if(side==0 && Read32(r)!=PARAM_RECORD_MAGIC &&
               !(Read32(r+248)==PARAM_COMMIT_MAGIC &&
                 Read32(r+252)==(uint32_t)~PARAM_COMMIT_MAGIC)) {
                for(k=0;k<256;k+=32) {
                    if(Read32(r+k)==0x46504750UL && (r[k+4]!=0 || r[k+5]>3)) s->unknown=1;
                    version=ParamRecord_DecodeLegacy(r+k,256-k,&p,&oldSeq);
                    if(version) {
                        s->legacy=1;
                        if(s->status.version<4 && oldSeq>s->status.sequence) {
                            s->latest=p; s->status.sequence=oldSeq; s->status.version=(uint16_t)version; s->status.copies=1;
                        }
                        k+=((version==3)?128U:((version==2)?64U:32U))-32U;
                    }
                }
            }
        }
    }
    if(s->conflict) s->status.state=PARAM_STORE_CONFLICT;
    else if(s->unknown) s->status.state=PARAM_STORE_UNKNOWN_FORMAT;
    else if(s->status.readErrorMask) s->status.state=PARAM_STORE_IO_ERROR;
    else if(!s->status.version) s->status.state=s->nonblank ? PARAM_STORE_CORRUPT : PARAM_STORE_EMPTY;
    else s->status.state=(s->status.version==4 && s->status.copies!=3)?PARAM_STORE_DEGRADED_COMMITTED:PARAM_STORE_COMMITTED;
    g_status=s->status;
}

int FpgaParamStore_LoadWithVersion(FpgaStoredParams *p,uint16_t *version)
{
    FlashTicket t; ScanResult s;
    if(!p || !version || FlashTxn_Begin(FLASH_OWNER_PARAMS,&t)) return -1;
    Scan(&s);
    if(FlashTxn_End(&t)) return -1;
    if(!s.status.version || s.conflict || s.unknown) return -1;
    *p=s.latest; *version=s.status.version; return 0;
}
int FpgaParamStore_Load(FpgaStoredParams *p)
{ uint16_t v; return FpgaParamStore_LoadWithVersion(p,&v); }
void FpgaParamStore_GetStatus(ParamStoreStatus *s) { if(s) *s=g_status; }
int FpgaParamStore_ParamsAreCorrupt(void)
{
    FpgaStoredParams p; (void)FpgaParamStore_Load(&p);
    return g_status.state!=PARAM_STORE_EMPTY && g_status.state!=PARAM_STORE_COMMITTED;
}
int FpgaParamStore_BeginUpdate(FpgaStoredParams *p)
{
    if(!p || g_updateActive || FlashTxn_Begin(FLASH_OWNER_PARAMS,&g_ticket)) return PARAM_STORE_BUSY;
    g_updateActive=1; Scan(&g_scan);
    if(g_scan.unknown || g_scan.conflict || g_scan.status.readErrorMask ||
       (!g_scan.status.version && g_scan.nonblank)) {
        int result=(int)g_scan.status.state; FpgaParamStore_CancelUpdate(); return result;
    }
    if(g_scan.status.version) *p=g_scan.latest;
    else ParamRecord_Defaults(p);
    return 0;
}
void FpgaParamStore_CancelUpdate(void)
{
    if(g_updateActive) { (void)FlashTxn_End(&g_ticket); g_updateActive=0; }
}
int FpgaParamStore_ResultHasSnapshot(int result)
{ return result==0 || result==PARAM_STORE_UNCHANGED || result==PARAM_STORE_DEGRADED_COMMITTED; }

/* The caller keeps the other replica (or A legacy) intact throughout this call. */
static int WriteSide(unsigned side,const FpgaStoredParams *p,uint64_t seq)
{
    uint32_t off=g_scan.next[side],i; uint8_t verify[256];
    FpgaStoredParams decoded; uint64_t got;
    if((side==0 && g_scan.legacy) || off==NO_SLOT) {
        if(FlashTxn_Erase(&g_ticket,g_base[side])) return -1;
        off=0;
        for(i=0;i<SECTOR_SIZE;i+=256) {
            if(FlashTxn_IsBlank(g_base[side]+i,256)!=1) return -1;
        }
    }
    if(FlashTxn_IsBlank(g_base[side]+off,256)!=1) return -1;
    for(i=0;i<240;i+=16) if(FlashTxn_Program(&g_ticket,g_base[side]+off+i,g_encoded+i,16)) return -1;
    if(FlashTxn_Program(&g_ticket,g_base[side]+off+240,g_encoded+240,8)) return -1;
    if(FlashTxn_Read(g_base[side]+off,verify,256) || memcmp(verify,g_encoded,248) || !Blank(verify+248,8)) return -1;
    /* Never program this ECC unit before the payload is verified. */
    (void)FlashTxn_Program(&g_ticket,g_base[side]+off+248,g_encoded+248,8);
    if(FlashTxn_Read(g_base[side]+off,verify,256)) return PARAM_STORE_COMMIT_UNCERTAIN;
    if(ParamRecord_Decode(verify,&decoded,&got) || got!=seq || !ParamRecord_Equal(&decoded,p)) return -1;
    return 0;
}
int FpgaParamStore_CommitUpdate(const FpgaStoredParams *p)
{
    uint64_t seq; unsigned first,second; int result,writeResult; uint8_t repairing;
    if(!g_updateActive) return PARAM_STORE_BUSY;
    result=PARAM_STORE_INVALID;
    if(ParamRecord_Validate(p)) goto done;
    repairing=(uint8_t)(g_scan.status.version==4 && g_scan.status.copies!=3);
    if(repairing) {
        if(!ParamRecord_Equal(p,&g_scan.latest)) { result=PARAM_STORE_NEEDS_REPAIR; goto done; }
        seq=g_scan.status.sequence;
        first=(g_scan.status.copies==1)?1:0; second=2;
    } else {
        if(g_scan.status.version==4 && ParamRecord_Equal(p,&g_scan.latest)) { result=0; goto done; }
        if(g_scan.status.sequence==UINT64_MAX) { result=PARAM_STORE_SEQUENCE_EXHAUSTED; goto done; }
        seq=g_scan.status.sequence+1;
        first=(g_scan.status.version && g_scan.status.version<4)?1:0; second=1-first;
    }
    if(ParamRecord_Encode(p,seq,g_encoded)) goto done;
    writeResult=WriteSide(first,p,seq);
    if(!writeResult && second<2) writeResult=WriteSide(second,p,seq);
    if(FlashTxn_IsQuarantined()) { result=PARAM_STORE_COMMIT_UNCERTAIN; goto done; }
    /* Re-scan also adjudicates an API error after a successful commit. */
    Scan(&g_scan);
    if(g_scan.status.readErrorMask || g_scan.conflict || g_scan.unknown) result=PARAM_STORE_COMMIT_UNCERTAIN;
    else if(g_scan.status.version==4 && g_scan.status.sequence==seq && ParamRecord_Equal(&g_scan.latest,p))
        result=(g_scan.status.copies==3)?0:PARAM_STORE_DEGRADED_COMMITTED;
    else result=repairing?PARAM_STORE_NEEDS_REPAIR:PARAM_STORE_IO_ERROR;
    (void)writeResult;
done:
    if(FlashTxn_End(&g_ticket)) result=PARAM_STORE_COMMIT_UNCERTAIN;
    g_updateActive=0;
    return result;
}
int FpgaParamStore_Save(const FpgaStoredParams *p)
{
    FpgaStoredParams current; int result;
    if(ParamRecord_Validate(p)) return PARAM_STORE_INVALID;
    result=FpgaParamStore_BeginUpdate(&current);
    return result ? result : FpgaParamStore_CommitUpdate(p);
}
int FpgaParamStore_LoadDataTransferEnabled(uint8_t *enabled)
{
    FpgaStoredParams p;
    if(!enabled) return -1;
    *enabled=0;
    if(FpgaParamStore_Load(&p)) return -1;
    *enabled=p.dataTransferEnabled; return 0;
}
int FpgaParamStore_SaveDataTransferEnabled(uint8_t enabled)
{
    FpgaStoredParams p; int result;
    if(enabled>1) return PARAM_STORE_INVALID;
    result=FpgaParamStore_BeginUpdate(&p);
    if(result) return result;
    p.dataTransferEnabled=enabled;
    return FpgaParamStore_CommitUpdate(&p);
}
#if defined(FPGA_PROTOCOL_HOST_TEST)
void FpgaParamStore_TestErase(void) { FlashTxn_TestReset(); g_updateActive=0; memset(&g_status,0,sizeof(g_status)); }
void FpgaParamStore_TestCorrupt(void) { memset(FlashTxn_TestBytes(g_base[0]),0,256); }
void FpgaParamStore_TestReboot(void) { FlashTxn_TestReboot(); g_updateActive=0; memset(&g_status,0,sizeof(g_status)); }
#endif
