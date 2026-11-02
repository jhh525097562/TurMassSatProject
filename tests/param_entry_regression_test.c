/* PC-only review probe. Reuse X's actual snapshot/save functions. */
#include "../source/fpga_protocol.c"

int main(void)
{
    FpgaStoredParams initial = {0}, atUpdate, loaded;
    initial.workMode = 3;
    initial.rateMode = 0;
    initial.centerFreqHz = 506500000;
    initial.rfMask = 255;
    initial.dcValidMask = 1;
    initial.dcI[0] = 100;
    initial.dcQ[0] = 200;
    FpgaParamStore_TestErase();
    if (FpgaParamStore_Save(&initial)) return 1;
    FpgaApplyStoredParamsToContext(&initial);

    /* Same storage operations as SatMainSaveRfTxDc: load, modify, save. */
    if (FpgaParamStore_Load(&atUpdate)) return 2;
    atUpdate.dcI[0] = 300;
    atUpdate.dcQ[0] = 400;
    if (FpgaParamStore_Save(&atUpdate)) return 3;
    if (FpgaParamStore_Load(&loaded) || loaded.dcI[0] != 300 || loaded.dcQ[0] != 400) return 4;
    printf("AFTER_AT_STORE I=%d Q=%d\n", loaded.dcI[0], loaded.dcQ[0]);

    /* Same snapshot/save as a subsequent FPGA RF mask command. */
    g_fpga.pendingParams.rfMask = 254;
    if (FpgaSaveCurrentParams(FPGA_CMD_RF_CHANNEL)) return 5;
    if (FpgaParamStore_Load(&loaded)) return 6;
    printf("AFTER_FPGA_SAVE I=%d Q=%d RF_MASK=%u\n", loaded.dcI[0], loaded.dcQ[0], loaded.rfMask);
    if (loaded.dcI[0] != 300 || loaded.dcQ[0] != 400 || loaded.rfMask != 254) return 7;
    printf("X_STALE_DC_REGRESSION_PASS sizeof(FpgaStoredParams)=%u\n", (unsigned)sizeof(initial));
    return 0;
}
