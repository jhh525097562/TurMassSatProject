#include "param_record.h"
#include <string.h>

static uint16_t R16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0]<<8)|p[1]); }
static uint32_t R32(const uint8_t *p) { return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }
static void W16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8); p[1]=(uint8_t)v; }
static void W32(uint8_t *p,uint32_t v) { p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v; }
uint32_t ParamRecord_Crc32(const uint8_t *data,uint32_t length)
{
    uint32_t crc=0xFFFFFFFFUL,i; uint8_t b;
    for(i=0;i<length;i++) { crc^=data[i]; for(b=0;b<8;b++) crc=(crc>>1)^((crc&1U)?0xEDB88320UL:0U); }
    return ~crc;
}
void ParamRecord_Defaults(FpgaStoredParams *p)
{
    memset(p,0,sizeof(*p));
    p->workMode=3; p->rateMode=6; p->txPower=46; p->centerFreqHz=506500000;
    p->rfMask=255; p->rateCount=1; p->slotByteLen[2]=52; p->slotByteLen[3]=52;
    p->rxGain=126; p->antennaMask=255; p->txBcnAntennaMask=255;
    p->mdAgc=1024; p->maxFrameCount=1; p->toneFreq=335544; p->toneGain=64;
    p->acmCalibCount=1; p->acmSnrThreshold=28;
}
int ParamRecord_Validate(const FpgaStoredParams *p)
{
    uint32_t i,block;
    if(!p || p->workMode>7 || !p->centerFreqHz || p->rateCount!=1 ||
       p->dataTransferEnabled>1 || p->bcnBits>31 || !p->maxFrameCount || p->maxFrameCount>64 ||
       p->sweepMode>3 || p->plCrcEnable>1 || p->localSync>1) return -1;
    if(!((p->rateMode>=5 && p->rateMode<=11) || p->rateMode==18)) return -1;
    block=(p->rateMode==18)?40:26;
    for(i=0;i<4;i++) if(p->slotByteLen[i]>1023 || (i && p->slotByteLen[i]>16*block)) return -1;
    if((!p->sweepStartFreqHz)!=(!p->sweepEndFreqHz) ||
       (p->sweepStartFreqHz && p->sweepEndFreqHz<p->sweepStartFreqHz)) return -1;
    if(p->sweepStartFreqHz && ((p->sweepEndFreqHz-p->sweepStartFreqHz)/(62500UL<<p->sweepMode))>=1024) return -1;
    return 0;
}

