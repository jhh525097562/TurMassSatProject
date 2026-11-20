#if defined(TK8710_REGISTER_RW_TEST)
#if !defined(PLATFORM_TMS570) || defined(FPGA_PROTOCOL_SELF_TEST) || defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
#error Register diagnostic requires TMS570 with real TK8710 hardware
#endif

#include "tk8710_register_test.h"
#include "external_watchdog.h"
#include "tk8710_tms570.h"
#include "driver/tk8710_driver_api.h"
#include "driver/tk8710_internal.h"
#include "driver/tk8710_regs.h"
#include "driver/tk8710_log.h"

/* Same RF setup as Test8710W_R_Reg.c. No parameter-store writes are made. */
static const ChiprfConfig g_regTestRfConfig = {
    .rftype = TK8710_RF_TYPE_1255_1M,
    .Freq = 509100000U,
    .rxgain = 0x7EU,
    .txgain = 0x2AU,
    .txadc = {
        {0x0C90, 0x1190}, {0xFE30, 0x0220}, {0x0210, 0x01A0}, {0x0B70, 0x07B0},
        {0x03AE, 0x0980}, {0x0740, 0x0990}, {0x0930, 0x0680}, {0x0DF0, 0x0190}
    }
};

volatile int g_tk8710RegisterTestResult = -1;

static void RegisterTestDelay(uint32_t ms)
{
    while (ms-- != 0U) {
        ExternalWatchdog_Process(TK8710GetTickMs());
        TK8710DelayMs(1U);
    }
}

int TK8710RegisterTest_Execute(void)
{
    uint32_t version = 0U;
    int ret;
    int cleanup;
    (void)TK8710LogConfig(TK8710_LOG_INFO, TK8710_LOG_MODULE_ALL, 0U);
    TK8710_LOG_CORE_INFO("REGTEST START SPI3 CS%u mode=%u speed=%luHz",
        (unsigned)TK8710_TMS570_SPI_CS_INDEX, (unsigned)TK8710_TMS570_SPI_MODE,
        (unsigned long)TK8710_TMS570_SPI_SPEED_HZ);
    TK8710_LOG_CORE_INFO("REGTEST basic register/RF init; SDRAM and ACM calibration are not required");

    TK8710GpioWrite(TK8710_TMS570_RST_PIN_DEFAULT, 0U);
    RegisterTestDelay(10U);
    TK8710GpioWrite(TK8710_TMS570_RST_PIN_DEFAULT, 1U);
    RegisterTestDelay(20U);
    ret = TK8710SpiReset(TK8710_RST_SM_AND_REG);
    TK8710_LOG_CORE_INFO("REGTEST reset %s ret=%d", ret == 0 ? "PASS" : "FAIL", ret);
    if (ret != 0) goto done;
    RegisterTestDelay(20U);
    ret = TK8710ReadReg(TK8710_REG_TYPE_GLOBAL,
                       MAC_BASE + offsetof(struct mac, obv_8), &version);
    TK8710_LOG_CORE_INFO("REGTEST version ret=%d value=0x%08lX", ret, (unsigned long)version);
    if (ret != TK8710_OK || version == 0U || version == 0xFFFFFFFFU) {
        ret = TK8710_ERR;
        TK8710_LOG_CORE_ERROR("REGTEST version FAIL; register tests skipped");
        goto done;
    }

    /* The reference's full TK8710Init also calibrates ACM. Raw register tests
     * only need reset and RF setup, so calibration cannot mask a bus failure. */
    ExternalWatchdog_Process(TK8710GetTickMs());
    ret = TK8710RfConfig(&g_regTestRfConfig);
    ExternalWatchdog_Process(TK8710GetTickMs());
    TK8710_LOG_CORE_INFO("REGTEST RF setup %s ret=%d", ret == TK8710_OK ? "PASS" : "FAIL", ret);
    if (ret == TK8710_OK) {
        ret = TK8710DebugCtrl(TK8710_DBG_TYPE_REG_RW, TK8710_DBG_OPT_SET, NULL, NULL);
    }
    /* The test changes working registers. Hold the state machine stopped. */
    cleanup = TK8710SpiReset(TK8710_RST_STATE_MACHINE);
    TK8710_LOG_CORE_INFO("REGTEST final reset %s ret=%d", cleanup == 0 ? "PASS" : "FAIL", cleanup);
    if (cleanup != 0) ret = TK8710_ERR;

done:
    ExternalWatchdog_Process(TK8710GetTickMs());
    g_tk8710RegisterTestResult = ret;
    TK8710_LOG_CORE_INFO("REGTEST RESULT %s ret=%d", ret == TK8710_OK ? "PASS" : "FAIL", ret);
    return ret;
}

void TK8710RegisterTest_Run(void)
{
    (void)TK8710RegisterTest_Execute();
    TK8710_LOG_CORE_INFO("REGTEST DONE; halted with watchdog service. Power cycle to repeat.");
    for (;;) RegisterTestDelay(10U);
}
#endif
