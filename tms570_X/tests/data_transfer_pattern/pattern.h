#ifndef DATA_TRANSFER_PATTERN_TEST_H
#define DATA_TRANSFER_PATTERN_TEST_H

#include <stdint.h>

#define DATA_TRANSFER_PATTERN_PERIOD_MS 5000U
#define DATA_TRANSFER_PATTERN_BYTES 512U
#define DATA_TRANSFER_PATTERN_TYPE 0x7DU

void DataTransferPatternTest_Init(uint32_t nowMs);
/* Foreground only: 0 = not due, 1 = queued, -1 = append failed.
 * A failed or delayed attempt is never retried before another five seconds. */
int DataTransferPatternTest_Process(uint32_t nowMs);

#endif
