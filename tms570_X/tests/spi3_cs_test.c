/* Exercise the real port with MibSPI registers/RAM and transfer completion mocked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mibspi.h"
#include "reg_rti.h"

static mibspiBASE_t registers;
static mibspiRAM_t ram;
static gioPORT_t mibspi_gpio;
static rtiBASE_t rti;
#undef mibspiREG3
#undef mibspiRAM3
#undef mibspiPORT5
#undef rtiREG1
#define mibspiREG3 (&registers)
#define mibspiRAM3 (&ram)
#define mibspiPORT5 (&mibspi_gpio)
#define rtiREG1 (&rti)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#include "../rk3506_8710/port/tk8710_tms570.c"
#pragma GCC diagnostic pop

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static unsigned transferred, bank_calls;
static int force_timeout;
static uint32 irq_status, irq_mask;
static unsigned irq_calls;
static unsigned watchdog_feeds;
static uint8_t dt_sram_test_allowed = 1U;
static unsigned sram_tests;

uint8_t DataTransfer_CanTestSram(void) { return dt_sram_test_allowed; }
void emif_ASYNC1Init(void) {}
int ExternalSram_Test(ExternalSramWord* memory, uint32_t words,
                      ExternalSramDiag* diag, void (*service)(void))
{
    CHECK((uintptr_t)memory == EXTERNAL_SRAM_BASE && words == EXTERNAL_SRAM_WORDS);
    CHECK(service != NULL);
    memset(diag, 0, sizeof(*diag));
    ++sram_tests;
    return 0;
}

void ExternalWatchdog_Process(uint32_t nowMs) { (void)nowMs; ++watchdog_feeds; }

uint32 _getCPSRValue_(void) { return 0U; }
void _disable_IRQ_interrupt_(void) {}
void _enable_interrupt_(void) {}

uint32 gioGetBit(gioPORT_t* port, uint32 bit)
{
    return (port->DIN >> bit) & 1U;
}

void gioSetBit(gioPORT_t* port, uint32 bit, uint32 value)
{
    if (value != 0U) port->DSET = 1U << bit;
    else port->DCLR = 1U << bit;
}

uint32_t TK8710GetIrqStatus(void) { return irq_status; }

int TK8710ReadReg(uint8_t regType, uint16_t addr, uint32_t* value)
{
    CHECK(regType == TK8710_REG_TYPE_GLOBAL);
    CHECK(addr == MAC_BASE + offsetof(struct mac, irq_ctrl0));
    *value = irq_mask;
    return TK8710_OK;
}

static void count_irq(void* user)
{
    CHECK(user == &irq_calls);
    irq_calls++;
}

static void test_turmass_pins(void)
{
    uint32 bit;
    CHECK(irq_port_from_pin(0, &bit) == mibspiPORT5 && bit == PIN_CS2);
    CHECK(gpio_port_from_pin(1, &bit) == mibspiPORT5 && bit == PIN_CS1);
    CHECK((MIBSPI5_PCDIR_CONFIGVALUE & (1U << PIN_CS2)) == 0U);
    CHECK((MIBSPI5_PCPSL_CONFIGVALUE & (1U << PIN_CS2)) == 0U);
    TK8710GpioWrite(1, 0U);
    CHECK(mibspi_gpio.DCLR == (1U << PIN_CS1));
    TK8710GpioWrite(1, 1U);
    CHECK(mibspi_gpio.DSET == (1U << PIN_CS1));
    CHECK(mibspi_gpio.DIR == (1U << PIN_CS1));

    g_irqCallback = count_irq;
    g_irqUser = &irq_calls;
    g_mibspiIrqEdge = TK8710_GPIO_EDGE_RISING;
    mibspi_gpio.DIN = 1U << PIN_CS2;
    poll_mibspi_irq();
    CHECK(irq_calls == 0U);
    g_mibspiIrqEnabled = 1U;
    poll_mibspi_irq();
    poll_mibspi_irq();
    CHECK(irq_calls == 1U && g_irqEdgeCount == 1U);
    mibspi_gpio.DIN = 0U;
    poll_mibspi_irq();

    irq_status = 1U << TK8710_IRQ_MD_DATA;
    irq_mask = irq_status;
    rti.CNT[0].FRCx = 10000U;
    poll_mibspi_irq();
    rti.CNT[0].FRCx += 10000U;
    poll_mibspi_irq();
    CHECK(irq_calls == 1U);
    irq_mask = 0U;
    rti.CNT[0].FRCx += 10000U;
    poll_mibspi_irq();
    CHECK(irq_calls == 2U && g_irqStatusPollCount == 1U);
    irq_status = 1U << TK8710_IRQ_ACM;
    rti.CNT[0].FRCx += 10000U;
    poll_mibspi_irq();
    CHECK(irq_calls == 2U);
}

void mibspiInit(void)
{
    memset((void*)&registers, 0, sizeof(registers));
    memset((void*)&ram, 0, sizeof(ram));
    /* HALCoGen defaults: CS1 and CS3 are both push-pull GPIO outputs, idle high. */
    registers.PC0 = 0xF01U;
    registers.PC1 = 0x63FU;
    registers.PC3 = 0x3FU;
    registers.PC8 = 0xFFFU;
}

