#include "miaoyue_can_link.h"

#include <string.h>

#define MIAOYUE_CAN_IFARB_XTD 0x40000000UL
#define MIAOYUE_CAN_IFARB_DIR 0x20000000UL

#if defined(PLATFORM_TMS570)
#include "can.h"
#include "tk8710_hal.h"

#define MIAOYUE_CAN_IFCMD_WRNRD 0x80U
#define MIAOYUE_CAN_IFCMD_ARB 0x20U
#define MIAOYUE_CAN_IFCMD_CONTROL 0x10U
#define MIAOYUE_CAN_IFCMD_TXRQST 0x04U
#define MIAOYUE_CAN_IFCMD_DATAA 0x02U
#define MIAOYUE_CAN_IFCMD_DATAB 0x01U
#define MIAOYUE_CAN_IFARB_MSGVAL 0x80000000UL
#define MIAOYUE_CAN_IFMCTL_TXRQST 0x00000100UL
#define MIAOYUE_CAN_IFMCTL_EOB 0x00000080UL
#define MIAOYUE_CAN_IF_READY_TIMEOUT 1000000UL
#define MIAOYUE_CAN_TX_READY_TIMEOUT 1000000UL

static const uint32_t s_miaoyueCanByteOrder[8U] = {3U, 2U, 1U, 0U, 7U, 6U, 5U, 4U};
#endif

static MiaoyueCanLinkContext *g_activeContext;

void MiaoyueCanLink_DeferControl(MiaoyueCanLinkContext *context, uint8_t defer)
{
    if (context != 0) context->defer_control = defer;
}

uint16_t MiaoyueCanLink_NormalizeStandardId(uint32_t arbitration_id)
{
    if ((arbitration_id & 0x1FFC0000UL) != 0UL) {
        return (uint16_t)((arbitration_id >> 18U) & 0x7FFUL);
    }
    return (uint16_t)(arbitration_id & 0x7FFUL);
}

int MiaoyueCanLink_NormalizeReceivedArbitration(uint32_t arbitration_id,
                                                uint16_t *id)
{
    if ((id == 0) ||
        ((arbitration_id &
          (MIAOYUE_CAN_IFARB_XTD | MIAOYUE_CAN_IFARB_DIR)) != 0U)) {
        return -1;
    }
    *id = MiaoyueCanLink_NormalizeStandardId(arbitration_id);
    return 0;
}

int MiaoyueCanLink_FrameMatchesBus(uint16_t id, uint8_t physical_bus)
{
    MiaoyueCanIdFields fields;

    return ((physical_bus <= MIAOYUE_CAN_BUS_B) &&
            (MiaoyueCan_ParseId(id, &fields) == 0) &&
            (fields.bus == physical_bus)) ? 1 : 0;
}

void MiaoyueCanLink_SetActiveContext(MiaoyueCanLinkContext *context)
{
    g_activeContext = context;
}

void MiaoyueCanLink_Init(MiaoyueCanLinkContext *context,
                         MiaoyueRuntimeContext *runtime,
                         const MiaoyueAdpOps *ops)
{
    if (context != 0) {
        (void)memset(context, 0, sizeof(*context));
        context->runtime = runtime;
        context->ops = ops;
    }
}

