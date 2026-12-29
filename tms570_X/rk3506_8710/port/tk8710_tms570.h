/**
 * @file tk8710_tms570.h
 * @brief TMS570LS3137 port definitions for TK8710.
 */

#ifndef TK8710_TMS570_H
#define TK8710_TMS570_H

#include <stdint.h>
#include <stddef.h>
#include "tk8710_hal.h"
#include "external_sram.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TK8710_TMS570_SPI_BITS         8U
/* TI POLARITY=0 / PHASE=1 is standard CPOL=0 / CPHA=0 (mode 0). */
#define TK8710_TMS570_SPI_MODE         0U
/* 80 MHz / (9 + 1) = 8 MHz. Diagnostics may reduce this between rounds. */
#define TK8710_TMS570_SPI_PRESCALE     9U
#define TK8710_TMS570_SPI_SPEED_HZ     (80000000UL / (TK8710_TMS570_SPI_PRESCALE + 1U))
#if TK8710_TMS570_SPI_SPEED_HZ > 16000000UL
#error TK8710 SPI clock must not exceed 16 MHz
#endif
#define TK8710_TMS570_SPI_CS_INDEX     1U /* MibSPI3 nCS1, ball V5. */
#define TK8710_TMS570_SPI_BANK_SIZE    64U
#define TK8710_TMS570_SPI_GROUP_WORDS  (TK8710_TMS570_SPI_BANK_SIZE * 2U)
#define TK8710_TMS570_UART_BAUD        115200UL
#define TK8710_TMS570_IRQ_PIN_DEFAULT  0  /* Logical Driver ID. */
#define TK8710_TMS570_RST_PIN_DEFAULT  1  /* Logical Driver ID. */
#define TK8710_TMS570_IRQ_GPIO_BIT     2U /* MibSPI5 nCS2, ball W6. */
#define TK8710_TMS570_RST_GPIO_BIT     1U /* MibSPI5 nCS1, ball B6. */
#define TK8710_TMS570_HEAP_SIZE        (8UL * 1024UL)

typedef struct {
    uint32_t heap_size;
    uint32_t heap_used;
    uint32_t heap_peak;
    uint32_t heap_fail_count;
    uint32_t spi_error_count;
    uint32_t irq_count;
    uint32_t irq_edge_count;
    uint32_t irq_level_recovery_count;
    uint32_t irq_status_poll_count;
    uint32_t spi_reset_count;
    uint32_t reset_drive_low_count;
    uint32_t reset_pin_low_count;
    uint32_t port_init_count;
    uint32_t spi_init_count;
    uint32_t reset_gio_dout;
    uint32_t reset_gio_dir;
    uint32_t gio_din;
    uint32_t gio_flg;
    uint32_t gio_enaset;
    uint32_t vim_reqmask0;
    uint8_t irq_pin_level;
    uint8_t reset_pin_level;
    uint8_t irq_callback_configured;
    uint8_t sram_available;
} TK8710Tms570Stats;

typedef ExternalSramDiag TK8710Tms570SramDiag;

typedef struct {
    uint32_t gpreg1;
    uint32_t midr;
    uint32_t awcc;
    uint32_t ce2cfg;
    uint32_t pmcr;
    uint32_t pinmmr29;
    uint32_t clk2cntl;
    uint32_t vclkacon1;
} TK8710Tms570EmifDiag;

int TK8710Tms570Init(void);
#if defined(TK8710_REGISTER_RW_TEST)
/* Diagnostic only: call between completed rounds, with no concurrent SPI users. */
int TK8710Tms570SetSpiSpeed(uint32_t speed_hz);
uint32_t TK8710Tms570GetSpiSpeed(void);
#endif
void TK8710Tms570PollIrq(void);
int TK8710Tms570SramSelfTest(void);
uint8_t TK8710Tms570SramIsAvailable(void);
void TK8710Tms570GetStats(TK8710Tms570Stats* stats);
void TK8710Tms570GetSramDiag(TK8710Tms570SramDiag* diag);
void TK8710Tms570GetEmifDiag(TK8710Tms570EmifDiag* diag);

#ifdef __cplusplus
}
#endif

#endif /* TK8710_TMS570_H */
