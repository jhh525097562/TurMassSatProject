#include "miaoyue_image_writer.h"

#include <string.h>

#ifndef MIAOYUE_APP_VERSION
#define MIAOYUE_APP_VERSION 0x00000000U
#endif

#if defined(PLATFORM_TMS570)
#include "external_watchdog.h"
#include "flash_txn.h"
#include "sys_core.h"
#include "system.h"
#endif

#define MIAOYUE_PROGRAM_FLASH_SECTOR_SIZE 0x00020000UL

static uint8_t g_verifyBuffer[64U];
static uint8_t g_statusBuffer[MIAOYUE_APP_STATUS_WORD_COUNT * 4U];
volatile uint32_t g_miaoyueImageWriterStage;
volatile uint32_t g_miaoyueImageWriterAddress;
volatile uint32_t g_miaoyueImageWriterLength;
volatile int32_t g_miaoyueImageWriterStatus;
static MiaoyueImageWriterServiceCallback g_serviceCallback;

#if defined(PLATFORM_TMS570)
static int F021Erase(void *user,uint32_t address,uint32_t length)
{
    FlashTicket ticket; uint32_t done=0; int result=0;
    (void)user;
    if(!length || (address&0x1FFFFU) || (length&0x1FFFFU) ||
       FlashTxn_Begin(FLASH_OWNER_IMAGE,&ticket)) return -1;
    while(done<length) {
        if(FlashTxn_Erase(&ticket,address+done)) { result=-1; break; }
        done+=MIAOYUE_PROGRAM_FLASH_SECTOR_SIZE;
        ExternalWatchdog_Process(0);
        if(g_serviceCallback) g_serviceCallback();
    }
    if(FlashTxn_End(&ticket)) result=-1;
    return result;
}
static int F021Program(void *user,uint32_t address,const uint8_t *data,uint32_t length)
{
    FlashTicket ticket; uint32_t done=0,chunk; int result=0;
    (void)user;
    if(!data || !length || (address&7U) || (length&7U) ||
       FlashTxn_Begin(FLASH_OWNER_IMAGE,&ticket)) return -1;
    while(done<length) {
        chunk=16U-((address+done)&15U); if(chunk>length-done) chunk=length-done;
        if(FlashTxn_Program(&ticket,address+done,data+done,chunk)) { result=-1; break; }
        done+=chunk;
    }
    if(FlashTxn_End(&ticket)) result=-1;
    return result;
}
static int F021Read(void *user,uint32_t address,uint8_t *data,uint32_t length)
{ (void)user; return FlashTxn_Read(address,data,length); }

#endif

static void WriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static uint32_t GetSlotBase(MiaoyueSlotId slot)
{
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return MIAOYUE_APP_A_BASE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return MIAOYUE_APP_B_BASE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT) {
        return MIAOYUE_DEFAULT_APP_BASE;
    }
    return 0U;
}

static uint32_t GetSlotSize(MiaoyueSlotId slot)
{
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return MIAOYUE_APP_A_SIZE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return MIAOYUE_APP_B_SIZE;
    }
    if (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT) {
        return MIAOYUE_DEFAULT_APP_SIZE;
    }
    return 0U;
}

static uint32_t UpdateCrc32(uint32_t crc, const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++) {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++) {
            if ((crc & 1U) != 0U) {
                crc = (crc >> 1U) ^ 0xEDB88320UL;
            } else {
                crc >>= 1U;
            }
        }
    }
    return crc;
}

static int ProgramImageBytes(MiaoyueImageWriterContext *context,
                             const uint8_t *data,
                             uint32_t length)
{
    uint32_t address;

    if (length == 0U) {
        return MIAOYUE_IMAGE_WRITER_OK;
    }
    address = context->base + MIAOYUE_IMAGE_CRC_OFFSET + context->programmed;
    if (context->ops->program(context->ops->user, address, data, length) != 0) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }
    context->programmed += length;
    return MIAOYUE_IMAGE_WRITER_OK;
}

