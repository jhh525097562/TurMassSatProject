#ifndef TX_FRAME_LOG_H
#define TX_FRAME_LOG_H
#include <stdint.h>

typedef enum { TX_FRAME_LOG_TM = 0, TX_FRAME_LOG_DT = 1 } TxFrameLogChannel;
void TxFrameLog_Init(void);
/* 0=unrecognized, 1=handled OK, -1=handled invalid argument. Foreground only. */
int TxFrameLog_HandleCommand(const char *line);
/* Foreground completion path only: copies bytes; performs no UART I/O. */
void TxFrameLog_Capture(TxFrameLogChannel channel, const uint8_t *frame,
                        uint16_t length, uint32_t sequence);
/* Print captured frames after transports have rearmed. */
void TxFrameLog_Process(void);
/* Platform writer: UART only, service watchdog between bounded output lines. */
void TxFrameLog_Write(const char *text);
#endif
