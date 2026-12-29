#include "test_spi_config.h"
#include "reg_spi.h"
#include "reg_mibspi.h"
#include "reg_sci.h"
#include "sys_core.h"
#include "sys_pmu.h"
#include "sys_vim.h"
#include "esm.h"
#include "sys_selftest.h"
#include <stdio.h>
#include <string.h>

#define SPI_RX_READY 0x00000100U
#define SPI_TX_READY 0x00000200U
#define SPI_ERRORS 0x0000005FU
#define SPI_INTERRUPTS 0x00000151U
#define SPI_ENABLE 0x01000000U
#define SPI_CS0_DATA 0x00FE0000U
#define SPI_VIM_MASK ((1U << 12U) | (1U << 17U))
#define FIFO_MASK (TEST_SPI_FIFO_CAPACITY - 1U)
#define LOG_MASK (TEST_SPI_LOG_CAPACITY - 1U)
#define LOG_TX2 0x100U
#define UART_TX_READY 0x100U
#define UART_RX_READY 0x200U
#define UART_ERRORS 0x07000000U
#define UART_LINE_CAPACITY 320U
#define COMMAND_CAPACITY 8U

volatile uint32 g_tk8710ResetCause;
volatile uint32_t g_appStartupSkippedTests;
volatile uint32_t g_testSpiReady;
volatile TestSpiStats g_testSpiStats;

typedef struct SpiStage
{
    uint8_t data;
    uint8_t payloadValid;
} SpiStage;

/* IRQs are normal, non-nesting IRQs. Foreground masks BOTH SPI requests when
 * acting as a producer or changing the pipeline. Volatile stores publish data
 * before the head index; only foreground consumes raw log events.
 */
static volatile uint8_t s_echo[TEST_SPI_FIFO_CAPACITY];
static volatile uint32_t s_logOffset[TEST_SPI_LOG_CAPACITY];
static volatile uint16_t s_logEvent[TEST_SPI_LOG_CAPACITY];
static volatile SpiStage s_stage[2];
static uint32_t s_csHighSince;
static char s_uartLine[UART_LINE_CAPACITY];
static uint32_t s_uartLength;
static uint32_t s_uartPosition;
static uint8_t s_logBytes[2][TEST_SPI_LOG_LINE_BYTES];
static uint32_t s_lineOffset[2];
static uint32_t s_lineCount[2];
static char s_command[32];
static uint32_t s_commandLength;
static uint32_t s_commandInvalid;
static uint8_t s_commands[COMMAND_CAPACITY];
static uint32_t s_commandHead;
static uint32_t s_commandTail;
static uint32_t s_commandOverflow;

enum Command
{
    COMMAND_STATUS = 1,
    COMMAND_CLEAR,
    COMMAND_HELP,
    COMMAND_INVALID
};

static void logPush(uint32_t direction, uint32_t offset, uint8_t data)
{
    uint32_t head = g_testSpiStats.logHead;
    if ((uint32_t)(head - g_testSpiStats.logTail) < TEST_SPI_LOG_CAPACITY)
    {
        s_logOffset[head & LOG_MASK] = offset;
        s_logEvent[head & LOG_MASK] = (uint16_t)(direction | data);
        g_testSpiStats.logHead = head + 1U;
    }
    else
    {
        ++g_testSpiStats.logOverflow;
    }
}

static void spi2Fill(void)
{
    uint32_t attempt;
    for (attempt = 0U; attempt < TEST_SPI_PIPELINE_DEPTH; ++attempt)
    {
        uint32_t count = g_testSpiStats.stageCount;
        uint32_t reserved = g_testSpiStats.echoReserved;
        uint32_t slot;
        uint8_t data = 0xFFU;
        uint8_t payload = 0U;
        if ((count >= TEST_SPI_PIPELINE_DEPTH) ||
            ((spiREG2->FLG & SPI_TX_READY) == 0U))
        {
            break;
        }
        if (reserved != g_testSpiStats.echoHead)
        {
            data = s_echo[reserved & FIFO_MASK];
            payload = 1U;
            g_testSpiStats.echoReserved = reserved + 1U;
        }
#if !TEST_SPI_SPI2_SLAVE
        else
        {
            break;
        }
#endif
        slot = (g_testSpiStats.stageHead + count) & 1U;
        s_stage[slot].data = data;
        s_stage[slot].payloadValid = payload;
        g_testSpiStats.stageCount = count + 1U;
        /* Slave: first word goes to the shifter, second to TXBUF. Master:
         * CSHOLD=0 deliberately releases CS0 after each completed byte.
         */
        spiREG2->DAT1 = SPI_CS0_DATA | data;
    }
}

