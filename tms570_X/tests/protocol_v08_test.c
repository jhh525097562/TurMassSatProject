/* Runs the real protocol/storage code with host peripheral substitutes. */
#include "../source/fpga_protocol.c"
#include "flash_txn.h"
#include "spi_flash.h"
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static int Send(uint8_t cmd, uint8_t a, uint8_t b, uint8_t c,
                uint8_t d, uint8_t e, uint8_t f)
{
    uint8_t frame[10] = {0x76, 0x25, cmd, a, b, c, d, e, f, 0};
    frame[9] = FpgaChecksum(frame, 2, 8);
    return FpgaProtocol_TestHandleRxFrameNoReset(frame, NULL);
}

static void ReceiveOnlyCommands(void)
{
    const uint8_t cmds[] = {0x07U, 0x08U, 0x0CU};
    const uint8_t fills[] = {0x00U, 0xAAU, 0xFFU};
    const char *names[] = {"reset", "upgrade", "rollback"};
    const uint8_t payload[] = {0xFFU, 0xFEU, 0xFDU};
    uint8_t flashBefore[0x10000], frame[10];
    uint8_t queueBefore[11], queueAfter[11];
    DataTransferSnapshot dtBefore, dtAfter;
    FpgaProtocolSnapshot before, after;
    uint32_t ops, programs, erases, calls, faults;
    unsigned i, j;

    FpgaProtocol_TestReset();
    DataTransfer_TestReset();
    FpgaProtocol_Init();
    CHECK(DataTransfer_AppendBytes(0x7DU, payload, sizeof(payload)) == 0);
    CHECK(DataTransfer_StartTransmit() == 0);
    DataTransfer_GetSnapshot(&dtBefore);
    CHECK(dtBefore.transmitActive);
    CHECK(DataTransfer_ReadPending(0, queueBefore, sizeof(queueBefore)) == sizeof(queueBefore));
    memcpy(flashBefore, FlashTxn_TestBytes(0xF0200000UL), sizeof(flashBefore));
    ops = FlashTxn_TestOperations();
    programs = SpiFlash_TestGetProgramCount();
    erases = SpiFlash_TestGetEraseCount();
    calls = g_hostTelecommandCount;
    faults = AppFaults_GetBitmap();

    for (i = 0; i < sizeof(cmds); ++i) {
        for (j = 0; j < sizeof(fills); ++j) {
            uint32_t logs = FpgaProtocol_TestGetLogCount();
            char expectedLog[96];
            memset(frame, fills[j], sizeof(frame));
            frame[0] = 0x76U; frame[1] = 0x25U; frame[2] = cmds[i];
            frame[9] = FpgaChecksum(frame, 2, 8);
            FpgaProtocol_GetSnapshot(&before);
            FpgaReceiveSpiFrame(frame);
            CHECK(FpgaProtocol_TestGetLogCount() == logs); /* ISR only queues. */
            FpgaProtocol_Process();
            CHECK(FpgaProtocol_TestGetResetRequestCount() == 0);
            CHECK(g_fpga.lastResult == SAT_PAYLOAD_OK);
            CHECK(FpgaProtocol_TestGetLogCount() == logs + 1U);
            snprintf(expectedLog, sizeof(expectedLog),
                     "RC OK CMD_%02X %s received (log only)\r\n", cmds[i], names[i]);
            CHECK(!strcmp(FpgaProtocol_TestGetLastLog(), expectedLog));
            FpgaProtocol_GetSnapshot(&after);
            before.rxFrameCount++;
            before.physicalRxFrameCount++;
            before.lastCommandId = cmds[i];
            memcpy(before.lastPhysicalRxFrame, frame, sizeof(frame));
            CHECK(!memcmp(&before, &after, sizeof(before)));
            CHECK(g_hostLastMode == before.workMode);
            CHECK(g_hostTelecommandCount == calls && AppFaults_GetBitmap() == faults);
            CHECK(FlashTxn_TestOperations() == ops);
            CHECK(!memcmp(flashBefore, FlashTxn_TestBytes(0xF0200000UL), sizeof(flashBefore)));
            CHECK(SpiFlash_TestGetProgramCount() == programs && SpiFlash_TestGetEraseCount() == erases);
            DataTransfer_GetSnapshot(&dtAfter);
            CHECK(!memcmp(&dtBefore, &dtAfter, sizeof(dtBefore)));
            CHECK(DataTransfer_ReadPending(0, queueAfter, sizeof(queueAfter)) == sizeof(queueAfter));
            CHECK(!memcmp(queueBefore, queueAfter, sizeof(queueBefore)));
        }
        /* A bad checksum is still rejected before the receive-only dispatch. */
        frame[9] ^= 1U;
        CHECK(FpgaProtocol_TestHandleRxFrameNoReset(frame, NULL) < 0);
        CHECK(strstr(FpgaProtocol_TestGetLastLog(), "RC ERR checksum") != NULL);
        CHECK(FpgaProtocol_TestGetResetRequestCount() == 0);
        CHECK(FlashTxn_TestOperations() == ops);
    }
    CHECK(Send(0xCC, 0x12, 0x34, 0x56, 0x78, 0, 0) == 0);
    CHECK(g_fpga.utcSeconds == FPGA_SAT_TIME_EPOCH_OFFSET + 0x12345678UL); /* Foreground remains responsive. */
    puts("PASS CMD 07/08/0C receipt logs only: no reset, Flash, boot flag, work-state or data-transfer changes");
}

