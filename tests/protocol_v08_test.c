/* Runs the real protocol/storage code with host peripheral substitutes. */
#include "../source/fpga_protocol.c"
#include "flash_txn.h"
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int Send(uint8_t cmd, uint8_t a, uint8_t b, uint8_t c,
                uint8_t d, uint8_t e, uint8_t f)
{
    uint8_t frame[10] = {0x76, 0x25, cmd, a, b, c, d, e, f, 0};
    frame[9] = FpgaChecksum(frame, 2, 8);
    return FpgaProtocol_TestHandleRxFrameNoReset(frame, NULL);
}

static void Reserved(void)
{
    const uint8_t cmds[] = {0x08, 0x0C};
    uint8_t before[0x4000];
    unsigned i;
    FpgaProtocol_TestReset();
    memcpy(before, FlashTxn_TestBytes(0xF0204000UL), sizeof(before));
    for (i = 0; i < sizeof(cmds); ++i) {
        uint32_t ops = FlashTxn_TestOperations();
        CHECK(Send(cmds[i], 0xC0, 0x20, 0xAA, 0xBB, 0xCC, 0xDD) < 0);
        CHECK(g_fpga.lastResult == SAT_PAYLOAD_ERR_UNSUPPORTED);
        CHECK(FpgaProtocol_TestGetResetRequestCount() == 0);
        CHECK(FlashTxn_TestOperations() == ops);
        CHECK(!memcmp(before, FlashTxn_TestBytes(0xF0204000UL), sizeof(before)));
    }
    puts("PASS retired APP 08/0C: no Flash writes or reset");
}

static void WriteRegister(void)
{
    static const struct { uint16_t address; uint32_t value; } cases[] = {
        {0xC020U, 0x12345678UL}, {0x0000U, 0x00000000UL},
        {0xFFFFU, 0xFFFFFFFFUL}
    };
    uint8_t bad[10] = {0x76,0x25,0x0A,0xC0,0x20,0x12,0x34,0x56,0x78,0};
    uint8_t before[0x4000];
    uint32_t ops;
    unsigned i;
    FpgaProtocol_TestReset();
    ops = FlashTxn_TestOperations();
    memcpy(before, FlashTxn_TestBytes(0xF0204000UL), sizeof(before));
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CHECK(!Send(0x0A, (uint8_t)(cases[i].address >> 8),
                    (uint8_t)cases[i].address, (uint8_t)(cases[i].value >> 24),
                    (uint8_t)(cases[i].value >> 16), (uint8_t)(cases[i].value >> 8),
                    (uint8_t)cases[i].value));
        CHECK(g_hostTelecommandCount == i + 1U);
        CHECK(g_hostLastTelecommand.commandId == SAT_PAYLOAD_TC_WRITE_REG);
        CHECK(g_hostLastTelecommand.payload.reg.address == cases[i].address);
        CHECK(g_hostLastTelecommand.payload.reg.value == cases[i].value);
        CHECK(g_fpga.lastResult == SAT_PAYLOAD_OK);
        CHECK(strstr(FpgaProtocol_TestGetLastLog(), "RC OK CMD_0A writeReg") != NULL);
    }
    /* Invalid checksum and each invalid sync byte must never reach the driver. */
    CHECK(FpgaProtocol_TestHandleRxFrameNoReset(bad, NULL) < 0);
    bad[9] = FpgaChecksum(bad, 2, 8);
    bad[0] = 0;
    (void)FpgaProtocol_TestHandleRxFrameNoReset(bad, NULL);
    CHECK(g_hostTelecommandCount == 3U);
    bad[0] = 0x76; bad[1] = 0;
    (void)FpgaProtocol_TestHandleRxFrameNoReset(bad, NULL);
    CHECK(g_hostTelecommandCount == 3U);

    g_hostTelecommandResult = SAT_PAYLOAD_ERR_DRIVER;
    CHECK(Send(0x0A,0xC0,0x20,0x12,0x34,0x56,0x78) < 0);
    CHECK(g_hostTelecommandCount == 4U && g_fpga.lastResult == SAT_PAYLOAD_ERR_DRIVER);
    CHECK((AppFaults_GetBitmap() & (1UL << APP_FAULT_TK8710_COMM)) != 0U);
    CHECK(strstr(FpgaProtocol_TestGetLastLog(), "RC OK") == NULL);
    /* No-radio firmware rejects at the payload API, after protocol dispatch. */
    g_hostTelecommandResult = SAT_PAYLOAD_ERR_UNSUPPORTED;
    CHECK(Send(0x0A,0xC0,0x20,0,0,0,0) < 0);
    CHECK(g_hostTelecommandCount == 5U && g_fpga.lastResult == SAT_PAYLOAD_ERR_UNSUPPORTED);
    CHECK(FlashTxn_TestOperations() == ops);
    CHECK(!memcmp(before, FlashTxn_TestBytes(0xF0204000UL), sizeof(before)));
    CHECK(FpgaProtocol_TestGetResetRequestCount() == 0);
    puts("PASS 0A write dispatch, big-endian address/value, bad frames, driver errors, no Flash/reset");
}

