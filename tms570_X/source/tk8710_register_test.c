#if defined(TK8710_REGISTER_RW_TEST) && (!defined(PLATFORM_TMS570) || defined(FPGA_PROTOCOL_SELF_TEST) || defined(DATA_TRANSFER_SPI2_SLAVE_TEST))
#error Register diagnostic requires TMS570 with real TK8710 hardware
#endif
#if defined(PLATFORM_TMS570) && !defined(FPGA_PROTOCOL_SELF_TEST)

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

static unsigned RegisterTestMac32Pattern(uint16_t address, uint32_t expected)
{
    uint32_t immediate = 0U;
    uint32_t delayed = 0U;
    unsigned failed;
    int writeRet;
    int immediateRet;
    int delayedRet;

    ExternalWatchdog_Process(TK8710GetTickMs());
    writeRet = TK8710WriteReg(TK8710_REG_TYPE_GLOBAL, address, expected);
    immediateRet = TK8710ReadReg(TK8710_REG_TYPE_GLOBAL, address, &immediate);
    RegisterTestDelay(10U);
    delayedRet = TK8710ReadReg(TK8710_REG_TYPE_GLOBAL, address, &delayed);
    failed = (writeRet != TK8710_OK || immediateRet != TK8710_OK ||
              delayedRet != TK8710_OK || immediate != expected || delayed != expected);
    TK8710_LOG_CORE_INFO(
        "MAC32 %s addr=0x%04X expected=0x%08lX immediate=0x%08lX delayed=0x%08lX ret=%d/%d/%d",
        failed ? "FAIL" : "PASS", (unsigned)address, (unsigned long)expected,
        (unsigned long)immediate, (unsigned long)delayed,
        writeRet, immediateRet, delayedRet);
    ExternalWatchdog_Process(TK8710GetTickMs());
    return failed;
}

static int RegisterTestMac32(void)
{
    static const uint16_t addresses[] = {0xC020U, 0xC024U};
    static const uint32_t patterns[] = {
        0x00000000U, 0x00000063U, 0x12345678U, 0x87654321U,
        0xF6097E0FU, 0x2C348939U, 0x55555555U, 0xAAAAAAAAU,
        0xFFFFFFFFU
    };
    unsigned addressIndex;
    unsigned patternIndex;
    unsigned bit;
    unsigned errors = 0U;

    TK8710_LOG_CORE_INFO("MAC32 START: C020/C024, full-width patterns, walking 1/0, immediate and 10ms reads");
    for (addressIndex = 0U; addressIndex < sizeof(addresses) / sizeof(addresses[0]); addressIndex++) {
        uint32_t initial = 0U;
        int ret = TK8710ReadReg(TK8710_REG_TYPE_GLOBAL, addresses[addressIndex], &initial);
        TK8710_LOG_CORE_INFO("MAC32 INITIAL addr=0x%04X value=0x%08lX ret=%d",
            (unsigned)addresses[addressIndex], (unsigned long)initial, ret);
        if (ret != TK8710_OK) errors++;
        for (patternIndex = 0U; patternIndex < sizeof(patterns) / sizeof(patterns[0]); patternIndex++) {
            errors += RegisterTestMac32Pattern(addresses[addressIndex], patterns[patternIndex]);
        }
        for (bit = 0U; bit < 32U; bit++) {
            uint32_t pattern = (uint32_t)1U << bit;
            errors += RegisterTestMac32Pattern(addresses[addressIndex], pattern);
            errors += RegisterTestMac32Pattern(addresses[addressIndex], ~pattern);
        }
    }
    TK8710_LOG_CORE_INFO("MAC32 RESULT %s errors=%u", errors == 0U ? "PASS" : "FAIL", errors);
    return errors == 0U ? TK8710_OK : TK8710_ERR;
}

int TK8710RegisterTest_Execute(void)
{
    uint32_t version = 0U;
    uint32_t speedHz = TK8710_TMS570_SPI_SPEED_HZ;
    int ret;
    int cleanup;
#if defined(TK8710_REGISTER_RW_TEST)
    speedHz = TK8710Tms570GetSpiSpeed();
#endif
    (void)TK8710LogConfig(TK8710_LOG_INFO, TK8710_LOG_MODULE_ALL, 0U);
    TK8710_LOG_CORE_INFO("REGTEST START SPI3 CS%u mode=%u speed=%luHz",
        (unsigned)TK8710_TMS570_SPI_CS_INDEX, (unsigned)TK8710_TMS570_SPI_MODE,
        (unsigned long)speedHz);
    TK8710_LOG_CORE_INFO("REGTEST basic register/RF init; external SRAM and ACM calibration are not required");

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
        ret = RegisterTestMac32();
    }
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

#if defined(TK8710_REGISTER_RW_TEST)
void TK8710RegisterTest_Run(void)
{
    uint32_t speedHz = TK8710_TMS570_SPI_SPEED_HZ;
    uint32_t nextSpeedHz;
    int ret;

    for (;;) {
        ret = TK8710Tms570SetSpiSpeed(speedHz);
        if (ret == 0) {
            ret = TK8710RegisterTest_Execute();
        } else {
            g_tk8710RegisterTestResult = TK8710_ERR;
            TK8710_LOG_CORE_ERROR("REGTEST RESULT FAIL; SPI3 speed setup failed requested=%luHz ret=%d",
                                 (unsigned long)speedHz, ret);
        }
        nextSpeedHz = speedHz;
        if ((ret != TK8710_OK) && (speedHz > 1000000U)) {
            nextSpeedHz = speedHz / 2U;
        }
        TK8710_LOG_CORE_INFO(
            "REGTEST DONE result=%s speed=%luHz next=%luHz; waiting 10 seconds with watchdog service.",
            ret == TK8710_OK ? "PASS" : "FAIL",
            (unsigned long)speedHz, (unsigned long)nextSpeedHz);
        RegisterTestDelay(10000U);
        if (nextSpeedHz != speedHz) {
            TK8710_LOG_CORE_INFO("REGTEST SPI3 downshift %luHz -> %luHz",
                                (unsigned long)speedHz, (unsigned long)nextSpeedHz);
        }
        speedHz = nextSpeedHz;
    }
}
#endif
#endif