int MiaoyueCanLink_AcceptFrame(MiaoyueCanLinkContext *context,
                               uint16_t id,
                               uint8_t dlc,
                               const uint8_t *data)
{
    MiaoyueCanFrame frame;
    MiaoyueCanIdFields fields;
    MiaoyueTtsCommand command;
    MiaoyueCanFrame reply;
    uint8_t telemetry[MIAOYUE_TTS_TELEMETRY_SIZE];
    uint8_t broadcast[38];
    uint32_t broadcast_length = 0U;
    uint8_t *pending_count;
    uint32_t i;
    int result;

    if ((context == 0) || (context->runtime == 0) || (context->ops == 0) ||
        (data == 0) || (dlc > MIAOYUE_CAN_FRAME_DATA_SIZE)) {
        if (context != 0) {
            context->error_count++;
            context->last_result = MIAOYUE_CAN_LINK_ERROR;
        }
        return MIAOYUE_CAN_LINK_ERROR;
    }

    (void)memset(&frame, 0, sizeof(frame));
    frame.id = id;
    frame.dlc = dlc;
    (void)memcpy(frame.data, data, dlc);

    context->rx_count++;
    context->last_id = id;
    context->last_dlc = dlc;

    if ((MiaoyueCan_ParseId(id, &fields) != 0) ||
        (fields.owner != MIAOYUE_CAN_OWNER_MASTER)) {
        goto invalid;
    }
    if ((fields.type == MIAOYUE_CAN_TYPE_POLL) &&
        (fields.node_addr == MIAOYUE_CAN_NODE_ANTENNA) &&
        (fields.frame_info == MIAOYUE_CAN_FRAME_SINGLE)) {
        if ((dlc != 2U) || (data[0] != 0x22U) || (data[1] != 0x01U) ||
            (context->build_telemetry == 0)) {
            goto invalid;
        }
        context->poll_count++;
        context->last_valid_bus = fields.bus;
        context->runtime->command_count++;
        if ((context->build_telemetry(context->telemetry_user, telemetry,
                                      sizeof(telemetry)) != 0) ||
            (MiaoyueCanLink_SendTelemetry(context, fields.bus, telemetry,
                                          sizeof(telemetry)) != MIAOYUE_CAN_LINK_EXECUTED)) {
            goto invalid;
        }
        context->last_result = MIAOYUE_CAN_LINK_EXECUTED;
        return MIAOYUE_CAN_LINK_EXECUTED;
    }
    if ((fields.type == MIAOYUE_CAN_TYPE_BUS) &&
        (fields.node_addr == MIAOYUE_CAN_NODE_ANTENNA) &&
        (fields.frame_info == MIAOYUE_CAN_FRAME_SINGLE)) {
        if ((dlc != 1U) || (data[0] != 0x55U) ||
            (context->recover_bus == 0) ||
            (context->recover_bus(context->recover_user) != 0)) {
            goto invalid;
        }
        (void)memset(&reply, 0, sizeof(reply));
        reply.id = MiaoyueCan_BuildId(MIAOYUE_CAN_OWNER_SLAVE,
                                      MIAOYUE_CAN_TYPE_BUS,
                                      MIAOYUE_CAN_NODE_ANTENNA,
                                      fields.bus, MIAOYUE_CAN_FRAME_SINGLE);
        reply.dlc = 1U;
        reply.data[0] = 0x66U;
        if ((context->transmit == 0) ||
            (context->transmit(context->transmit_user, &reply) != 0)) {
            goto invalid;
        }
        context->tx_count++;
        context->recovery_count++;
        context->last_valid_bus = fields.bus;
        context->last_result = MIAOYUE_CAN_LINK_EXECUTED;
        return MIAOYUE_CAN_LINK_EXECUTED;
    }
    if ((fields.type == MIAOYUE_CAN_TYPE_BROADCAST) &&
        (fields.node_addr == 0U)) {
        pending_count = &context->broadcast_frame_count[fields.bus];
        if (fields.frame_info == MIAOYUE_CAN_FRAME_SINGLE) {
            *pending_count = 0U;
            if ((dlc != 8U) || (data[0] != 0xAAU) ||
                (context->ops->set_utc_seconds == 0)) {
                goto invalid;
            }
            context->ops->set_utc_seconds(context->ops->user,
                (uint32_t)data[2] | ((uint32_t)data[3] << 8U) |
                ((uint32_t)data[4] << 16U) | ((uint32_t)data[5] << 24U));
        } else {
            if (fields.frame_info == MIAOYUE_CAN_FRAME_FIRST) {
                *pending_count = 0U;
                if ((dlc != 8U) ||
                    (((uint32_t)data[1] << 8U) | data[0]) > sizeof(broadcast)) {
                    goto invalid;
                }
            } else if ((*pending_count == 0U) || (*pending_count >= 6U)) {
                goto invalid;
            }
            context->broadcast_frames[fields.bus][*pending_count] = frame;
            (*pending_count)++;
            if (fields.frame_info == MIAOYUE_CAN_FRAME_LAST) {
                if (MiaoyueCan_UnpackApplicationData(
                    context->broadcast_frames[fields.bus], *pending_count,
                    broadcast, sizeof(broadcast), &broadcast_length) != 0) {
                    *pending_count = 0U;
                    goto invalid;
                }
                *pending_count = 0U;
                if ((broadcast_length == sizeof(context->orbit)) &&
                    (broadcast[0] == 0xBBU)) {
                    (void)memcpy(context->orbit, broadcast, broadcast_length);
                    context->orbit_valid = 1U;
                } else if ((broadcast_length == sizeof(context->attitude)) &&
                           (broadcast[0] == 0xCCU)) {
                    (void)memcpy(context->attitude, broadcast, broadcast_length);
                    context->attitude_valid = 1U;
                } else {
                    goto invalid;
                }
            }
        }
        context->broadcast_count++;
        context->last_valid_bus = fields.bus;
        context->last_result = MIAOYUE_CAN_LINK_EXECUTED;
        return MIAOYUE_CAN_LINK_EXECUTED;
    }
    if ((fields.type != MIAOYUE_CAN_TYPE_CONTROL) ||
        (fields.node_addr != MIAOYUE_CAN_NODE_ANTENNA) ||
        (MiaoyueTts_CanRxAccept(&context->runtime->can_rx, &frame,
                                &command) != MIAOYUE_TTS_RX_COMMAND) ||
        (command.command == 0x0FU)) {
        goto invalid;
    }
    if (context->defer_control != 0U &&
        context->queue_count >= MIAOYUE_CAN_LINK_QUEUE_CAPACITY) {
        context->queue_overflow_count++;
        goto invalid;
    }
    (void)memset(&reply, 0, sizeof(reply));
    reply.id = MiaoyueCan_BuildId(MIAOYUE_CAN_OWNER_SLAVE,
                                  MIAOYUE_CAN_TYPE_CONTROL,
                                  MIAOYUE_CAN_NODE_ANTENNA,
                                  fields.bus, MIAOYUE_CAN_FRAME_SINGLE);
    reply.dlc = 8U;
    reply.data[0] = 0x76U;
    reply.data[1] = 0x0FU;
    reply.data[2] = command.command;
    for (i = 3U; i < 8U; i++) {
        reply.data[i] = 0xAAU;
    }
    if ((context->transmit == 0) ||
        (context->transmit(context->transmit_user, &reply) != 0)) {
        goto invalid;
    }
    context->tx_count++;
    context->last_valid_bus = fields.bus;

    if (context->defer_control != 0U) {
        uint8_t queued_at = context->queue_tail;
        result = MiaoyueCanLink_QueueFrame(context, id, dlc, data);
        if (result == MIAOYUE_CAN_LINK_PENDING) {
            context->queue_acknowledged[queued_at] = 1U;
        }
        return result;
    }

    result = MiaoyueRuntime_ProcessCanFrame(context->runtime, context->ops, &frame);
    if (result == MIAOYUE_RUNTIME_EXECUTED) {
        context->last_result = MIAOYUE_CAN_LINK_EXECUTED;
        return MIAOYUE_CAN_LINK_EXECUTED;
    }
    context->last_result = MIAOYUE_CAN_LINK_ERROR;
    return MIAOYUE_CAN_LINK_ERROR;
invalid:
    context->error_count++;
    context->last_result = MIAOYUE_CAN_LINK_ERROR;
    return MIAOYUE_CAN_LINK_ERROR;
}