/* Fixed schema offsets; never persist compiler padding. */
static void EncodePayload(const FpgaStoredParams *p,uint8_t *d)
{
    d[0]=p->workMode;
    d[1]=p->rateMode;
    d[2]=p->slotConfig;
    d[3]=p->txPower;
    W32(d+4,(uint32_t)p->centerFreqHz);
    d[8]=p->rfMask;
    d[9]=p->dcValidMask;
    W16(d+10,(uint16_t)p->dcI[0]);
    W16(d+12,(uint16_t)p->dcI[1]);
    W16(d+14,(uint16_t)p->dcI[2]);
    W16(d+16,(uint16_t)p->dcI[3]);
    W16(d+18,(uint16_t)p->dcI[4]);
    W16(d+20,(uint16_t)p->dcI[5]);
    W16(d+22,(uint16_t)p->dcI[6]);
    W16(d+24,(uint16_t)p->dcI[7]);
    W16(d+26,(uint16_t)p->dcQ[0]);
    W16(d+28,(uint16_t)p->dcQ[1]);
    W16(d+30,(uint16_t)p->dcQ[2]);
    W16(d+32,(uint16_t)p->dcQ[3]);
    W16(d+34,(uint16_t)p->dcQ[4]);
    W16(d+36,(uint16_t)p->dcQ[5]);
    W16(d+38,(uint16_t)p->dcQ[6]);
    W16(d+40,(uint16_t)p->dcQ[7]);
    d[42]=p->dataTransferEnabled;
    d[43]=p->rateCount;
    W16(d+44,(uint16_t)p->slotByteLen[0]);
    W16(d+46,(uint16_t)p->slotByteLen[1]);
    W16(d+48,(uint16_t)p->slotByteLen[2]);
    W16(d+50,(uint16_t)p->slotByteLen[3]);
    W32(d+52,(uint32_t)p->slotDaM[0]);
    W32(d+56,(uint32_t)p->slotDaM[1]);
    W32(d+60,(uint32_t)p->slotDaM[2]);
    W32(d+64,(uint32_t)p->slotDaM[3]);
    d[68]=p->rxGain;
    d[69]=p->antennaMask;
    d[70]=p->bcnBits;
    d[71]=p->txBcnAntennaMask;
    W32(d+72,(uint32_t)p->mdAgc);
    W32(d+76,(uint32_t)p->maxFrameCount);
    W32(d+80,(uint32_t)p->sweepStartFreqHz);
    W32(d+84,(uint32_t)p->sweepEndFreqHz);
    d[88]=p->sweepMode;
    W32(d+89,(uint32_t)p->toneFreq);
    d[93]=p->toneGain;
    d[94]=p->acmCalibCount;
    d[95]=p->acmSnrThreshold;
    d[96]=p->plCrcEnable;
    d[97]=p->localSync;
    W32(d+98,(uint32_t)p->rxDelay);
}
static void DecodePayload(const uint8_t *d,FpgaStoredParams *p)
{
    memset(p,0,sizeof(*p));
    p->workMode=d[0];
    p->rateMode=d[1];
    p->slotConfig=d[2];
    p->txPower=d[3];
    p->centerFreqHz=R32(d+4);
    p->rfMask=d[8];
    p->dcValidMask=d[9];
    p->dcI[0]=(int16_t)R16(d+10);
    p->dcI[1]=(int16_t)R16(d+12);
    p->dcI[2]=(int16_t)R16(d+14);
    p->dcI[3]=(int16_t)R16(d+16);
    p->dcI[4]=(int16_t)R16(d+18);
    p->dcI[5]=(int16_t)R16(d+20);
    p->dcI[6]=(int16_t)R16(d+22);
    p->dcI[7]=(int16_t)R16(d+24);
    p->dcQ[0]=(int16_t)R16(d+26);
    p->dcQ[1]=(int16_t)R16(d+28);
    p->dcQ[2]=(int16_t)R16(d+30);
    p->dcQ[3]=(int16_t)R16(d+32);
    p->dcQ[4]=(int16_t)R16(d+34);
    p->dcQ[5]=(int16_t)R16(d+36);
    p->dcQ[6]=(int16_t)R16(d+38);
    p->dcQ[7]=(int16_t)R16(d+40);
    p->dataTransferEnabled=d[42];
    p->rateCount=d[43];
    p->slotByteLen[0]=R16(d+44);
    p->slotByteLen[1]=R16(d+46);
    p->slotByteLen[2]=R16(d+48);
    p->slotByteLen[3]=R16(d+50);
    p->slotDaM[0]=R32(d+52);
    p->slotDaM[1]=R32(d+56);
    p->slotDaM[2]=R32(d+60);
    p->slotDaM[3]=R32(d+64);
    p->rxGain=d[68];
    p->antennaMask=d[69];
    p->bcnBits=d[70];
    p->txBcnAntennaMask=d[71];
    p->mdAgc=R32(d+72);
    p->maxFrameCount=R32(d+76);
    p->sweepStartFreqHz=R32(d+80);
    p->sweepEndFreqHz=R32(d+84);
    p->sweepMode=d[88];
    p->toneFreq=R32(d+89);
    p->toneGain=d[93];
    p->acmCalibCount=d[94];
    p->acmSnrThreshold=d[95];
    p->plCrcEnable=d[96];
    p->localSync=d[97];
    p->rxDelay=R32(d+98);
}
int ParamRecord_Equal(const FpgaStoredParams *a,const FpgaStoredParams *b)
{
    uint8_t x[102],y[102]; EncodePayload(a,x); EncodePayload(b,y); return memcmp(x,y,sizeof(x))==0;
}
int ParamRecord_Encode(const FpgaStoredParams *p,uint64_t sequence,uint8_t *r)
{
    uint32_t crc;
    if(!r || !sequence || ParamRecord_Validate(p)) return -1;
    memset(r,0,256); W32(r,PARAM_RECORD_MAGIC); W16(r+4,4); W16(r+6,32);
    W16(r+8,256); W16(r+10,102); W16(r+12,1);
    W32(r+16,(uint32_t)(sequence>>32)); W32(r+20,(uint32_t)sequence);
    EncodePayload(p,r+32); crc=ParamRecord_Crc32(r,240);
    W32(r+240,crc); W32(r+244,~crc); W32(r+248,PARAM_COMMIT_MAGIC); W32(r+252,~PARAM_COMMIT_MAGIC);
    return 0;
}
int ParamRecord_Decode(const uint8_t *r,FpgaStoredParams *p,uint64_t *sequence)
{
    uint32_t crc,i;
    if(!r || !p || !sequence || R32(r)!=PARAM_RECORD_MAGIC || R16(r+4)!=4 ||
       R16(r+6)!=32 || R16(r+8)!=256 || R16(r+10)!=102 || R16(r+12)!=1 || R16(r+14)!=0 ||
       R32(r+248)!=PARAM_COMMIT_MAGIC || R32(r+252)!=(uint32_t)~PARAM_COMMIT_MAGIC) return -1;
    for(i=24;i<32;i++) if(r[i]) return -1;
    for(i=134;i<240;i++) if(r[i]) return -1;
    crc=ParamRecord_Crc32(r,240);
    if(R32(r+240)!=crc || R32(r+244)!=~crc) return -1;
    *sequence=((uint64_t)R32(r+16)<<32)|R32(r+20);
    DecodePayload(r+32,p);
    return *sequence ? ParamRecord_Validate(p) : -1;
}
int ParamRecord_DecodeLegacy(const uint8_t *r,uint32_t available,FpgaStoredParams *p,uint32_t *sequence)
{
    uint32_t len,i,sum=0; uint16_t version; uint8_t payload[102];
    if(available<32 || R32(r)!=0x46504750UL) return 0;
    version=R16(r+4); len=(version==1)?32:((version==2)?64:((version==3)?128:0));
    if(!len || len>available || R16(r+6)!=((version==1)?12:((version==2)?44:108))) return 0;
    for(i=0;i<len-4;i++) sum=sum*31+r[i];
    if(R32(r+len-4)!=~sum || !R32(r+8)) return 0;
    ParamRecord_Defaults(p);
    if(version==3) {
        memcpy(payload,r+12,89); memcpy(payload+89,r+104,9); memcpy(payload+98,r+116,4);
        DecodePayload(payload,p);
        if(p->rateMode<=2) p->rateMode+=6;
    } else {
        if(r[12]<=7) p->workMode=r[12];
        if(version==2) {
            p->dcValidMask=r[21]; p->dataTransferEnabled=(r[22]==1)?1:0;
            for(i=0;i<8;i++) { p->dcI[i]=(int16_t)R16(r+24+2*i); p->dcQ[i]=(int16_t)R16(r+40+2*i); }
        }
    }
    if(ParamRecord_Validate(p)) return 0;
    *sequence=R32(r+8); return version;
}
