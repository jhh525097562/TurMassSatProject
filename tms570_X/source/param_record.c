#include "param_record.h"
#include "fpga_protocol.h"
#include <string.h>

static uint16_t R16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static uint32_t R32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static void W16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void W32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

uint32_t ParamRecord_Crc32(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL, i;
    uint8_t bit;
    for (i = 0; i < length; ++i) {
        crc ^= data[i];
        for (bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0U);
    }
    return ~crc;
}

void ParamRecord_Defaults(FpgaStoredParams *p)
{
    memset(p, 0, sizeof(*p));
    p->workMode = DEFAULT_WORK_MODE; p->rateMode = DEFAULT_RATE_MODE;
    p->slotConfig = DEFAULT_SLOT_CONFIG; p->txPower = DEFAULT_TX_POWER;
    p->centerFreqHz = DEFAULT_FREQ; p->rfMask = DEFAULT_RF_MASK;
}

int ParamRecord_Validate(const FpgaStoredParams *p)
{
    if (!p || p->workMode > 7 || !p->centerFreqHz) return -1;
    /* X stores both FPGA protocol rates (0..2) and AT TK8710 rates. */
    return (p->rateMode <= 2 || (p->rateMode >= 5 && p->rateMode <= 11) || p->rateMode == 18) ? 0 : -1;
}

static void EncodeParams(const FpgaStoredParams *p, uint8_t *d)
{
    unsigned i;
    d[0] = p->workMode; d[1] = p->rateMode; d[2] = p->slotConfig; d[3] = p->txPower;
    W32(d + 4, p->centerFreqHz); d[8] = p->rfMask; d[9] = p->dcValidMask;
    for (i = 0; i < 8; ++i) { W16(d + 10 + i * 2, (uint16_t)p->dcI[i]); W16(d + 26 + i * 2, (uint16_t)p->dcQ[i]); }
}

static void DecodeParams(const uint8_t *d, FpgaStoredParams *p)
{
    unsigned i;
    memset(p, 0, sizeof(*p));
    p->workMode = d[0]; p->rateMode = d[1]; p->slotConfig = d[2]; p->txPower = d[3];
    p->centerFreqHz = R32(d + 4); p->rfMask = d[8]; p->dcValidMask = d[9];
    for (i = 0; i < 8; ++i) { p->dcI[i] = (int16_t)R16(d + 10 + i * 2); p->dcQ[i] = (int16_t)R16(d + 26 + i * 2); }
}

int ParamRecord_Equal(const FpgaStoredParams *a, const FpgaStoredParams *b)
{
    uint8_t x[42], y[42];
    EncodeParams(a, x); EncodeParams(b, y);
    return memcmp(x, y, sizeof(x)) == 0;
}

int ParamRecord_SnapshotEqual(const ParamSnapshot *a, const ParamSnapshot *b)
{
    return a->resetCount == b->resetCount && a->hasParams == b->hasParams && ParamRecord_Equal(&a->params, &b->params);
}

int ParamRecord_Encode(const ParamSnapshot *p, uint64_t sequence, uint8_t *r)
{
    uint32_t crc;
    if (!r || !p || !sequence || p->hasParams > 1 || ParamRecord_Validate(&p->params)) return -1;
    memset(r, 0, PARAM_RECORD_SIZE);
    W32(r, PARAM_RECORD_MAGIC); W16(r + 4, 4); W16(r + 6, 32);
    W16(r + 8, 256); W16(r + 10, 47); W16(r + 12, 1);
    W32(r + 16, (uint32_t)(sequence >> 32)); W32(r + 20, (uint32_t)sequence);
    EncodeParams(&p->params, r + 32); W32(r + 74, p->resetCount); r[78] = p->hasParams;
    crc = ParamRecord_Crc32(r, 240); W32(r + 240, crc); W32(r + 244, ~crc);
    W32(r + 248, PARAM_COMMIT_MAGIC); W32(r + 252, ~PARAM_COMMIT_MAGIC);
    return 0;
}

int ParamRecord_IsCommitted(const uint8_t *r)
{
    return R32(r + 248) == PARAM_COMMIT_MAGIC && R32(r + 252) == (uint32_t)~PARAM_COMMIT_MAGIC &&
           R32(r + 240) == ParamRecord_Crc32(r, 240) && R32(r + 244) == ~R32(r + 240);
}

int ParamRecord_Decode(const uint8_t *r, ParamSnapshot *p, uint64_t *sequence)
{
    unsigned i;
    if (!r || !p || !sequence || !ParamRecord_IsCommitted(r) || R32(r) != PARAM_RECORD_MAGIC ||
        R16(r + 4) != 4 || R16(r + 6) != 32 || R16(r + 8) != 256 || R16(r + 10) != 47 ||
        R16(r + 12) != 1 || R16(r + 14) || r[78] > 1) return -1;
    for (i = 24; i < 32; ++i) if (r[i]) return -1;
    for (i = 79; i < 240; ++i) if (r[i]) return -1;
    *sequence = ((uint64_t)R32(r + 16) << 32) | R32(r + 20);
    DecodeParams(r + 32, &p->params); p->resetCount = R32(r + 74); p->hasParams = r[78];
    return *sequence ? ParamRecord_Validate(&p->params) : -1;
}

int ParamRecord_DecodeLegacy(const uint8_t *r, uint32_t kind, ParamSnapshot *p, uint32_t *sequence)
{
    uint32_t i, sum = 0, len = (kind == 0) ? 60 : ((kind == 1) ? 64 : 16);
    static const uint32_t magic[3] = {0x46504750UL, 0x43414C42UL, 0x52534554UL};
    if (kind > 2 || R32(r) != magic[kind]) return -1;
    for (i = 0; i < len - 4; ++i) sum = sum * 31 + r[i];
    if (R32(r + len - 4) != ~sum) return -1;
    *sequence = R32(r + ((kind == 2) ? 4 : 8));
    if (!*sequence) return -1;
    if (kind == 2) { p->resetCount = R32(r + 8); return 0; }
    if (R16(r + 4) != 3 || R16(r + 6) != ((kind == 0) ? 44 : 36)) return -1;
    if (kind == 0) {
        p->params.workMode = r[12]; p->params.rateMode = r[13];
        p->params.slotConfig = r[14]; p->params.txPower = r[15];
        p->params.centerFreqHz = R32(r + 16); p->params.rfMask = r[20]; p->hasParams = 1;
        return ParamRecord_Validate(&p->params);
    }
    p->params.dcValidMask = r[12];
    for (i = 0; i < 8; ++i) { p->params.dcI[i] = (int16_t)R16(r + 16 + i * 2); p->params.dcQ[i] = (int16_t)R16(r + 32 + i * 2); }
    return 0;
}
