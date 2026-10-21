#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "can.h"
#include "miaoyue_can_link.h"

canBASE_t mock_can1;
canBASE_t mock_can2;

uint32 canGetData(canBASE_t *node, uint32 messageBox, uint8 *data)
{
    uint32_t i;
    (void)node;
    (void)messageBox;
    for (i = 0U; i < 8U; i++) {
        data[i] = 0U;
    }
    return 1U;
}

void TK8710DelayUs(uint32_t microseconds)
{
    (void)microseconds;
}

int MiaoyueRuntime_ProcessCanFrame(MiaoyueRuntimeContext *context,
                                   const MiaoyueAdpOps *ops,
                                   const MiaoyueCanFrame *frame)
{
    (void)context;
    (void)ops;
    (void)frame;
    return MIAOYUE_RUNTIME_ERROR;
}

void canMessageNotification(canBASE_t *node, uint32 messageBox);

int main(void)
{
    MiaoyueCanLinkContext link;
    MiaoyueCanFrame frame = {0};

    MiaoyueCanLink_Init(&link, 0, 0);
    MiaoyueCanLink_SetHalTransmit(&link, canREG1, canREG2, 1U);
    frame.id = MiaoyueCan_BuildId(MIAOYUE_CAN_OWNER_SLAVE,
                                  MIAOYUE_CAN_TYPE_CONTROL,
                                  MIAOYUE_CAN_NODE_ANTENNA,
                                  MIAOYUE_CAN_BUS_B,
                                  MIAOYUE_CAN_FRAME_SINGLE);
    frame.dlc = 1U;
    frame.data[0] = 0x66U;
    assert(link.transmit(link.transmit_user, &frame) == 0);
    assert(mock_can2.IF1NO == 1U && mock_can1.IF1NO == 0U);
    assert(mock_can2.IF1ARB == (0xA0000000UL | ((uint32_t)frame.id << 18U)));
    assert(mock_can2.IF1DATx[3] == 0x66U);

    frame.id = MiaoyueCan_BuildId(MIAOYUE_CAN_OWNER_SLAVE,
                                  MIAOYUE_CAN_TYPE_CONTROL,
                                  MIAOYUE_CAN_NODE_ANTENNA,
                                  MIAOYUE_CAN_BUS_A,
                                  MIAOYUE_CAN_FRAME_SINGLE);
    assert(link.transmit(link.transmit_user, &frame) == 0);
    assert(mock_can1.IF1NO == 1U);
    assert(mock_can1.IF1ARB == (0xA0000000UL | ((uint32_t)frame.id << 18U)));

    frame.id = 0x800U;
    assert(link.transmit(link.transmit_user, &frame) != 0);

    MiaoyueCanLink_SetActiveContext(&link);
    mock_can1.IF2ARB = (uint32_t)MiaoyueCan_BuildId(1U, 0U, 0x15U,
                                                    MIAOYUE_CAN_BUS_B, 0U) << 18U;
    mock_can1.IF2MCTL = 1U;
    canMessageNotification(canREG1, 2U);
    assert(link.queue_count == 0U);

    mock_can1.IF2ARB = (uint32_t)MiaoyueCan_BuildId(1U, 0U, 0x15U,
                                                    MIAOYUE_CAN_BUS_A, 0U) << 18U;
    canMessageNotification(canREG1, 2U);
    assert(link.queue_count == 1U);
    assert(link.queue[0].id == MiaoyueCan_BuildId(1U, 0U, 0x15U,
                                                 MIAOYUE_CAN_BUS_A, 0U));

    mock_can2.IF2ARB = (uint32_t)MiaoyueCan_BuildId(1U, 0U, 0x15U,
                                                    MIAOYUE_CAN_BUS_B, 0U) << 18U;
    mock_can2.IF2MCTL = 1U;
    canMessageNotification(canREG2, 2U);
    assert(link.queue_count == 2U);
    assert(link.queue[1].id == MiaoyueCan_BuildId(1U, 0U, 0x15U,
                                                 MIAOYUE_CAN_BUS_B, 0U));
    puts("CAN_HAL_PASS");
    return 0;
}
