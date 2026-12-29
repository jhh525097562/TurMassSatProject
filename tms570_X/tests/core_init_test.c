/* Exercise real initialization/reinitialization with a modeled SPI register bank. */
#include <stdio.h>
#include <stdlib.h>
#include "../rk3506_8710/src/driver/tk8710_core.c"

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static uint32_t registers[0x10000U / 4U];
static slotCfg_t slots;
static unsigned debug_calls, writes, resets, spi_inits;
static int fail_reset, fail_write;
static int fail_tx_gain;
static uint8_t last_tx_gain;
static unsigned tx_gain_writes;
static TK8710LogLevel log_level;

int TK8710SpiInit(const SpiConfig* cfg)
{
    CHECK(cfg != NULL);
    spi_inits++;
    return 0;
}
int TK8710SpiReset(uint8_t type)
{
    (void)type;
    resets++;
    memset(registers, 0, sizeof(registers));
    return fail_reset ? -1 : 0;
}
int TK8710SpiWriteReg(uint16_t addr, const uint32_t* data, uint8_t count)
{
    CHECK((addr & 3U) == 0U && count == 1U);
    if (fail_write) return -1;
    if (addr == RX_FE_BASE + offsetof(struct rx_top, spi_cfg1) &&
        ((*data >> 8) & 0xFFU) == 0x88U) {
        if (fail_tx_gain) return -1;
        last_tx_gain = (uint8_t)*data;
        tx_gain_writes++;
    }
    registers[addr / 4U] = *data;
    writes++;
    return 0;
}
int TK8710SpiReadReg(uint16_t addr, uint32_t* data, uint8_t count)
{
    CHECK((addr & 3U) == 0U && count == 1U);
    *data = registers[addr / 4U];
    return 0;
}
const slotCfg_t* TK8710GetSlotConfig(void) { return &slots; }
void TK8710_IRQHandler(void) {}
void TK8710DelayMs(uint32_t ms) { (void)ms; }
void TK8710DelayUs(uint32_t us) { (void)us; }
void TK8710GpioWrite(int pin, uint8_t level) { (void)pin; (void)level; }
int TK8710GpioInit(int pin, TK8710GpioEdge edge, TK8710GpioIrqCallback cb, void* user)
{
    (void)pin; (void)edge; (void)cb; (void)user;
    return 0;
}
int TK8710GpioIrqEnable(uint8_t pin, uint8_t enable)
{
    (void)pin; (void)enable;
    return 0;
}
int TK8710PortStorageRead(const char* key, uint32_t offset, void* data, size_t len)
{
    (void)key; (void)offset; (void)data; (void)len;
    return -1;
}
int TK8710DebugCtrl(TK8710DebugCtrlType type, CtrlOptType opt, const void* input, void* output)
{
    (void)opt; (void)input;
    debug_calls++;
    if (type == TK8710_DBG_TYPE_ACM_CALIBRATE && output != NULL) *(int*)output = 20;
    return TK8710_OK;
}
int TK8710LogInit(const TK8710LogConfig_t* cfg) { log_level = cfg->level; return 0; }
TK8710LogLevel TK8710LogGetLevel(void) { return log_level; }
uint32_t TK8710LogGetModuleMask(void) { return TK8710_LOG_MODULE_ALL; }
void TK8710LogOutput(TK8710LogLevel level, TK8710LogModule module,
                    const char* file, int line, const char* func, const char* fmt, ...)
{
    (void)level; (void)module; (void)file; (void)line; (void)func; (void)fmt;
}

int main(void)
{
    ChipConfig cfg = g_defaultChipConfig;
    ChiprfConfig rf = {0};
    unsigned before;
    rf.rftype = TK8710_RF_TYPE_1255_1M;
    rf.Freq = 503100000U;
    rf.txgain = 0x2EU;
    cfg.rfConfig = &rf;

    CHECK(TK8710Init(&cfg) == TK8710_OK);
    CHECK(debug_calls == 0U); /* Neither auto-gain nor ACM is run at boot. */
    CHECK(writes > 0U && resets == 1U && spi_inits == 1U);
    CHECK(slots.antEn == cfg.ant_en && slots.rfSel == cfg.rf_sel);

    before = writes;
    cfg.bcn_agc = 45U;
    CHECK(TK8710Init(&cfg) == TK8710_OK); /* Mode change reinitialization. */
    CHECK(debug_calls == 0U && writes > before && resets == 2U);
    CHECK(registers[(MAC_BASE + offsetof(struct mac, init_0)) / 4U] ==
          TK8710_S_INIT_0_ENCODE(cfg.bcn_agc, cfg.interval, cfg.tx_dly));
    CHECK(TK8710Init(&g_runtimeChipConfig) == TK8710_OK); /* Runtime rebuild. */
    CHECK(debug_calls == 0U && resets == 3U);

    fail_reset = 1;
    before = writes;
    CHECK(TK8710Init(&cfg) == TK8710_ERR && writes == before);
    fail_reset = 0;
    fail_write = 1;
    CHECK(TK8710Init(&cfg) == TK8710_ERR);
    CHECK(debug_calls == 0U);
    puts("CORE_INIT PASS: boot, mode reinit and runtime rebuild skip automatic calibration; failures propagate");
    fail_write = 0;
    {
        static const uint8_t gains[] = {46U, 44U, 42U};
        unsigned i;
        for (i = 0; i < sizeof(gains); ++i) {
            rf.txgain = gains[i];
            before = tx_gain_writes;
            CHECK(TK8710RfConfig(&rf) == TK8710_OK);
            CHECK(tx_gain_writes == before + 1U && last_tx_gain == gains[i]);
        }
        fail_tx_gain = 1;
        CHECK(TK8710RfConfig(&rf) == TK8710_ERR);
    }
    puts("RF_GAIN PASS: TK8710RfConfig writes 46/44/42 to RF command 0x88; write failure propagates");
    return 0;
}
