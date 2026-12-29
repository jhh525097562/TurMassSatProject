#ifndef FPGA_PARAM_STORE_H
#define FPGA_PARAM_STORE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define FPGA_BOOT_METADATA_BANK7_SECTOR0_BASE 0xF0200000UL
#define FPGA_BOOT_METADATA_BANK7_SECTOR0_SIZE 0x00004000UL
#define FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE 0xF0204000UL
#define FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_SIZE 0x00004000UL
#define FPGA_PARAM_STORE_BANK7_SECTOR2_BASE 0xF0208000UL
#define FPGA_PARAM_STORE_BANK7_SECTOR2_SIZE 0x00004000UL
#define FPGA_CALIB_STORE_BANK7_SECTOR3_BASE 0xF020C000UL
#define FPGA_CALIB_STORE_BANK7_SECTOR3_SIZE 0x00004000UL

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
    } FpgaStoredParams;

    typedef enum {
        PARAM_STORE_COMMITTED = 0,
        PARAM_STORE_DEGRADED_COMMITTED = -2, PARAM_STORE_NEEDS_REPAIR = -3,
        PARAM_STORE_INVALID = -4, PARAM_STORE_BUSY = -5, PARAM_STORE_IO_ERROR = -6,
        PARAM_STORE_CONFLICT = -7, PARAM_STORE_UNKNOWN_FORMAT = -8,
        PARAM_STORE_CORRUPT = -9, PARAM_STORE_EMPTY = -10,
        PARAM_STORE_COMMIT_UNCERTAIN = -11, PARAM_STORE_SEQUENCE_EXHAUSTED = -12
    } ParamStoreResult;
    typedef struct {
        uint64_t sequence;
        uint32_t resetCount;
        uint16_t version;
        uint8_t copies; /* bit0=A, bit1=B; scratch is never counted as a mirror */
        uint8_t readErrorMask;
        ParamStoreResult state;
    } ParamStoreStatus;

    /* Single main-loop writer. Begin retains ownership through commit/cancel. */
    int FpgaParamStore_BeginUpdate(FpgaStoredParams *params);
    int FpgaParamStore_CommitUpdate(const FpgaStoredParams *params);
    void FpgaParamStore_CancelUpdate(void);
    void FpgaParamStore_GetStatus(ParamStoreStatus *status);
    int FpgaParamStore_ResultHasSnapshot(int result);
    int FpgaParamStore_Repair(void);
    int FpgaParamStore_SaveDc(uint8_t antenna, int16_t iDc, int16_t qDc);

    int FpgaParamStore_Load(FpgaStoredParams *params);
    int FpgaParamStore_LoadCalibration(FpgaStoredParams *params);
    int FpgaParamStore_Save(const FpgaStoredParams *params);
    int FpgaParamStore_EraseParams(void);
    int FpgaParamStore_ParamsAreCorrupt(void);
    int FpgaParamStore_LoadBootFlag(uint8_t *flag);
    int FpgaParamStore_SaveBootFlag(uint8_t flag);
    int FpgaParamStore_LoadResetCount(uint32_t *count);
    int FpgaParamStore_SaveResetCount(uint32_t count);

#if defined(FPGA_PROTOCOL_HOST_TEST)
    void FpgaParamStore_TestErase(void);
    void FpgaParamStore_TestReboot(void);
    uint32_t FpgaParamStore_TestGetParamSequence(void);
    uint32_t FpgaParamStore_TestGetCalibrationSequence(void);
    void FpgaParamStore_TestCorrupt(void);
    void FpgaParamStore_TestSetBootFlagSaveFailure(uint8_t enabled);
    void FpgaParamStore_TestSetBootFlagReadback(uint8_t enabled, uint8_t value);
    void FpgaParamStore_TestSetEraseParamsFailure(uint8_t enabled);
#endif

#ifdef __cplusplus
}
#endif

#endif /* FPGA_PARAM_STORE_H */