static void spi2Service(void)
{
    uint32_t flags = spiREG2->FLG;
    if ((flags & SPI_ERRORS) != 0U)
    {
        ++g_testSpiStats.spi2Errors;
        g_testSpiStats.spi2ErrorFlags |= flags & SPI_ERRORS;
        /* FLG is W1C. In particular, never acknowledge RX with this write. */
        spiREG2->FLG = flags & SPI_ERRORS;
    }
    if ((flags & SPI_RX_READY) != 0U)
    {
        uint32_t slot = g_testSpiStats.stageHead;
        uint32_t offset = g_testSpiStats.txBytes;
        (void)spiREG2->BUF; /* Exactly one read per received word. */
        g_testSpiStats.lastSpi2Cycle = _pmuGetCycleCount_();
        if (g_testSpiStats.stageCount != 0U)
        {
            uint8_t data = s_stage[slot].data;
            if (s_stage[slot].payloadValid != 0U)
            {
                ++g_testSpiStats.echoTail;
            }
            else
            {
                ++g_testSpiStats.underrun;
            }
            g_testSpiStats.stageHead = slot ^ 1U;
            --g_testSpiStats.stageCount;
            g_testSpiStats.txBytes = offset + 1U;
            /* Refill before logging to leave the full next byte as margin. */
            spi2Fill();
            logPush(LOG_TX2, offset, data);
        }
        else
        {
            /* The transmitted byte is unknown; do not invent a TX log. */
            ++g_testSpiStats.underrun;
            ++g_testSpiStats.spi2Errors;
            g_testSpiStats.spi2ErrorFlags |= 0x80000000U;
        }
    }
    spi2Fill();
}

#pragma CODE_STATE(testSpi1Interrupt, 32)
#pragma INTERRUPT(testSpi1Interrupt, IRQ)
void testSpi1Interrupt(void)
{
    uint32_t flags = spiREG1->FLG;
    if ((flags & SPI_ERRORS) != 0U)
    {
        ++g_testSpiStats.spi1Errors;
        g_testSpiStats.spi1ErrorFlags |= flags & SPI_ERRORS;
        spiREG1->FLG = flags & SPI_ERRORS;
    }
    if ((flags & SPI_RX_READY) != 0U)
    {
        uint8_t data = (uint8_t)spiREG1->BUF;
        uint32_t head = g_testSpiStats.echoHead;
        uint32_t offset = g_testSpiStats.rxBytes;
        g_testSpiStats.lastSpi1Cycle = _pmuGetCycleCount_();
        g_testSpiStats.rxBytes = offset + 1U;
        if ((uint32_t)(head - g_testSpiStats.echoTail) < TEST_SPI_FIFO_CAPACITY)
        {
            s_echo[head & FIFO_MASK] = data;
            g_testSpiStats.echoHead = head + 1U;
        }
        else
        {
            ++g_testSpiStats.echoOverflow;
        }
        if ((spiREG1->FLG & SPI_TX_READY) != 0U)
        {
            spiREG1->DAT1 = SPI_CS0_DATA | 0xFFU;
        }
#if !TEST_SPI_SPI2_SLAVE
        spi2Fill();
#endif
        logPush(0U, offset, data);
    }
}

#pragma CODE_STATE(testSpi2Interrupt, 32)
#pragma INTERRUPT(testSpi2Interrupt, IRQ)
void testSpi2Interrupt(void)
{
    spi2Service();
}

static uint32_t hostQuiet(uint32_t now)
{
    return ((spiREG1->PC2 & 1U) != 0U) &&
           ((spiREG2->PC2 & 1U) != 0U) &&
           ((spiREG1->FLG & SPI_RX_READY) == 0U) &&
           ((spiREG2->FLG & SPI_RX_READY) == 0U) &&
           ((uint32_t)(now - s_csHighSince) >= TEST_SPI_HOST_GUARD_CYCLES) &&
           ((uint32_t)(now - g_testSpiStats.lastSpi1Cycle) >= TEST_SPI_HOST_GUARD_CYCLES) &&
           ((uint32_t)(now - g_testSpiStats.lastSpi2Cycle) >= TEST_SPI_HOST_GUARD_CYCLES);
}

