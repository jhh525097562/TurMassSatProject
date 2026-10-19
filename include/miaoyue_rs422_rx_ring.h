#ifndef MIAOYUE_RS422_RX_RING_H
#define MIAOYUE_RS422_RX_RING_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef MIAOYUE_RS422_RX_RING_CAPACITY
#define MIAOYUE_RS422_RX_RING_CAPACITY 4096U
#endif

#define MIAOYUE_RS422_RX_ERROR_FE    0x04000000UL
#define MIAOYUE_RS422_RX_ERROR_OE    0x02000000UL
#define MIAOYUE_RS422_RX_ERROR_PE    0x01000000UL
#define MIAOYUE_RS422_RX_ERROR_BREAK 0x00000001UL

typedef struct {
    volatile uint32_t head;
    volatile uint32_t tail;
    volatile uint32_t error_epoch;
    volatile uint32_t received_count;
    volatile uint32_t framing_error_count;
    volatile uint32_t overrun_error_count;
    volatile uint32_t parity_error_count;
    volatile uint32_t break_error_count;
    volatile uint32_t overflow_count;
    uint8_t data[MIAOYUE_RS422_RX_RING_CAPACITY];
} MiaoyueRs422RxRing;

void MiaoyueRs422RxRing_Init(MiaoyueRs422RxRing *ring);
int MiaoyueRs422RxRing_Push(MiaoyueRs422RxRing *ring, uint8_t byte_value);
int MiaoyueRs422RxRing_Pop(MiaoyueRs422RxRing *ring, uint8_t *byte_value);
void MiaoyueRs422RxRing_SignalError(MiaoyueRs422RxRing *ring, uint32_t error_flags);
uint32_t MiaoyueRs422RxRing_GetErrorEpoch(const MiaoyueRs422RxRing *ring);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_RX_RING_H */
