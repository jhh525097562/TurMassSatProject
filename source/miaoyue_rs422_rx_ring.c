#include "miaoyue_rs422_rx_ring.h"

#include <string.h>

#if !defined(__GNUC__)
#pragma CODE_SECTION(MiaoyueRs422RxRing_Push, ".flashAPI")
#pragma CODE_SECTION(MiaoyueRs422RxRing_SignalError, ".flashAPI")
#endif

static uint32_t RingMask(void)
{
    return MIAOYUE_RS422_RX_RING_CAPACITY - 1U;
}

void MiaoyueRs422RxRing_Init(MiaoyueRs422RxRing *ring)
{
    if (ring != 0) {
        memset(ring, 0, sizeof(*ring));
    }
}

int MiaoyueRs422RxRing_Push(MiaoyueRs422RxRing *ring, uint8_t byte_value)
{
    uint32_t head;
    uint32_t next;

    if (ring == 0) {
        return -1;
    }
    head = ring->head;
    next = (head + 1U) & RingMask();
    if (next == ring->tail) {
        ring->tail = head;
        ring->overflow_count++;
        ring->error_epoch++;
        return -1;
    }
    ring->data[head] = byte_value;
    ring->head = next;
    ring->received_count++;
    return 0;
}

int MiaoyueRs422RxRing_Pop(MiaoyueRs422RxRing *ring, uint8_t *byte_value)
{
    uint32_t tail;

    if ((ring == 0) || (byte_value == 0)) {
        return -1;
    }
    tail = ring->tail;
    if (tail == ring->head) {
        return 0;
    }
    *byte_value = ring->data[tail];
    ring->tail = (tail + 1U) & RingMask();
    return 1;
}

void MiaoyueRs422RxRing_SignalError(MiaoyueRs422RxRing *ring, uint32_t error_flags)
{
    if (ring == 0) {
        return;
    }
    if ((error_flags & MIAOYUE_RS422_RX_ERROR_FE) != 0U) {
        ring->framing_error_count++;
    }
    if ((error_flags & MIAOYUE_RS422_RX_ERROR_OE) != 0U) {
        ring->overrun_error_count++;
    }
    if ((error_flags & MIAOYUE_RS422_RX_ERROR_PE) != 0U) {
        ring->parity_error_count++;
    }
    if ((error_flags & MIAOYUE_RS422_RX_ERROR_BREAK) != 0U) {
        ring->break_error_count++;
    }
    ring->tail = ring->head;
    ring->error_epoch++;
}

uint32_t MiaoyueRs422RxRing_GetErrorEpoch(const MiaoyueRs422RxRing *ring)
{
    return (ring == 0) ? 0U : ring->error_epoch;
}
