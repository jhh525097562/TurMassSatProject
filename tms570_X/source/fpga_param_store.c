#include "fpga_param_store.h"
#include "param_record.h"
#include "flash_txn.h"
#include <string.h>

#define SECTOR_SIZE 0x4000UL
#define NO_SLOT 0xFFFFFFFFUL
#define SCRATCH_BASE FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE
static const uint32_t g_base[2] = {
    FPGA_PARAM_STORE_BANK7_SECTOR2_BASE, FPGA_CALIB_STORE_BANK7_SECTOR3_BASE
};
typedef struct {
    ParamStoreStatus status;
    ParamSnapshot latest;
    uint32_t next[2];
    uint32_t scratchNext;
    uint8_t nonblank, scratchPresent, scratchValid, conflict, unknown;
} ScanResult;
static ScanResult g_scan;
static ParamStoreStatus g_status;
static FlashTicket g_ticket;
static uint8_t g_updateActive;
static uint8_t g_encoded[PARAM_RECORD_SIZE];
/* Static scratch keeps the main stack bounded; the ticket excludes reentry. */
static uint64_t g_seenSequence[191];
static uint32_t g_seenAddress[191];
#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_bootFlagSaveFailure, g_bootFlagReadbackOverride, g_bootFlagReadbackValue, g_eraseParamsFailure;
#endif