#if TEST_SPI_SPI2_SLAVE
static uint32_t spi2StaleIdle(void)
{
    uint32_t i;
    uint32_t idle = 0U;
    for (i = 0U; i < g_testSpiStats.stageCount; ++i)
    {
        if (s_stage[(g_testSpiStats.stageHead + i) & 1U].payloadValid == 0U)
        {
            idle = 1U;
        }
        else if (idle != 0U)
        {
            return 1U;
        }
    }
    return idle && (g_testSpiStats.echoReserved != g_testSpiStats.echoHead);
}
#endif

static void spi2Foreground(void)
{
    uint32_t now = _pmuGetCycleCount_();
    uint32_t refill = (g_testSpiStats.stageCount < TEST_SPI_PIPELINE_DEPTH) &&
                      ((spiREG2->FLG & SPI_TX_READY) != 0U);
    uint32_t rearm = 0U;
    if (((spiREG1->PC2 & 1U) == 0U) || ((spiREG2->PC2 & 1U) == 0U))
    {
        s_csHighSince = now;
    }
#if TEST_SPI_SPI2_SLAVE
    rearm = hostQuiet(now) && spi2StaleIdle();
#else
    refill = refill && (g_testSpiStats.echoReserved != g_testSpiStats.echoHead);
#endif
    if ((refill == 0U) && (rearm == 0U))
    {
        return;
    }

    /* Also mask SPI1: spi2Service can publish a raw log event here. No UART
     * work, formatting or wait loops are allowed inside this short section.
     */
    vimREG->REQMASKCLR0 = SPI_VIM_MASK;
    spi2Service();
#if TEST_SPI_SPI2_SLAVE
    now = _pmuGetCycleCount_();
    if (hostQuiet(now) && spi2StaleIdle())
    {
        /* Only the host's quiet guard permits replacing stale idle preload.
         * Reservations are rolled back, never the committed tail. Ordinary
         * CS edges and partial reads leave both pipeline tags untouched.
         */
        spiREG2->GCR1 &= ~SPI_ENABLE;
        spiREG2->FLG = SPI_ERRORS | SPI_RX_READY;
        g_testSpiStats.stageCount = 0U;
        g_testSpiStats.stageHead = 0U;
        g_testSpiStats.echoReserved = g_testSpiStats.echoTail;
        spiREG2->GCR1 |= SPI_ENABLE;
        spi2Fill();
    }
#endif
    vimREG->REQMASKSET0 = SPI_VIM_MASK;
}

static void peripheralsInit(void)
{
    sciBASE_t *uart = TEST_SPI_UART_REG;
    uart->GCR0 = 0U;
    uart->GCR0 = 1U;
    uart->CLEARINT = 0xFFFFFFFFU;
    uart->CLEARINTLVL = 0xFFFFFFFFU;
    uart->GCR1 = 0x03000022U;
    uart->GCR2 = 0U;
    uart->BRS = 48U;
    uart->FORMAT = 7U;
    uart->PIO0 = 6U;
    uart->PIO1 = 0U;
    uart->PIO3 = 0U;
    uart->PIO4 = 0U;
    uart->PIO5 = 0U;
    uart->PIO6 = 0U;
    uart->PIO7 = 0U;
    uart->PIO8 = 6U;
    uart->GCR1 |= 0x80U;

    spiREG1->GCR0 = 0U;
    spiREG1->GCR0 = 1U;
    mibspiREG1->MIBSPIE = 0U;
    spiREG1->GCR1 = 0U;
    spiREG1->INT0 = 0U;
    spiREG1->LVL = 0U;
    spiREG1->PC0 = 0xE01U;
    spiREG1->PC1 = 0x800U;
    spiREG1->PC3 = 0U;
    spiREG1->PC6 = 0U;
    spiREG1->PC7 = 0U;
    spiREG1->PC8 = 0xE01U;
    spiREG1->DELAY = 0U;
    spiREG1->FMT0 = 0x00010008U; /* TI PHASE=1 is standard SPI mode 0. */
    spiREG1->DEF = 0xFFU;
    spiREG1->FLG = SPI_ERRORS | SPI_RX_READY;

    spiREG2->GCR0 = 0U;
    spiREG2->GCR0 = 1U;
    spiREG2->INT0 = 0U;
    spiREG2->LVL = 0U;
    spiREG2->PC0 = 0xE01U;
    spiREG2->PC3 = 1U;
    spiREG2->PC6 = 0U;
    spiREG2->PC7 = 0U;
    spiREG2->PC8 = 0xE01U;
    spiREG2->DELAY = 0U;
    spiREG2->DEF = 0xFFU;
#if TEST_SPI_SPI2_SLAVE
    spiREG2->GCR1 = 0U;
    spiREG2->PC1 = 0x800U;
    spiREG2->FMT0 = 8U; /* Standard SPI mode 1. */
#else
    spiREG2->GCR1 = 3U;
    spiREG2->PC1 = 0x601U;
    spiREG2->FMT0 = (89U << 8U) | 8U;
#endif
    spiREG2->FLG = SPI_ERRORS | SPI_RX_READY;
    spiREG2->GCR1 |= SPI_ENABLE;
    spi2Fill();
    spiREG1->GCR1 |= SPI_ENABLE;
    spiREG1->DAT1 = SPI_CS0_DATA | 0xFFU;
}

