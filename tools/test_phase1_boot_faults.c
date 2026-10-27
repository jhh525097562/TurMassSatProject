#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "miaoyue_boot_decision.h"
#include "miaoyue_boot_report_flash.h"
#include "miaoyue_boot_request_flash.h"
#include "miaoyue_boot_request_store.h"
#include "miaoyue_boot_state.h"

typedef struct {
    uint8_t sector[3U * MIAOYUE_RECORD_SLOT_SIZE];
    uint8_t fail_commit;
    uint8_t tear_report;
} FlashStub;

static int StubRead(void *user, uint32_t offset,
                    uint8_t *data, uint32_t length)
{
    FlashStub *stub = (FlashStub *)user;
    if (offset + length > sizeof(stub->sector)) { return -1; }
    memcpy(data, &stub->sector[offset], length);
    return 0;
}

static int StubProgram(void *user, uint32_t offset,
                       const uint8_t *data, uint32_t length)
{
    FlashStub *stub = (FlashStub *)user;
    if (offset + length > sizeof(stub->sector)) { return -1; }
    if (stub->fail_commit != 0U &&
        (offset == MIAOYUE_RECORD_SLOT_SIZE) && (length == 8U)) {
        return -1;
    }
    if (stub->tear_report != 0U &&
        (offset == MIAOYUE_RECORD_SLOT_SIZE)) {
        memcpy(&stub->sector[offset], data,
               MIAOYUE_RECORD_HEADER_LEN + 1U);
        return -1;
    }
    memcpy(&stub->sector[offset], data, length);
    return 0;
}

static int StubErase(void *user)
{
    FlashStub *stub = (FlashStub *)user;
    memset(stub->sector, 0xFF, sizeof(stub->sector));
    return 0;
}

static void TestAppToBootRecords(void)
{
    uint8_t sector[3U * MIAOYUE_RECORD_SLOT_SIZE];
    MiaoyueAppToBoot request = {0};
    MiaoyueAppToBoot latest = {0};
    uint32_t sequence = 0U;

    memset(sector, 0xFF, sizeof(sector));
    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_CONFIRMED;
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_A;
    request.confirmed_slot = (uint8_t)MIAOYUE_SLOT_APP_A;
    assert(MiaoyueBootRequestStore_Append(sector, sizeof(sector),
                                          &request, &sequence) == 0);
    assert(sequence == 1U);

    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_TRIAL;
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    request.pending_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    assert(MiaoyueBootRequestStore_Append(sector, sizeof(sector),
                                          &request, &sequence) == 0);
    assert(sequence == 2U);
    assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector),
                                              &latest, &sequence) == 0);
    assert(sequence == 2U && latest.current_slot == MIAOYUE_SLOT_APP_B);
    printf("ME01_APP_TO_BOOT latest_seq=%lu slot=%u\n",
           (unsigned long)sequence, latest.current_slot);

    sector[MIAOYUE_RECORD_SLOT_SIZE + MIAOYUE_RECORD_HEADER_LEN + 1U] ^= 1U;
    assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector),
                                              &latest, &sequence) == 0);
    assert(sequence == 1U && latest.current_slot == MIAOYUE_SLOT_APP_A);
    printf("ME01_APP_TO_BOOT bad_crc_fallback_seq=%lu\n",
           (unsigned long)sequence);

    memset(&sector[MIAOYUE_RECORD_SLOT_SIZE], 0xFF,
           MIAOYUE_RECORD_SLOT_SIZE);
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    assert(MiaoyueBootState_EncodeAppToBoot(
               &sector[2U * MIAOYUE_RECORD_SLOT_SIZE],
               MIAOYUE_RECORD_SLOT_SIZE, 3U, &request, &sequence) == 0);
    memset(&sector[2U * MIAOYUE_RECORD_SLOT_SIZE], 0xFF,
           MIAOYUE_RECORD_COMMIT_LEN);
    assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector),
                                              &latest, &sequence) == 0);
    assert(sequence == 1U && latest.current_slot == MIAOYUE_SLOT_APP_A);
    printf("ME01_APP_TO_BOOT torn_commit_fallback_seq=%lu\n",
           (unsigned long)sequence);
}

