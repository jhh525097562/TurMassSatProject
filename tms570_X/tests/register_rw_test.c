/* Run the SDK's actual register tests against a register-bank model. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <setjmp.h>
#include <stdint.h>
int TK8710Tms570SetSpiSpeed(uint32_t speed_hz);
uint32_t TK8710Tms570GetSpiSpeed(void);
#include "../rk3506_8710/src/driver/tk8710_config.c"
#include "../source/tk8710_register_test.c"

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static uint32_t global_regs[0x10000U / 4U];
static uint32_t rf_regs[8][128];
static unsigned global_writes, rf_writes, rf_reads[8], feeds;
static int fault;
static int reset_fail, setup_fail;
static unsigned reset_calls, setup_calls, gpio_pulses, delay_ms;
static char last_result[96];
static void reset_model(void);
static jmp_buf loop_exit;
static unsigned loop_round, loop_active, virtual_ms, total_feeds;
static unsigned result_ms, result_feeds;
static uint32_t spi_speed = TK8710_TMS570_SPI_SPEED_HZ;
enum { NONE, GLOBAL_WRITE, GLOBAL_READ, GLOBAL_MISMATCH,
       RF_WRITE, RF_READ, RF_MISMATCH, RF_TYPE_READ, GLOBAL_HIGH_MISMATCH };

int TK8710WriteReg(uint8_t type, uint16_t addr, uint32_t value)
{
    CHECK(type == TK8710_REG_TYPE_GLOBAL && !(addr & 3U));
    global_writes++;
    if (fault == GLOBAL_WRITE) return TK8710_ERR;
    global_regs[addr / 4U] = value;
    return TK8710_OK;
}

int TK8710ReadReg(uint8_t type, uint16_t addr, uint32_t *value)
{
    CHECK(type == TK8710_REG_TYPE_GLOBAL && !(addr & 3U));
    if (fault == GLOBAL_READ || (fault == RF_TYPE_READ &&
        addr == MAC_BASE + offsetof(struct mac, init_11))) return TK8710_ERR;
    *value = global_regs[addr / 4U];
    if (fault == GLOBAL_MISMATCH) *value ^= 1U;
    if (fault == GLOBAL_HIGH_MISMATCH && addr == 0xC020U &&
        *value == 0x12345678U) *value = 0x1B3E7678U;
    return TK8710_OK;
}

int tk8710_rf_write(uint8_t mask, uint16_t addr, uint32_t value)
{
    unsigned channel;
    CHECK(mask == 0xFFU);
    rf_writes++;
    if (fault == RF_WRITE) return TK8710_ERR;
    for (channel = 0; channel < 8U; channel++) rf_regs[channel][addr & 0x7FU] = value;
    return TK8710_OK;
}

int tk8710_rf_read(uint8_t channel, uint16_t addr, uint32_t *value)
{
    CHECK(channel < 8U); /* Reads take an index, never the write mask 0xFF. */
    rf_reads[channel]++;
    if (fault == RF_READ) return TK8710_ERR;
    *value = rf_regs[channel][addr & 0x7FU];
    if (fault == RF_MISMATCH && channel == 7U) *value ^= 1U;
    return TK8710_OK;
}