static void uartReceive(void)
{
    uint32_t budget;
    for (budget = 0U; budget < 8U; ++budget)
    {
        uint32_t flags = TEST_SPI_UART_REG->FLR;
        uint8_t data;
        if ((flags & UART_ERRORS) != 0U)
        {
            TEST_SPI_UART_REG->FLR = flags & UART_ERRORS;
            s_commandInvalid = 1U;
        }
        if ((flags & UART_RX_READY) == 0U)
        {
            break;
        }
        data = (uint8_t)TEST_SPI_UART_REG->RD;
        if ((data == '\r') || (data == '\n'))
        {
            uint8_t command = COMMAND_INVALID;
            if ((s_commandLength == 0U) && (s_commandInvalid == 0U))
            {
                continue;
            }
            s_command[s_commandLength] = '\0';
            if (s_commandInvalid == 0U)
            {
                if (strcmp(s_command, "STATUS") == 0)
                {
                    command = COMMAND_STATUS;
                }
                else if (strcmp(s_command, "CLEAR") == 0)
                {
                    command = COMMAND_CLEAR;
                }
                else if (strcmp(s_command, "HELP") == 0)
                {
                    command = COMMAND_HELP;
                }
            }
            if ((uint32_t)(s_commandHead - s_commandTail) < COMMAND_CAPACITY)
            {
                s_commands[s_commandHead & (COMMAND_CAPACITY - 1U)] = command;
                ++s_commandHead;
            }
            else
            {
                s_commandOverflow = 1U;
            }
            s_commandLength = 0U;
            s_commandInvalid = 0U;
        }
        else if ((data == 8U) || (data == 127U))
        {
            if (s_commandLength != 0U)
            {
                --s_commandLength;
            }
        }
        else if ((data < 32U) || (data > 126U))
        {
            s_commandInvalid = 1U;
        }
        else if (s_commandLength < (sizeof(s_command) - 1U))
        {
            if ((data >= 'a') && (data <= 'z'))
            {
                data = (uint8_t)(data - 'a' + 'A');
            }
            s_command[s_commandLength++] = (char)data;
        }
        else
        {
            s_commandInvalid = 1U;
        }
    }
}

static uint32_t clearTest(uint32_t *discarded, uint32_t *logs)
{
    uint32_t now;
    uint32_t flags;
    vimREG->REQMASKCLR0 = SPI_VIM_MASK;
    now = _pmuGetCycleCount_();
    if (!hostQuiet(now)
#if !TEST_SPI_SPI2_SLAVE
        || (g_testSpiStats.stageCount != 0U)
#endif
       )
    {
        vimREG->REQMASKSET0 = SPI_VIM_MASK;
        return 0U;
    }

    *discarded = g_testSpiStats.echoHead - g_testSpiStats.echoTail;
    *logs = g_testSpiStats.logHead - g_testSpiStats.logTail +
            s_lineCount[0] + s_lineCount[1];
    /* CLEAR explicitly discards queued AND reserved payloads and pending logs.
     * The current UART line has finished before this function is called.
     */
    spiREG2->GCR1 &= ~SPI_ENABLE;
    spiREG2->FLG = SPI_ERRORS | SPI_RX_READY;
    flags = spiREG1->FLG;
    spiREG1->FLG = flags & SPI_ERRORS;
    g_testSpiStats.rxBytes = 0U;
    g_testSpiStats.txBytes = 0U;
    g_testSpiStats.echoOverflow = 0U;
    g_testSpiStats.logOverflow = 0U;
    g_testSpiStats.spi1Errors = 0U;
    g_testSpiStats.spi2Errors = 0U;
    g_testSpiStats.underrun = 0U;
    g_testSpiStats.echoHead = 0U;
    g_testSpiStats.echoTail = 0U;
    g_testSpiStats.echoReserved = 0U;
    g_testSpiStats.logHead = 0U;
    g_testSpiStats.logTail = 0U;
    g_testSpiStats.stageHead = 0U;
    g_testSpiStats.stageCount = 0U;
    g_testSpiStats.spi1ErrorFlags = 0U;
    g_testSpiStats.spi2ErrorFlags = 0U;
    g_testSpiStats.lastSpi1Cycle = now;
    g_testSpiStats.lastSpi2Cycle = now;
    s_csHighSince = now;
    s_lineCount[0] = 0U;
    s_lineCount[1] = 0U;
    spiREG2->GCR1 |= SPI_ENABLE;
    spi2Fill();
    vimREG->REQMASKSET0 = SPI_VIM_MASK;
    return 1U;
}

