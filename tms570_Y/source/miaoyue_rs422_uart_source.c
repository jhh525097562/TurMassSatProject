#include "miaoyue_rs422_uart_source.h"

#include <string.h>

static int ReadByte(void *user, uint8_t *byte_value)
{
    MiaoyueRs422UartSource *adapter = (MiaoyueRs422UartSource *)user;
    char uart_byte = 0;
    int status;

    if ((adapter == 0) || (adapter->rx_byte == 0) || (byte_value == 0)) {
        return -1;
    }
    status = adapter->rx_byte(adapter->uart, &uart_byte, adapter->timeout);
    if (status > 0) {
        *byte_value = (uint8_t)uart_byte;
        return 1;
    }
    if (status == 0) {
        return 0;
    }
    return -1;
}

static uint32_t GetErrorEpoch(void *user)
{
    MiaoyueRs422UartSource *adapter = (MiaoyueRs422UartSource *)user;

    if ((adapter == 0) || (adapter->error_epoch == 0)) {
        return 0U;
    }
    return adapter->error_epoch(adapter->uart);
}

int MiaoyueRs422UartSource_Init(MiaoyueRs422UartSource *adapter,
                                 void *uart,
                                 uint32_t timeout,
                                 MiaoyueRs422UartRxByte rx_byte,
                                 MiaoyueRs422UartErrorEpoch error_epoch)
{
    if ((adapter == 0) || (rx_byte == 0)) {
        return -1;
    }
    memset(adapter, 0, sizeof(*adapter));
    adapter->source.user = adapter;
    adapter->source.read_byte = ReadByte;
    adapter->source.get_error_epoch = GetErrorEpoch;
    adapter->uart = uart;
    adapter->timeout = timeout;
    adapter->rx_byte = rx_byte;
    adapter->error_epoch = error_epoch;
    return 0;
}
