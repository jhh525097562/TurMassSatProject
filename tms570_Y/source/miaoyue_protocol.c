#include "miaoyue_protocol.h"

#include <string.h>

static uint8_t Sum8(const uint8_t *data, uint32_t length)
{
    uint32_t sum = 0U;
    uint32_t i;

    for (i = 0U; i < length; i++) {
        sum += data[i];
    }
    return (uint8_t)sum;
}

uint16_t MiaoyueCan_BuildId(uint8_t owner, uint8_t type, uint8_t node_addr,
                            uint8_t bus, uint8_t frame_info)
{
    return (uint16_t)((((uint16_t)owner & 0x1U) << 10U) |
                      (((uint16_t)type & 0x3U) << 8U) |
                      (((uint16_t)node_addr & 0x1FU) << 3U) |
                      (((uint16_t)bus & 0x1U) << 2U) |
                      ((uint16_t)frame_info & 0x3U));
}

int MiaoyueCan_ParseId(uint16_t id, MiaoyueCanIdFields *fields)
{
    if ((fields == 0) || ((id & ~0x7FFU) != 0U)) {
        return -1;
    }
    fields->owner = (uint8_t)((id >> 10U) & 0x1U);
    fields->type = (uint8_t)((id >> 8U) & 0x3U);
    fields->node_addr = (uint8_t)((id >> 3U) & 0x1FU);
    fields->bus = (uint8_t)((id >> 2U) & 0x1U);
    fields->frame_info = (uint8_t)(id & 0x3U);
    return 0;
}

static int BuildFrame(MiaoyueCanFrame *frame, uint8_t owner, uint8_t type,
                      uint8_t node_addr, uint8_t bus, uint8_t info,
                      const uint8_t *data, uint8_t dlc)
{
    if ((frame == 0) || ((dlc != 0U) && (data == 0)) || (dlc > 8U)) {
        return -1;
    }
    frame->id = MiaoyueCan_BuildId(owner, type, node_addr, bus, info);
    frame->dlc = dlc;
    memset(frame->data, 0, sizeof(frame->data));
    if (dlc != 0U) {
        memcpy(frame->data, data, dlc);
    }
    return 0;
}

int MiaoyueCan_PackApplicationData(uint8_t owner, uint8_t type, uint8_t node_addr,
                                   uint8_t bus, const uint8_t *data,
                                   uint32_t data_length, MiaoyueCanFrame *frames,
                                   uint32_t frame_capacity, uint32_t *frame_count)
{
    uint32_t offset;
    uint32_t index;
    uint8_t first[8];
    uint8_t last[8];
    uint32_t remaining;
    uint32_t chunk;

    if ((frame_count == 0) || (frames == 0) ||
        ((data_length != 0U) && (data == 0)) ||
        (data_length > MIAOYUE_CAN_MAX_DATA_LEN)) {
        return -1;
    }
    *frame_count = 0U;

    if (data_length <= 8U) {
        if (frame_capacity < 1U) {
            return -1;
        }
        if (BuildFrame(&frames[0], owner, type, node_addr, bus,
                       MIAOYUE_CAN_FRAME_SINGLE, data, (uint8_t)data_length) != 0) {
            return -1;
        }
        *frame_count = 1U;
        return 0;
    }

    remaining = data_length;
    index = 0U;
    if (frame_capacity < 2U) {
        return -1;
    }

    first[0] = (uint8_t)data_length;
    first[1] = (uint8_t)(data_length >> 8U);
    memcpy(&first[2], data, 6U);
    if (BuildFrame(&frames[index], owner, type, node_addr, bus,
                   MIAOYUE_CAN_FRAME_FIRST, first, 8U) != 0) {
        return -1;
    }
    index++;
    offset = 6U;
    remaining -= 6U;

    while (remaining > 7U) {
        if (index >= frame_capacity) {
            return -1;
        }
        if (BuildFrame(&frames[index], owner, type, node_addr, bus,
                       MIAOYUE_CAN_FRAME_MIDDLE, &data[offset], 8U) != 0) {
            return -1;
        }
        index++;
        offset += 8U;
        remaining -= 8U;
    }

    if (index >= frame_capacity) {
        return -1;
    }
    chunk = remaining;
    memset(last, 0, sizeof(last));
    if (chunk != 0U) {
        memcpy(last, &data[offset], chunk);
    }
    last[chunk] = (uint8_t)(Sum8(first, 2U) + Sum8(data, data_length));
    if (BuildFrame(&frames[index], owner, type, node_addr, bus,
                   MIAOYUE_CAN_FRAME_LAST, last, (uint8_t)(chunk + 1U)) != 0) {
        return -1;
    }
    index++;
    *frame_count = index;
    return 0;
}

