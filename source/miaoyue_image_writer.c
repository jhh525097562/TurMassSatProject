#include "miaoyue_image_writer.h"

#include <string.h>

#ifndef MIAOYUE_APP_VERSION
#define MIAOYUE_APP_VERSION 0x00000000U
#endif

#if defined(PLATFORM_TMS570)
#include "external_watchdog.h"
#include "F021.h"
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
#pragma CODE_SECTION(F021Init, ".flashAPI")
#pragma CODE_SECTION(F021Erase, ".flashAPI")
#pragma CODE_SECTION(F021Program, ".flashAPI")

static Fapi_FlashBankType BankForAddress(uint32_t address)
{
    return (address >= 0x00180000UL) ? Fapi_FlashBank1 : Fapi_FlashBank0;
}

static int F021Init(uint32_t address)
{
    if (Fapi_initializeFlashBanks((uint32_t)(HCLK_FREQ + 0.999999F)) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    if (Fapi_setActiveFlashBank(BankForAddress(address)) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    if (Fapi_enableMainBankSectors(0xFFFFU) != Fapi_Status_Success) {
        return -1;
    }
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
    }
    return 0;
}

static int F021Erase(void *user, uint32_t address, uint32_t length)
{
    uint32_t erase_address = address;
    uint32_t end_address = address + length;
    int result = -1;

    (void)user;
    g_miaoyueImageWriterStage = 1U;
    g_miaoyueImageWriterAddress = address;
    g_miaoyueImageWriterLength = length;
    _disable_interrupt_();
    if (length == 0U) {
        g_miaoyueImageWriterStatus = -1;
        goto out;
    }

    while (erase_address < end_address) {
        if (F021Init(erase_address) != 0) {
            g_miaoyueImageWriterStatus = -1;
            goto out;
        }
        if (Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,
                                               (uint32_t *)erase_address) != Fapi_Status_Success) {
            g_miaoyueImageWriterStatus = -2;
            goto out;
        }
        while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
        }
        if (FAPI_GET_FSM_STATUS != Fapi_Status_Success) {
            g_miaoyueImageWriterStatus = -3;
            goto out;
        }
        _enable_interrupt_();
        ExternalWatchdog_Process(0U);
        if (g_serviceCallback != 0) {
            g_serviceCallback();
        }
        _disable_interrupt_();
        erase_address += MIAOYUE_PROGRAM_FLASH_SECTOR_SIZE;
    }
    g_miaoyueImageWriterStatus = 0;
    result = 0;

out:
    _enable_interrupt_();
    return result;
}

static int F021Program(void *user, uint32_t address, const uint8_t *data, uint32_t length)
{
    uint32_t written = 0U;
    Fapi_FlashBankType active_bank;
    uint8_t chunk;
    int result = -1;

    (void)user;
    g_miaoyueImageWriterStage = 2U;
    g_miaoyueImageWriterAddress = address;
    g_miaoyueImageWriterLength = length;
    _disable_interrupt_();
    if ((data == 0) || (length == 0U)) {
        g_miaoyueImageWriterStatus = -4;
        goto out;
    }

    if (F021Init(address) != 0) {
        g_miaoyueImageWriterStatus = -4;
        goto out;
    }
    active_bank = BankForAddress(address);
    while (written < length) {
        if (BankForAddress(address + written) != active_bank) {
            if (F021Init(address + written) != 0) {
                g_miaoyueImageWriterStatus = -4;
                goto out;
            }
            active_bank = BankForAddress(address + written);
        }
        chunk = (uint8_t)(((length - written) > 16U) ? 16U : (length - written));
        if (Fapi_issueProgrammingCommand((uint32_t *)(address + written),
                                         (uint8_t *)&data[written],
                                         chunk,
                                         0,
                                          0,
                                          Fapi_AutoEccGeneration) != Fapi_Status_Success) {
            g_miaoyueImageWriterStatus = -5;
            goto out;
        }
        while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
        }
        if (FAPI_GET_FSM_STATUS != Fapi_Status_Success) {
            g_miaoyueImageWriterStatus = -6;
            goto out;
        }
        written += chunk;
    }
    g_miaoyueImageWriterStatus = 0;
    result = 0;

out:
    _enable_interrupt_();
    return result;
}

static int F021Read(void *user, uint32_t address, uint8_t *data, uint32_t length)
{
    (void)user;
    if ((data == 0) || (length == 0U)) {
        return -1;
    }
    memcpy(data, (const void *)address, length);
    return 0;
}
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