static void PersistentDataTransferCommand(void)
{
    uint8_t payload[]={0xFF,0xFE,0xFD}, frame[512];
    DataTransferSnapshot s;
    unsigned i;
    FpgaProtocol_TestReset(); DataTransfer_TestReset(); FpgaProtocol_Init();
    CHECK(!Send(9,1,0,0,0,0,0));
    for(i=0;i<10;++i) DataTransfer_Process();
    DataTransfer_GetSnapshot(&s); CHECK(s.transmitActive && !s.txFramesSent);
    for(i=0;i<3;++i) {
        CHECK(!DataTransfer_AppendBytes(0x7D,payload,sizeof(payload)));
        DataTransfer_Process();
        CHECK(DataTransfer_TestCopyLastFrame(frame)==1);
        CHECK(FpgaReadBe16(frame+6)==i && !memcmp(frame+16,payload,sizeof(payload)));
        CHECK(!DataTransfer_GetPendingLength());
    }
    CHECK(!Send(9,0,0,0,0,0,0));
    CHECK(!DataTransfer_AppendBytes(0x7D,payload,sizeof(payload)));
    for(i=0;i<10;++i) DataTransfer_Process();
    DataTransfer_GetSnapshot(&s);
    CHECK(!s.transmitActive && s.txFramesSent==3 && DataTransfer_GetPendingLength()==11);
    puts("PASS actual CMD_09 dispatch: one ON across empty queues and later batches; OFF gates sends");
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

static void ReadRegisterFailure(void)
{
    static const SatPayloadResult failures[] = {
        SAT_PAYLOAD_ERR_DRIVER, SAT_PAYLOAD_ERR_UNSUPPORTED
    };
    uint8_t before[122], after[122];
    uint32_t ops;
    unsigned i;
    FpgaProtocol_TestReset();
    CHECK(!Send(0x0B,0x12,0x34,0x56,0x78,0,0));
    g_fpga.lastRegValue = 0x89ABCDEFUL; /* Previous successful hardware result. */
    FpgaProtocol_TestBuildTelemetry(before);
    ops = FlashTxn_TestOperations();
    for (i = 0; i < sizeof(failures) / sizeof(failures[0]); ++i) {
        g_hostTelecommandResult = failures[i];
        CHECK(Send(0x0B,0xAB,0xCD,0xEF,0x01,0,0) < 0);
        CHECK(g_hostLastTelecommand.commandId == SAT_PAYLOAD_TC_READ_REG);
        CHECK(g_hostLastTelecommand.payload.reg.address == 0xEF01U);
        FpgaProtocol_TestBuildTelemetry(after);
        CHECK(!memcmp(before + 64, after + 64, 8));
        CHECK((AppFaults_GetBitmap() & (1UL << APP_FAULT_TK8710_COMM)) != 0U);
        CHECK(FlashTxn_TestOperations() == ops);
    }
    g_hostTelecommandResult = SAT_PAYLOAD_OK;
    CHECK(!Send(0x0B,0xAB,0xCD,0xEF,0x01,0,0));
    FpgaProtocol_TestBuildTelemetry(after);
    CHECK(FpgaReadBe16(after + 64) == 0xABCDU);
    CHECK(FpgaReadBe16(after + 66) == 0xEF01U);
    CHECK(FpgaReadBe32(after + 68) == 0x12345678UL);
    CHECK(FlashTxn_TestOperations() == ops);
    puts("PASS 0B failed read preserves complete last successful telemetry; recovery updates all fields");
}

static void Telemetry(void)
{
    static const uint16_t indices[] = {0U, 1U, 31U, 32U, 64U, 0x1234U, 0xFFFFU};
    uint8_t storage[146], *tm = storage + 1;
    unsigned i;
    FpgaProtocol_TestReset();
    CHECK(FPGA_PROTOCOL_TM_FRAME_LEN == 122U);
    memset(storage, 0xCD, sizeof(storage));
    g_fpga.resetCount = 123U;
    g_fpga.resetType = 2U;
    g_hostTelemetry.gpioIrqCount = 0x1234U;
    g_hostTelemetry.lastRx.frameNo = 0x42;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe16(tm + 18) == 0U); /* idle, independent of generation 0x5678 */
    CHECK(tm[58] == 0x42); /* RF frame number, not local receipt counter */
    CHECK(tm[121] == FpgaChecksum(tm, 2, 120));
    CHECK(FpgaReadBe16(tm + 48) == 3300 && FpgaReadBe16(tm + 50) == 1200);
    g_hostTelemetry.adcArmTempC = -40;
    g_hostTelemetry.adcPaTempC = -128;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe16(tm + 44) == 0xFFD8U);
    CHECK(FpgaReadBe16(tm + 46) == 0xFF80U);
    CHECK(FpgaReadBe16(tm + 48) == 3300 && FpgaReadBe16(tm + 50) == 1200);
    g_hostTelemetry.adcPaMv = 0x1234U;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe16(tm + 52) == 0x1234U && tm[61] == 0U);
    CHECK(tm[54] == (uint8_t)-42 && tm[55] == 0x25 && FpgaReadBe16(tm + 56) == 0x3456);
    CHECK(tm[58] == 0x42 && FpgaReadBe16(tm + 62) == 0x1234U);
    CHECK(tm[121] == FpgaChecksum(tm, 2, 120));
    g_hostTelemetry.adcPaMv = 5000U;
    g_hostTelemetry.lastRx.frameNo = 0x1FE;
    for (i = 0; i < sizeof(indices) / sizeof(indices[0]); ++i) {
        g_hostTelemetry.sweepFrequencyIndex = indices[i];
        FpgaProtocol_TestBuildTelemetry(tm);
        CHECK(FpgaReadBe16(tm + 18) == indices[i] && tm[58] == 0xFE);
        CHECK(tm[18] == (uint8_t)(indices[i] >> 8) && tm[19] == (uint8_t)indices[i]);
        CHECK(tm[121] == FpgaChecksum(tm, 2, 120));
    }
    CHECK(tm[0] == 0xEBU && tm[1] == 0x90U);
    CHECK(FpgaReadBe16(tm + 2) == (uint16_t)-1376);
    CHECK(FpgaReadBe16(tm + 4) == (uint16_t)-32640);
    CHECK(FpgaReadBe16(tm + 6) == 0U && FpgaReadBe16(tm + 16) == (uint16_t)-576);
    CHECK(tm[29] == FPGA_PROTOCOL_VERSION_MAJOR && tm[30] == FPGA_PROTOCOL_VERSION_MINOR &&
          tm[31] == FPGA_PROTOCOL_VERSION_PATCH);
    CHECK(FpgaReadBe32(tm + 32) == 123U && FpgaReadBe32(tm + 36) == 7U &&
          FpgaReadBe32(tm + 40) == 9U);
    CHECK(tm[54] == (uint8_t)-42 && tm[55] == 0x25 && FpgaReadBe16(tm + 56) == 0x3456);
    CHECK(FpgaReadBe16(tm + 52) == 5000U && tm[59] == 0U && tm[60] == 0U && tm[61] == 0U);
    CHECK(FpgaReadBe16(tm + 62) == 0x1234U);
    /* Five ACM pairs are channels 4..8, not the first five channels. */
    for (i = 0; i < 5; ++i) {
        CHECK(FpgaReadBe32(tm + 72 + 8*i) == 0x01020307UL + i);
        CHECK(FpgaReadBe32(tm + 76 + 8*i) == 0x11223347UL + i);
    }
    CHECK(tm[112] == 123U && tm[113] == 2U);
    /* Whole internal RAM allocation, independent of TK8710 heap activity. */
    CHECK(tm[114] == 93U && tm[115] == 0U && tm[116] == 0U);
    CHECK(FpgaReadBe32(tm + 117) == AppFaults_GetBitmap());
    CHECK(storage[0] == 0xCDU);
    for (i = 123; i < sizeof(storage); ++i) CHECK(storage[i] == 0xCDU);
    g_hostTelemetry.heapUsed = g_hostTelemetry.heapPeak;
    g_fpga.resetCount = 256U;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(tm[114] == 93U && tm[112] == 255U);
    g_hostTelemetry.heapUsed = UINT32_MAX;
    g_hostTelemetry.heapPeak = UINT32_MAX;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(tm[114] == 93U);
    g_hostTelemetry.heapPeak = 0U;
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(tm[114] == 93U && tm[121] == FpgaChecksum(tm, 2, 120));
    {
        static uint8_t payload[DATA_TRANSFER_FLASH_SECTOR_SIZE - 8U];
        DataTransfer_TestReset();
        for (i=0; i<DATA_TRANSFER_FLASH_COMMIT_SIZE / DATA_TRANSFER_FLASH_SECTOR_SIZE; ++i)
            CHECK(DataTransfer_AppendBytes(1U, payload, sizeof(payload)) == 0);
        ResourceUsage_TestSetTicks(0U);
        ResourceUsage_Init();
        ResourceUsage_BeginBusy();
        ResourceUsage_TestSetTicks(4000000U);
        ResourceUsage_EndBusy();
        ResourceUsage_TestSetTicks(10000000U);
        FpgaProtocol_TestBuildTelemetry(tm);
        CHECK(tm[114] == 93U && tm[115] == DATA_TRANSFER_FLASH_COMMIT_SIZE * 100U /
              (DATA_TRANSFER_FLASH_TOTAL_SIZE - DATA_TRANSFER_FLASH_DATA_START - DATA_TRANSFER_FLASH_SECTOR_SIZE)
              && tm[116] == 40U);
        CHECK(tm[121] == FpgaChecksum(tm, 2, 120));
        ResourceUsage_Init();
        DataTransfer_TestReset();
    }
    puts("PASS 122-byte telemetry: EB 90, ADC, RX, ACM4..8, reset/load/faults, checksum, no trailing bytes");
}