static void Telemetry(void)
{
    static const uint16_t indices[] = {0U, 1U, 31U, 32U, 64U, 0x1234U, 0xFFFFU};
    uint8_t tm[144];
    unsigned i;
    FpgaProtocol_TestReset();
    g_hostTelemetry.lastRx.frameNo = 0x42;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe16(tm + 18) == 0U); /* idle, independent of generation 0x5678 */
    CHECK(tm[57] == 0x42); /* RF frame number, not local receipt counter */
    CHECK(tm[143] == FpgaChecksum(tm, 2, 142));
    CHECK(FpgaReadBe16(tm + 139) == 3300 && FpgaReadBe16(tm + 141) == 1200);
    g_hostTelemetry.lastRx.frameNo = 0x1FE;
    for (i = 0; i < sizeof(indices) / sizeof(indices[0]); ++i) {
        g_hostTelemetry.sweepFrequencyIndex = indices[i];
        FpgaProtocol_TestBuildTelemetry(tm);
        CHECK(FpgaReadBe16(tm + 18) == indices[i] && tm[57] == 0xFE);
        CHECK(tm[18] == (uint8_t)(indices[i] >> 8) && tm[19] == (uint8_t)indices[i]);
        CHECK(tm[143] == FpgaChecksum(tm, 2, 142));
    }
    puts("PASS telemetry full 16-bit sweep index (including 32/64), received frame number, ADC and checksum");
}

static void BoundsAndPersistence(void)
{
    FpgaStoredParams p;
    unsigned n;
    uint32_t ops;
    FpgaProtocol_TestReset();
    for (n = 0; n < 8; ++n) CHECK(!Send(1, (uint8_t)n, 0,0,0,0,0));
    CHECK(Send(1,8,0,0,0,0,0) < 0 && g_fpga.activeMode == 7);
    CHECK(Send(1,255,0,0,0,0,0) < 0 && g_fpga.activeMode == 7);
    for (n = 0; n < 3; ++n) {
        CHECK(!Send(2,(uint8_t)n,0,0,0,0,0));
        CHECK(FpgaProtocol_TestGetHostAppliedRateMode() == n + 6);
    }
    CHECK(Send(2,3,0,0,0,0,0) < 0);
    CHECK(Send(2,255,0,0,0,0,0) < 0);
    CHECK(!Send(3,1,0,0,0,0,0));
    CHECK(Send(3,0,0,0,0,0,0) < 0 && g_fpga.slotConfig == 1);
    CHECK(Send(9,2,0,0,0,0,0) < 0);
    CHECK(!Send(14,1,0x80,0,0x7F,0xFF,0xAA));
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == -32768 && p.dcQ[0] == 32767);
    ops = FlashTxn_TestOperations();
    for (n = 0; n < 100; ++n) CHECK(!Send(14,1,0x80,0,0x7F,0xFF,0xAA));
    CHECK(FlashTxn_TestOperations() == ops);
    CHECK(Send(14,0,0,0,0,0,0) < 0 && Send(14,9,0,0,0,0,0) < 0);
    CHECK(!FpgaParamStore_SaveDc(0,300,400));
    CHECK(!Send(6,254,0,0,0,0,0));
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == 300 && p.dcQ[0] == 400);
    FpgaParamStore_TestReboot();
    FpgaProtocol_Init();
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == 300 && p.dcQ[0] == 400);
    puts("PASS command bounds, rate mapping, signed DC, 100 identical saves, cross-entry and reboot");
}

static void ErrorsAndAlerts(void)
{
    uint8_t bad[10] = {0x76,0x25,1,7,0,0,0,0,0,0};
    uint8_t tm[144];
    uint32_t ops;
    FpgaProtocol_TestReset();
    CHECK(!Send(1,3,0,0,0,0,0));
    ops = FlashTxn_TestOperations();
    CHECK(FpgaProtocol_TestHandleRxFrameNoReset(bad,NULL) < 0);
    bad[9] = FpgaChecksum(bad,2,8); bad[0] = 0;
    (void)FpgaProtocol_TestHandleRxFrameNoReset(bad,NULL);
    CHECK(g_fpga.activeMode == 3 && FlashTxn_TestOperations() == ops);
    AppFaults_Init();
    AppSelfTest_TestInjectEccFault(1);
    AppSelfTest_TestInjectAdcFault(0,1);
    CHECK(AppSelfTest_Run() != 0);
    AppSelfTest_TestInjectEccFault(0);
    AppSelfTest_TestInjectAdcFault(0,0);
    CHECK(AppSelfTest_Run() != 0); /* latched after fault removed */
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe32(tm+49) == AppFaults_GetBitmap());
    CHECK(FlashTxn_TestOperations() == ops);
    AppFaults_Init();
    CHECK(AppSelfTest_Run() == 0);
    puts("PASS malformed header/checksum, self-test alerts latched, big endian, no Flash, reset clear");
}

int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "write_reg")) WriteRegister();
    if (argc < 2 || !strcmp(argv[1], "reserved")) Reserved();
    if (argc < 2 || !strcmp(argv[1], "telemetry")) Telemetry();
    if (argc < 2 || !strcmp(argv[1], "bounds")) BoundsAndPersistence();
    if (argc < 2 || !strcmp(argv[1], "errors")) ErrorsAndAlerts();
    puts("PROTOCOL_V08 PASS");
    return 0;
}
