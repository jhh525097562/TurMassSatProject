#ifndef TEST_SPI_CONFIG_H
#define TEST_SPI_CONFIG_H

#include <stdint.h>

#define TEST_SPI_VERSION "1.0.1"

#ifndef TEST_SPI_SPI2_SLAVE
#define TEST_SPI_SPI2_SLAVE 0
#endif

#ifdef TEST_SPI_UART_LEGACY
#error TEST_SPI_UART_LEGACY was removed; all test_spi variants use LIN_UART
#endif

#if (TEST_SPI_SPI2_SLAVE != 0) && (TEST_SPI_SPI2_SLAVE != 1)
#error TEST_SPI_SPI2_SLAVE must be 0 or 1
#endif

#define MAX_TEST_BYTES 4096U
#define TEST_SPI_FIFO_CAPACITY 16384U
#define TEST_SPI_LOG_CAPACITY 32768U /* Events, each with a byte and an offset. */
#define TEST_SPI_LOG_LINE_BYTES 32U
#define TEST_SPI_CPU_HZ 180000000U
#define TEST_SPI_HOST_GUARD_US 100U
#define TEST_SPI_HOST_GUARD_CYCLES \
    ((TEST_SPI_CPU_HZ / 1000000U) * TEST_SPI_HOST_GUARD_US)
#define TEST_SPI_LOG_IDLE_CYCLES (TEST_SPI_CPU_HZ / 1000U)

#if (TEST_SPI_FIFO_CAPACITY & (TEST_SPI_FIFO_CAPACITY - 1U)) != 0U
#error TEST_SPI_FIFO_CAPACITY must be a power of two
#endif
#if (TEST_SPI_LOG_CAPACITY & (TEST_SPI_LOG_CAPACITY - 1U)) != 0U
#error TEST_SPI_LOG_CAPACITY must be a power of two
#endif

/* Split arrays avoid struct padding: 208 KiB for FIFO plus raw log events. */
#if (TEST_SPI_FIFO_CAPACITY + (6U * TEST_SPI_LOG_CAPACITY)) > (250U * 1024U)
#error Test buffers exceed the TC RAM budget
#endif

#if TEST_SPI_SPI2_SLAVE
#define TEST_SPI_SPI2_NAME "SLAVE"
#define TEST_SPI_PIPELINE_DEPTH 2U
#else
#define TEST_SPI_SPI2_NAME "MASTER"
#define TEST_SPI_PIPELINE_DEPTH 1U
#endif

/* LIN in UART mode, 115200 8N1: B7/A7, J11 TX=6/RX=5, base 0xFFF7E400. */
#define TEST_SPI_UART_REG scilinREG
#define TEST_SPI_UART_NAME "LIN_UART"

typedef struct TestSpiStats
{
    uint32_t rxBytes;
    uint32_t txBytes; /* Tagged SPI2 completions, including clocked idle bytes. */
    uint32_t echoOverflow;
    uint32_t logOverflow;
    uint32_t spi1Errors;
    uint32_t spi2Errors;
    uint32_t underrun; /* Clocked idle bytes or completions without a tag. */
    uint32_t echoHead;
    uint32_t echoTail; /* Committed only on a payload's RX completion. */
    uint32_t echoReserved; /* Next payload not yet loaded into SPI2. */
    uint32_t logHead;
    uint32_t logTail;
    uint32_t stageHead;
    uint32_t stageCount;
    uint32_t spi1ErrorFlags;
    uint32_t spi2ErrorFlags;
    uint32_t lastSpi1Cycle;
    uint32_t lastSpi2Cycle;
    uint32_t startupErrors;
} TestSpiStats;

extern volatile TestSpiStats g_testSpiStats;
extern volatile uint32_t g_testSpiReady;

/* No framing or transaction length is imposed. Host writes 1..4096 bytes to
 * SPI1 (mode 0), waits 100 ms, then reads SPI2 (mode 1). Slave mode requires
 * that host guard; simultaneous zero-gap writes/reads are not guaranteed.
 * Master mode uses nominal 1 MHz at 90 MHz VCLK and releases CS0 per byte.
 * At 115200, allow about 3 s to drain both logs after each 4096-byte test.
 */

#endif