static void BoundsAndPersistence(void)
{
    FpgaStoredParams p;
    unsigned n;
    uint32_t ops;
    ParamStoreStatus before, after;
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
    {
        uint32_t frequency = g_fpga.pendingParams.centerFreqHz;
        ops = FlashTxn_TestOperations();
        CHECK(Send(5,0,0,0,0,0,0) < 0);
        CHECK(g_fpga.pendingParams.centerFreqHz == frequency);
        CHECK(FlashTxn_TestOperations() == ops);
    }
    CHECK(!Send(3,1,0,0,0,0,0));
    CHECK(Send(3,0,0,0,0,0,0) < 0 && g_fpga.slotConfig == 1);
    CHECK(Send(9,2,0,0,0,0,0) < 0);
    CHECK(!Send(13,1,0x80,0,0x7F,0xFF,0xAA));
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == -32768 && p.dcQ[0] == 32767);
    ops = FlashTxn_TestOperations();
    for (n = 0; n < 100; ++n) CHECK(!Send(13,1,0x80,0,0x7F,0xFF,0xAA));
    CHECK(FlashTxn_TestOperations() == ops);
    CHECK(Send(13,0,0,0,0,0,0) < 0);
    CHECK(Send(14,1,0,0,0,0,0) < 0); /* Obsolete command must not update DC. */
    ops = FlashTxn_TestOperations();
    FpgaParamStore_GetStatus(&before);
    g_hostDcApplyCount = 0U;
    CHECK(!Send(13,0x81,0xFF,0xFE,0x12,0x34,0));
    FpgaParamStore_GetStatus(&after);
    CHECK(after.sequence == before.sequence + 1U && after.copies == 3U);
    CHECK(g_hostDcApplyCount == 2U && g_hostDcAntenna[0] == 0U && g_hostDcAntenna[1] == 7U);
    CHECK(g_hostDcI[0] == -2 && g_hostDcQ[1] == 0x1234);
    CHECK(FlashTxn_TestOperations() > ops);
    CHECK(!FpgaParamStore_Load(&p) && (p.dcValidMask & 0x81) == 0x81);
    CHECK(p.dcI[0] == -2 && p.dcQ[0] == 0x1234 && p.dcI[7] == -2 && p.dcQ[7] == 0x1234);
    ops = FlashTxn_TestOperations();
    CHECK(!Send(13,0x81,0xFF,0xFE,0x12,0x34,0));
    CHECK(FlashTxn_TestOperations() == ops);
    g_hostDcApplyCount = 0U;
    CHECK(!Send(13,0xFF,0,1,0,2,0));
    CHECK(g_hostDcApplyCount == 8U);
    for (n = 0; n < 8; ++n) CHECK(g_hostDcAntenna[n] == n);
    CHECK(!FpgaParamStore_Load(&p) && p.dcValidMask == 0xFF);
    for (n = 0; n < 8; ++n) CHECK(p.dcI[n] == 1 && p.dcQ[n] == 2);
    CHECK(!FpgaParamStore_SaveDc(0,300,400));
    CHECK(!Send(6,254,0,0,0,0,0));
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == 300 && p.dcQ[0] == 400);
    FpgaParamStore_TestReboot();
    FpgaProtocol_Init();
    CHECK(!FpgaParamStore_Load(&p) && p.dcI[0] == 300 && p.dcQ[0] == 400);
    CHECK(g_hostDcApplyCount == 8U && g_hostDcI[0] == 300 && g_hostDcQ[0] == 400);
    for (n = 1; n < 8; ++n) CHECK(g_hostDcAntenna[n] == n && g_hostDcI[n] == 1 && g_hostDcQ[n] == 2);
    puts("PASS command bounds, rate mapping, DC masks/one commit, 100 identical saves, cross-entry and reboot");
}

