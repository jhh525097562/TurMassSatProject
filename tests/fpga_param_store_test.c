#include "fpga_param_store.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        (void)fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    FpgaStoredParams params;
    FpgaStoredParams loaded;
    uint32_t expectedSequence = 1U;

    (void)memset(&params, 0, sizeof(params));
    params.workMode = 1U;
    params.rateMode = 2U;
    params.slotConfig = 3U;
    params.txPower = 4U;
    params.centerFreqHz = 473200000U;
    params.rfMask = 5U;
    FpgaParamStore_TestErase();

    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == expectedSequence);
    CHECK(FpgaParamStore_TestGetCalibrationSequence() == 1U);
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == expectedSequence);
    CHECK(FpgaParamStore_TestGetCalibrationSequence() == 1U);

    params.workMode++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);
    params.rateMode++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);
    params.slotConfig++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);
    params.txPower++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);
    params.centerFreqHz++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);
    params.rfMask++;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == ++expectedSequence);

    params.dcValidMask = 1U;
    params.dcI[0] = 16;
    params.dcQ[0] = -16;
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == expectedSequence);
    CHECK(FpgaParamStore_TestGetCalibrationSequence() == 2U);
    CHECK(FpgaParamStore_Save(&params) == 0);
    CHECK(FpgaParamStore_TestGetParamSequence() == expectedSequence);
    CHECK(FpgaParamStore_TestGetCalibrationSequence() == 2U);

    CHECK(FpgaParamStore_Load(&loaded) == 0);
    CHECK(loaded.workMode == params.workMode);
    CHECK(loaded.rateMode == params.rateMode);
    CHECK(loaded.slotConfig == params.slotConfig);
    CHECK(loaded.txPower == params.txPower);
    CHECK(loaded.centerFreqHz == params.centerFreqHz);
    CHECK(loaded.rfMask == params.rfMask);
    CHECK(loaded.dcValidMask == params.dcValidMask);
    CHECK(loaded.dcI[0] == params.dcI[0]);
    CHECK(loaded.dcQ[0] == params.dcQ[0]);

    (void)puts("fpga_param_store_test PASS");
    return 0;
}