void mibspiTransfer(mibspiBASE_t* spi, uint32 group)
{
    unsigned start = group == 0U ? 0U : 64U;
    unsigned end = group == 0U ? ((spi->TGCTRL[1] >> 8U) & 0xFFU)
                               : (((spi->LTGPEND >> 8U) & 0xFFU) + 1U);
    unsigned i;
    CHECK(spi == &registers);
    CHECK(group == 0U || group == 7U);
    CHECK(registers.PC5 == (1U << PIN_CS1));
    CHECK(registers.PC4 == 0U); /* CS must not be released between 64-byte banks. */
    CHECK((registers.PC0 & (1U << PIN_CS1)) == 0U);
    CHECK(end > start && end - start <= 64U);
    for (i = start; i < end; i++) {
        CHECK((ram.tx[i].control & 0xFFU) == CS_1);
        CHECK(((ram.tx[i].control >> 12U) & 1U) == (i + 1U < end));
        ram.rx[i].data = (uint16)((transferred + i - start) & 0xFFU);
        ram.rx[i].flags = 0U;
    }
    transferred += end - start;
    bank_calls++;
}

boolean mibspiIsTransferComplete(mibspiBASE_t* spi, uint32 group)
{
    (void)spi; (void)group;
    return force_timeout ? FALSE : TRUE;
}

static void reset_transfer(void)
{
    registers.PC4 = 0U;
    registers.PC5 = 0U;
    transferred = bank_calls = 0U;
    force_timeout = 0;
}

