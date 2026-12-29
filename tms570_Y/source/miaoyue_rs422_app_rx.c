#include "miaoyue_rs422_app_rx.h"

#include "sci.h"
#include "sys_core.h"
#include "sys_dma.h"
#include "sys_vim.h"

#include <string.h>

#define MIAOYUE_RS422_DMA_CHANNEL 0U
#define MIAOYUE_RS422_DMA_CHANNEL_MASK ((uint32)1U << MIAOYUE_RS422_DMA_CHANNEL)
#define MIAOYUE_RS422_DMA_REQUEST_SCI_RX 30U
#define MIAOYUE_RS422_DMA_BLOCK_SIZE 896U
#define MIAOYUE_SCI_RX_DMA_ENABLE (((uint32)1U << 18U) | ((uint32)1U << 17U))
#define MIAOYUE_RS422_DMA_PORT_B_ASSIGNMENT 4U
#define MIAOYUE_RS422_DMA_PORT_B_BYPASS ((uint32)1U << 18U)

#if !defined(__GNUC__)
#pragma DATA_ALIGN(g_rs422DmaRx, 32)
#endif

typedef struct {
    volatile uint32_t error_epoch;
    volatile uint32_t dma_bytes;
    volatile uint32_t dma_blocks;
    volatile uint32_t dma_dropped_blocks;
    volatile uint32_t framing_error_count;
    volatile uint32_t overrun_error_count;
    volatile uint32_t parity_error_count;
    volatile uint32_t break_error_count;
    volatile uint32_t active_dma_buffer;
    volatile uint32_t dma_paused;
    volatile uint8_t ready[2U];
    uint32_t read_buffer;
    uint32_t read_offset;
    uint8_t buffer[2U][MIAOYUE_RS422_DMA_BLOCK_SIZE];
} MiaoyueRs422AppDmaRx;

static MiaoyueRs422AppDmaRx g_rs422DmaRx;
static MiaoyueRs422RxRing g_rs422RxDiagnostics;

static void ConfigureDmaPacket(uint32_t buffer_index)
{
    g_dmaCTRL packet;

    (void)memset(&packet, 0, sizeof(packet));
    /* TMS570 is big-endian; the SCI RD data byte is in the low byte lane. */
    packet.SADD = (uint32)&sciREG->RD + 3U;
    packet.DADD = (uint32)&g_rs422DmaRx.buffer[buffer_index][0U];
    packet.FRCNT = MIAOYUE_RS422_DMA_BLOCK_SIZE;
    packet.ELCNT = 1U;
    packet.RDSIZE = ACCESS_8_BIT;
    packet.WRSIZE = ACCESS_8_BIT;
    packet.TTYPE = FRAME_TRANSFER;
    packet.PORTASGN = MIAOYUE_RS422_DMA_PORT_B_ASSIGNMENT;
    packet.ADDMODERD = ADDR_FIXED;
    packet.ADDMODEWR = ADDR_INC1;
    packet.AUTOINIT = AUTOINIT_OFF;

    dmaReqAssign(MIAOYUE_RS422_DMA_CHANNEL, MIAOYUE_RS422_DMA_REQUEST_SCI_RX);
    dmaSetCtrlPacket(MIAOYUE_RS422_DMA_CHANNEL, packet);
    dmaSetPriority(MIAOYUE_RS422_DMA_CHANNEL, HIGHPRIORITY);
}

static void ArmDmaBuffer(uint32_t buffer_index)
{
    g_rs422DmaRx.active_dma_buffer = buffer_index;
    g_rs422DmaRx.dma_paused = 0U;
    dmaREG->HWCHENAR = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    dmaREG->FTCFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    dmaREG->LFSFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    dmaREG->HBCFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    dmaREG->BTCFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    ConfigureDmaPacket(buffer_index);
    dmaSetChEnable(MIAOYUE_RS422_DMA_CHANNEL, DMA_HW);
}

