#include "param_record.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { printf("FAIL line=%d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    FpgaStoredParams p, q;
    uint8_t r[256], copy[256];
    uint64_t seq;
    unsigned i;
    CHECK(ParamRecord_Crc32((const uint8_t *)"123456789", 9) == 0xCBF43926UL);
    CHECK(ParamRecord_Crc32((const uint8_t *)"", 0) == 0);
    ParamRecord_Defaults(&p);
    CHECK(ParamRecord_Validate(&p) == 0);
    p.dcValidMask=255; p.dcI[0]=-123; p.dcQ[7]=1234;
    p.slotDaM[1]=0x11223344; p.toneFreq=0x12345678; p.rxDelay=0x87654321;
    CHECK(ParamRecord_Encode(&p, 0x0102030405060708ULL, r) == 0);
    CHECK(memcmp(r, "MYP4", 4) == 0 && r[16]==1 && r[23]==8);
    CHECK(r[32+89]==0x12 && r[32+98]==0x87);
    CHECK(ParamRecord_Decode(r, &q, &seq) == 0);
    CHECK(seq == 0x0102030405060708ULL && ParamRecord_Equal(&p, &q));
    for(i=0;i<256;i++) {
        memcpy(copy,r,256); copy[i]^=1;
        CHECK(ParamRecord_Decode(copy,&q,&seq) != 0);
    }
    p.rateCount=2; CHECK(ParamRecord_Validate(&p)!=0); p.rateCount=1;
    p.centerFreqHz=0; CHECK(ParamRecord_Validate(&p)!=0); p.centerFreqHz=473200000;
    p.workMode=8; CHECK(ParamRecord_Validate(&p)!=0); p.workMode=3;
    p.slotByteLen[1]=417; CHECK(ParamRecord_Validate(&p)!=0); p.slotByteLen[1]=416;
    p.localSync=2; CHECK(ParamRecord_Validate(&p)!=0); p.localSync=0;
    CHECK(ParamRecord_Encode(&p,0,r)!=0);
    puts("PARAM_RECORD_PASS crc,all-byte-corruption,encoding,semantic-boundaries");
    return 0;
}