int MiaoyueCan_UnpackApplicationData(const MiaoyueCanFrame *frames,
                                     uint32_t frame_count, uint8_t *data,
                                     uint32_t data_capacity,
                                     uint32_t *data_length)
{
    MiaoyueCanIdFields fields;
    uint32_t expected;
    uint32_t copied;
    uint32_t i;
    uint32_t payload_len;
    uint8_t expected_sum;

    if ((frames == 0) || (data == 0) || (data_length == 0) || (frame_count == 0U)) {
        return -1;
    }
    *data_length = 0U;

    if (MiaoyueCan_ParseId(frames[0].id, &fields) != 0) {
        return -1;
    }
    if (fields.frame_info == MIAOYUE_CAN_FRAME_SINGLE) {
        if ((frame_count != 1U) || (frames[0].dlc > data_capacity)) {
            return -1;
        }
        memcpy(data, frames[0].data, frames[0].dlc);
        *data_length = frames[0].dlc;
        return 0;
    }
    if ((fields.frame_info != MIAOYUE_CAN_FRAME_FIRST) || (frames[0].dlc != 8U)) {
        return -1;
    }
    expected = ((uint32_t)frames[0].data[1] << 8U) | frames[0].data[0];
    if ((expected > data_capacity) || (expected > MIAOYUE_CAN_MAX_DATA_LEN)) {
        return -1;
    }
    copied = 0U;
    payload_len = (expected < 6U) ? expected : 6U;
    memcpy(data, &frames[0].data[2], payload_len);
    copied += payload_len;

    for (i = 1U; i < frame_count; i++) {
        MiaoyueCanIdFields next;

        if ((MiaoyueCan_ParseId(frames[i].id, &next) != 0) ||
            (next.owner != fields.owner) || (next.type != fields.type) ||
            (next.node_addr != fields.node_addr) ||
            (next.bus != fields.bus)) {
            return -1;
        }
        if (next.frame_info == MIAOYUE_CAN_FRAME_MIDDLE) {
            if ((frames[i].dlc != 8U) || ((copied + 8U) > expected)) {
                return -1;
            }
            memcpy(&data[copied], frames[i].data, 8U);
            copied += 8U;
        } else if (next.frame_info == MIAOYUE_CAN_FRAME_LAST) {
            if (i != (frame_count - 1U)) {
                return -1;
            }
            if ((frames[i].dlc == 0U) || ((copied + (uint32_t)frames[i].dlc - 1U) != expected)) {
                return -1;
            }
            if (frames[i].dlc > 1U) {
                memcpy(&data[copied], frames[i].data, (uint32_t)frames[i].dlc - 1U);
            }
            expected_sum = (uint8_t)(((expected >> 8U) & 0xFFU) + (expected & 0xFFU) + Sum8(data, expected));
            if (frames[i].data[frames[i].dlc - 1U] != expected_sum) {
                return -1;
            }
            *data_length = expected;
            return 0;
        } else {
            return -1;
        }
    }
    return -1;
}

int MiaoyueRs422_BuildDownlinkFrame(uint32_t frame_count,
                                    const uint8_t *data, uint32_t data_length,
                                    uint8_t *frame)
{
    if ((frame == 0) || ((data_length != 0U) && (data == 0)) ||
        (data_length > MIAOYUE_RS422_DOWNLINK_PAYLOAD_SIZE)) {
        return -1;
    }
    memset(frame, 0xAA, MIAOYUE_RS422_FRAME_SIZE);
    frame[0] = MIAOYUE_RS422_SYNC0;
    frame[1] = MIAOYUE_RS422_SYNC1;
    frame[2] = MIAOYUE_RS422_SYNC2;
    frame[3] = MIAOYUE_RS422_SYNC3;
    frame[4] = MIAOYUE_RS422_PROTOCOL;
    frame[5] = MIAOYUE_RS422_TYPE_ANTENNA;
    frame[6] = (uint8_t)(frame_count >> 16U);
    frame[7] = (uint8_t)(frame_count >> 8U);
    frame[8] = (uint8_t)frame_count;
    frame[9] = MIAOYUE_RS422_SIGNAL_DOWNLINK;
    frame[10] = (uint8_t)(data_length >> 8U);
    frame[11] = (uint8_t)data_length;
    if (data_length != 0U) {
        memcpy(&frame[12], data, data_length);
    }
    frame[895] = Sum8(&frame[4], 891U);
    return 0;
}

int MiaoyueRs422_ParseUploadFrame(const uint8_t *frame, uint8_t *data,
                                  uint32_t data_capacity, uint32_t *data_length,
                                  uint32_t *frame_count, uint8_t *data_type)
{
    if ((frame == 0) || (data == 0) || (data_length == 0) ||
        (frame_count == 0) || (data_type == 0) ||
        (data_capacity < MIAOYUE_RS422_UPLOAD_PAYLOAD_SIZE)) {
        return -1;
    }
    if ((frame[0] != MIAOYUE_RS422_SYNC0) || (frame[1] != MIAOYUE_RS422_SYNC1) ||
        (frame[2] != MIAOYUE_RS422_SYNC2) || (frame[3] != MIAOYUE_RS422_SYNC3) ||
        (frame[4] != MIAOYUE_RS422_PROTOCOL) ||
        (frame[9] != MIAOYUE_RS422_SIGNAL_UPLOAD) ||
        (frame[10] != MIAOYUE_RS422_DEST_ANTENNA)) {
        return -1;
    }
    if ((frame[5] != MIAOYUE_RS422_TYPE_UPLOAD_EMPTY) &&
        (frame[5] != MIAOYUE_RS422_TYPE_UPLOAD_VALID)) {
        return -1;
    }
    if (frame[895] != Sum8(&frame[4], 891U)) {
        return -1;
    }
    *data_type = frame[5];
    *frame_count = ((uint32_t)frame[6] << 16U) | ((uint32_t)frame[7] << 8U) | frame[8];
    *data_length = MIAOYUE_RS422_UPLOAD_PAYLOAD_SIZE;
    memcpy(data, &frame[11], MIAOYUE_RS422_UPLOAD_PAYLOAD_SIZE);
    return 0;
}