void MiaoyueCanLink_SetTelemetryBuilder(MiaoyueCanLinkContext *context,
                                        int (*build)(void *, uint8_t *, uint32_t),
                                        void *user)
{
    if (context != 0) {
        context->build_telemetry = build;
        context->telemetry_user = user;
    }
}

void MiaoyueCanLink_SetRecovery(MiaoyueCanLinkContext *context,
                                int (*recover)(void *), void *user)
{
    if (context != 0) {
        context->recover_bus = recover;
        context->recover_user = user;
    }
}

int MiaoyueCanLink_QueueFrame(MiaoyueCanLinkContext *context,
                              uint16_t id,
                              uint8_t dlc,
                              const uint8_t *data)
{
    MiaoyueCanFrame *frame;

    if ((context == 0) || (data == 0) || (dlc > MIAOYUE_CAN_FRAME_DATA_SIZE)) {
        if (context != 0) {
            context->error_count++;
            context->last_result = MIAOYUE_CAN_LINK_ERROR;
        }
        return MIAOYUE_CAN_LINK_ERROR;
    }
    if (context->queue_count >= MIAOYUE_CAN_LINK_QUEUE_CAPACITY) {
        context->queue_overflow_count++;
        context->last_result = MIAOYUE_CAN_LINK_ERROR;
        return MIAOYUE_CAN_LINK_ERROR;
    }

    frame = &context->queue[context->queue_tail];
    context->queue_acknowledged[context->queue_tail] = 0U;
    (void)memset(frame, 0, sizeof(*frame));
    frame->id = id;
    frame->dlc = dlc;
    (void)memcpy(frame->data, data, dlc);
    context->queue_tail = (uint8_t)((context->queue_tail + 1U) % MIAOYUE_CAN_LINK_QUEUE_CAPACITY);
    context->queue_count++;
    context->last_result = MIAOYUE_CAN_LINK_PENDING;
    return MIAOYUE_CAN_LINK_PENDING;
}

