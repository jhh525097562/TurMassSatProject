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

int main(void)
{
    static uint8_t tx[6003], rx[6003];
    static const unsigned sizes[] = {1U, 7U, 8U, 64U, 65U, 128U, 129U, 5164U};
    unsigned i, j;
    configure_mibspi3();
    CHECK(registers.PC4 == (1U << PIN_CS1));
    CHECK((registers.PC1 & (1U << PIN_CS1)) != 0U);
    CHECK((registers.PC0 & (1U << PIN_CS1)) == 0U);
    /* Decode the programmed divider, not just the advertised speed. */
    CHECK(80000000UL / (((registers.FMT0 >> 8U) & 0xFFU) + 1U) <= 16000000UL);
    CHECK(registers.FMT0 == 0x00010408U); /* Mode 0, 8 bits, divide by 5. */
    CHECK(registers.FMT1 == registers.FMT0 && registers.FMT2 == registers.FMT0 &&
          registers.FMT3 == registers.FMT0);
    CHECK(TK8710_TMS570_SPI_MODE == 0U);
    CHECK(TK8710_TMS570_SPI_SPEED_HZ == 16000000UL);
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
    puts("SPI3_CS PASS: CS1 selection, bank boundaries, large GetInfo, timeout release, Mode 0 at 16 MHz");
    test_turmass_pins();
    puts("TURMASS_GPIO PASS: B6 reset, W6 IRQ, short pulse recovery and masks");
    return 0;
}