static int FlushPendingImageBytes(MiaoyueImageWriterContext *context)
{
    uint8_t i;

    if (context->pending_length == 0U) {
        return MIAOYUE_IMAGE_WRITER_OK;
    }
    for (i = context->pending_length; i < sizeof(context->pending); i++) {
        context->pending[i] = 0xFFU;
    }
    if (ProgramImageBytes(context, context->pending, sizeof(context->pending)) != MIAOYUE_IMAGE_WRITER_OK) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }
    context->pending_length = 0U;
    return MIAOYUE_IMAGE_WRITER_OK;
}

int MiaoyueImageWriter_Begin(MiaoyueImageWriterContext *context,
                             const MiaoyueImageWriterOps *ops,
                             MiaoyueSlotId slot,
                             uint32_t image_size,
                             uint32_t image_crc)
{
    uint32_t base = GetSlotBase(slot);
    if (base == 0U) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }
    return MiaoyueImageWriter_BeginWithEntry(context,
                                            ops,
                                            slot,
                                            image_size,
                                            image_crc,
                                            base + MIAOYUE_IMAGE_CRC_OFFSET);
}

int MiaoyueImageWriter_BeginWithEntry(MiaoyueImageWriterContext *context,
                                      const MiaoyueImageWriterOps *ops,
                                      MiaoyueSlotId slot,
                                      uint32_t image_size,
                                      uint32_t image_crc,
                                      uint32_t entry_address)
{
    return MiaoyueImageWriter_BeginWithEntryAndVersion(context,
                                                       ops,
                                                       slot,
                                                       image_size,
                                                       image_crc,
                                                       entry_address,
                                                       MIAOYUE_APP_VERSION);
}

int MiaoyueImageWriter_BeginWithEntryAndVersion(MiaoyueImageWriterContext *context,
                                                const MiaoyueImageWriterOps *ops,
                                                MiaoyueSlotId slot,
                                                uint32_t image_size,
                                                uint32_t image_crc,
                                                uint32_t entry_address,
                                                uint32_t app_version)
{
    uint32_t base = GetSlotBase(slot);
    uint32_t slot_size = GetSlotSize(slot);

    if ((context == 0) || (ops == 0) || (ops->erase == 0) ||
        (ops->program == 0) || (ops->read == 0) || (base == 0U) ||
        (image_size == 0U) || (image_size > (slot_size - MIAOYUE_IMAGE_CRC_OFFSET)) ||
        (entry_address < (base + MIAOYUE_IMAGE_CRC_OFFSET)) ||
        (entry_address >= (base + MIAOYUE_IMAGE_CRC_OFFSET + image_size)) ||
        ((entry_address & 0x3U) != 0U)) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }

#if defined(PLATFORM_TMS570)
    if(app_version < MIAOYUE_PARAM_MIN_APP_VERSION) return MIAOYUE_IMAGE_WRITER_ERR;
#endif
    memset(context, 0, sizeof(*context));
    context->ops = ops;
    context->slot = slot;
    context->base = base;
    context->slot_size = slot_size;
    context->expected_size = image_size;
    context->expected_crc = image_crc;
    context->entry_address = entry_address;
    context->app_version = app_version;
    context->running_crc = 0xFFFFFFFFUL;

    if (ops->erase(ops->user, base, slot_size) != 0) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }

    return MIAOYUE_IMAGE_WRITER_OK;
}