int MiaoyueCanLink_ProcessQueued(MiaoyueCanLinkContext *context)
{
    MiaoyueCanFrame frame;
    uint8_t acknowledged;
    uint32_t processed = 0U;
    int result = MIAOYUE_CAN_LINK_PENDING;

    if (context == 0) {
        return MIAOYUE_CAN_LINK_ERROR;
    }
    if (context->defer_control != 0U) return MIAOYUE_CAN_LINK_PENDING;

    while (context->queue_count != 0U && processed++ < MIAOYUE_CAN_LINK_QUEUE_CAPACITY) {
        frame = context->queue[context->queue_head];
        acknowledged = context->queue_acknowledged[context->queue_head];
        context->queue_acknowledged[context->queue_head] = 0U;
        context->queue_head = (uint8_t)((context->queue_head + 1U) % MIAOYUE_CAN_LINK_QUEUE_CAPACITY);
        context->queue_count--;
        if (acknowledged != 0U) {
            result = MiaoyueRuntime_ProcessCanFrame(context->runtime, context->ops, &frame);
            context->last_result = result;
        } else {
            result = MiaoyueCanLink_AcceptFrame(context, frame.id, frame.dlc, frame.data);
        }
    }
    return result;
}

void MiaoyueCanLink_SetTransmit(MiaoyueCanLinkContext *context,
                                int (*transmit)(void *user,
                                                const MiaoyueCanFrame *frame),
                                void *user)
{
    if (context != 0) {
        context->transmit = transmit;
        context->transmit_user = user;
    }
}

#if defined(PLATFORM_TMS570)
static int MiaoyueCanLink_WaitCanIf1Ready(canBASE_t *node)
{
    uint32_t timeout = MIAOYUE_CAN_IF_READY_TIMEOUT;

    while (((node->IF1STAT & 0x80U) == 0x80U) && (timeout != 0U)) {
        timeout--;
    }
    return (timeout == 0U) ? -1 : 0;
}

static int MiaoyueCanLink_WaitTxMailboxReady(canBASE_t *node,
                                             uint32_t message_box)
{
    uint32_t reg_index = (message_box - 1U) >> 5U;
    uint32_t bit_index = 1UL << ((message_box - 1U) & 0x1FU);
    uint32_t timeout = MIAOYUE_CAN_TX_READY_TIMEOUT;

    while (((node->TXRQx[reg_index] & bit_index) != 0U) && (timeout != 0U)) {
        timeout--;
    }
    return (timeout == 0U) ? -1 : 0;
}

static void WriteHalDataBytes(canBASE_t *node, const MiaoyueCanFrame *frame)
{
    uint32_t i;

    for (i = 0U; i < MIAOYUE_CAN_FRAME_DATA_SIZE; i++) {
#if ((__little_endian__ == 1) || (__LITTLE_ENDIAN__ == 1))
        node->IF1DATx[i] = (i < frame->dlc) ? frame->data[i] : 0U;
#else
        node->IF1DATx[s_miaoyueCanByteOrder[i]] = (i < frame->dlc) ? frame->data[i] : 0U;
#endif
    }
}

static int HalTransmit(void *user, const MiaoyueCanFrame *frame)
{
    MiaoyueCanLinkContext *context = (MiaoyueCanLinkContext *)user;
    MiaoyueCanIdFields fields;
    canBASE_t *node;

    if ((context == 0) || (frame == 0) ||
        (MiaoyueCan_ParseId(frame->id, &fields) != 0) ||
        (context->hal_tx_nodes[fields.bus] == 0)) {
        return -1;
    }

    node = (canBASE_t *)context->hal_tx_nodes[fields.bus];
    if (MiaoyueCanLink_WaitCanIf1Ready(node) != 0) {
        return -1;
    }
    if (MiaoyueCanLink_WaitTxMailboxReady(node, context->hal_tx_message_box) != 0) {
        return -1;
    }

    node->IF1CMD = (uint8)(MIAOYUE_CAN_IFCMD_WRNRD |
                           MIAOYUE_CAN_IFCMD_ARB |
                           MIAOYUE_CAN_IFCMD_CONTROL |
                           MIAOYUE_CAN_IFCMD_TXRQST |
                           MIAOYUE_CAN_IFCMD_DATAA |
                           MIAOYUE_CAN_IFCMD_DATAB);
    node->IF1ARB = MIAOYUE_CAN_IFARB_MSGVAL |
                   MIAOYUE_CAN_IFARB_DIR |
                   ((uint32_t)frame->id << 18U);
    node->IF1MCTL = MIAOYUE_CAN_IFMCTL_TXRQST |
                     MIAOYUE_CAN_IFMCTL_EOB |
                     (uint32_t)(frame->dlc & 0xFU);
    WriteHalDataBytes(node, frame);
    node->IF1NO = (uint8)context->hal_tx_message_box;
    if (MiaoyueCanLink_WaitCanIf1Ready(node) != 0) {
        return -1;
    }
    return MiaoyueCanLink_WaitTxMailboxReady(node,
                                             context->hal_tx_message_box);
}
#endif

