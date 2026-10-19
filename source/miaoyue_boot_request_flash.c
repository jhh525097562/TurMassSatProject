#include "miaoyue_boot_request_flash.h"

#include <string.h>

#if defined(PLATFORM_TMS570)
#include "F021.h"
#include "reg_flash.h"
#include "system.h"
#endif

static uint8_t g_requestSlot[MIAOYUE_RECORD_SLOT_SIZE];
static uint8_t g_requestEncodedSlot[MIAOYUE_RECORD_SLOT_SIZE];

#define MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE MIAOYUE_RECORD_COMMIT_LEN
#define MIAOYUE_DATA_FLASH_DATA_WIDTH 16U

static int ProgramAndVerify(const MiaoyueBootRequestFlashOps *ops,
                            uint32_t offset,
                            const uint8_t *data,
                            uint32_t length);

static uint32_t ReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}

#if defined(PLATFORM_TMS570)
#define MIAOYUE_APP_TO_BOOT_EEPROM_SECTOR 1U

static void AllowBlankEepromReads(void)
{
    flashWREG->FSMWRENA = 0x5U;
    flashWREG->EECTRL1 |= 0x00000020U;
    flashWREG->FSMWRENA = 0xAU;
}

#if !defined(MIAOYUE_F021_WATCHDOG_EXTERNAL)
Fapi_StatusType Fapi_serviceWatchdogTimer(void)
{
    return Fapi_Status_Success;
}
#endif