static void test_sram_capture(void)
{
    static uint8_t raw[TK8710_CAPTURE_MAX_RAW_BYTES];
    ExternalSramWord* stored = g_captureBanks[1][6];
    uint32_t i, n, k;
    const uint32_t lengths[] = {4096U, 32768U};
    g_captureBanks[1][5][TK8710_CAPTURE_MAX_RAW_BYTES / 2U - 1U].value = 0xA55AU;
    g_captureBanks[1][7][0].value = 0x5AA5U;
    for (n = 0U; n < 2U; ++n) {
        uint32_t bytes = lengths[n];
        for (i = 0U; i < bytes / 2U; ++i) stored[i].value = 0U;
        reset_transfer();
        CHECK(transfer_get_info_to(TK8710_GET_INFO_CAPTURE_0 + 6U, NULL, stored, bytes - 10U) == 0U);
        CHECK(transferred == bytes - 7U);
        CHECK(registers.PC4 == (1U << PIN_CS1));
        g_sramAvailable = 1U;
        g_captureContext.publishedBank = 1U;
        g_captureContext.publishedValid = 1U;
        g_captureContext.publishedRawBytes = bytes;
        g_captureContext.generation = 42U;
        CHECK(TK8710CaptureReadAntenna(42U, 6U, 0U, raw, bytes) == 0);
        for (i = 0U; i < bytes - 10U; ++i) CHECK(raw[i] == (uint8_t)((i ^ 1U) + 3U));
        for (; i < bytes; ++i) CHECK(raw[i] == 0U);
        CHECK(TK8710CaptureReadAntenna(42U, 6U, 61U, raw, 71U) == 0);
        for (i = 0U; i < 71U; ++i) CHECK(raw[i] == (uint8_t)(((i + 61U) ^ 1U) + 3U));
        CHECK(TK8710CaptureReadAntenna(41U, 6U, 0U, raw, 1U) != 0);
        CHECK(TK8710CaptureReadAntenna(42U, 6U, bytes, raw, 1U) != 0);
    }
    CHECK(g_captureBanks[1][5][TK8710_CAPTURE_MAX_RAW_BYTES / 2U - 1U].value == 0xA55AU);
    CHECK(g_captureBanks[1][7][0].value == 0x5AA5U);

    /* Compare the SRAM FFT to an independent direct DFT. */
    capture_prepare_twiddles(8U);
    for (i = 0U; i < 8U; ++i) {
        TK8710CaptureComplex input = {(float)i / 8.0F, (float)(i % 3U) / 4.0F};
        capture_write_complex(&g_captureFft[i], input);
    }
    capture_fft_radix2(8U);
    for (k = 0U; k < 8U; ++k) {
        double re = 0.0, im = 0.0;
        TK8710CaptureComplex output = capture_read_complex(&g_captureFft[k]);
        for (i = 0U; i < 8U; ++i) {
            double angle = -2.0 * 3.141592653589793 * i * k / 8.0;
            re += (double)i / 8.0 * cos(angle) - (double)(i % 3U) / 4.0 * sin(angle);
            im += (double)i / 8.0 * sin(angle) + (double)(i % 3U) / 4.0 * cos(angle);
        }
        CHECK(fabs(output.real - re) < 0.00001 && fabs(output.imag - im) < 0.00001);
    }
    capture_prepare_twiddles(TK8710_CAPTURE_MAX_FFT_LEN);
    for (i = 0U; i < TK8710_CAPTURE_MAX_FFT_LEN; ++i) {
        TK8710CaptureComplex input = {i == 0U ? 0.5F : 0.0F, 0.0F};
        capture_write_complex(&g_captureFft[i], input);
    }
    capture_fft_radix2(TK8710_CAPTURE_MAX_FFT_LEN);
    CHECK(watchdog_feeds > 50U);
    for (i = 0U; i < TK8710_CAPTURE_MAX_FFT_LEN; ++i) {
        TK8710CaptureComplex output = capture_read_complex(&g_captureFft[i]);
        CHECK(fabs(output.real - 0.5) < 0.00001 && fabs(output.imag) < 0.00001);
    }
    puts("SRAM_CAPTURE PASS: 4K/32K capture, bank boundaries, LE samples, tail padding, bounds and 8/8192 point FFT");
}

