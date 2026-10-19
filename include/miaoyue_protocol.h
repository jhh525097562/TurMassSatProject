#ifndef MIAOYUE_PROTOCOL_H
#define MIAOYUE_PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MIAOYUE_CAN_NODE_ANTENNA 0x15U

#define MIAOYUE_CAN_OWNER_SLAVE  0U
#define MIAOYUE_CAN_OWNER_MASTER 1U

#define MIAOYUE_CAN_TYPE_CONTROL   0U
#define MIAOYUE_CAN_TYPE_BROADCAST 1U
#define MIAOYUE_CAN_TYPE_BUS       2U
#define MIAOYUE_CAN_TYPE_POLL      3U

#define MIAOYUE_CAN_BUS_A 0U
#define MIAOYUE_CAN_BUS_B 1U

#define MIAOYUE_CAN_FRAME_SINGLE 0U
#define MIAOYUE_CAN_FRAME_FIRST  1U
#define MIAOYUE_CAN_FRAME_MIDDLE 2U
#define MIAOYUE_CAN_FRAME_LAST   3U

#define MIAOYUE_CAN_MAX_DATA_LEN 1024U
#define MIAOYUE_CAN_FRAME_DATA_SIZE 8U

#define MIAOYUE_RS422_FRAME_SIZE 896U
#define MIAOYUE_RS422_DOWNLINK_PAYLOAD_SIZE 883U
#define MIAOYUE_RS422_UPLOAD_PAYLOAD_SIZE 884U

#define MIAOYUE_RS422_SYNC0 0x1AU
#define MIAOYUE_RS422_SYNC1 0xCFU
#define MIAOYUE_RS422_SYNC2 0xFCU
#define MIAOYUE_RS422_SYNC3 0x1DU
#define MIAOYUE_RS422_PROTOCOL 0x43U
#define MIAOYUE_RS422_TYPE_ANTENNA 0x16U
#define MIAOYUE_RS422_TYPE_UPLOAD_EMPTY 0x00U
#define MIAOYUE_RS422_TYPE_UPLOAD_VALID 0x2AU
#define MIAOYUE_RS422_SIGNAL_DOWNLINK 0xAAU
#define MIAOYUE_RS422_SIGNAL_UPLOAD 0x00U
#define MIAOYUE_RS422_DEST_ANTENNA 0x16U

typedef struct {
    uint16_t id;
    uint8_t dlc;
    uint8_t data[MIAOYUE_CAN_FRAME_DATA_SIZE];
} MiaoyueCanFrame;

typedef struct {
    uint8_t owner;
    uint8_t type;
    uint8_t node_addr;
    uint8_t bus;
    uint8_t frame_info;
} MiaoyueCanIdFields;

uint16_t MiaoyueCan_BuildId(uint8_t owner, uint8_t type, uint8_t node_addr,
                            uint8_t bus, uint8_t frame_info);
int MiaoyueCan_ParseId(uint16_t id, MiaoyueCanIdFields *fields);
int MiaoyueCan_PackApplicationData(uint8_t owner, uint8_t type, uint8_t node_addr,
                                   uint8_t bus, const uint8_t *data,
                                   uint32_t data_length, MiaoyueCanFrame *frames,
                                   uint32_t frame_capacity, uint32_t *frame_count);
int MiaoyueCan_UnpackApplicationData(const MiaoyueCanFrame *frames,
                                     uint32_t frame_count, uint8_t *data,
                                     uint32_t data_capacity,
                                     uint32_t *data_length);

int MiaoyueRs422_BuildDownlinkFrame(uint32_t frame_count,
                                    const uint8_t *data, uint32_t data_length,
                                    uint8_t *frame);
int MiaoyueRs422_ParseUploadFrame(const uint8_t *frame, uint8_t *data,
                                  uint32_t data_capacity, uint32_t *data_length,
                                  uint32_t *frame_count, uint8_t *data_type);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_PROTOCOL_H */
