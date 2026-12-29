#include "miaoyue_boot_request_flash.h"

#include <string.h>

#if defined(PLATFORM_TMS570)
#include "flash_txn.h"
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
static FlashTicket g_flashTicket;
static int DataFlashRead(void *user,uint32_t off,uint8_t *data,uint32_t len)
{
    (void)user;
    if(off>=MIAOYUE_DATA_FLASH_SECTOR_SIZE || len>MIAOYUE_DATA_FLASH_SECTOR_SIZE-off) return -1;
    return FlashTxn_Read(MIAOYUE_APP_TO_BOOT_BASE+off,data,len);
}
static int DataFlashErase(void *user)
{ (void)user; return FlashTxn_Erase(&g_flashTicket,MIAOYUE_APP_TO_BOOT_BASE); }
static int DataFlashProgram(void *user,uint32_t off,const uint8_t *data,uint32_t len)
{
    uint32_t done=0,chunk;
    (void)user;
    if(!data || !len || (off&7U) || (len&7U) || off>=MIAOYUE_DATA_FLASH_SECTOR_SIZE || len>MIAOYUE_DATA_FLASH_SECTOR_SIZE-off) return -1;
    while(done<len) {
        chunk=16U-((off+done)&15U); if(chunk>len-done) chunk=len-done;
        if(FlashTxn_Program(&g_flashTicket,MIAOYUE_APP_TO_BOOT_BASE+off+done,data+done,chunk)) return -1;
        done+=chunk;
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

static int MiaoyueBootRequestFlash_SaveImpl(const MiaoyueBootRequestFlashOps *ops,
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

int MiaoyueBootRequestFlash_Save(const MiaoyueBootRequestFlashOps *ops,
                                 uint32_t sector_length,
                                 const MiaoyueAppToBoot *request,
                                 uint32_t *sequence)
{
    int result;
#if defined(PLATFORM_TMS570)
    int target=(ops && ops->read==DataFlashRead);
    if(target && FlashTxn_Begin(FLASH_OWNER_REQUEST,&g_flashTicket)) return -1;
#endif
    result=MiaoyueBootRequestFlash_SaveImpl(ops,sector_length,request,sequence);
#if defined(PLATFORM_TMS570)
    if(target && FlashTxn_End(&g_flashTicket)) result=-1;
#endif
    return result;
}

static int MiaoyueBootRequestFlash_AppendWithoutEraseImpl(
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

int MiaoyueBootRequestFlash_AppendWithoutErase(
    const MiaoyueBootRequestFlashOps *ops,
    uint32_t sector_length,
    const MiaoyueAppToBoot *request,
    uint32_t *sequence)
{
    int result;
#if defined(PLATFORM_TMS570)
    int target=(ops && ops->read==DataFlashRead);
    if(target && FlashTxn_Begin(FLASH_OWNER_REQUEST,&g_flashTicket)) return -1;
#endif
    result=MiaoyueBootRequestFlash_AppendWithoutEraseImpl(ops,sector_length,request,sequence);
#if defined(PLATFORM_TMS570)
    if(target && FlashTxn_End(&g_flashTicket)) result=-1;
#endif
    return result;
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
