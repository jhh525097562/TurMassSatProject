#include "miaoyue_tts.h"

#include <string.h>

void MiaoyueTts_CanRxInit(MiaoyueTtsCanRx *rx)
{
    if (rx != 0) {
        rx->last_error = MIAOYUE_TTS_OK;
    }
}

int MiaoyueTts_ParseCanCommand(const uint8_t *data, uint32_t length,
                               uint8_t bus, MiaoyueTtsCommand *command)
{
    if ((data == 0) || (command == 0)) {
        return MIAOYUE_TTS_ERR_ARG;
    }
    if (length != MIAOYUE_TTS_CAN_COMMAND_SIZE) {
        return MIAOYUE_TTS_ERR_LENGTH;
    }
    if (data[0] != 0x76U) {
        return MIAOYUE_TTS_ERR_HEADER;
    }

    memset(command, 0, sizeof(*command));
    memcpy(command->raw, data, MIAOYUE_TTS_CAN_COMMAND_SIZE);
    command->command = data[1];
    memcpy(command->params, &data[2], sizeof(command->params));
    command->bus = bus;
    return MIAOYUE_TTS_OK;
}

int MiaoyueTts_CanRxAccept(MiaoyueTtsCanRx *rx, const MiaoyueCanFrame *frame,
                           MiaoyueTtsCommand *command)
{
    MiaoyueCanIdFields fields;
    int status;

    if (rx == 0) {
        return MIAOYUE_TTS_RX_ERROR;
    }
    if ((frame == 0) || (command == 0)) {
        rx->last_error = MIAOYUE_TTS_ERR_ARG;
        return MIAOYUE_TTS_RX_ERROR;
    }
    if (MiaoyueCan_ParseId(frame->id, &fields) != 0) {
        rx->last_error = MIAOYUE_TTS_ERR_FRAME;
        return MIAOYUE_TTS_RX_ERROR;
    }
    if ((fields.owner != MIAOYUE_CAN_OWNER_MASTER) ||
        (fields.type != MIAOYUE_CAN_TYPE_CONTROL) ||
        (fields.node_addr != MIAOYUE_CAN_NODE_ANTENNA)) {
        rx->last_error = MIAOYUE_TTS_ERR_FRAME;
        return MIAOYUE_TTS_RX_ERROR;
    }
    if (fields.frame_info != MIAOYUE_CAN_FRAME_SINGLE) {
        rx->last_error = MIAOYUE_TTS_ERR_FRAME;
        return MIAOYUE_TTS_RX_ERROR;
    }

    status = MiaoyueTts_ParseCanCommand(frame->data, frame->dlc,
                                        fields.bus, command);
    rx->last_error = status;
    return (status == MIAOYUE_TTS_OK) ? MIAOYUE_TTS_RX_COMMAND : MIAOYUE_TTS_RX_ERROR;
}

int MiaoyueTts_PackTelemetry(uint8_t bus, const uint8_t *telemetry,
                             uint32_t telemetry_length, MiaoyueCanFrame *frames,
                             uint32_t frame_capacity, uint32_t *frame_count)
{
    if ((telemetry == 0) || (telemetry_length != MIAOYUE_TTS_TELEMETRY_SIZE)) {
        return MIAOYUE_TTS_ERR_ARG;
    }
    return MiaoyueCan_PackApplicationData(MIAOYUE_CAN_OWNER_SLAVE,
                                         MIAOYUE_CAN_TYPE_POLL,
                                         MIAOYUE_CAN_NODE_ANTENNA,
                                         bus,
                                         telemetry,
                                         telemetry_length,
                                         frames,
                                         frame_capacity,
                                         frame_count);
}