void ExternalWatchdog_Process(uint32_t now) { (void)now; feeds++; total_feeds++; }
uint32_t TK8710GetTickMs(void) { return feeds; }
TK8710LogLevel TK8710LogGetLevel(void) { return TK8710_LOG_INFO; }
uint32_t TK8710LogGetModuleMask(void) { return TK8710_LOG_MODULE_ALL; }
void TK8710LogOutput(TK8710LogLevel level, TK8710LogModule module,
                    const char *file, int line, const char *func, const char *fmt, ...)
{
    (void)level; (void)module; (void)file; (void)line; (void)func;
    if (loop_active && strstr(fmt, "REGTEST START") != NULL) {
        static const uint32_t expected_speeds[] = {
            8000000U, 8000000U, 4000000U, 4000000U,
            2000000U, 1000000U, 1000000U, 1000000U
        };
        static const int faults[] = {
            NONE, GLOBAL_HIGH_MISMATCH, NONE, RF_MISMATCH,
            GLOBAL_READ, NONE, RF_MISMATCH, NONE
        };
        unsigned cs, mode;
        unsigned long logged_speed;
        va_list args;
        if (loop_round == sizeof(expected_speeds) / sizeof(expected_speeds[0])) {
            longjmp(loop_exit, 1);
        }
        va_start(args, fmt);
        cs = va_arg(args, unsigned);
        mode = va_arg(args, unsigned);
        logged_speed = va_arg(args, unsigned long);
        va_end(args);
        CHECK(cs == 1U && mode == 0U);
        CHECK(logged_speed == expected_speeds[loop_round]);
        CHECK(spi_speed == expected_speeds[loop_round]);
        if (loop_round != 0U) {
            CHECK(virtual_ms - result_ms == 10000U);
            CHECK(total_feeds - result_feeds >= 10000U);
        }
        reset_model();
        fault = faults[loop_round++];
    }
    if (strstr(fmt, "REGTEST RESULT") != NULL) {
        va_list args;
        va_start(args, fmt);
        vsnprintf(last_result, sizeof(last_result), fmt, args);
        va_end(args);
        result_ms = virtual_ms;
        result_feeds = total_feeds;
    }
}

int TK8710LogConfig(TK8710LogLevel level, uint32_t mask, uint8_t files)
{
    CHECK(level == TK8710_LOG_INFO && mask == TK8710_LOG_MODULE_ALL && files == 0U);
    return 0;
}

void TK8710DelayMs(uint32_t ms) { delay_ms += ms; virtual_ms += ms; }
int TK8710Tms570SetSpiSpeed(uint32_t speed_hz)
{
    CHECK(speed_hz == 8000000U || speed_hz == 4000000U ||
          speed_hz == 2000000U || speed_hz == 1000000U);
    if (loop_active && loop_round != 0U) {
        CHECK(virtual_ms - result_ms == 10000U);
    }
    spi_speed = speed_hz;
    return 0;
}
uint32_t TK8710Tms570GetSpiSpeed(void) { return spi_speed; }
void TK8710GpioWrite(int pin, uint8_t level)
{
    CHECK(pin == TK8710_TMS570_RST_PIN_DEFAULT);
    CHECK(level == (gpio_pulses == 0U ? 0U : 1U));
    gpio_pulses++;
}
int TK8710SpiReset(uint8_t type)
{
    reset_calls++;
    CHECK(type == (reset_calls == 1U ? TK8710_RST_SM_AND_REG : TK8710_RST_STATE_MACHINE));
    return reset_calls == (unsigned)reset_fail ? -1 : 0;
}
int TK8710RfConfig(const ChiprfConfig *cfg)
{
    setup_calls++;
    CHECK(cfg->rftype == TK8710_RF_TYPE_1255_1M && cfg->Freq == 509100000U);
    CHECK(cfg->rxgain == 0x7EU && cfg->txgain == 0x2AU);
    return setup_fail ? TK8710_ERR : TK8710_OK;
}

static void reset_model(void)
{
    memset(global_regs, 0, sizeof(global_regs));
    memset(rf_regs, 0, sizeof(rf_regs));
    memset(rf_reads, 0, sizeof(rf_reads));
    global_writes = rf_writes = feeds = 0U;
    reset_calls = setup_calls = gpio_pulses = delay_ms = 0U;
    reset_fail = setup_fail = 0;
    last_result[0] = '\0';
    global_regs[(MAC_BASE + offsetof(struct mac, obv_8)) / 4U] = 0x10203040U;
    fault = NONE;
}