static void TestBootToAppRecords(void)
{
    uint8_t sector[2U * MIAOYUE_RECORD_SLOT_SIZE];
    MiaoyueBootToApp report = {0};
    MiaoyueBootToApp latest = {0};
    uint32_t used = 0U;

    memset(sector, 0xFF, sizeof(sector));
    report.boot_target = (uint8_t)MIAOYUE_SLOT_APP_A;
    report.boot_action = (uint8_t)MIAOYUE_BOOT_ACTION_NORMAL;
    report.image_crc_status = (uint16_t)MIAOYUE_IMAGE_CRC_STATUS_OK;
    assert(MiaoyueBootState_EncodeBootToApp(sector,
                                            MIAOYUE_RECORD_SLOT_SIZE,
                                            1U, &report, &used) == 0);
    report.boot_target = (uint8_t)MIAOYUE_SLOT_APP_B;
    report.boot_action = (uint8_t)MIAOYUE_BOOT_ACTION_TRIAL;
    assert(MiaoyueBootState_EncodeBootToApp(
               &sector[MIAOYUE_RECORD_SLOT_SIZE],
               MIAOYUE_RECORD_SLOT_SIZE, 2U, &report, &used) == 0);
    assert(MiaoyueBootState_FindLatestBootToApp(sector, sizeof(sector),
                                                &latest) == 0);
    assert(latest.boot_target == MIAOYUE_SLOT_APP_B &&
           latest.boot_action == MIAOYUE_BOOT_ACTION_TRIAL);
    printf("ME01_BOOT_TO_APP latest_slot=%u action=%u\n",
           latest.boot_target, latest.boot_action);

    sector[MIAOYUE_RECORD_SLOT_SIZE + MIAOYUE_RECORD_HEADER_LEN] ^= 1U;
    assert(MiaoyueBootState_FindLatestBootToApp(sector, sizeof(sector),
                                                &latest) == 0);
    assert(latest.boot_target == MIAOYUE_SLOT_APP_A &&
           latest.boot_action == MIAOYUE_BOOT_ACTION_NORMAL);
    printf("ME01_BOOT_TO_APP bad_crc_fallback_slot=%u\n",
           latest.boot_target);
}

static void TestFlashRecordCommit(void)
{
    FlashStub stub;
    MiaoyueBootRequestFlashOps request_ops;
    MiaoyueBootReportFlashOps report_ops;
    MiaoyueAppToBoot request = {0};
    MiaoyueAppToBoot loaded_request = {0};
    MiaoyueBootToApp report = {0};
    MiaoyueBootToApp loaded_report = {0};
    uint32_t sequence = 0U;

    memset(&stub, 0xFF, sizeof(stub));
    stub.fail_commit = 0U;
    stub.tear_report = 0U;
    memset(&request_ops, 0, sizeof(request_ops));
    request_ops.user = &stub;
    request_ops.read = StubRead;
    request_ops.program = StubProgram;
    request_ops.erase_sector = StubErase;
    request.confirmed_slot = (uint8_t)MIAOYUE_SLOT_APP_A;
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_A;
    assert(MiaoyueBootRequestFlash_Save(&request_ops, sizeof(stub.sector),
                                        &request, &sequence) == 0);
    assert(sequence == 1U);
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    stub.fail_commit = 1U;
    assert(MiaoyueBootRequestFlash_Save(&request_ops, sizeof(stub.sector),
                                        &request, &sequence) != 0);
    assert(MiaoyueBootRequestFlash_LoadLatest(
               &request_ops, sizeof(stub.sector),
               &loaded_request, &sequence) == 0);
    assert(sequence == 1U &&
           loaded_request.current_slot == MIAOYUE_SLOT_APP_A);
    printf("ME01_FLASH_REQUEST torn_commit_fallback_seq=%lu\n",
           (unsigned long)sequence);

    StubErase(&stub);
    memset(&report_ops, 0, sizeof(report_ops));
    report_ops.user = &stub;
    report_ops.read = StubRead;
    report_ops.program = StubProgram;
    report_ops.erase_sector = StubErase;
    sequence = 0U;
    report.boot_target = (uint8_t)MIAOYUE_SLOT_APP_A;
    assert(MiaoyueBootReportFlash_Save(&report_ops, sizeof(stub.sector),
                                       &report, &sequence) == 0);
    report.boot_target = (uint8_t)MIAOYUE_SLOT_APP_B;
    stub.tear_report = 1U;
    assert(MiaoyueBootReportFlash_Save(&report_ops, sizeof(stub.sector),
                                       &report, &sequence) != 0);
    assert(MiaoyueBootReportFlash_LoadLatest(
               &report_ops, sizeof(stub.sector),
               &loaded_report, &sequence) == 0);
    assert(sequence == 1U &&
           loaded_report.boot_target == MIAOYUE_SLOT_APP_A);
    printf("ME01_FLASH_REPORT torn_record_fallback_seq=%lu\n",
           (unsigned long)sequence);
}

