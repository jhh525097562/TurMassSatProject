/* Exercise the real port with MibSPI registers/RAM and transfer completion mocked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mibspi.h"

static mibspiBASE_t registers;
static mibspiRAM_t ram;
#undef mibspiREG3
#undef mibspiRAM3
#define mibspiREG3 (&registers)
#define mibspiRAM3 (&ram)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#include "../rk3506_8710/port/tk8710_tms570.c"
#pragma GCC diagnostic pop

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); exit(1); } } while (0)

static unsigned transferred, bank_calls;
static int force_timeout;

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
    CHECK(90000000UL / (((registers.FMT0 >> 8U) & 0xFFU) + 1U) <= 16000000UL);
    CHECK(registers.FMT0 == 0x00027708U); /* Mode 3, 8 bits, divide by 120. */
    CHECK(registers.FMT1 == registers.FMT0 && registers.FMT2 == registers.FMT0 &&
          registers.FMT3 == registers.FMT0);
    CHECK(TK8710_TMS570_SPI_MODE == 3U);
    CHECK(TK8710_TMS570_SPI_SPEED_HZ == 750000UL);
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
    puts("SPI3_CS PASS: CS1 selection, bank boundaries, large GetInfo, timeout release, Mode 3 at 750 kHz");
    return 0;
}
