#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "miaoyue_can_link.h"
#include "miaoyue_telemetry.h"

typedef struct {
    MiaoyueCanFrame frames[32];
    uint32_t count;
    uint32_t exit_count;
    uint32_t recover_count;
    uint32_t utc_seconds;
} TestState;

static int Capture(void *user, const MiaoyueCanFrame *frame)
{
    TestState *state = (TestState *)user;
    assert(state->count < 32U);
    state->frames[state->count++] = *frame;
    return 0;
}

static int BuildTelemetry(void *user, uint8_t *data, uint32_t length)
{
    MiaoyueTelemetryInput input;
    (void)user;
    MiaoyueTelemetry_InitInput(&input);
    input.center_freq_hz = 0x12345678U;
    input.poll_count = 1U;
    input.command_count = 2U;
    input.error_count = 3U;
    return MiaoyueTelemetry_BuildFrame(&input, data, length);
}

static int ExitUpgrade(void *user)
{
    ((TestState *)user)->exit_count++;
    return 0;
}

static int Recover(void *user)
{
    ((TestState *)user)->recover_count++;
    return 0;
}

static void SetUtc(void *user, uint32_t seconds)
{
    ((TestState *)user)->utc_seconds = seconds;
}

int main(void)
{
    TestState state = {0};
    MiaoyueRuntimeContext runtime;
    MiaoyueCanLinkContext link;
    MiaoyueAdpOps ops = {0};
    MiaoyueCanFrame packed[26];
    uint8_t telemetry[200];
    uint8_t unpacked[200];
    uint8_t command[8] = {0x76U, 0x10U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    uint8_t poll[2] = {0x22U, 0x01U};
    uint8_t recover[1] = {0x55U};
    uint8_t utc[8] = {0xAAU, 0x11U, 0x78U, 0x56U, 0x34U, 0x12U, 0U, 0U};
    uint8_t orbit[34] = {0xBBU, 0x11U};
    MiaoyueCanFrame broadcast[6];
    uint32_t count = 0U;
    uint32_t length = 0U;

    assert(MiaoyueCanLink_FrameMatchesBus(
        MiaoyueCan_BuildId(1U, 0U, 0x15U, MIAOYUE_CAN_BUS_A, 0U),
        MIAOYUE_CAN_BUS_A) == 1);
    assert(MiaoyueCanLink_FrameMatchesBus(
        MiaoyueCan_BuildId(1U, 0U, 0x15U, MIAOYUE_CAN_BUS_B, 0U),
        MIAOYUE_CAN_BUS_A) == 0);
    assert(MiaoyueCanLink_FrameMatchesBus(
        MiaoyueCan_BuildId(1U, 1U, 0U, MIAOYUE_CAN_BUS_B, 0U),
        MIAOYUE_CAN_BUS_B) == 1);
    assert(MiaoyueCanLink_FrameMatchesBus(0x800U, MIAOYUE_CAN_BUS_A) == 0);
    assert(MiaoyueCanLink_FrameMatchesBus(0U, 2U) == 0);

    assert(BuildTelemetry(&state, telemetry, sizeof(telemetry)) == 0);
    assert(telemetry[0] == 0x90U && telemetry[1] == 0xEBU);
    assert(telemetry[24] == 0x78U && telemetry[27] == 0x12U);
    assert(telemetry[143] == 1U && telemetry[146] == 2U && telemetry[149] == 3U);
    assert(MiaoyueTts_PackTelemetry(1U, telemetry, sizeof(telemetry),
                                   packed, 26U, &count) == 0);
    assert(count == 26U);
    assert(packed[0].data[0] == 0xC8U && packed[0].data[1] == 0U);
    assert(packed[25].dlc == 3U && packed[25].data[0] == telemetry[198] &&
           packed[25].data[1] == telemetry[199]);
    assert(MiaoyueCan_UnpackApplicationData(packed, count, unpacked,
                                            sizeof(unpacked), &length) == 0);
    assert(length == 200U && memcmp(telemetry, unpacked, 200U) == 0);

    MiaoyueRuntime_Init(&runtime);
    ops.user = &state;
    ops.exit_upgrade = ExitUpgrade;
    ops.set_utc_seconds = SetUtc;
    MiaoyueCanLink_Init(&link, &runtime, &ops);
    MiaoyueCanLink_SetTransmit(&link, Capture, &state);
    MiaoyueCanLink_SetTelemetryBuilder(&link, BuildTelemetry, &state);
    MiaoyueCanLink_SetRecovery(&link, Recover, &state);
    assert(MiaoyueCanLink_AcceptFrame(&link,
        MiaoyueCan_BuildId(1U, 0U, 0x15U, 1U, 0U), 8U, command) == 1);
    assert(state.exit_count == 1U && state.count == 1U);
    assert(state.frames[0].id == MiaoyueCan_BuildId(0U, 0U, 0x15U, 1U, 0U));
    assert(state.frames[0].dlc == 8U && state.frames[0].data[0] == 0x76U &&
           state.frames[0].data[1] == 0x0FU && state.frames[0].data[2] == 0x10U &&
           state.frames[0].data[7] == 0xAAU);
    assert(MiaoyueCanLink_AcceptFrame(&link,
        MiaoyueCan_BuildId(1U, 3U, 0x15U, 1U, 0U), 2U, poll) == 1);
    assert(state.count == 27U && link.poll_count == 1U);
    assert(state.frames[1].id == MiaoyueCan_BuildId(0U, 3U, 0x15U, 1U, 1U));
    assert(MiaoyueCanLink_AcceptFrame(&link,
        MiaoyueCan_BuildId(1U, 1U, 0U, 0U, 0U), 8U, utc) == 1);
    assert(state.utc_seconds == 0x12345678U && link.broadcast_count == 1U);
    assert(MiaoyueCan_PackApplicationData(1U, 1U, 0U, 0U, orbit,
                                          sizeof(orbit), broadcast, 6U,
                                          &count) == 0);
    for (uint32_t i = 0U; i < count; i++) {
        assert(MiaoyueCanLink_AcceptFrame(&link, broadcast[i].id,
            broadcast[i].dlc, broadcast[i].data) == 1);
    }
    assert(link.orbit_valid == 1U && memcmp(link.orbit, orbit, sizeof(orbit)) == 0);
    assert(MiaoyueCanLink_AcceptFrame(&link,
        MiaoyueCan_BuildId(1U, 2U, 0x15U, 0U, 0U), 1U, recover) == 1);
    assert(state.recover_count == 1U && state.frames[27].data[0] == 0x66U);
    assert(MiaoyueCanLink_AcceptFrame(&link,
        MiaoyueCan_BuildId(1U, 0U, 0x15U, 0U, 0U), 7U, command) == -1);
    assert(state.count == 28U);
    puts("CAN_V04_PASS");
    return 0;
}