int main(void)
{
    static uint8_t tx[6003], rx[6003];
    static const unsigned sizes[] = {1U, 7U, 8U, 64U, 65U, 128U, 129U, 5164U};
    unsigned i, j;
    g_sramAvailable = 1U;
    dt_sram_test_allowed = 0U;
    CHECK(TK8710Tms570SramSelfTest() == TK8710_CAPTURE_ERR_BUSY);
    CHECK(sram_tests == 0U && g_sramAvailable == 1U);
    dt_sram_test_allowed = 1U;
    CHECK(TK8710Tms570SramSelfTest() == 0);
    CHECK(sram_tests == 1U && g_sramAvailable == 1U);
    configure_mibspi3();
    CHECK(registers.PC4 == (1U << PIN_CS1));
    CHECK((registers.PC1 & (1U << PIN_CS1)) != 0U);
    CHECK((registers.PC0 & (1U << PIN_CS1)) == 0U);
    /* Decode the programmed divider, not just the advertised speed. */
    CHECK(80000000UL / (((registers.FMT0 >> 8U) & 0xFFU) + 1U) <= 16000000UL);
    CHECK(registers.FMT0 == 0x00010908U); /* Mode 0, 8 bits, divide by 10. */
    CHECK(TK8710_TMS570_SPI_SPEED_HZ == 8000000UL);
    CHECK(registers.FMT1 == registers.FMT0 && registers.FMT2 == registers.FMT0 &&
          registers.FMT3 == registers.FMT0);
    CHECK(TK8710_TMS570_SPI_MODE == 0U);
#if defined(TK8710_REGISTER_RW_TEST)
    {
        static const uint32_t speeds[] = {8000000U, 4000000U, 2000000U, 1000000U};
        static const uint32_t formats[] = {0x10908U, 0x11308U, 0x12708U, 0x14F08U};
        uint32 saved_gcr1 = registers.GCR1;
        uint32 saved_pc0 = registers.PC0;
        uint32 saved_pc1 = registers.PC1;
        CHECK(TK8710Tms570SetSpiSpeed(8000000U) != 0); /* Uninitialized port. */
        g_spiInitialized = 1U;
        for (i = 0U; i < sizeof(speeds) / sizeof(speeds[0]); i++) {
            registers.TGCTRL[0] |= 0x80000000U;
            registers.TGCTRL[7] |= 0x80000000U;
            CHECK(TK8710Tms570SetSpiSpeed(speeds[i]) == 0);
            CHECK(TK8710Tms570GetSpiSpeed() == speeds[i]);
            CHECK(registers.FMT0 == formats[i] && registers.FMT1 == formats[i] &&
                  registers.FMT2 == formats[i] && registers.FMT3 == formats[i]);
            CHECK(registers.GCR1 == saved_gcr1);
            CHECK(registers.PC0 == saved_pc0 && registers.PC1 == saved_pc1);
            CHECK(registers.PC4 == (1U << PIN_CS1));
            CHECK((registers.TGCTRL[0] & 0x80000000U) == 0U);
            CHECK((registers.TGCTRL[7] & 0x80000000U) == 0U);
            reset_transfer();
            CHECK(transfer_ping_pong(tx, rx, 129U) == 0U);
            CHECK(transferred == 129U && bank_calls == 3U);
            for (j = 0U; j < 129U; j++) CHECK(rx[j] == (uint8_t)j);
            CHECK(registers.FMT0 == formats[i]);
        }
        CHECK(TK8710Tms570SetSpiSpeed(0U) != 0);
        CHECK(TK8710Tms570SetSpiSpeed(500000U) != 0);
        CHECK(TK8710Tms570SetSpiSpeed(3000000U) != 0);
        CHECK(TK8710Tms570SetSpiSpeed(16000000U) != 0);
        CHECK(TK8710Tms570GetSpiSpeed() == 1000000U);
        CHECK(TK8710Tms570SetSpiSpeed(8000000U) == 0);
        puts("SPI3_SPEED PASS: real divider fields for 8/4/2/1 MHz, CS1/mode preserved, invalid rates rejected");
    }
#endif
    for (i = 0U; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        reset_transfer();
        CHECK(transfer_ping_pong(tx, rx, sizes[i]) == 0U);
        CHECK(registers.PC4 == (1U << PIN_CS1));
        CHECK(transferred == sizes[i]);
        CHECK(bank_calls == (sizes[i] + 63U) / 64U);
        for (j = 0U; j < sizes[i]; j++) CHECK(rx[j] == (uint8_t)j);
    }
    reset_transfer();
    CHECK(transfer_get_info(12U, rx, 6000U) == 0U);
    CHECK(transferred == 6003U && registers.PC4 == (1U << PIN_CS1));
    for (i = 0U; i < 6000U; i++) CHECK(rx[i] == (uint8_t)(i + 3U));
    reset_transfer();
    force_timeout = 1;
    CHECK(transfer_ping_pong(tx, rx, 8U) == TK8710_MIBSPI3_STATUS_TIMEOUT);
    CHECK(registers.PC4 == (1U << PIN_CS1));
    printf("SPI3_CS PASS: CS1 selection, bank boundaries, large GetInfo, timeout release, Mode 0 at %lu Hz\n",
           (unsigned long)TK8710_TMS570_SPI_SPEED_HZ);
    test_turmass_pins();
    puts("TURMASS_GPIO PASS: B6 reset, W6 IRQ, short pulse recovery and masks");
    test_sram_capture();
    return 0;
}
