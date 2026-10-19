#include "miaoyue_rs422_link.h"

#include <string.h>

void MiaoyueRs422Link_Init(MiaoyueRs422LinkContext *context,
                           int (*transmit)(void *user, const uint8_t *frame),
                           void *user)
{
    if (context != 0) {
        (void)memset(context, 0, sizeof(*context));
        context->transmit = transmit;
        context->user = user;
    }
}

int MiaoyueRs422Link_SendData(MiaoyueRs422LinkContext *context,
                              const uint8_t *data,
                              uint32_t length)
{
    uint8_t frame[MIAOYUE_RS422_FRAME_SIZE];
    uint32_t offset = 0U;
    uint32_t chunk;

    if ((context == 0) || (context->transmit == 0) ||
        ((length != 0U) && (data == 0))) {
        if (context != 0) {
            context->error_count++;
        }
        return MIAOYUE_RS422_LINK_ERR;
    }

    while (offset < length) {
        chunk = length - offset;
        if (chunk > MIAOYUE_RS422_DOWNLINK_PAYLOAD_SIZE) {
            chunk = MIAOYUE_RS422_DOWNLINK_PAYLOAD_SIZE;
        }
        if (MiaoyueRs422_BuildDownlinkFrame(context->frame_count,
                                            &data[offset],
                                            chunk,
                                            frame) != 0) {
            context->error_count++;
            return MIAOYUE_RS422_LINK_ERR;
        }
        if (context->transmit(context->user, frame) != 0) {
            context->error_count++;
            return MIAOYUE_RS422_LINK_ERR;
        }
        context->frame_count = (context->frame_count + 1U) & 0x00FFFFFFUL;
        context->bytes_sent += chunk;
        offset += chunk;
    }

    return MIAOYUE_RS422_LINK_OK;
}