int main(void)
{
    unsigned channel, type;
    int error;
    for (type = TK8710_RF_TYPE_1255_1M; type <= TK8710_RF_TYPE_1257_32M; type++) {
        uint32_t expected = (uint32_t)(474950000.0 /
            (type == TK8710_RF_TYPE_1257_32M ? RF_SX1257_FREQ_STEP : RF_SX1255_FREQ_STEP));
        reset_model();
        global_regs[(MAC_BASE + offsetof(struct mac, init_11)) / 4U] =
            TK8710_S_INIT_11_RF_TYPE_SET(0U, type);
        CHECK(TK8710DebugCtrl(TK8710_DBG_TYPE_REG_RW, TK8710_DBG_OPT_SET, NULL, NULL) == TK8710_OK);
        CHECK(global_writes == 1400U && rf_writes == 600U);
        for (channel = 0; channel < 8U; channel++) {
            CHECK(rf_reads[channel] == 600U);
            CHECK(((rf_regs[channel][1] << 16U) | (rf_regs[channel][2] << 8U) |
                   rf_regs[channel][3]) == expected);
            CHECK(((rf_regs[channel][4] << 16U) | (rf_regs[channel][5] << 8U) |
                   rf_regs[channel][6]) == expected);
        }
        CHECK(feeds >= 700U);
    }
    for (error = GLOBAL_WRITE; error <= RF_TYPE_READ; error++) {
        reset_model();
        fault = error;
        CHECK(TK8710DebugCtrl(TK8710_DBG_TYPE_REG_RW, TK8710_DBG_OPT_SET, NULL, NULL) != TK8710_OK);
    }
    reset_model();
    global_regs[(MAC_BASE + offsetof(struct mac, init_11)) / 4U] =
        TK8710_S_INIT_11_RF_TYPE_SET(0U, 3U);
    CHECK(TK8710DebugCtrl(TK8710_DBG_TYPE_REG_RW, TK8710_DBG_OPT_SET, NULL, NULL) != TK8710_OK);
    CHECK(rf_writes == 0U);

    reset_model();
    CHECK(TK8710RegisterTest_Execute() == TK8710_OK);
    CHECK(g_tk8710RegisterTestResult == TK8710_OK && strstr(last_result, "PASS"));
    CHECK(reset_calls == 2U && setup_calls == 1U && gpio_pulses == 2U && delay_ms == 1510U);
    CHECK(global_writes == 1546U && rf_writes == 600U);
    /* The previous 0..99 suite misses the observed upper-bit corruption. */
    reset_model();
    fault = GLOBAL_HIGH_MISMATCH;
    CHECK(TK8710DebugCtrl(TK8710_DBG_TYPE_REG_RW, TK8710_DBG_OPT_SET, NULL, NULL) == TK8710_OK);
    reset_model();
    fault = GLOBAL_HIGH_MISMATCH;
    CHECK(TK8710RegisterTest_Execute() != TK8710_OK);
    CHECK(g_tk8710RegisterTestResult != TK8710_OK && strstr(last_result, "FAIL"));
    for (error = 0; error < 7; error++) {
        reset_model();
        switch (error) {
            case 0: reset_fail = 1; break;
            case 1: global_regs[(MAC_BASE + offsetof(struct mac, obv_8)) / 4U] = 0U; break;
            case 2: global_regs[(MAC_BASE + offsetof(struct mac, obv_8)) / 4U] = 0xFFFFFFFFU; break;
            case 3: fault = GLOBAL_READ; break;
            case 4: setup_fail = 1; break;
            case 5: reset_fail = 2; break;
            case 6: fault = RF_MISMATCH; break;
        }
        CHECK(TK8710RegisterTest_Execute() != TK8710_OK);
        CHECK(g_tk8710RegisterTestResult != TK8710_OK && strstr(last_result, "FAIL"));
        if (error <= 4) CHECK(global_writes == 0U && rf_writes == 0U);
        if (error <= 3) CHECK(setup_calls == 0U);
    }
    puts("REGISTER_RW PASS: 1400 baseband pairs, 4800 RF reads, all RF types, errors propagate, watchdog serviced");
    puts("REGISTER_BOOT PASS: reset, version gate, RF setup, final reset, failure summaries");
    puts("MAC32 PASS: full-width and walking patterns; 0x12345678 -> 0x1B3E7678 fault cannot pass diagnostic");
    loop_active = 1U;
    loop_round = 0U;
    if (setjmp(loop_exit) == 0) TK8710RegisterTest_Run();
    loop_active = 0U;
    CHECK(loop_round == 8U);
    puts("REGISTER_SPEED PASS: 8/8/4/4/2/1/1/1 MHz; failures downshift, passes hold, 10-second delay and watchdog");
    return 0;
}