static void TestBootFallback(void)
{
    MiaoyueAppToBoot request = {0};
    MiaoyueBootDecision decision;

    request.upgrade_state = (uint8_t)MIAOYUE_UPGRADE_CONFIRMED;
    request.current_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    request.confirmed_slot = (uint8_t)MIAOYUE_SLOT_APP_B;
    request.previous_slot = (uint8_t)MIAOYUE_SLOT_APP_A;
    assert(MiaoyueBootDecision_SelectWithAvailability(
               &request, 1U, 0U, 0U, 1U, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_DEFAULT &&
           decision.boot_to_app.boot_action == MIAOYUE_BOOT_ACTION_DEFAULT &&
           decision.boot_to_app.rollback_reason ==
               MIAOYUE_ROLLBACK_CONFIRMED_SLOT_INVALID);
    printf("ER08_DEFAULT_FALLBACK slot=%u action=%u\n",
           decision.boot_to_app.boot_target,
           decision.boot_to_app.boot_action);

    assert(MiaoyueBootDecision_SelectWithAvailability(
               &request, 1U, 0U, 0U, 0U, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_NONE &&
           decision.boot_to_app.boot_action ==
               MIAOYUE_BOOT_ACTION_RECOVERY_WAIT);
    printf("ER08_ALL_INVALID slot=%u action=%u\n",
           decision.boot_to_app.boot_target,
           decision.boot_to_app.boot_action);
}

static void TestRecordHeaderBoundaries(void)
{
    uint8_t sector[2U * MIAOYUE_RECORD_SLOT_SIZE], good[sizeof(sector)];
    const unsigned offsets[] = {0U, 4U, 6U, 7U};
    MiaoyueAppToBoot request = {0}, loaded = {0};
    MiaoyueBootDecision decision;
    uint32_t sequence = 0U;
    unsigned i;
    memset(sector, 255, sizeof(sector));
    assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector), &loaded, &sequence) != 0);
    request.current_slot = MIAOYUE_SLOT_APP_A;
    request.confirmed_slot = MIAOYUE_SLOT_APP_A;
    assert(MiaoyueBootRequestStore_Append(sector, sizeof(sector), &request, &sequence) == 0);
    request.current_slot = MIAOYUE_SLOT_APP_B;
    assert(MiaoyueBootRequestStore_Append(sector, sizeof(sector), &request, &sequence) == 0);
    memcpy(good, sector, sizeof(good));
    for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        memcpy(sector, good, sizeof(sector));
        sector[MIAOYUE_RECORD_SLOT_SIZE + offsets[i]] ^= 1U;
        assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector), &loaded, &sequence) == 0);
        assert(sequence == 1U && loaded.current_slot == MIAOYUE_SLOT_APP_A);
    }
    memset(sector, 0, sizeof(sector));
    assert(MiaoyueBootRequestStore_LoadLatest(sector, sizeof(sector), &loaded, &sequence) != 0);
    assert(MiaoyueBootDecision_SelectWithAvailability(0, 0, 1, 1, 1, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_APP_A);
    assert(MiaoyueBootDecision_SelectWithAvailability(0, 0, 0, 1, 1, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_APP_B);
    assert(MiaoyueBootDecision_SelectWithAvailability(0, 0, 0, 0, 1, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_DEFAULT);
    assert(MiaoyueBootDecision_SelectWithAvailability(0, 0, 0, 0, 0, &decision) == 0);
    assert(decision.slot == MIAOYUE_SLOT_NONE);
    puts("ME03_BOUNDARIES_PASS blank,invalid,magic,version,length,fallback_priority");
}

int main(void)
{
    TestAppToBootRecords();
    TestBootToAppRecords();
    TestFlashRecordCommit();
    TestBootFallback();
    TestRecordHeaderBoundaries();
    puts("PHASE1_BOOT_FAULTS_PASS");
    return 0;
}