static void TxPowerMapping(void)
{
    static const uint8_t powers[] = {15U, 14U, 13U};
    static const uint8_t gains[] = {46U, 44U, 42U};
    static const uint8_t unmapped[] = {0U, 12U, 16U, 26U, 255U};
    FpgaStoredParams stored;
    uint8_t tm[122], bad[10] = {0x76,0x25,4,15,0xAA,0xAA,0xAA,0xAA,0xAA,0};
    uint32_t ops;
    unsigned i, repeat;

    FpgaProtocol_TestReset();
    FpgaProtocol_Init();
    for (i = 0; i < sizeof(powers); ++i) {
        uint8_t mode = g_hostLastMode;
        CHECK(!Send(4,powers[i],0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(g_fpga.pendingParams.txGain == gains[i]);
        CHECK(g_hostTelemetry.activeParams.txGain == gains[i]); /* Payload API input. */
        CHECK(g_hostLastMode == mode); /* CMD_04 does not restart the radio. */
        CHECK(!FpgaParamStore_Load(&stored) && stored.txPower == powers[i]);
        FpgaProtocol_TestBuildTelemetry(tm);
        CHECK(tm[23] == powers[i]); /* Telemetry keeps the protocol code, not the gain. */
        ops = FlashTxn_TestOperations();
        for (repeat = 0; repeat < 10U; ++repeat)
            CHECK(!Send(4,powers[i],0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(FlashTxn_TestOperations() == ops);

        CHECK(!Send(5,0x1E,0x2D,0x86,0x60,0xAA,0xAA));
        CHECK(!Send(2,0,0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(!Send(6,15,0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(g_hostTelemetry.activeParams.txGain == gains[i]);
        CHECK(!Send(1,4,0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(g_hostLastMode == 4U);

        FpgaParamStore_TestReboot();
        FpgaProtocol_Init();
        CHECK(g_fpga.txPower == powers[i] && g_fpga.pendingParams.txGain == gains[i]);
        CHECK(g_hostTelemetry.activeParams.txGain == gains[i]);
        CHECK(g_hostLastMode == 4U);
    }
    for (i = 0; i < sizeof(unmapped); ++i) {
        CHECK(!Send(4,unmapped[i],0xAA,0xAA,0xAA,0xAA,0xAA));
        CHECK(g_fpga.txPower == unmapped[i]);
        CHECK(g_fpga.pendingParams.txGain == 42U && g_hostTelemetry.activeParams.txGain == 42U);
    }
    ops = FlashTxn_TestOperations();
    bad[9] = FpgaChecksum(bad, 2, 8) ^ 1U;
    CHECK(FpgaProtocol_TestHandleRxFrameNoReset(bad, NULL) < 0);
    CHECK(g_fpga.txPower == 255U && g_fpga.pendingParams.txGain == 42U);
    CHECK(FlashTxn_TestOperations() == ops);
    puts("PASS CMD_04 gain mapping, payload API, telemetry codes, unchanged saves, reboot and unmapped values");
}

static void ErrorsAndAlerts(void)
{
    uint8_t bad[10] = {0x76,0x25,1,7,0,0,0,0,0,0};
    uint8_t tm[122];
    uint32_t ops;
    unsigned i;
    FpgaProtocol_TestReset();
    CHECK(!Send(1,3,0,0,0,0,0));
    ops = FlashTxn_TestOperations();
    CHECK(FpgaProtocol_TestHandleRxFrameNoReset(bad,NULL) < 0);
    bad[9] = FpgaChecksum(bad,2,8); bad[0] = 0;
    (void)FpgaProtocol_TestHandleRxFrameNoReset(bad,NULL);
    CHECK(g_fpga.activeMode == 3 && FlashTxn_TestOperations() == ops);
    AppFaults_Init();
    AppSelfTest_TestInjectPeripheralFault(1);
    AppSelfTest_TestInjectEccFault(1);
    for (i = 0; i < 4; ++i) AppSelfTest_TestInjectAdcFault(i,1);
    CHECK(AppSelfTest_Run() == ((1UL << APP_FAULT_SELFTEST_PERIPHERAL) |
                              (1UL << APP_FAULT_ECC_WARNING) | (15UL << APP_FAULT_ADC1)));
    AppSelfTest_TestInjectPeripheralFault(0);
    AppSelfTest_TestInjectEccFault(0);
    for (i = 0; i < 4; ++i) AppSelfTest_TestInjectAdcFault(i,0);
    CHECK(AppSelfTest_Run() != 0); /* latched after fault removed */
    FpgaProtocol_TestBuildTelemetry(tm);
    CHECK(FpgaReadBe32(tm+ 117) == AppFaults_GetBitmap());
    CHECK(FlashTxn_TestOperations() == ops);
    AppFaults_Init();
    CHECK(AppSelfTest_Run() == 0);
    AppSelfTest_TestInjectAdcFault(3,1);
    CHECK(AppSelfTest_Run() == (1UL << APP_FAULT_ADC4));
    AppSelfTest_TestInjectAdcFault(3,0);
    AppFaults_Init();
    puts("PASS malformed header/checksum, self-test alerts latched, big endian, no Flash, reset clear");
}

static void ReceiveWhileBusy(void)
{
    uint8_t frame[10] = {0x76,0x25,0xCC,0,0,0,0,0,0,0};
    uint8_t idle[10] = {0};
    FpgaProtocolSnapshot snapshot;
    uint32_t i, ops;
    FpgaProtocol_TestReset();
    g_fpga.initialized = 1U;
    /* Cross both the ring index and the uint32_t producer/consumer wrap. */
    g_spiRx.head = g_spiRx.tail = UINT32_MAX - 7U;
    ops = FlashTxn_TestOperations();
    for (i = 0U; i < FPGA_RC_QUEUE_CAPACITY; ++i) {
        FpgaWriteBe32(frame + 3, 0x01020304UL + i);
        frame[9] = FpgaChecksum(frame, 2, 8);
        FpgaReceiveSpiFrame(frame);
    }
    for (i = 0U; i < 200U; ++i) FpgaReceiveSpiFrame(idle);
    memset(idle, 255, sizeof(idle));
    FpgaReceiveSpiFrame(idle);
    CHECK(g_fpga.rxFrameCount == 0U && g_fpga.utcSeconds == 0U);
    CHECK(FlashTxn_TestOperations() == ops); /* No command/Flash work in ISR. */
    FpgaProtocol_GetSnapshot(&snapshot);
    CHECK(snapshot.rxQueuePending == FPGA_RC_QUEUE_CAPACITY);
    CHECK(snapshot.rxQueueOverflows == 0U);
    CHECK(snapshot.physicalRxFrameCount == FPGA_RC_QUEUE_CAPACITY + 201U);
    FpgaReceiveSpiFrame(frame);
    CHECK(g_spiRx.overflows == 1U); /* Drop newest; preserve the accepted FIFO. */
    for (i = 0U; i < FPGA_RC_QUEUE_CAPACITY; ++i) {
        FpgaProtocol_Process();
        CHECK(g_fpga.utcSeconds == FPGA_SAT_TIME_EPOCH_OFFSET + 0x01020304UL + i);
    }
    FpgaProtocol_GetSnapshot(&snapshot);
    CHECK(snapshot.rxQueuePending == 0U && snapshot.rxQueueOverflows == 1U);
    CHECK(snapshot.rxFrameCount == FPGA_RC_QUEUE_CAPACITY && snapshot.rxErrorCount == 1U);
    FpgaReceiveSpiFrame(frame);
    FpgaProtocol_Process();
    CHECK(g_fpga.rxFrameCount == FPGA_RC_QUEUE_CAPACITY + 1U);
    CHECK(FlashTxn_TestOperations() == ops);

    puts("PASS deferred SPI receive FIFO, idle filtering, wrap, explicit overflow/recovery");
}

/* Model a complete hardware transfer: the preloaded frame leaves the wire
 * before the completion ISR sees MOSI. Foreground is a separate step. */
static void ExchangePreloadedFrame(const uint8_t *request, uint8_t *wire)
{
    uint8_t padded[FPGA_PROTOCOL_SPI_TRANSFER_LEN] = {0};
    uint16_t words[FPGA_PROTOCOL_SPI_WORD_COUNT];
    CHECK(g_fpga.spiTransferNeedsRearm == 0U);
    memcpy(wire, g_fpga.txFrame, FPGA_PROTOCOL_TM_FRAME_LEN);
    memcpy(padded, request, FPGA_PROTOCOL_RC_FRAME_LEN);
    FpgaProtocol_TestPackSpiWords(padded, words);
    FpgaReceiveSpiWords(words);
    g_fpga.spiTransferNeedsRearm = 1U;
}

static void ReceiveTriggersTelemetry(void)
{
    const uint8_t poll[10] = {0x76, 0x25};
    uint8_t command[10] = {0x76, 0x25, 0x04, 17, 0, 0, 0, 0, 0, 0};
    uint8_t tx[122], saved[122];
    uint32_t ops;
    FpgaProtocol_TestReset();
    FpgaProtocol_Init();
    ops = FlashTxn_TestOperations();
    memcpy(saved, g_fpga.txFrame, sizeof(saved));

    /* Nothing on MOSI is needed to make the very first telemetry available. */
    CHECK(saved[0] == 0xEBU && saved[1] == 0x90U);
    CHECK(saved[121] == FpgaChecksum(saved, 2, 120));
    ExchangePreloadedFrame(poll, tx);
    CHECK(memcmp(tx, saved, sizeof(tx)) == 0);
    CHECK(g_fpga.spiTransferNeedsRearm == 1U);
    FpgaProtocol_Process();
    CHECK(g_fpga.spiTransferNeedsRearm == 0U);
    CHECK(FlashTxn_TestOperations() == ops && g_fpga.rxFrameCount == 0U);

    /* Freeze all 122 bytes even when live state changes mid-transaction. */
    memcpy(saved, g_fpga.txFrame, sizeof(saved));
    memcpy(tx, g_fpga.txFrame, 10U);
    g_fpga.txPower = 42U;
    FpgaProtocol_Process();
    memcpy(tx + 10U, g_fpga.txFrame + 10U, sizeof(tx) - 10U);
    CHECK(memcmp(tx, saved, sizeof(tx)) == 0);

    /* The SAME transaction receives the command and returns the old snapshot.
     * After processing, the very next transaction returns the changed value. */
    command[9] = FpgaChecksum(command, 2, 8);
    ExchangePreloadedFrame(command, tx);
    CHECK(memcmp(tx, saved, sizeof(tx)) == 0 && g_fpga.rxFrameCount == 0U);
    FpgaPrepareNextTransfer(); /* Must not rearm ahead of a queued command. */
    CHECK(g_fpga.spiTransferNeedsRearm == 1U);
    FpgaProtocol_Process();
    CHECK(g_fpga.rxFrameCount == 1U && g_fpga.spiTransferNeedsRearm == 0U);
    ExchangePreloadedFrame(poll, tx);
    CHECK(tx[0] == 0xEBU && tx[23] == 17U);
    CHECK(tx[121] == FpgaChecksum(tx, 2, 120));
    FpgaProtocol_Process();

    /* Clocking zeros also shifts out preloaded data, without RC side effects. */
    ops = FlashTxn_TestOperations();
    ExchangePreloadedFrame((uint8_t[10]){0}, tx);
    CHECK(tx[0] == 0xEBU && tx[23] == 17U);
    FpgaProtocol_Process();
    CHECK(g_fpga.rxFrameCount == 1U && FlashTxn_TestOperations() == ops);
    puts("PASS preloaded full-duplex snapshot: first CS, immutable in flight, command effects next CS, no dummy transfers");
}

static void TelemetryOnlyRequest(void)
{
    const uint8_t poll[10] = {0x76,0x25,0,0,0,0,0,0,0,0};
    uint8_t frame[10], tx[122];
    FpgaProtocolSnapshot before, after;
    uint32_t ops;
    unsigned i;
    FpgaProtocol_TestReset();
    g_fpga.initialized = 1U;
    FpgaProtocol_Init();
    g_fpga.lastCommandId = 4U;
    g_fpga.lastResult = -7;
    g_fpga.txPower = 17U;
    g_fpga.spiTransferNeedsRearm = 1U;
    FpgaPrepareNextTransfer();
    FpgaProtocol_GetSnapshot(&before);
    ops = FlashTxn_TestOperations();
    for (i = 0; i < 100U; ++i) {
        ExchangePreloadedFrame(poll, tx);
        CHECK(g_spiRx.head == g_spiRx.tail && g_spiRx.overflows == 0U);
        CHECK(tx[0] == 0xEBU && tx[1] == 0x90U && tx[23] == 17U);
        CHECK(tx[121] == FpgaChecksum(tx, 2, 120));
        FpgaProtocol_Process();
        CHECK(g_fpga.spiTransferNeedsRearm == 0U);
    }
    FpgaProtocol_GetSnapshot(&after);
    CHECK(after.physicalRxFrameCount == before.physicalRxFrameCount + 100U);
    before.physicalRxFrameCount = after.physicalRxFrameCount;
    memcpy(before.lastPhysicalRxFrame, after.lastPhysicalRxFrame, sizeof(before.lastPhysicalRxFrame));
    CHECK(memcmp(&before, &after, sizeof(before)) == 0);
    CHECK(g_fpga.lastResult == -7 && FlashTxn_TestOperations() == ops);
    CHECK(FpgaProtocol_TestGetLogCount() == 0U);

    /* It consumes no command queue slot even when normal commands fill it. */
    g_spiRx.head = FPGA_RC_QUEUE_CAPACITY;
    g_spiRx.tail = 0U;
    FpgaReceiveSpiFrame(poll);
    CHECK(g_spiRx.head == FPGA_RC_QUEUE_CAPACITY && g_spiRx.overflows == 0U);

    /* Exact 10-byte recognition: near matches still use normal validation. */
    for (i = 0; i < sizeof(frame); ++i) {
        FpgaProtocol_TestReset();
        g_fpga.initialized = 1U;
        memcpy(frame, poll, sizeof(frame));
        frame[i] ^= 1U;
        FpgaReceiveSpiFrame(frame);
        CHECK(g_spiRx.head - g_spiRx.tail == 1U);
        FpgaProtocol_Process();
        CHECK(FpgaProtocol_TestGetLogCount() == 1U);
    }
    puts("PASS exact telemetry-only trigger: no command queue, counters, RC log or Flash side effects");
}

static void SpiWordOrder(void)
{
    uint8_t tx[122], command[10] = {0x76,0x25,0xCC,0x12,0x34,0x56,0x78,0,0,0};
    uint16_t words[FPGA_PROTOCOL_SPI_WORD_COUNT + 1U];
    unsigned i;
    CHECK(FPGA_PROTOCOL_SPI_TRANSFER_LEN == 122U && FPGA_PROTOCOL_SPI_WORD_COUNT == 61U);
    for (i = 0; i < sizeof(tx); ++i) tx[i] = (uint8_t)(i ^ 0xA5U);
    words[61] = 0xDEADU;
    FpgaProtocol_TestPackSpiWords(tx, words);
    for (i = 0; i < 61; ++i) {
        CHECK((words[i] >> 8) == tx[2*i]);
        CHECK((words[i] & 255U) == tx[2*i+1]);
    }
    CHECK(words[61] == 0xDEADU); /* Exactly 61 words; no legacy trailing words written. */
    FpgaProtocol_TestReset();
    g_fpga.initialized = 1U;
    command[9] = FpgaChecksum(command, 2, 8);
    memcpy(tx, command, sizeof(command));
    FpgaProtocol_TestPackSpiWords(tx, words);
    CHECK(words[0] == 0x7625U && words[1] == 0xCC12U);
    FpgaProtocol_TestReceiveSpiWords(words);
    FpgaProtocol_Process();
    CHECK(g_fpga.utcSeconds == FPGA_SAT_TIME_EPOCH_OFFSET + 0x12345678U && g_fpga.rxFrameCount == 1U);
    for (i = 0; i < sizeof(command); ++i) CHECK(g_spiRx.lastFrame[i] == command[i]);
    puts("PASS 61 MSB-first TX words, RX command byte order and TX buffer boundary");
}

static void SatelliteTime(void)
{
    uint8_t payload = 0xABU, records[27], invalid[10] = {0x76,0x25,0xCC,0,0,0,1,0,0,0};
    FpgaProtocolSnapshot snapshot;
    char text[32];
    uint32_t ops;

    FpgaProtocol_TestReset();
    DataTransfer_TestReset();
    FpgaProtocol_Init();
    ops = FlashTxn_TestOperations();
    DataTransfer_TestSetTimeUs(10750000ULL);
    CHECK(!Send(0xCC,0,0,0,0,0x03,0xE7)); /* epoch + 999 ms */
    FpgaProtocol_GetSnapshot(&snapshot);
    CHECK(snapshot.utcValid && snapshot.utcSeconds == 502070400U && snapshot.utcMilliseconds == 999U);
    FpgaProtocol_FormatUtcTime(snapshot.utcSeconds, text, sizeof(text));
    CHECK(!strcmp(text, "2024-11-29 00:00:00"));
    CHECK(!DataTransfer_AppendBytes(0x37U,&payload,1));
    DataTransfer_TestSetTimeUs(10751000ULL);
    CHECK(!DataTransfer_AppendBytes(0x37U,&payload,1)); /* fractional carry after 1 ms */
    CHECK(Send(0xCC,0,0,0,1,0x03,0xE8) < 0); /* 1000 ms invalid */
    CHECK(Send(0xCC,0xFF,0xFF,0xFF,0xFF,0,0) < 0); /* record overflow */
    CHECK(FpgaProtocol_TestHandleRxFrameNoReset(invalid,NULL) < 0);
    DataTransfer_TestSetTimeUs(12751000ULL);
    CHECK(!DataTransfer_AppendBytes(0x37U,&payload,1));
    CHECK(DataTransfer_ReadPending(0,records,sizeof(records)) == sizeof(records));
    CHECK(FpgaReadBe32(records) == 502070400U && FpgaReadBe32(records+9) == 502070401U && FpgaReadBe32(records+18) == 502070403U);
    CHECK(g_fpga.utcSeconds == 502070400U && g_fpga.utcMilliseconds == 999U);
    CHECK(FlashTxn_TestOperations() == ops);
    CHECK(!Send(0xCC,0xE2,0x13,0x03,0x7F,0,0));
    CHECK(g_fpga.utcSeconds == UINT32_MAX);
    puts("PASS CMD_CC 2024 UTC epoch, milliseconds, record timestamp compatibility, bad-frame and overflow rejection");
}

static void SingleTransferTelemetry(void)
{
    uint8_t expected[122], wire[122];
    FpgaProtocol_TestReset();
    FpgaProtocol_Init();
    FpgaProtocol_TestBuildTelemetry(expected);
    memset(wire, 0xCC, sizeof(wire));
    /* First transaction must already have a complete snapshot before RX. */
    memcpy(wire, g_fpga.txFrame, sizeof(wire));
    CHECK(memcmp(wire, expected, sizeof(wire)) == 0);
    puts("PASS all 122 telemetry bytes, including checksum, in one transfer");
}

int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "poll")) TelemetryOnlyRequest();
    if (argc < 2 || !strcmp(argv[1], "continuous")) { SingleTransferTelemetry(); SpiWordOrder(); }
    if (argc < 2 || !strcmp(argv[1], "request")) ReceiveTriggersTelemetry();
    if (argc < 2 || !strcmp(argv[1], "write_reg")) WriteRegister();
    if (argc < 2 || !strcmp(argv[1], "receive")) ReceiveWhileBusy();
    if (argc < 2 || !strcmp(argv[1], "read_reg")) ReadRegisterFailure();
    if (argc < 2 || !strcmp(argv[1], "dt_enable")) PersistentDataTransferCommand();
    if (argc < 2 || !strcmp(argv[1], "reserved") || !strcmp(argv[1], "receipt_only")) ReceiveOnlyCommands();
    if (argc < 2 || !strcmp(argv[1], "telemetry")) Telemetry();
    if (argc < 2 || !strcmp(argv[1], "bounds")) BoundsAndPersistence();
    if (argc < 2 || !strcmp(argv[1], "utc")) SatelliteTime();
    if (argc < 2 || !strcmp(argv[1], "tx_power")) TxPowerMapping();
    if (argc < 2 || !strcmp(argv[1], "errors")) ErrorsAndAlerts();
    puts("PROTOCOL_V08 PASS");
    return 0;
}