static uint32_t Read32(const uint8_t *p)
{ return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static int Blank(const uint8_t *p, uint32_t n)
{ uint32_t i; for (i = 0; i < n; ++i) if (p[i] != 255) return 0; return 1; }

static void AcceptRecord(ScanResult *s, const uint8_t *r, uint32_t address, unsigned side, uint32_t *seen)
{
    ParamSnapshot p;
    uint64_t seq;
    uint32_t h;
    uint8_t previous[PARAM_RECORD_SIZE];
    if (ParamRecord_Decode(r, &p, &seq)) {
        if (ParamRecord_IsCommitted(r)) s->unknown = 1;
        return;
    }
    for (h = 0; h < *seen; ++h) {
        if (g_seenSequence[h] == seq) {
            if (FlashTxn_Read(g_seenAddress[h], previous, sizeof(previous))) s->status.readErrorMask |= 7;
            else if (memcmp(previous, r, sizeof(previous))) s->conflict = 1;
        }
    }
    g_seenSequence[*seen] = seq; g_seenAddress[(*seen)++] = address;
    if (side == 2) s->scratchValid = 1;
    if (s->status.version != 4 || seq > s->status.sequence) {
        s->latest = p; s->status.sequence = seq; s->status.version = 4;
        s->status.copies = (side < 2) ? (uint8_t)(1U << side) : 0;
    } else if (seq == s->status.sequence && side < 2) s->status.copies |= (uint8_t)(1U << side);
}

/* Decode the three X legacy components independently. Only used when no V4
 * snapshot survives, so nested payload bytes cannot become legacy records. */
static void ScanLegacy(ScanResult *s)
{
    uint32_t kind, off, size, base, step, seq, best, magic;
    uint8_t r[64], dirty, found;
    ParamSnapshot candidate;
    ParamRecord_Defaults(&s->latest.params);
    for (kind = 0; kind < 3; ++kind) {
        base = (kind == 1) ? g_base[1] : g_base[0] + ((kind == 2) ? 0x3000 : 0);
        size = (kind == 1) ? 0x4000 : ((kind == 2) ? 0x1000 : 0x3000);
        step = (kind == 2) ? 16 : 64; best = 0; dirty = 0; found = 0;
        for (off = 0; off < size; off += step) {
            if (FlashTxn_Read(base + off, r, step)) { s->status.readErrorMask |= (kind == 1) ? 2 : 1; continue; }
            if (Blank(r, step)) continue;
            dirty = 1; magic = Read32(r);
            if ((magic == 0x46504750UL || magic == 0x43414C42UL) && (r[4] != 0 || r[5] != 3)) s->unknown = 1;
            candidate = s->latest;
            if (!ParamRecord_DecodeLegacy(r, kind, &candidate, &seq)) {
                if (found && seq == best && !ParamRecord_SnapshotEqual(&candidate, &s->latest)) s->conflict = 1;
                if (!found || seq >= best) { s->latest = candidate; best = seq; found = 1; }
            }
        }
        if (dirty && !found) s->nonblank |= 0x80;
        if (found) s->status.version = 3;
    }
}

static void Scan(ScanResult *s)
{
    uint32_t side, off, address, seen = 0;
    uint8_t r[PARAM_RECORD_SIZE];
    int blank;
    memset(s, 0, sizeof(*s));
    s->next[0] = s->next[1] = s->scratchNext = NO_SLOT;
    ParamRecord_Defaults(&s->latest.params);
    for (side = 0; side < 3; ++side) {
        for (off = (side == 2) ? 0x100 : 0; off < SECTOR_SIZE; off += PARAM_RECORD_SIZE) {
            address = ((side == 2) ? SCRATCH_BASE : g_base[side]) + off;
            if (FlashTxn_Read(address, r, sizeof(r))) { s->status.readErrorMask |= (uint8_t)(1U << side); continue; }
            if (Blank(r, sizeof(r))) {
                blank = FlashTxn_IsBlank(address, sizeof(r));
                if (blank == 1) {
                    if (side == 2) { if (s->scratchNext == NO_SLOT) s->scratchNext = off; }
                    else if (s->next[side] == NO_SLOT) s->next[side] = off;
                    continue;
                }
                if (blank < 0) s->status.readErrorMask |= (uint8_t)(1U << side);
            }
            if (side == 2) s->scratchPresent = 1;
            else s->nonblank |= (uint8_t)(1U << side);
            AcceptRecord(s, r, address, side, &seen);
        }
    }
    if (!s->status.version) ScanLegacy(s);
    if (s->conflict) s->status.state = PARAM_STORE_CONFLICT;
    else if (s->unknown) s->status.state = PARAM_STORE_UNKNOWN_FORMAT;
    else if (s->status.readErrorMask) s->status.state = PARAM_STORE_IO_ERROR;
    else if ((s->nonblank & 0x80) || (!s->status.version && s->nonblank)) s->status.state = PARAM_STORE_CORRUPT;
    else if (!s->status.version) s->status.state = PARAM_STORE_EMPTY;
    else if (s->status.version == 4 && s->status.copies != 3) s->status.state = PARAM_STORE_DEGRADED_COMMITTED;
    else s->status.state = PARAM_STORE_COMMITTED;
    s->status.resetCount = s->latest.resetCount;
    g_status = s->status;
}

static int Readable(const ScanResult *s)
{ return s->status.version && !s->conflict && !s->unknown && !(s->nonblank & 0x80); }
static int Writable(const ScanResult *s)
{ return !s->status.readErrorMask && !s->conflict && !s->unknown && s->status.state != PARAM_STORE_CORRUPT; }

static int ReadSnapshot(ParamSnapshot *p)
{
    FlashTicket ticket;
    ScanResult s;
    if (FlashTxn_Begin(FLASH_OWNER_PARAMS, &ticket)) return PARAM_STORE_BUSY;
    Scan(&s);
    if (FlashTxn_End(&ticket)) return PARAM_STORE_IO_ERROR;
    if (!Readable(&s)) return s.status.state ? (int)s.status.state : PARAM_STORE_CORRUPT;
    *p = s.latest;
    return 0;
}
int FpgaParamStore_Load(FpgaStoredParams *p)
{
    ParamSnapshot s;
    int result;
    if (!p) return PARAM_STORE_INVALID;
    result = ReadSnapshot(&s);
    if (result) return result;
    if (!s.hasParams) return PARAM_STORE_EMPTY;
    *p = s.params;
    return 0;
}
int FpgaParamStore_LoadCalibration(FpgaStoredParams *p)
{
    ParamSnapshot s;
    int result;
    if (!p) return PARAM_STORE_INVALID;
    result = ReadSnapshot(&s);
    if (result) return result;
    p->dcValidMask = s.params.dcValidMask;
    memcpy(p->dcI, s.params.dcI, sizeof(p->dcI)); memcpy(p->dcQ, s.params.dcQ, sizeof(p->dcQ));
    return 0;
}
void FpgaParamStore_GetStatus(ParamStoreStatus *s) { if (s) *s = g_status; }
int FpgaParamStore_ParamsAreCorrupt(void)
{
    ParamSnapshot s;
    (void)ReadSnapshot(&s);
    return g_status.state != PARAM_STORE_EMPTY && g_status.state != PARAM_STORE_COMMITTED;
}

/* A controller error after commit is adjudicated by decoding the readback. */
static int WriteRecord(uint32_t address, const ParamSnapshot *p, uint64_t sequence)
{
    uint32_t off;
    uint8_t verify[PARAM_RECORD_SIZE];
    uint64_t got;
    ParamSnapshot decoded;
    if (ParamRecord_Encode(p, sequence, g_encoded) || FlashTxn_IsBlank(address, PARAM_RECORD_SIZE) != 1) return PARAM_STORE_IO_ERROR;
    for (off = 0; off < 240; off += 16)
        if (FlashTxn_Program(&g_ticket, address + off, g_encoded + off, 16)) return PARAM_STORE_IO_ERROR;
    if (FlashTxn_Program(&g_ticket, address + 240, g_encoded + 240, 8)) return PARAM_STORE_IO_ERROR;
    if (FlashTxn_Read(address, verify, sizeof(verify)) || memcmp(verify, g_encoded, 248) || !Blank(verify + 248, 8)) return PARAM_STORE_IO_ERROR;
    (void)FlashTxn_Program(&g_ticket, address + 248, g_encoded + 248, 8);
    if (FlashTxn_Read(address, verify, sizeof(verify))) return PARAM_STORE_COMMIT_UNCERTAIN;
    if (ParamRecord_Decode(verify, &decoded, &got) || got != sequence || !ParamRecord_SnapshotEqual(&decoded, p)) return PARAM_STORE_IO_ERROR;
    return 0;
}
static int WriteSide(unsigned side, const ParamSnapshot *p, uint64_t sequence, int forceErase)
{
    uint32_t off = g_scan.next[side];
    if (forceErase || off == NO_SLOT) {
        if (FlashTxn_Erase(&g_ticket, g_base[side]) || FlashTxn_IsBlank(g_base[side], SECTOR_SIZE) != 1) return PARAM_STORE_IO_ERROR;
        off = 0;
    }
    return WriteRecord(g_base[side] + off, p, sequence);
}

/* Stage the entire merged legacy state in Sector1 before erasing either source.
 * Normal boot does not erase Sector1; boot requests are serialized below.
 * No changed value is admitted until both mirrors exist and scratch is clear. */
static int Migrate(void)
{
    ParamSnapshot original;
    uint64_t sequence;
    uint32_t side, off;
    uint8_t flag;
    int result;
    if (g_scan.status.version != 3 && !g_scan.scratchPresent) return 0;
    if (FlashTxn_Read(SCRATCH_BASE, &flag, 1) || flag != 255) return PARAM_STORE_BUSY;
    if (g_scan.status.version == 3) {
        off = g_scan.scratchNext;
        if (off == NO_SLOT) {
            /* Still legacy: both original components are intact. */
            if (FlashTxn_EraseScratch(&g_ticket)) return PARAM_STORE_IO_ERROR;
            off = 0x100;
        }
        original = g_scan.latest;
        result = WriteRecord(SCRATCH_BASE + off, &original, 1);
        if (result) return result;
        Scan(&g_scan);
    }
    if (!Writable(&g_scan) || !Readable(&g_scan)) return PARAM_STORE_IO_ERROR;
    original = g_scan.latest; sequence = g_scan.status.sequence;
    for (side = 0; side < 2; ++side) {
        if (!(g_scan.status.copies & (1U << side))) {
            /* Scratch or the other mirror remains untouched. */
            result = WriteSide(side, &original, sequence, 1);
            if (result) return result;
            Scan(&g_scan);
            if (!Writable(&g_scan)) return PARAM_STORE_COMMIT_UNCERTAIN;
        }
    }
    if (g_scan.status.copies != 3 || FlashTxn_EraseScratch(&g_ticket) ||
        FlashTxn_IsBlank(SCRATCH_BASE, SECTOR_SIZE) != 1) return PARAM_STORE_IO_ERROR;
    Scan(&g_scan);
    return 0;
}

static int Begin(void)
{
    int result;
    if (g_updateActive || FlashTxn_Begin(FLASH_OWNER_PARAMS, &g_ticket)) return PARAM_STORE_BUSY;
    g_updateActive = 1;
    Scan(&g_scan);
    result = Writable(&g_scan) ? Migrate() : (int)g_scan.status.state;
    if (result) FpgaParamStore_CancelUpdate();
    return result;
}
int FpgaParamStore_BeginUpdate(FpgaStoredParams *p)
{
    int result;
    if (!p) return PARAM_STORE_INVALID;
    result = Begin();
    if (!result) *p = g_scan.latest.params;
    return result;
}
void FpgaParamStore_CancelUpdate(void)
{
    if (g_updateActive) { (void)FlashTxn_End(&g_ticket); g_updateActive = 0; }
}
int FpgaParamStore_ResultHasSnapshot(int result)
{ return result == 0 || result == PARAM_STORE_DEGRADED_COMMITTED; }

static int Commit(const ParamSnapshot *p)
{
    uint64_t sequence;
    unsigned first, second;
    int result = PARAM_STORE_INVALID, writeResult;
    int repairing;
    if (!g_updateActive) return PARAM_STORE_BUSY;
    if (ParamRecord_Validate(&p->params)) goto done;
    repairing = (g_scan.status.version == 4 && g_scan.status.copies != 3);
    if (repairing) {
        if (!ParamRecord_SnapshotEqual(p, &g_scan.latest)) { result = PARAM_STORE_NEEDS_REPAIR; goto done; }
        sequence = g_scan.status.sequence; first = (g_scan.status.copies == 1) ? 1 : 0; second = 2;
    } else {
        if (g_scan.status.version == 4 && ParamRecord_SnapshotEqual(p, &g_scan.latest)) { result = 0; goto done; }
        if (g_scan.status.sequence == UINT64_MAX) { result = PARAM_STORE_SEQUENCE_EXHAUSTED; goto done; }
        sequence = g_scan.status.sequence + 1; first = 0; second = 1;
    }
    writeResult = WriteSide(first, p, sequence, 0);
    if (!writeResult && second < 2) writeResult = WriteSide(second, p, sequence, 0);
    if (FlashTxn_IsQuarantined()) { result = PARAM_STORE_COMMIT_UNCERTAIN; goto done; }
    Scan(&g_scan);
    if (!Writable(&g_scan)) result = PARAM_STORE_COMMIT_UNCERTAIN;
    else if (g_scan.status.version == 4 && g_scan.status.sequence == sequence && ParamRecord_SnapshotEqual(&g_scan.latest, p))
        result = (g_scan.status.copies == 3) ? 0 : PARAM_STORE_DEGRADED_COMMITTED;
    else result = repairing ? PARAM_STORE_NEEDS_REPAIR : PARAM_STORE_IO_ERROR;
    (void)writeResult;
done:
    if (FlashTxn_End(&g_ticket)) result = PARAM_STORE_COMMIT_UNCERTAIN;
    g_updateActive = 0;
    return result;
}
int FpgaParamStore_CommitUpdate(const FpgaStoredParams *p)
{
    ParamSnapshot candidate;
    if (!g_updateActive) return PARAM_STORE_BUSY;
    if (!p) { FpgaParamStore_CancelUpdate(); return PARAM_STORE_INVALID; }
    candidate = g_scan.latest; candidate.params = *p; candidate.hasParams = 1;
    return Commit(&candidate);
}
int FpgaParamStore_Save(const FpgaStoredParams *p)
{
    int result;
    if (ParamRecord_Validate(p)) return PARAM_STORE_INVALID;
    result = Begin();
    return result ? result : FpgaParamStore_CommitUpdate(p);
}
int FpgaParamStore_Repair(void)
{
    ParamSnapshot current;
    int result = Begin();
    if (result) return result;
    if (!g_scan.status.version) { FpgaParamStore_CancelUpdate(); return 0; }
    current = g_scan.latest;
    return Commit(&current);
}
int FpgaParamStore_SaveDc(uint8_t antenna, int16_t iDc, int16_t qDc)
{
    FpgaStoredParams p;
    int result;
    if (antenna >= 8) return PARAM_STORE_INVALID;
    result = FpgaParamStore_BeginUpdate(&p);
    if (result) return result;
    p.dcValidMask |= (uint8_t)(1U << antenna); p.dcI[antenna] = iDc; p.dcQ[antenna] = qDc;
    return FpgaParamStore_CommitUpdate(&p);
}
int FpgaParamStore_EraseParams(void)
{
    ParamSnapshot p;
    int result;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    if (g_eraseParamsFailure) return PARAM_STORE_IO_ERROR;
#endif
    result = Begin();
    if (result) return result;
    p = g_scan.latest; ParamRecord_Defaults(&p.params);
    p.params.dcValidMask = g_scan.latest.params.dcValidMask;
    memcpy(p.params.dcI, g_scan.latest.params.dcI, sizeof(p.params.dcI));
    memcpy(p.params.dcQ, g_scan.latest.params.dcQ, sizeof(p.params.dcQ));
    p.hasParams = 0;
    return Commit(&p);
}
int FpgaParamStore_LoadResetCount(uint32_t *count)
{
    ParamSnapshot p;
    int result;
    if (!count) return PARAM_STORE_INVALID;
    result = ReadSnapshot(&p);
    if (result == PARAM_STORE_EMPTY) { *count = 0; return 0; }
    if (!result) *count = p.resetCount;
    return result;
}
int FpgaParamStore_SaveResetCount(uint32_t count)
{
    ParamSnapshot p;
    int result = Begin();
    if (result) return result;
    p = g_scan.latest;
    if (count < p.resetCount) { FpgaParamStore_CancelUpdate(); return PARAM_STORE_INVALID; }
    p.resetCount = count;
    return Commit(&p);
}
int FpgaParamStore_LoadBootFlag(uint8_t *flag)
{
    if (!flag) return PARAM_STORE_INVALID;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    if (g_bootFlagReadbackOverride) { *flag = g_bootFlagReadbackValue; return 0; }
#endif
    return FlashTxn_Read(SCRATCH_BASE, flag, 1);
}
int FpgaParamStore_SaveBootFlag(uint8_t flag)
{
    FlashTicket ticket;
    uint8_t data[8], readback;
    int result;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    if (g_bootFlagSaveFailure) return PARAM_STORE_IO_ERROR;
#endif
    if (flag != 1 && flag != 2 && flag != 255) return PARAM_STORE_INVALID;
    /* A boot request must never erase the sole migration snapshot. */
    result = FpgaParamStore_Repair();
    if (result) return result;
    if (FlashTxn_Begin(FLASH_OWNER_REQUEST, &ticket)) return PARAM_STORE_BUSY;
    result = FlashTxn_Read(SCRATCH_BASE, &readback, 1);
    if (!result && readback != flag) {
        result = FlashTxn_Erase(&ticket, SCRATCH_BASE);
        if (!result && flag != 255) {
            memset(data, 255, sizeof(data)); data[0] = flag;
            result = FlashTxn_Program(&ticket, SCRATCH_BASE, data, sizeof(data));
        }
        if (!result && (FlashTxn_Read(SCRATCH_BASE, &readback, 1) || readback != flag)) result = PARAM_STORE_IO_ERROR;
    }
    if (FlashTxn_End(&ticket)) result = PARAM_STORE_COMMIT_UNCERTAIN;
    return result;
}

#if defined(FPGA_PROTOCOL_HOST_TEST)
void FpgaParamStore_TestErase(void)
{
    FlashTxn_TestReset(); g_updateActive = 0; memset(&g_status, 0, sizeof(g_status));
    g_bootFlagSaveFailure = g_bootFlagReadbackOverride = g_eraseParamsFailure = 0; g_bootFlagReadbackValue = 255;
}
void FpgaParamStore_TestReboot(void) { FlashTxn_TestReboot(); g_updateActive = 0; memset(&g_status, 0, sizeof(g_status)); }
uint32_t FpgaParamStore_TestGetParamSequence(void) { ParamSnapshot p; (void)ReadSnapshot(&p); return (uint32_t)g_status.sequence; }
uint32_t FpgaParamStore_TestGetCalibrationSequence(void) { return FpgaParamStore_TestGetParamSequence(); }
void FpgaParamStore_TestCorrupt(void) { memset(FlashTxn_TestBytes(g_base[0]), 0, PARAM_RECORD_SIZE); }
void FpgaParamStore_TestSetBootFlagSaveFailure(uint8_t enabled) { g_bootFlagSaveFailure = enabled; }
void FpgaParamStore_TestSetBootFlagReadback(uint8_t enabled, uint8_t value) { g_bootFlagReadbackOverride = enabled; g_bootFlagReadbackValue = value; }
void FpgaParamStore_TestSetEraseParamsFailure(uint8_t enabled) { g_eraseParamsFailure = enabled; }
#endif
