#ifndef FPGA_PARAM_STORE_H
#define FPGA_PARAM_STORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FPGA_PARAM_STORE_BANK7_SECTOR2_BASE 0xF0208000UL
#define FPGA_PARAM_STORE_BANK7_SECTOR2_SIZE 0x00004000UL
#define FPGA_PARAM_STORE_FORMAT_VERSION 4U
#define FPGA_PARAM_STORE_BANK7_SECTOR3_BASE 0xF020C000UL

    typedef struct
    {
        uint8_t workMode;
        uint8_t rateMode;
        uint8_t slotConfig;
        uint8_t txPower;
        uint32_t centerFreqHz;
        uint8_t rfMask;
        uint8_t dcValidMask;
        int16_t dcI[8U];
        int16_t dcQ[8U];
        uint8_t dataTransferEnabled;
        uint8_t rateCount;
        uint16_t slotByteLen[4U];
        uint32_t slotDaM[4U];
        uint8_t rxGain;
        uint8_t antennaMask;
        uint8_t bcnBits;
        uint8_t txBcnAntennaMask;
        uint32_t mdAgc;
        uint32_t maxFrameCount;
        uint32_t sweepStartFreqHz;
        uint32_t sweepEndFreqHz;
        uint8_t sweepMode;
        uint32_t toneFreq;
        uint8_t toneGain;
        uint8_t acmCalibCount;
        uint8_t acmSnrThreshold;
        uint8_t plCrcEnable;
        uint8_t localSync;
        uint32_t rxDelay;
    } FpgaStoredParams;

    typedef enum {
        PARAM_STORE_COMMITTED=0, PARAM_STORE_UNCHANGED=1,
        PARAM_STORE_DEGRADED_COMMITTED=-2, PARAM_STORE_NEEDS_REPAIR=-3,
        PARAM_STORE_INVALID=-4, PARAM_STORE_BUSY=-5, PARAM_STORE_IO_ERROR=-6,
        PARAM_STORE_CONFLICT=-7, PARAM_STORE_UNKNOWN_FORMAT=-8,
        PARAM_STORE_CORRUPT=-9, PARAM_STORE_EMPTY=-10,
        PARAM_STORE_COMMIT_UNCERTAIN=-11, PARAM_STORE_SEQUENCE_EXHAUSTED=-12
    } ParamStoreResult;
    typedef struct {
        uint64_t sequence;
        uint16_t version;
        uint8_t copies;
        uint8_t readErrorMask;
        ParamStoreResult state;
    } ParamStoreStatus;
    int FpgaParamStore_Load(FpgaStoredParams *params);
    int FpgaParamStore_LoadWithVersion(FpgaStoredParams *params, uint16_t *version);
    int FpgaParamStore_Save(const FpgaStoredParams *params);
    int FpgaParamStore_LoadDataTransferEnabled(uint8_t *enabled);
    int FpgaParamStore_SaveDataTransferEnabled(uint8_t enabled);
    int FpgaParamStore_ParamsAreCorrupt(void);
    void FpgaParamStore_GetStatus(ParamStoreStatus *status);
    /* Begin/commit retain the Flash owner across read-modify-write and mode start. */
    int FpgaParamStore_BeginUpdate(FpgaStoredParams *params);
    int FpgaParamStore_CommitUpdate(const FpgaStoredParams *params);
    void FpgaParamStore_CancelUpdate(void);
    int FpgaParamStore_ResultHasSnapshot(int result);
#if defined(FPGA_PROTOCOL_HOST_TEST)
    void FpgaParamStore_TestErase(void);
    void FpgaParamStore_TestCorrupt(void);
    void FpgaParamStore_TestReboot(void);
#endif
#ifdef __cplusplus
}
#endif
#endif