static void commandLine(uint8_t command)
{
    if (command == COMMAND_STATUS)
    {
        TestSpiStats snapshot;
        vimREG->REQMASKCLR0 = SPI_VIM_MASK;
        snapshot = g_testSpiStats;
        vimREG->REQMASKSET0 = SPI_VIM_MASK;
        (void)snprintf(s_uartLine, sizeof(s_uartLine),
            "STAT rx=%lu tx=%lu queued=%lu overflow=%lu logdrop=%lu "
            "spi1err=%lu spi2err=%lu underrun=%lu spi2=%s uart=%s\r\n",
            (unsigned long)snapshot.rxBytes, (unsigned long)snapshot.txBytes,
            (unsigned long)(snapshot.echoHead - snapshot.echoTail),
            (unsigned long)snapshot.echoOverflow, (unsigned long)snapshot.logOverflow,
            (unsigned long)snapshot.spi1Errors, (unsigned long)snapshot.spi2Errors,
            (unsigned long)snapshot.underrun, TEST_SPI_SPI2_NAME, TEST_SPI_UART_NAME);
    }
    else if (command == COMMAND_CLEAR)
    {
        uint32_t discarded;
        uint32_t logs;
        if (clearTest(&discarded, &logs) != 0U)
        {
            (void)snprintf(s_uartLine, sizeof(s_uartLine),
                "CLEARED discarded=%lu logs=%lu\r\n",
                (unsigned long)discarded, (unsigned long)logs);
        }
        else
        {
            (void)snprintf(s_uartLine, sizeof(s_uartLine), "BUSY CLEAR\r\n");
        }
    }
    else if (command == COMMAND_HELP)
    {
        (void)snprintf(s_uartLine, sizeof(s_uartLine),
            "HELP STATUS | CLEAR (both CS high/idle; discards echo/logs and resets counters)\r\n");
    }
    else
    {
        (void)snprintf(s_uartLine, sizeof(s_uartLine), "ERR command; use STATUS CLEAR HELP\r\n");
    }
    s_uartLength = (uint32_t)strlen(s_uartLine);
}

static void logLine(void)
{
    static const char hex[] = "0123456789ABCDEF";
    uint32_t budget;
    uint32_t selected = 2U;
    uint32_t now;
    /* Separate small accumulators keep interleaved RX/TX events in 32-byte
     * lines. Event offsets preserve visible gaps when the raw ring overflows.
     */
    for (budget = 0U; budget < 64U; ++budget)
    {
        uint32_t tail = g_testSpiStats.logTail;
        uint32_t event;
        uint32_t offset;
        uint32_t direction;
        uint32_t count;
        if (tail == g_testSpiStats.logHead)
        {
            break;
        }
        event = s_logEvent[tail & LOG_MASK];
        offset = s_logOffset[tail & LOG_MASK];
        direction = (event & LOG_TX2) != 0U ? 1U : 0U;
        count = s_lineCount[direction];
        if ((count != 0U) && (offset != (uint32_t)(s_lineOffset[direction] + count)))
        {
            selected = direction;
            break;
        }
        if (count == 0U)
        {
            s_lineOffset[direction] = offset;
        }
        s_logBytes[direction][count] = (uint8_t)event;
        s_lineCount[direction] = count + 1U;
        g_testSpiStats.logTail = tail + 1U;
        if (s_lineCount[direction] == TEST_SPI_LOG_LINE_BYTES)
        {
            selected = direction;
            break;
        }
    }
    now = _pmuGetCycleCount_();
    if ((selected == 2U) &&
        ((uint32_t)(now - g_testSpiStats.lastSpi1Cycle) >= TEST_SPI_LOG_IDLE_CYCLES) &&
        ((uint32_t)(now - g_testSpiStats.lastSpi2Cycle) >= TEST_SPI_LOG_IDLE_CYCLES))
    {
        if (s_lineCount[0] != 0U)
        {
            selected = 0U;
        }
        else if (s_lineCount[1] != 0U)
        {
            selected = 1U;
        }
    }
    if (selected != 2U)
    {
        uint32_t i;
        uint32_t length;
        (void)snprintf(s_uartLine, sizeof(s_uartLine), "%s %08lX:",
            selected == 0U ? "RX1" : "TX2", (unsigned long)s_lineOffset[selected]);
        length = (uint32_t)strlen(s_uartLine);
        for (i = 0U; i < s_lineCount[selected]; ++i)
        {
            uint8_t data = s_logBytes[selected][i];
            s_uartLine[length++] = ' ';
            s_uartLine[length++] = hex[data >> 4U];
            s_uartLine[length++] = hex[data & 15U];
        }
        s_uartLine[length++] = '\r';
        s_uartLine[length++] = '\n';
        s_uartLine[length] = '\0';
        s_uartLength = length;
        s_lineCount[selected] = 0U;
    }
}