int MiaoyueImageWriter_Write(MiaoyueImageWriterContext *context,
                             const uint8_t *data,
                             uint32_t length)
{
    uint32_t offset = 0U;
    uint32_t chunk;
    uint8_t fill;

    if ((context == 0) || (context->ops == 0) || (data == 0)) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }
    if ((length == 0U) || ((context->written + length) > context->expected_size)) {
        return MIAOYUE_IMAGE_WRITER_RANGE;
    }

    while (offset < length) {
        if (context->pending_length != 0U) {
            fill = (uint8_t)(sizeof(context->pending) - context->pending_length);
            if (fill > (length - offset)) {
                fill = (uint8_t)(length - offset);
            }
            memcpy(&context->pending[context->pending_length], &data[offset], fill);
            context->running_crc = UpdateCrc32(context->running_crc, &data[offset], fill);
            context->pending_length = (uint8_t)(context->pending_length + fill);
            context->written += fill;
            offset += fill;
            if (context->pending_length == sizeof(context->pending)) {
                if (ProgramImageBytes(context, context->pending, sizeof(context->pending)) != MIAOYUE_IMAGE_WRITER_OK) {
                    return MIAOYUE_IMAGE_WRITER_ERR;
                }
                context->pending_length = 0U;
            }
            continue;
        }

        chunk = (length - offset) & ~0xFUL;
        if (chunk != 0U) {
            if (ProgramImageBytes(context, &data[offset], chunk) != MIAOYUE_IMAGE_WRITER_OK) {
                return MIAOYUE_IMAGE_WRITER_ERR;
            }
            context->running_crc = UpdateCrc32(context->running_crc, &data[offset], chunk);
            context->written += chunk;
            offset += chunk;
            continue;
        }

        chunk = length - offset;
        memcpy(context->pending, &data[offset], chunk);
        context->running_crc = UpdateCrc32(context->running_crc, &data[offset], chunk);
        context->pending_length = (uint8_t)chunk;
        context->written += chunk;
        offset += chunk;
    }
    return MIAOYUE_IMAGE_WRITER_OK;
}

int MiaoyueImageWriter_Finish(MiaoyueImageWriterContext *context)
{
    uint32_t verified = 0U;
    uint32_t crc;
    uint32_t chunk;

    if ((context == 0) || (context->ops == 0)) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }
    if (context->written != context->expected_size) {
        return MIAOYUE_IMAGE_WRITER_RANGE;
    }
    if (FlushPendingImageBytes(context) != MIAOYUE_IMAGE_WRITER_OK) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }

    crc = 0xFFFFFFFFUL;
    while (verified < context->expected_size) {
        chunk = context->expected_size - verified;
        if (chunk > sizeof(g_verifyBuffer)) {
            chunk = sizeof(g_verifyBuffer);
        }
        if (context->ops->read(context->ops->user,
                               context->base + MIAOYUE_IMAGE_CRC_OFFSET + verified,
                               g_verifyBuffer,
                               chunk) != 0) {
            return MIAOYUE_IMAGE_WRITER_ERR;
        }
        crc = UpdateCrc32(crc, g_verifyBuffer, chunk);
        verified += chunk;
    }

    if ((~crc) != context->expected_crc) {
        return MIAOYUE_IMAGE_WRITER_CRC_MISMATCH;
    }

    memset(g_statusBuffer, 0, sizeof(g_statusBuffer));
    WriteBe32(&g_statusBuffer[0], MIAOYUE_APP_STATUS_MAGIC);
    WriteBe32(&g_statusBuffer[4], context->entry_address);
    WriteBe32(&g_statusBuffer[8], context->expected_size);
    WriteBe32(&g_statusBuffer[12], context->app_version);
    WriteBe32(&g_statusBuffer[16], context->expected_crc);
    WriteBe32(&g_statusBuffer[20], context->expected_crc);
    if (context->ops->program(context->ops->user,
                              context->base,
                              g_statusBuffer,
                              sizeof(g_statusBuffer)) != 0) {
        return MIAOYUE_IMAGE_WRITER_ERR;
    }

    return MIAOYUE_IMAGE_WRITER_OK;
}

void MiaoyueImageWriter_InitF021Ops(MiaoyueImageWriterOps *ops)
{
    if (ops == 0) {
        return;
    }
    memset(ops, 0, sizeof(*ops));
#if defined(PLATFORM_TMS570)
    ops->erase = F021Erase;
    ops->program = F021Program;
    ops->read = F021Read;
#endif
}

void MiaoyueImageWriter_SetServiceCallback(MiaoyueImageWriterServiceCallback callback)
{
    g_serviceCallback = callback;
}