void MiaoyueCanLink_SetHalTransmit(MiaoyueCanLinkContext *context,
                                   void *node_a, void *node_b,
                                   uint32_t message_box)
{
    if (context == 0) {
        return;
    }
    context->hal_tx_nodes[MIAOYUE_CAN_BUS_A] = node_a;
    context->hal_tx_nodes[MIAOYUE_CAN_BUS_B] = node_b;
    context->hal_tx_message_box = message_box;
#if defined(PLATFORM_TMS570)
    MiaoyueCanLink_SetTransmit(context, HalTransmit, context);
#else
    (void)node_a;
    (void)node_b;
    (void)message_box;
#endif
}

int MiaoyueCanLink_SendTelemetry(MiaoyueCanLinkContext *context,
                                 uint8_t bus,
                                 const uint8_t *telemetry,
                                 uint32_t telemetry_length)
{
    MiaoyueCanFrame frames[26];
    uint32_t frame_count = 0U;
    uint32_t i;

    if ((context == 0) || (context->transmit == 0) ||
        (telemetry == 0) ||
        (MiaoyueTts_PackTelemetry(bus, telemetry, telemetry_length,
                                  frames,
                                  (uint32_t)(sizeof(frames) / sizeof(frames[0])),
                                  &frame_count) != MIAOYUE_TTS_OK)) {
        if (context != 0) {
            context->tx_error_count++;
            context->last_result = MIAOYUE_CAN_LINK_ERROR;
        }
        return MIAOYUE_CAN_LINK_ERROR;
    }

    for (i = 0U; i < frame_count; i++) {
        if (context->transmit(context->transmit_user, &frames[i]) != 0) {
            context->tx_error_count++;
            context->last_result = MIAOYUE_CAN_LINK_ERROR;
            return MIAOYUE_CAN_LINK_ERROR;
        }
        context->tx_count++;
#if defined(PLATFORM_TMS570)
        if ((i + 1U) < frame_count) {
            TK8710DelayUs(120U);
        }
#endif
    }

    context->last_result = MIAOYUE_CAN_LINK_EXECUTED;
    return MIAOYUE_CAN_LINK_EXECUTED;
}

#if defined(PLATFORM_TMS570)
static uint8_t ReadLastDlcFromIf2(const canBASE_t *node)
{
    uint32_t dlc = node->IF2MCTL & 0xFU;
    return (uint8_t)dlc;
}

void canMessageNotification(canBASE_t *node, uint32 messageBox)
{
    uint8_t data[MIAOYUE_CAN_FRAME_DATA_SIZE] = {0U};
    uint32_t raw_id;
    uint16_t id;
    uint8_t dlc;
    uint8_t physical_bus;

    if ((g_activeContext == 0) ||
        ((node != canREG1) && (node != canREG2))) {
        return;
    }
    physical_bus = (node == canREG1) ? MIAOYUE_CAN_BUS_A : MIAOYUE_CAN_BUS_B;

    if (canGetData(node, messageBox, data) == 0U) {
        return;
    }

    dlc = ReadLastDlcFromIf2(node);
    raw_id = node->IF2ARB;
    if ((MiaoyueCanLink_NormalizeReceivedArbitration(raw_id, &id) != 0) ||
        (MiaoyueCanLink_FrameMatchesBus(id, physical_bus) == 0)) {
        return;
    }
    (void)MiaoyueCanLink_QueueFrame(g_activeContext,
                                    id,
                                    dlc,
                                    data);
}
#endif
