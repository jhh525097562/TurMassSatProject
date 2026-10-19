#ifndef MIAOYUE_RS422_UART_SOURCE_H
#define MIAOYUE_RS422_UART_SOURCE_H

#include "miaoyue_rs422_upgrade.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*MiaoyueRs422UartRxByte)(void *uart, char *byte_value, uint32_t timeout);
typedef uint32_t (*MiaoyueRs422UartErrorEpoch)(void *uart);

typedef struct {
    MiaoyueRs422ByteSource source;
    void *uart;
    uint32_t timeout;
    MiaoyueRs422UartRxByte rx_byte;
    MiaoyueRs422UartErrorEpoch error_epoch;
} MiaoyueRs422UartSource;

int MiaoyueRs422UartSource_Init(MiaoyueRs422UartSource *adapter,
                                 void *uart,
                                 uint32_t timeout,
                                 MiaoyueRs422UartRxByte rx_byte,
                                 MiaoyueRs422UartErrorEpoch error_epoch);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_UART_SOURCE_H */
