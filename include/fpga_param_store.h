#ifndef FPGA_PARAM_STORE_H
#define FPGA_PARAM_STORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FPGA_PARAM_STORE_BANK7_SECTOR2_BASE 0xF0208000UL
#define FPGA_PARAM_STORE_BANK7_SECTOR2_SIZE 0x00004000UL
#define FPGA_PARAM_STORE_FORMAT_VERSION 3U

#define FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE 0xF0204000UL
#define FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_SIZE 0x00004000UL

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

    int FpgaParamStore_Load(FpgaStoredParams *params);
    int FpgaParamStore_LoadWithVersion(FpgaStoredParams *params,
                                       uint16_t *version);
    int FpgaParamStore_Save(const FpgaStoredParams *params);
    int FpgaParamStore_LoadDataTransferEnabled(uint8_t *enabled);
    int FpgaParamStore_SaveDataTransferEnabled(uint8_t enabled);
    int FpgaParamStore_EraseParams(void);
    int FpgaParamStore_ParamsAreCorrupt(void);
    int FpgaParamStore_LoadBootFlag(uint8_t *flag);
    int FpgaParamStore_SaveBootFlag(uint8_t flag);
    int FpgaParamStore_LoadResetCount(uint32_t *count);
    int FpgaParamStore_SaveResetCount(uint32_t count);

#if defined(FPGA_PROTOCOL_HOST_TEST)
    void FpgaParamStore_TestErase(void);
    void FpgaParamStore_TestCorrupt(void);
    void FpgaParamStore_TestSetBootFlagSaveFailure(uint8_t enabled);
    void FpgaParamStore_TestSetBootFlagReadback(uint8_t enabled, uint8_t value);
    void FpgaParamStore_TestSetEraseParamsFailure(uint8_t enabled);
    void FpgaParamStore_TestSeedVersion2(const FpgaStoredParams *params,
                                         uint32_t sequence);
#endif

#ifdef __cplusplus
}
#endif

#endif /* FPGA_PARAM_STORE_H */