static uint32_t DrainSciRx(void)
{
    uint32_t remaining = MIAOYUE_RS422_DMA_BLOCK_SIZE;
    uint32_t drained = 0U;
    uint32_t status = sciREG->FLR;

    while (((status & (uint32)SCI_RX_INT) != 0U) && (remaining != 0U)) {
        (void)sciREG->RD;
        remaining--;
        drained++;
        status = sciREG->FLR;
    }
    return drained;
}

void MiaoyueRs422AppRx_Init(void)
{
    (void)memset(&g_rs422DmaRx, 0, sizeof(g_rs422DmaRx));
    MiaoyueRs422RxRing_Init(&g_rs422RxDiagnostics);

    (void)DrainSciRx();
    sciREG->FLR = (uint32)(SCI_FE_INT | SCI_OE_INT | SCI_PE_INT | SCI_BREAK_INT);
    dmaEnable();
    dmaREG->PTCRL |= MIAOYUE_RS422_DMA_PORT_B_BYPASS;
    dmaDisableInterrupt(MIAOYUE_RS422_DMA_CHANNEL, BTC);

    vimChannelMap(40U, 40U, &MiaoyueRs422AppRxDmaInterrupt);
    vimEnableInterrupt(40U, SYS_IRQ);
    vimChannelMap(64U, 64U, &MiaoyueRs422AppRxSciInterrupt);
    vimEnableInterrupt(64U, SYS_IRQ);

    sciREG->SETINT = MIAOYUE_SCI_RX_DMA_ENABLE;
    (void)DrainSciRx();
    ArmDmaBuffer(0U);
    dmaEnableInterrupt(MIAOYUE_RS422_DMA_CHANNEL, BTC);
    sciEnableNotification(sciREG, SCI_OE_INT | SCI_FE_INT | SCI_PE_INT | SCI_BREAK_INT);
    _enable_interrupt_();
}

void MiaoyueRs422AppRx_Stop(void)
{
    vimDisableInterrupt(40U);
    vimDisableInterrupt(64U);
    sciDisableNotification(sciREG,
                           SCI_OE_INT | SCI_FE_INT | SCI_PE_INT | SCI_BREAK_INT);
    sciREG->CLEARINT = MIAOYUE_SCI_RX_DMA_ENABLE;
    dmaDisableInterrupt(MIAOYUE_RS422_DMA_CHANNEL, BTC);
    dmaREG->HWCHENAR = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    dmaREG->BTCFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    g_rs422DmaRx.dma_paused = 1U;
    (void)DrainSciRx();
    sciREG->FLR = (uint32)(SCI_FE_INT | SCI_OE_INT | SCI_PE_INT | SCI_BREAK_INT);
}

int MiaoyueRs422AppRx_ReadByte(void *user, uint8_t *byte_value)
{
    uint32_t ready;
    uint32_t buffer_index;
    uint32_t freed_buffer;

    (void)user;
    if (byte_value == 0) {
        return -1;
    }

    if (g_rs422DmaRx.read_offset >= MIAOYUE_RS422_DMA_BLOCK_SIZE) {
        freed_buffer = g_rs422DmaRx.read_buffer;
        g_rs422DmaRx.ready[freed_buffer] = 0U;
        g_rs422DmaRx.read_offset = 0U;
        if (g_rs422DmaRx.dma_paused != 0U) {
            if (DrainSciRx() != 0U) {
                g_rs422DmaRx.dma_dropped_blocks++;
                g_rs422DmaRx.error_epoch++;
            }
            ArmDmaBuffer(freed_buffer);
        }
    }

    ready = g_rs422DmaRx.ready[g_rs422DmaRx.read_buffer];
    if ((ready == 0U) ||
        (g_rs422DmaRx.read_offset >= MIAOYUE_RS422_DMA_BLOCK_SIZE)) {
        buffer_index = (g_rs422DmaRx.read_buffer == 0U) ? 1U : 0U;
        if (g_rs422DmaRx.ready[buffer_index] == 0U) {
            return 0;
        }
        g_rs422DmaRx.read_buffer = buffer_index;
        g_rs422DmaRx.read_offset = 0U;
    }

    *byte_value = g_rs422DmaRx.buffer[g_rs422DmaRx.read_buffer][g_rs422DmaRx.read_offset];
    g_rs422DmaRx.read_offset++;
    return 1;
}