static int DataFlashInit(void)
{
    if (Fapi_initializeFlashBanks((uint32_t)(HCLK_FREQ + 0.999999F)) != Fapi_Status_Success) {
        return -1;
    }
    AllowBlankEepromReads();
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    if (Fapi_setActiveFlashBank(Fapi_FlashBank7) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    if (Fapi_enableEepromBankSectors((uint32_t)1U << MIAOYUE_APP_TO_BOOT_EEPROM_SECTOR,
                                     0U) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    return 0;
}

static int DataFlashRead(void *user, uint32_t offset, uint8_t *data, uint32_t length)
{
    (void)user;
    if ((data == 0) || ((offset + length) > MIAOYUE_DATA_FLASH_SECTOR_SIZE)) {
        return -1;
    }
#if defined(PLATFORM_TMS570)
    AllowBlankEepromReads();
#endif
    memcpy(data, (const void *)(MIAOYUE_APP_TO_BOOT_BASE + offset), length);
    return 0;
}

static int DataFlashErase(void *user)
{
    (void)user;
    if (DataFlashInit() != 0) {
        return -1;
    }
    if (Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,
                                          (uint32_t *)MIAOYUE_APP_TO_BOOT_BASE) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    if (FAPI_GET_FSM_STATUS != Fapi_Status_Success) {
        return -1;
    }
    Fapi_flushPipeline();
    return 0;
}

static int DataFlashProgram(void *user, uint32_t offset, const uint8_t *data, uint32_t length)
{
    uint32_t written = 0U;
    uint8_t chunk;

    (void)user;
    if ((data == 0) || ((offset + length) > MIAOYUE_DATA_FLASH_SECTOR_SIZE) ||
        ((offset % MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0U) ||
        ((length % MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0U) ||
        (DataFlashInit() != 0)) {
        return -1;
    }

    while (written < length) {
        chunk = (uint8_t)(((length - written) > 16U) ? 16U : (length - written));
        if (Fapi_issueProgrammingCommand((uint32_t *)(MIAOYUE_APP_TO_BOOT_BASE + offset + written),
                                         (uint8_t *)&data[written],
                                         chunk,
                                         0,
                                         0,
                                         Fapi_AutoEccGeneration) != Fapi_Status_Success) {
            return -1;
        }
        while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
        }
        if (FAPI_GET_FSM_STATUS != Fapi_Status_Success) {
            return -1;
        }
        Fapi_flushPipeline();
        written += chunk;
    }
    return 0;
}
#endif

static int ProgramSlot(const MiaoyueBootRequestFlashOps *ops,
                       uint32_t offset,
                       const uint8_t *slot)
{
    uint8_t verify[MIAOYUE_RECORD_SLOT_SIZE];

    if ((ops == 0) || (ops->program == 0) || (ops->read == 0) || (slot == 0)) {
        return -1;
    }
    if (ProgramAndVerify(ops,
                         offset + MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE,
                         &slot[MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE],
                         MIAOYUE_RECORD_SLOT_SIZE -
                             MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0) {
        return -1;
    }
    if (ops->program(ops->user,
                     offset,
                     slot,
                     MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0) {
        return -1;
    }
    if (ops->read(ops->user, offset, verify, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
        return 0;
    }
    return (memcmp(verify, slot, MIAOYUE_RECORD_SLOT_SIZE) == 0) ? 0 : -1;
}

static int ProgramAndVerify(const MiaoyueBootRequestFlashOps *ops,
                            uint32_t offset,
                            const uint8_t *data,
                            uint32_t length)
{
    uint8_t verify[MIAOYUE_RECORD_SLOT_SIZE];
    uint32_t programmed = 0U;

    if ((ops == 0) || (ops->program == 0) || (ops->read == 0) ||
        (data == 0) || (length > sizeof(verify))) {
        return -1;
    }
    while (programmed < length) {
        uint32_t address = offset + programmed;
        uint32_t chunk = MIAOYUE_DATA_FLASH_DATA_WIDTH -
                         (address % MIAOYUE_DATA_FLASH_DATA_WIDTH);
        if (chunk > (length - programmed)) {
            chunk = length - programmed;
        }
        if (ops->program(ops->user, address, &data[programmed], chunk) != 0) {
            return -1;
        }
        programmed += chunk;
    }
    if (ops->read(ops->user, offset, verify, length) != 0) {
        return -1;
    }
    return (memcmp(verify, data, length) == 0) ? 0 : -1;
}

static uint32_t BytesAreBlank(const uint8_t *data, uint32_t length)
{
    uint32_t i;

    for (i = 0U; i < length; i++) {
        if (data[i] != 0xFFU) {
            return 0U;
        }
    }
    return 1U;
}

static uint32_t SlotIsBlank(const uint8_t *slot)
{
    return BytesAreBlank(slot, MIAOYUE_RECORD_SLOT_SIZE);
}

int MiaoyueBootRequestFlash_LoadLatest(const MiaoyueBootRequestFlashOps *ops,
                                       uint32_t sector_length,
                                       MiaoyueAppToBoot *request,
                                       uint32_t *sequence)
{
    uint32_t offset;
    uint32_t best_sequence = 0U;
    uint8_t found = 0U;
    MiaoyueAppToBoot candidate;

    if ((ops == 0) || (ops->read == 0) || (request == 0) ||
        (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE)) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    for (offset = 0U; (offset + MIAOYUE_RECORD_MIN_LEN) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (ops->read(ops->user, offset, g_requestSlot, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return MIAOYUE_BOOT_REQUEST_STORE_ERR;
        }
        if (MiaoyueBootState_DecodeAppToBoot(g_requestSlot, MIAOYUE_RECORD_SLOT_SIZE, &candidate) == 0) {
            uint32_t candidate_sequence = ReadBe32(&g_requestSlot[8U]);
            if ((found == 0U) || (candidate_sequence > best_sequence)) {
                best_sequence = candidate_sequence;
                *request = candidate;
                found = 1U;
            }
        }
    }

    if (found == 0U) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }
    if (sequence != 0) {
        *sequence = best_sequence;
    }
    return MIAOYUE_BOOT_REQUEST_STORE_OK;
}

int MiaoyueBootRequestFlash_Save(const MiaoyueBootRequestFlashOps *ops,
                                 uint32_t sector_length,
                                 const MiaoyueAppToBoot *request,
                                 uint32_t *sequence)
{
    uint32_t used = 0U;
    uint32_t offset;
    uint32_t next_sequence;
    uint32_t target_offset = MIAOYUE_DATA_FLASH_SECTOR_SIZE;

    if ((request == 0) || (sequence == 0) ||
        (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE) ||
        (ops == 0) || (ops->read == 0) || (ops->erase_sector == 0)) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    for (offset = 0U; offset < sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (ops->read(ops->user, offset, g_requestSlot, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return MIAOYUE_BOOT_REQUEST_STORE_ERR;
        }
        if (SlotIsBlank(g_requestSlot) != 0U) {
            target_offset = offset;
            break;
        }
    }

    if (target_offset == MIAOYUE_DATA_FLASH_SECTOR_SIZE) {
        return MIAOYUE_BOOT_REQUEST_STORE_FULL;
    }

    next_sequence = *sequence + 1U;
    if (MiaoyueBootState_EncodeAppToBoot(g_requestEncodedSlot,
                                         sizeof(g_requestEncodedSlot),
                                         next_sequence,
                                         request,
                                         &used) != MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    if (ProgramSlot(ops, target_offset, g_requestEncodedSlot) != 0) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }
    *sequence = next_sequence;
    return MIAOYUE_BOOT_REQUEST_STORE_OK;
}

int MiaoyueBootRequestFlash_AppendWithoutErase(
    const MiaoyueBootRequestFlashOps *ops,
    uint32_t sector_length,
    const MiaoyueAppToBoot *request,
    uint32_t *sequence)
{
    MiaoyueAppToBoot verified_request;
    uint32_t used = 0U;
    uint32_t offset;
    uint32_t next_sequence;
    uint32_t target_offset = MIAOYUE_DATA_FLASH_SECTOR_SIZE;

    if ((request == 0) || (sequence == 0) ||
        (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE) ||
        (ops == 0) || (ops->read == 0) || (ops->program == 0)) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    for (offset = 0U;
         (offset + MIAOYUE_RECORD_SLOT_SIZE) <= sector_length;
         offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (ops->read(ops->user, offset, g_requestSlot,
                      MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return MIAOYUE_BOOT_REQUEST_STORE_ERR;
        }
        if (SlotIsBlank(g_requestSlot) != 0U) {
            target_offset = offset;
            break;
        }
    }
    if (target_offset == MIAOYUE_DATA_FLASH_SECTOR_SIZE) {
        return MIAOYUE_BOOT_REQUEST_STORE_FULL;
    }

    next_sequence = *sequence + 1U;
    (void)memset(g_requestEncodedSlot, 0xFF, sizeof(g_requestEncodedSlot));
    if (MiaoyueBootState_EncodeAppToBoot(g_requestEncodedSlot,
                                         sizeof(g_requestEncodedSlot),
                                         next_sequence,
                                         request,
                                         &used) != MIAOYUE_BOOT_REQUEST_STORE_OK) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    if (ProgramAndVerify(ops,
                         target_offset + MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE,
                         &g_requestEncodedSlot[MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE],
                         MIAOYUE_RECORD_SLOT_SIZE -
                             MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }
    if (ops->program(ops->user,
                     target_offset,
                     g_requestEncodedSlot,
                     MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0) {
        return MIAOYUE_BOOT_REQUEST_STORE_ERR;
    }

    /* A successful commit program is authoritative if its readback is unavailable. */
    if (ops->read(ops->user,
                  target_offset,
                  g_requestSlot,
                  MIAOYUE_RECORD_SLOT_SIZE) == 0) {
        if ((memcmp(g_requestSlot,
                    g_requestEncodedSlot,
                    MIAOYUE_RECORD_SLOT_SIZE) != 0) ||
            (MiaoyueBootState_DecodeAppToBoot(g_requestSlot,
                                              MIAOYUE_RECORD_SLOT_SIZE,
                                              &verified_request) != 0)) {
            return MIAOYUE_BOOT_REQUEST_STORE_ERR;
        }
    }

    *sequence = next_sequence;
    return MIAOYUE_BOOT_REQUEST_STORE_OK;
}

int MiaoyueBootRequestFlash_InspectLatest(
    const MiaoyueBootRequestFlashOps *ops,
    uint32_t sector_length,
    MiaoyueAppToBoot *request,
    uint32_t *sequence)
{
    MiaoyueAppToBoot candidate;
    MiaoyueAppToBoot latest;
    uint32_t best_sequence = 0U;
    uint32_t offset;
    uint8_t found = 0U;
    uint8_t corrupt = 0U;

    if ((ops == 0) || (ops->read == 0) || (request == 0) ||
        (sequence == 0) ||
        (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE)) {
        return MIAOYUE_BOOT_REQUEST_FLASH_READ_ERR;
    }

    for (offset = 0U;
         (offset + MIAOYUE_RECORD_SLOT_SIZE) <= sector_length;
         offset += MIAOYUE_RECORD_SLOT_SIZE) {
        uint32_t candidate_sequence;

        if (ops->read(ops->user, offset, g_requestSlot,
                      MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return MIAOYUE_BOOT_REQUEST_FLASH_READ_ERR;
        }
        if (SlotIsBlank(g_requestSlot) != 0U) {
            continue;
        }
        if (BytesAreBlank(g_requestSlot,
                          MIAOYUE_DATA_FLASH_ECC_UNIT_SIZE) != 0U) {
            continue;
        }
        if (MiaoyueBootState_DecodeAppToBoot(g_requestSlot,
                                             MIAOYUE_RECORD_SLOT_SIZE,
                                             &candidate) != 0) {
            corrupt = 1U;
            continue;
        }
        candidate_sequence = ReadBe32(&g_requestSlot[8U]);
        if ((found == 0U) || (candidate_sequence > best_sequence)) {
            latest = candidate;
            best_sequence = candidate_sequence;
            found = 1U;
        }
    }

    if (corrupt != 0U) {
        return MIAOYUE_BOOT_REQUEST_FLASH_CORRUPT;
    }
    if (found == 0U) {
        return MIAOYUE_BOOT_REQUEST_FLASH_BLANK;
    }
    *request = latest;
    *sequence = best_sequence;
    return MIAOYUE_BOOT_REQUEST_FLASH_VALID;
}

void MiaoyueBootRequestFlash_InitDataFlashOps(MiaoyueBootRequestFlashOps *ops)
{
    if (ops == 0) {
        return;
    }
    memset(ops, 0, sizeof(*ops));
#if defined(PLATFORM_TMS570)
    ops->read = DataFlashRead;
    ops->erase_sector = DataFlashErase;
    ops->program = DataFlashProgram;
#endif
}