static void uartForeground(void)
{
    uartReceive();
    if (s_uartPosition == s_uartLength)
    {
        s_uartPosition = 0U;
        s_uartLength = 0U;
        if (s_commandTail != s_commandHead)
        {
            uint8_t command = s_commands[s_commandTail & (COMMAND_CAPACITY - 1U)];
            ++s_commandTail;
            commandLine(command);
        }
        else if (s_commandOverflow != 0U)
        {
            s_commandOverflow = 0U;
            (void)snprintf(s_uartLine, sizeof(s_uartLine), "ERR command queue overflow\r\n");
            s_uartLength = (uint32_t)strlen(s_uartLine);
        }
        else
        {
            logLine();
        }
    }
    if ((s_uartPosition < s_uartLength) &&
        ((TEST_SPI_UART_REG->FLR & UART_TX_READY) != 0U))
    {
        TEST_SPI_UART_REG->TD = (uint8_t)s_uartLine[s_uartPosition++];
    }
}

void esmGroup1Notification(uint32 channel)
{
    (void)channel;
    g_testSpiStats.startupErrors |= 1U;
}

void esmGroup2Notification(uint32 channel)
{
    (void)channel;
    g_testSpiStats.startupErrors |= 2U;
}

void memoryPort0TestFailNotification(uint32 groupSelect, uint32 dataSelect,
                                    uint32 address, uint32 data)
{
    (void)groupSelect;
    (void)dataSelect;
    (void)address;
    (void)data;
    g_testSpiStats.startupErrors |= 4U;
}

int main(void)
{
    /* Shared startup owns clocks, RAM, VIM initialization and pinmux. */
    _disable_interrupt_();
    g_testSpiReady = 0U;
    _pmuInit_();
    _pmuStartCounters_(pmuCYCLE_COUNTER);
    vimREG->REQMASKCLR0 = SPI_VIM_MASK;
    vimChannelMap(12U, 12U, &testSpi1Interrupt);
    vimChannelMap(17U, 17U, &testSpi2Interrupt);
    peripheralsInit();
    s_csHighSince = _pmuGetCycleCount_();
    g_testSpiStats.lastSpi1Cycle = s_csHighSince;
    g_testSpiStats.lastSpi2Cycle = s_csHighSince;
    (void)snprintf(s_uartLine, sizeof(s_uartLine),
        "APP version=" TEST_SPI_VERSION " build=" __DATE__ " " __TIME__ "\r\n"
        "TEST_SPI READY spi1=SLAVE spi2=%s uart=%s baud=115200 max=4096\r\n",
        TEST_SPI_SPI2_NAME, TEST_SPI_UART_NAME);
    s_uartLength = (uint32_t)strlen(s_uartLine);
    spiREG1->INT0 = SPI_INTERRUPTS;
    spiREG2->INT0 = SPI_INTERRUPTS;
    vimEnableInterrupt(12U, SYS_IRQ);
    vimEnableInterrupt(17U, SYS_IRQ);
    _enable_interrupt_();
    g_testSpiReady = 1U;
    for (;;)
    {
        spi2Foreground();
        uartForeground();
    }
}