uint32_t MiaoyueRs422AppRx_GetErrorEpoch(void *user)
{
    (void)user;
    return g_rs422DmaRx.error_epoch;
}

const MiaoyueRs422RxRing *MiaoyueRs422AppRx_GetDiagnostics(void)
{
    g_rs422RxDiagnostics.head = (uint32_t)g_rs422DmaRx.ready[0U] |
                                ((uint32_t)g_rs422DmaRx.ready[1U] << 1U);
    g_rs422RxDiagnostics.tail = g_rs422DmaRx.read_offset;
    g_rs422RxDiagnostics.error_epoch = g_rs422DmaRx.error_epoch;
    g_rs422RxDiagnostics.received_count = g_rs422DmaRx.dma_bytes;
    g_rs422RxDiagnostics.framing_error_count = g_rs422DmaRx.framing_error_count;
    g_rs422RxDiagnostics.overrun_error_count = g_rs422DmaRx.overrun_error_count;
    g_rs422RxDiagnostics.parity_error_count = g_rs422DmaRx.parity_error_count;
    g_rs422RxDiagnostics.break_error_count = g_rs422DmaRx.break_error_count;
    g_rs422RxDiagnostics.overflow_count = g_rs422DmaRx.dma_dropped_blocks;
    return &g_rs422RxDiagnostics;
}

#pragma CODE_STATE(MiaoyueRs422AppRxDmaInterrupt, 32)
#pragma INTERRUPT(MiaoyueRs422AppRxDmaInterrupt, IRQ)
void MiaoyueRs422AppRxDmaInterrupt(void)
{
    uint32_t completed = g_rs422DmaRx.active_dma_buffer;
    uint32_t next = (completed == 0U) ? 1U : 0U;

    dmaREG->BTCFLAG = MIAOYUE_RS422_DMA_CHANNEL_MASK;
    if (g_rs422DmaRx.ready[completed] != 0U) {
        g_rs422DmaRx.dma_dropped_blocks++;
        g_rs422DmaRx.error_epoch++;
        g_rs422DmaRx.dma_paused = 1U;
        dmaREG->HWCHENAR = MIAOYUE_RS422_DMA_CHANNEL_MASK;
        return;
    }
    g_rs422DmaRx.ready[completed] = 1U;
    g_rs422DmaRx.dma_blocks++;
    g_rs422DmaRx.dma_bytes += MIAOYUE_RS422_DMA_BLOCK_SIZE;

    if (g_rs422DmaRx.ready[next] != 0U) {
        g_rs422DmaRx.dma_paused = 1U;
        dmaREG->HWCHENAR = MIAOYUE_RS422_DMA_CHANNEL_MASK;
        return;
    }
    ArmDmaBuffer(next);
}

#pragma CODE_STATE(MiaoyueRs422AppRxSciInterrupt, 32)
#pragma INTERRUPT(MiaoyueRs422AppRxSciInterrupt, IRQ)
void MiaoyueRs422AppRxSciInterrupt(void)
{
    uint32 status = sciREG->FLR;
    uint32 errors = status & (uint32)(SCI_FE_INT | SCI_OE_INT | SCI_PE_INT | SCI_BREAK_INT);

    if ((errors & (uint32)SCI_FE_INT) != 0U) {
        g_rs422DmaRx.framing_error_count++;
    }
    if ((errors & (uint32)SCI_OE_INT) != 0U) {
        g_rs422DmaRx.overrun_error_count++;
    }
    if ((errors & (uint32)SCI_PE_INT) != 0U) {
        g_rs422DmaRx.parity_error_count++;
    }
    if ((errors & (uint32)SCI_BREAK_INT) != 0U) {
        g_rs422DmaRx.break_error_count++;
    }
    if (errors != 0U) {
        g_rs422DmaRx.error_epoch++;
        sciREG->FLR = errors;
    }
}
