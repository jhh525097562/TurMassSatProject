#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "data_transfer.h"

int main(void)
{
    uint8_t data[495];
    uint8_t frame[DATA_TRANSFER_FRAME_LEN];
    const uint32_t expected[] = {0xFFFFFEU, 0xFFFFFFU, 0x000000U};
    uint32_t i;

    memset(data, 0x5A, sizeof(data));
    DataTransfer_TestReset();
    DataTransfer_Init();
    for (i = 0U; i < 4U; i++) {
        assert(DataTransfer_AppendBytes(3U, data, sizeof(data)) == 0);
    }
    assert(DataTransfer_StartTransmit() == 0);
    DataTransfer_TestSetPacketSeq(expected[0]);
    for (i = 0U; i < 3U; i++) {
        uint32_t sequence;
        assert(DataTransfer_TestBuildNextFrame(frame) == 1);
        sequence = ((uint32_t)frame[6] << 16U) |
                   ((uint32_t)frame[7] << 8U) | frame[8];
        assert(sequence == expected[i]);
        printf("DT05_FRAME index=%lu seq=0x%06lX\n",
               (unsigned long)i, (unsigned long)sequence);
    }
    puts("DT05_WRAP_PASS sequence=FFFFFE,FFFFFF,000000");
    return 0;
}
