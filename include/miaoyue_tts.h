#ifndef MIAOYUE_TTS_H
#define MIAOYUE_TTS_H

#include <stdint.h>
#include "miaoyue_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MIAOYUE_TTS_CAN_COMMAND_SIZE 8U
#define MIAOYUE_TTS_TELEMETRY_SIZE 144U

typedef enum {
    MIAOYUE_TTS_RX_COMMAND = 1,
    MIAOYUE_TTS_RX_ERROR = -1
} MiaoyueTtsRxResult;

typedef enum {
    MIAOYUE_TTS_OK = 0,
    MIAOYUE_TTS_ERR_ARG = -1,
    MIAOYUE_TTS_ERR_HEADER = -2,
    MIAOYUE_TTS_ERR_LENGTH = -3,
    MIAOYUE_TTS_ERR_FRAME = -5
} MiaoyueTtsStatus;

typedef struct {
    uint8_t raw[MIAOYUE_TTS_CAN_COMMAND_SIZE];
    uint8_t command;
    uint8_t params[6];
    uint8_t bus;
} MiaoyueTtsCommand;

typedef struct {
    int32_t last_error;
} MiaoyueTtsCanRx;

void MiaoyueTts_CanRxInit(MiaoyueTtsCanRx *rx);
int MiaoyueTts_ParseCanCommand(const uint8_t *data, uint32_t length,
                               uint8_t bus, MiaoyueTtsCommand *command);
int MiaoyueTts_CanRxAccept(MiaoyueTtsCanRx *rx, const MiaoyueCanFrame *frame,
                           MiaoyueTtsCommand *command);
int MiaoyueTts_PackTelemetry(uint8_t bus, const uint8_t *telemetry,
                             uint32_t telemetry_length, MiaoyueCanFrame *frames,
                             uint32_t frame_capacity, uint32_t *frame_count);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_TTS_H */
