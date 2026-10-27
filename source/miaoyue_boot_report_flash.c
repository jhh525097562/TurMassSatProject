#include "miaoyue_boot_report_flash.h"

#include <string.h>

#if defined(PLATFORM_TMS570)
#include "flash_txn.h"
#endif

static uint8_t g_reportSlot[MIAOYUE_RECORD_SLOT_SIZE];
static uint8_t g_reportEncodedSlot[MIAOYUE_RECORD_SLOT_SIZE];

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
    return FlashTxn_Read(MIAOYUE_BOOT_TO_APP_BASE+off,data,len);
}
static int DataFlashErase(void *user)
{ (void)user; return FlashTxn_Erase(&g_flashTicket,MIAOYUE_BOOT_TO_APP_BASE); }
static int DataFlashProgram(void *user,uint32_t off,const uint8_t *data,uint32_t len)
{
    uint32_t done=0,chunk;
    (void)user;
    if(!data || !len || (off&7U) || (len&7U) || off>=MIAOYUE_DATA_FLASH_SECTOR_SIZE || len>MIAOYUE_DATA_FLASH_SECTOR_SIZE-off) return -1;
    while(done<len) {
        chunk=16U-((off+done)&15U); if(chunk>len-done) chunk=len-done;
        if(FlashTxn_Program(&g_flashTicket,MIAOYUE_BOOT_TO_APP_BASE+off+done,data+done,chunk)) return -1;
        done+=chunk;
    }
    return 0;
}
#endif

static int ProgramSlot(const MiaoyueBootReportFlashOps *ops,
                       uint32_t offset,
                       const uint8_t *slot)
{
    uint8_t verify[MIAOYUE_RECORD_SLOT_SIZE];

    if ((ops == 0) || (ops->program == 0) || (ops->read == 0) || (slot == 0)) {
        return -1;
    }
    if (ops->program(ops->user, offset, slot, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
        return -1;
    }
    if (ops->read(ops->user, offset, verify, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
        return -1;
    }
    return (memcmp(verify, slot, MIAOYUE_RECORD_SLOT_SIZE) == 0) ? 0 : -1;
}

static uint32_t SlotIsBlank(const uint8_t *slot)
{
    uint32_t i;

    for (i = 0U; i < MIAOYUE_RECORD_SLOT_SIZE; i++) {
        if (slot[i] != 0xFFU) {
            return 0U;
        }
    }
    return 1U;
}

int MiaoyueBootReportFlash_LoadLatest(const MiaoyueBootReportFlashOps *ops,
                                      uint32_t sector_length,
                                      MiaoyueBootToApp *report,
                                      uint32_t *sequence)
{
    uint32_t offset;
    uint32_t best_sequence = 0U;
    uint8_t found = 0U;
    MiaoyueBootToApp candidate;

    if ((ops == 0) || (ops->read == 0) || (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE)) {
        return -1;
    }
    if (report == 0) {
        return -1;
    }

    for (offset = 0U; (offset + MIAOYUE_RECORD_MIN_LEN) <= sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (ops->read(ops->user, offset, g_reportSlot, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return -1;
        }
        if (MiaoyueBootState_DecodeBootToApp(g_reportSlot, MIAOYUE_RECORD_SLOT_SIZE, &candidate) == 0) {
            uint32_t candidate_sequence = ReadBe32(&g_reportSlot[8U]);
            if ((found == 0U) || (candidate_sequence > best_sequence)) {
                best_sequence = candidate_sequence;
                *report = candidate;
                found = 1U;
            }
        }
    }

    if (found == 0U) {
        return -1;
    }
    if (sequence != 0) {
        *sequence = best_sequence;
    }
    return 0;
}

static int MiaoyueBootReportFlash_SaveImpl(const MiaoyueBootReportFlashOps *ops,
                                uint32_t sector_length,
                                const MiaoyueBootToApp *report,
                                uint32_t *sequence)
{
    uint32_t offset;
    uint32_t target_offset = MIAOYUE_DATA_FLASH_SECTOR_SIZE;
    uint32_t used = 0U;

    if ((report == 0) || (sequence == 0) || (sector_length > MIAOYUE_DATA_FLASH_SECTOR_SIZE) ||
        (ops == 0) || (ops->read == 0) || (ops->erase_sector == 0)) {
        return -1;
    }

    for (offset = 0U; offset < sector_length; offset += MIAOYUE_RECORD_SLOT_SIZE) {
        if (ops->read(ops->user, offset, g_reportSlot, MIAOYUE_RECORD_SLOT_SIZE) != 0) {
            return -1;
        }
        if (SlotIsBlank(g_reportSlot) != 0U) {
            target_offset = offset;
            break;
        }
    }

    if (target_offset == MIAOYUE_DATA_FLASH_SECTOR_SIZE) {
        if (ops->erase_sector(ops->user) != 0) {
            return -1;
        }
        target_offset = 0U;
    }

    *sequence += 1U;
    if (MiaoyueBootState_EncodeBootToApp(g_reportEncodedSlot,
                                         sizeof(g_reportEncodedSlot),
                                         *sequence,
                                         report,
                                         &used) != 0) {
        return -1;
    }

    return ProgramSlot(ops, target_offset, g_reportEncodedSlot);
}

int MiaoyueBootReportFlash_Save(const MiaoyueBootReportFlashOps *ops,
                                uint32_t sector_length,
                                const MiaoyueBootToApp *report,
                                uint32_t *sequence)
{
    int result;
#if defined(PLATFORM_TMS570)
    int target=(ops && ops->read==DataFlashRead);
    if(target && FlashTxn_Begin(FLASH_OWNER_REPORT,&g_flashTicket)) return -1;
#endif
    result=MiaoyueBootReportFlash_SaveImpl(ops,sector_length,report,sequence);
#if defined(PLATFORM_TMS570)
    if(target && FlashTxn_End(&g_flashTicket)) result=-1;
#endif
    return result;
}

void MiaoyueBootReportFlash_InitDataFlashOps(MiaoyueBootReportFlashOps *ops)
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
