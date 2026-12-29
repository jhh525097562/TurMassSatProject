#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "miaoyue_adp.h"

typedef struct {
    MiaoyueAdpRuntimeParams last;
    unsigned int calls;
} CaptureState;

static int CaptureParams(void *user, const MiaoyueAdpRuntimeParams *params)
{
    CaptureState *state = (CaptureState *)user;
    state->last = *params;
    state->calls++;
    return 0;
}

int main(void)
{
    MiaoyueAdpContext context;
    MiaoyueAdpOps ops;
    MiaoyueAdpAction action;
    CaptureState state = {0};

    MiaoyueAdp_InitContext(&context);
    memset(&ops, 0, sizeof(ops));
    memset(&action, 0, sizeof(action));
    ops.user = &state;
    ops.set_work_params = CaptureParams;

    action.type = MIAOYUE_ADP_ACTION_SET_FREQUENCY;
    action.value.frequency_hz = 473200000U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.last.frequency_valid == 1U);

    action.type = MIAOYUE_ADP_ACTION_SET_TX_POWER;
    action.value.tx_power = 4U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.last.tx_power_valid == 1U);
    assert(state.last.frequency_valid == 0U);

    action.type = MIAOYUE_ADP_ACTION_SET_RATE;
    action.value.rate = 1U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.calls == 3U);
    assert(state.last.rate_valid == 1U);
    assert(state.last.frequency_valid == 0U);
    assert(state.last.tx_power_valid == 0U);

    {
        MiaoyueTtsCommand command = {0};
        MiaoyueAdpAction reserved = {0};
        const uint16_t addresses[] = {0xC020U, 0xC024U};
        unsigned int i;

        command.command = 0x0AU;
        for (i = 0U; i < sizeof(addresses) / sizeof(addresses[0]); i++) {
            command.params[0] = (uint8_t)addresses[i];
            command.params[1] = (uint8_t)(addresses[i] >> 8U);
            command.params[2] = 0xA5U;
            command.params[3] = 0x5AU;
            command.params[4] = 0xA5U;
            command.params[5] = 0x5AU;
            assert(MiaoyueAdp_TranslateCommand(&command, &reserved) ==
                   MIAOYUE_ADP_ERR_UNSUPPORTED);
            assert(reserved.type == MIAOYUE_ADP_ACTION_NONE);
        }

        command.command = 0x0CU;
        memset(command.params, 0xAA, sizeof(command.params));
        assert(MiaoyueAdp_TranslateCommand(&command, &reserved) ==
               MIAOYUE_ADP_ERR_UNSUPPORTED);
        assert(reserved.type == MIAOYUE_ADP_ACTION_NONE);

        command.command = 0x0DU;
        command.params[0] = 0x78U;
        command.params[1] = 0x56U;
        command.params[2] = 0x34U;
        command.params[3] = 0x12U;
        assert(MiaoyueAdp_TranslateCommand(&command, &reserved) ==
               MIAOYUE_ADP_ERR_UNSUPPORTED);
        assert(reserved.type == MIAOYUE_ADP_ACTION_NONE);
    }

    action.type = MIAOYUE_ADP_ACTION_SET_SYNC_MODE;
    action.value.local_sync = 0U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.last.local_sync_valid == 1U && state.last.local_sync == 0U);
    action.value.local_sync = 1U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.last.local_sync_valid == 1U && state.last.local_sync == 1U);
    action.value.local_sync = 2U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_ERR_RANGE);
    action.type = MIAOYUE_ADP_ACTION_SET_RATE;
    action.value.rate = 1U;
    assert(MiaoyueAdp_ExecuteAction(&context, &ops, &action) == MIAOYUE_ADP_OK);
    assert(state.last.local_sync_valid == 0U);
    puts("MIAOYUE_ADP_PARAMS_PASS");
    return 0;
}
