#ifndef MIAOYUE_CAN_LINK_H
#define MIAOYUE_CAN_LINK_H

#include <stdint.h>

#include "miaoyue_runtime.h"

#define MIAOYUE_CAN_LINK_QUEUE_CAPACITY 8U

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_CAN_LINK_ERROR = -1,
    MIAOYUE_CAN_LINK_PENDING = 0,
    MIAOYUE_CAN_LINK_EXECUTED = 1
} MiaoyueCanLinkResult;

typedef struct {
    MiaoyueRuntimeContext *runtime;
    const MiaoyueAdpOps *ops;
    int (*transmit)(void *user, const MiaoyueCanFrame *frame);
    void *transmit_user;
    int (*build_telemetry)(void *user, uint8_t *data, uint32_t length);
    void *telemetry_user;
    int (*recover_bus)(void *user);
    void *recover_user;
    void *hal_tx_nodes[2];
    uint32_t hal_tx_message_box;
    MiaoyueCanFrame queue[MIAOYUE_CAN_LINK_QUEUE_CAPACITY];
    uint8_t queue_head;
    uint8_t queue_tail;
    uint8_t queue_count;
    uint32_t rx_count;
    uint32_t tx_count;
    uint32_t error_count;
    uint32_t tx_error_count;
    uint32_t queue_overflow_count;
    uint32_t poll_count;
    uint32_t recovery_count;
    uint32_t broadcast_count;
    uint8_t last_valid_bus;
    uint8_t broadcast_frame_count[2];
    MiaoyueCanFrame broadcast_frames[2][6];
    uint8_t orbit[34];
    uint8_t attitude[38];
    uint8_t orbit_valid;
    uint8_t attitude_valid;
    uint16_t last_id;
    uint8_t last_dlc;
    int32_t last_result;
    uint8_t defer_control;
    uint8_t queue_acknowledged[MIAOYUE_CAN_LINK_QUEUE_CAPACITY];
} MiaoyueCanLinkContext;

void MiaoyueCanLink_Init(MiaoyueCanLinkContext *context,
                         MiaoyueRuntimeContext *runtime,
                         const MiaoyueAdpOps *ops);
/* Main-loop cooperative service: acknowledge/queue control without reentry. */
void MiaoyueCanLink_DeferControl(MiaoyueCanLinkContext *context, uint8_t defer);
int MiaoyueCanLink_AcceptFrame(MiaoyueCanLinkContext *context,
                               uint16_t id,
                               uint8_t dlc,
                               const uint8_t *data);
int MiaoyueCanLink_QueueFrame(MiaoyueCanLinkContext *context,
                              uint16_t id,
                              uint8_t dlc,
                              const uint8_t *data);
int MiaoyueCanLink_ProcessQueued(MiaoyueCanLinkContext *context);
void MiaoyueCanLink_SetTransmit(MiaoyueCanLinkContext *context,
                                int (*transmit)(void *user,
                                                const MiaoyueCanFrame *frame),
                                void *user);
void MiaoyueCanLink_SetTelemetryBuilder(MiaoyueCanLinkContext *context,
                                        int (*build)(void *, uint8_t *, uint32_t),
                                        void *user);
void MiaoyueCanLink_SetRecovery(MiaoyueCanLinkContext *context,
                                int (*recover)(void *), void *user);
void MiaoyueCanLink_SetHalTransmit(MiaoyueCanLinkContext *context,
                                   void *node_a, void *node_b,
                                   uint32_t message_box);
int MiaoyueCanLink_FrameMatchesBus(uint16_t id, uint8_t physical_bus);
int MiaoyueCanLink_SendTelemetry(MiaoyueCanLinkContext *context,
                                 uint8_t bus,
                                 const uint8_t *telemetry,
                                 uint32_t telemetry_length);
uint16_t MiaoyueCanLink_NormalizeStandardId(uint32_t arbitration_id);
int MiaoyueCanLink_NormalizeReceivedArbitration(uint32_t arbitration_id,
                                                uint16_t *id);
void MiaoyueCanLink_SetActiveContext(MiaoyueCanLinkContext *context);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_CAN_LINK_H */
