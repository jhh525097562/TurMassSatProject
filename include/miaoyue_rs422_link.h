#ifndef MIAOYUE_RS422_LINK_H
#define MIAOYUE_RS422_LINK_H

#include <stdint.h>

#include "miaoyue_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_RS422_LINK_OK = 0,
    MIAOYUE_RS422_LINK_ERR = -1
} MiaoyueRs422LinkStatus;

typedef struct {
    int (*transmit)(void *user, const uint8_t *frame);
    void *user;
    uint32_t frame_count;
    uint32_t bytes_sent;
    uint32_t error_count;
} MiaoyueRs422LinkContext;

void MiaoyueRs422Link_Init(MiaoyueRs422LinkContext *context,
                           int (*transmit)(void *user, const uint8_t *frame),
                           void *user);
int MiaoyueRs422Link_SendData(MiaoyueRs422LinkContext *context,
                              const uint8_t *data,
                              uint32_t length);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_LINK_H */
