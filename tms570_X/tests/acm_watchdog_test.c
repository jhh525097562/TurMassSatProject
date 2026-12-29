/* Run production ACM code with timed SPI/UART models; no register-test macro. */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <setjmp.h>
#include "../rk3506_8710/src/driver/tk8710_config.c"

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static uint64_t now_us, last_feed_us, max_gap_us, trigger_us;
static uint64_t total_max_gap_us;
static unsigned feeds, triggers, irq_reads, timeout_logs;
static uint32_t irq_delay_us;
static int never_irq, low_snr, fail_write, freeze_clock;
static jmp_buf stuck_poll;

static void advance_time(uint64_t us)
{
    now_us += us;
    if (now_us - last_feed_us > max_gap_us) max_gap_us = now_us - last_feed_us;
}

uint64_t TK8710GetTimeUs(void) { return freeze_clock ? 0U : now_us; }
uint32_t TK8710GetTickMs(void) { return (uint32_t)(TK8710GetTimeUs() / 1000U); }
void ExternalWatchdog_Process(uint32_t now_ms)
{
    CHECK(now_ms == TK8710GetTickMs());
    last_feed_us = now_us;
    feeds++;
}

int TK8710WriteReg(uint8_t type, uint16_t addr, uint32_t value)
{
    (void)value;
    CHECK(type == TK8710_REG_TYPE_GLOBAL);
    advance_time(100U);
    if (fail_write) return TK8710_ERR;
    if (addr == MAC_BASE + offsetof(struct mac, acm_ctrl)) {
        trigger_us = now_us;
        triggers++;
    }
    return TK8710_OK;
}

int TK8710ReadReg(uint8_t type, uint16_t addr, uint32_t *value)
{
    CHECK(type == TK8710_REG_TYPE_GLOBAL);
    advance_time(100U);
    *value = 0U;
    if (addr == MAC_BASE + offsetof(struct mac, irq_res)) {
        irq_reads++;
        /* Escape only in the fixture: a stopped clock must not feed forever. */
        if (freeze_clock && irq_reads == 2000U) longjmp(stuck_poll, 1);
        if (!never_irq && now_us - trigger_us >= irq_delay_us) {
            *value = 1U << TK8710_IRQ_ACM;
        }
    } else if (addr >= ACM_BASE + offsetof(struct acm, acm_obv17) &&
               addr <= ACM_BASE + offsetof(struct acm, acm_obv24)) {
        *value = low_snr ? 0U : 0x28282828U;
    }
    return TK8710_OK;
}

int TK8710SpiReset(uint8_t type)
{
    CHECK(type == TK8710_RST_STATE_MACHINE);
    advance_time(100U);
    return TK8710_OK;
}

TK8710LogLevel TK8710LogGetLevel(void) { return TK8710_LOG_DEBUG; }
uint32_t TK8710LogGetModuleMask(void) { return TK8710_LOG_MODULE_ALL; }
void TK8710LogOutput(TK8710LogLevel level, TK8710LogModule module,
                    const char *file, int line, const char *func, const char *fmt, ...)
{
    char line_text[512];
    va_list args;
    int length;
    (void)level; (void)module; (void)file; (void)line; (void)func;
    va_start(args, fmt);
    length = vsnprintf(line_text, sizeof(line_text), fmt, args);
    va_end(args);
    CHECK(length > 0 && (unsigned)length < sizeof(line_text));
    if (strstr(fmt, "ACM IRQ wait timeout")) timeout_logs++;
    /* UART 115200 8N1, with prefix and formatting time included. */
    advance_time(((uint64_t)length + 40U) * 10U * 1000000U / 115200U + 1000U);
}

static void reset_model(void)
{
    now_us = last_feed_us = max_gap_us = trigger_us = 0U;
    feeds = triggers = irq_reads = timeout_logs = 0U;
    irq_delay_us = 0U;
    never_irq = low_snr = fail_write = freeze_clock = 0;
}

static void check_watchdog(const char *name)
{
    printf("%s: simulated_ms=%llu feeds=%u max_gap_us=%llu timeouts=%u\n",
           name, (unsigned long long)(now_us / 1000U), feeds,
           (unsigned long long)max_gap_us, timeout_logs);
    CHECK(feeds > 0U);
    /* A regression bound for this timing model, not a measured board limit. */
    CHECK(max_gap_us < 50000U);
    if (max_gap_us > total_max_gap_us) total_max_gap_us = max_gap_us;
}

int main(void)
{
    int snr[32], result;
    reset_model();
    never_irq = low_snr = 1;
    CHECK(tk8710_acm_get_gain() == TK8710_OK);
    CHECK(triggers == 75U && timeout_logs == 75U);
    CHECK(now_us >= 7500000U && now_us < 20000000U);
    check_watchdog("auto gain / missing IRQ");

    reset_model();
    CHECK(tk8710_acm_get_gain() == TK8710_OK);
    CHECK(triggers == 75U && timeout_logs == 0U);
    check_watchdog("auto gain / ready IRQ");

    reset_model();
    irq_delay_us = 99000U;
    CHECK(tk8710_acm_get_snr(snr, 28U) == 32);
    CHECK(timeout_logs == 0U && irq_reads >= 990U);
    check_watchdog("SNR / late IRQ");

    reset_model();
    never_irq = low_snr = 1;
    CHECK(tk8710_acm_get_snr(snr, 28U) == 0);
    CHECK(timeout_logs == 1U && irq_reads >= 1000U && irq_reads <= 1002U);
    check_watchdog("SNR / 100 ms timeout");

    reset_model();
    irq_delay_us = 50000U;
    result = tk8710_acm_calibrate(20U, 28U);
    CHECK(result == 20 && triggers == 20U && timeout_logs == 0U);
    CHECK(g_lastAcmCalibrationFactorsValid == 1U);
    check_watchdog("calibration / 20 valid samples");

    reset_model();
    never_irq = low_snr = 1;
    result = tk8710_acm_calibrate(20U, 28U);
    CHECK(result == 0 && triggers == 20U && timeout_logs == 20U);
    CHECK(g_lastAcmCalibrationFactorsValid == 0U);
    check_watchdog("calibration / no valid samples");

    reset_model();
    fail_write = 1;
    CHECK(tk8710_acm_get_gain() == TK8710_ERR && triggers == 0U);
    CHECK(tk8710_acm_calibrate(20U, 28U) == TK8710_ERR && triggers == 0U);

    reset_model();
    freeze_clock = never_irq = 1;
    if (setjmp(stuck_poll) == 0) {
        (void)tk8710_acm_get_snr(snr, 28U);
        CHECK(0);
    }
    CHECK(feeds <= 1U && max_gap_us >= 200000U);
    printf("ACM_WATCHDOG PASS: timeout preserved, errors return, stopped clock stops feeds; "
           "model max gap=%llu us\n", (unsigned long long)total_max_gap_us);
    return 0;
}
