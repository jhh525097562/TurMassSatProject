#ifndef MIAOYUE_RUNTIME_H
#define MIAOYUE_RUNTIME_H

#include <stdint.h>

#include "miaoyue_adp.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_RUNTIME_ERROR = -1,
    MIAOYUE_RUNTIME_EXECUTED = 1
} MiaoyueRuntimeResult;

typedef struct {
    MiaoyueTtsCanRx can_rx;
    MiaoyueAdpContext adp;
    void (*log)(void *user, const char *text);
    void *log_user;
    uint32_t command_count;
    uint32_t error_count;
    int32_t last_result;
    uint8_t last_command;
    uint8_t last_command_bus;
} MiaoyueRuntimeContext;

void MiaoyueRuntime_Init(MiaoyueRuntimeContext *context);
void MiaoyueRuntime_SetLog(MiaoyueRuntimeContext *context,
                           void (*log)(void *user, const char *text),
                           void *user);
/* Board diagnostic hook: accepts only a valid legacy CMD_0C rollback frame. */
int MiaoyueRuntime_ProcessLegacyCommand(MiaoyueRuntimeContext *context,
                                        const MiaoyueAdpOps *ops,
                                        const uint8_t *data,
                                        uint32_t length,
                                        uint8_t bus);
int MiaoyueRuntime_ProcessCanFrame(MiaoyueRuntimeContext *context,
                                   const MiaoyueAdpOps *ops,
                                   const MiaoyueCanFrame *frame);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RUNTIME_H */
