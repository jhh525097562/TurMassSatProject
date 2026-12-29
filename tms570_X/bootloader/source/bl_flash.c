#include "bl_config.h"
#include "bl_flash.h"
#include "F021.h"
#include "flash_defines.h"
#include "reg_flash.h"

#include <string.h>

#define BL_FAPI_TIMEOUT             10000000U
#define BL_METADATA_MAGIC           0x424C4D44U
#define BL_METADATA_VERSION         1U
#define BL_PROGRAM_CHUNK_SIZE       16U
#define BL_COPY_CHUNK_SIZE          256U
#define BL_EEPROM_METADATA_SECTOR   0U
#define BL_EEPROM_FLAG_SECTOR       1U

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t length;
    uint32_t normalSize;
    uint32_t normalCrc;
    uint32_t rollbackSize;
    uint32_t rollbackCrc;
    uint32_t sequence;
    uint32_t checksum;
} BLImageMetadata;

static uint8_t g_activeBank = 0xFFU;

static uint32_t BLWaitForFsm(void)
{
    uint32_t timeout = BL_FAPI_TIMEOUT;

    while ((FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) && (timeout > 0U))
    {
        timeout--;
    }
    if ((timeout == 0U) || (FAPI_GET_FSM_STATUS != Fapi_Status_Success))
    {
        return 1U;
    }
    return 0U;
}

static uint32_t BLRangeIsValid(uint32_t address, uint32_t size,
                               uint32_t base, uint32_t capacity)
{
    if ((size == 0U) || (address < base) || (size > capacity))
    {
        return 0U;
    }
    if ((address - base) > (capacity - size))
    {
        return 0U;
    }
    return 1U;
}

static uint32_t BLFindSector(uint32_t address, uint32_t *index)
{
    uint32_t i;

    for (i = 0U; i < NUMBEROFSECTORS; i++)
    {
        uint32_t start = (uint32_t)flash_sector[i].start;
        uint32_t end = start + flash_sector[i].length;
        if ((address >= start) && (address < end))
        {
            *index = i;
            return 0U;
        }
    }
    return 1U;
}

static uint32_t BLMainBankInit(uint8_t bank)
{
    if (Fapi_initializeFlashBanks((uint32_t)SYS_CLK_FREQ) != Fapi_Status_Success)
    {
        return 1U;
    }
    if (Fapi_setActiveFlashBank((Fapi_FlashBankType)bank) != Fapi_Status_Success)
    {
        return 1U;
    }
    if (Fapi_enableMainBankSectors(0xFFFFU) != Fapi_Status_Success)
    {
        return 1U;
    }
    if (BLWaitForFsm() != 0U)
    {
        return 1U;
    }
    g_activeBank = bank;
    return 0U;
}

static void BLAllowBlankEepromReads(void)
{
    flashWREG->FSMWRENA = 0x5U;
    flashWREG->EECTRL1 |= 0x00000020U;
    flashWREG->FSMWRENA = 0xAU;
}

static uint32_t BLEepromInit(uint32_t sector)
{
    if (Fapi_initializeFlashBanks((uint32_t)SYS_CLK_FREQ) != Fapi_Status_Success)
    {
        return 1U;
    }
    BLAllowBlankEepromReads();
    if (Fapi_setActiveFlashBank(Fapi_FlashBank7) != Fapi_Status_Success)
    {
        return 1U;
    }
    if (Fapi_enableEepromBankSectors((uint32_t)1U << sector, 0U) != Fapi_Status_Success)
    {
        return 1U;
    }
    return BLWaitForFsm();
}

static uint32_t BLEepromErase(uint32_t address, uint32_t sector)
{
    if (BLEepromInit(sector) != 0U)
    {
        return 1U;
    }
    if (Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,
                                           (uint32_t *)address) != Fapi_Status_Success)
    {
        return 1U;
    }
    return BLWaitForFsm();
}

static uint32_t BLEepromProgram(uint32_t address, const uint8_t *data, uint32_t size,
                                uint32_t sector)
{
    uint32_t written = 0U;

    if (BLEepromInit(sector) != 0U)
    {
        return 1U;
    }
    while (written < size)
    {
        uint32_t chunk = size - written;
        if (chunk > BL_PROGRAM_CHUNK_SIZE)
        {
            chunk = BL_PROGRAM_CHUNK_SIZE;
        }
        if (Fapi_issueProgrammingCommand((uint32_t *)(address + written),
                                         (uint8_t *)&data[written], chunk,
                                         0, 0, Fapi_AutoEccGeneration) != Fapi_Status_Success)
        {
            return 1U;
        }
        if (BLWaitForFsm() != 0U)
        {
            return 1U;
        }
        written += chunk;
    }
    return (memcmp((const void *)address, data, size) == 0) ? 0U : 1U;
}

static uint32_t BLCrc32(const uint8_t *data, uint32_t size)
{
    uint32_t crc = 0xFFFFFFFFU;
    uint32_t i;

    while (size > 0U)
    {
        crc ^= *data++;
        for (i = 0U; i < 8U; i++)
        {
            crc = (crc >> 1U) ^ ((0U - (crc & 1U)) & 0xEDB88320U);
        }
        size--;
    }
    return ~crc;
}

static uint32_t BLMetadataChecksum(const BLImageMetadata *metadata)
{
    return BLCrc32((const uint8_t *)metadata,
                   (uint32_t)sizeof(*metadata) - (uint32_t)sizeof(metadata->checksum));
}

static uint32_t BLMetadataRead(BLImageMetadata *metadata)
{
    const BLImageMetadata *stored;

    BLAllowBlankEepromReads();
    stored = (const BLImageMetadata *)BOOT_METADATA_ADDRESS;
    *metadata = *stored;
    if ((metadata->magic != BL_METADATA_MAGIC) ||
        (metadata->version != BL_METADATA_VERSION) ||
        (metadata->length != sizeof(*metadata)) ||
        (metadata->checksum != BLMetadataChecksum(metadata)))
    {
        return 1U;
    }
    return 0U;
}

static uint32_t BLMetadataWrite(BLImageMetadata *metadata)
{
    metadata->magic = BL_METADATA_MAGIC;
    metadata->version = BL_METADATA_VERSION;
    metadata->length = sizeof(*metadata);
    metadata->checksum = BLMetadataChecksum(metadata);

    if (BLEepromErase(BOOT_METADATA_ADDRESS, BL_EEPROM_METADATA_SECTOR) != 0U)
    {
        return 1U;
    }
    return BLEepromProgram(BOOT_METADATA_ADDRESS, (const uint8_t *)metadata,
                           sizeof(*metadata), BL_EEPROM_METADATA_SECTOR);
}

uint32_t BLInternalFlashFirstSectorSizeGet(void)
{
    return flash_sector[0].length;
}

uint32_t BLInternalFlashSizeGet(void)
{
    return PROGRAM_FLASH_END;
}

uint32_t BLInternalFlashStartAddrCheck(uint32_t address, uint32_t imageSize)
{
    if ((address & 3U) != 0U)
    {
        return 0U;
    }
    if (imageSize == 0U)
    {
        return (address == APP_START_ADDRESS) ? 1U : 0U;
    }
    return BLRangeIsValid(address, imageSize, APP_START_ADDRESS, APP_SIZE_BYTES);
}

uint32_t Fapi_Init(uint32_t startBank, uint32_t endBank)
{
    uint32_t bank;

    for (bank = startBank; bank <= endBank; bank++)
    {
        if (BLMainBankInit((uint8_t)bank) != 0U)
        {
            return 1U;
        }
    }
    return 0U;
}

uint32_t Fapi_BlockErase(uint32_t address, uint32_t size)
{
    uint32_t first;
    uint32_t last;
    uint32_t i;
    uint32_t end;

    if ((BLRangeIsValid(address, size, APP_START_ADDRESS, APP_SIZE_BYTES) == 0U) ||
        ((address & 3U) != 0U))
    {
        return 1U;
    }
    end = address + size - 1U;
    if ((BLFindSector(address, &first) != 0U) || (BLFindSector(end, &last) != 0U))
    {
        return 1U;
    }
    if (BLMainBankInit(flash_sector[first].bankNumber) != 0U)
    {
        return 1U;
    }
    for (i = first; i <= last; i++)
    {
        if (flash_sector[i].bankNumber != g_activeBank)
        {
            if (BLMainBankInit(flash_sector[i].bankNumber) != 0U)
            {
                return 1U;
            }
        }
        if (Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,
                                               flash_sector[i].start) != Fapi_Status_Success)
        {
            return 1U;
        }
        if (BLWaitForFsm() != 0U)
        {
            return 1U;
        }
    }
    return Flash_Erase_Check(address, size);
}

uint32_t Fapi_BlockProgram(uint32_t flashAddress, uint32_t dataAddress, uint32_t size)
{
    const uint8_t *source = (const uint8_t *)dataAddress;
    uint32_t written = 0U;
    uint32_t sector;

    if ((BLRangeIsValid(flashAddress, size, APP_START_ADDRESS, APP_SIZE_BYTES) == 0U) ||
        ((flashAddress & 3U) != 0U) || (BLFindSector(flashAddress, &sector) != 0U))
    {
        return 1U;
    }
    if ((g_activeBank != flash_sector[sector].bankNumber) &&
        (BLMainBankInit(flash_sector[sector].bankNumber) != 0U))
    {
        return 1U;
    }
    while (written < size)
    {
        uint32_t chunk = size - written;
        if (chunk > BL_PROGRAM_CHUNK_SIZE)
        {
            chunk = BL_PROGRAM_CHUNK_SIZE;
        }
        if (Fapi_issueProgrammingCommand((uint32_t *)(flashAddress + written),
                                         (uint8_t *)&source[written], chunk,
                                         0, 0, Fapi_AutoEccGeneration) != Fapi_Status_Success)
        {
            return 1U;
        }
        if (BLWaitForFsm() != 0U)
        {
            return 1U;
        }
        written += chunk;
    }
    return Flash_Program_Check(flashAddress, dataAddress, size);
}

uint32_t Fapi_UpdateStatusProgram(uint32_t flashAddress, uint32_t dataAddress, uint32_t size)
{
    (void)flashAddress;
    (void)dataAddress;
    (void)size;
    return 1U;
}

uint32_t Flash_Program_Check(uint32_t programAddress, uint32_t sourceAddress, uint32_t size)
{
    return (memcmp((const void *)programAddress, (const void *)sourceAddress, size) == 0) ? 0U : 1U;
}

uint32_t Flash_Erase_Check(uint32_t address, uint32_t size)
{
    const uint8_t *data = (const uint8_t *)address;

    while (size > 0U)
    {
        if (*data++ != 0xFFU)
        {
            return 1U;
        }
        size--;
    }
    return 0U;
}

uint32_t Fapi_BlockRead(uint32_t flashAddress, uint32_t dataAddress, uint32_t size)
{
    (void)memcpy((void *)dataAddress, (const void *)flashAddress, size);
    return 0U;
}

uint8_t BLReadBootFlag(void)
{
    BLAllowBlankEepromReads();
    return *(const volatile uint8_t *)BOOT_FLAG_ADDRESS;
}

uint32_t BLClearBootFlag(void)
{
    return BLEepromErase(BOOT_FLAG_ADDRESS, BL_EEPROM_FLAG_SECTOR);
}

uint32_t BLApplicationIsValid(void)
{
    BLImageMetadata metadata;
    uint32_t firstInstruction = *(const volatile uint32_t *)APP_START_ADDRESS;

    if ((firstInstruction == 0xFFFFFFFFU) || (firstInstruction == 0U))
    {
        return 0U;
    }
    if (BLMetadataRead(&metadata) != 0U)
    {
        return 1U;
    }
    if (BLRangeIsValid(APP_START_ADDRESS, metadata.normalSize,
                       APP_START_ADDRESS, APP_SIZE_BYTES) == 0U)
    {
        return 0U;
    }
    return (BLCrc32((const uint8_t *)APP_START_ADDRESS, metadata.normalSize) ==
            metadata.normalCrc) ? 1U : 0U;
}

uint32_t BLCommitNormalImage(uint32_t imageSize)
{
    BLImageMetadata metadata;

    if (BLRangeIsValid(APP_START_ADDRESS, imageSize,
                       APP_START_ADDRESS, APP_SIZE_BYTES) == 0U)
    {
        return 1U;
    }
    if (BLMetadataRead(&metadata) != 0U)
    {
        (void)memset(&metadata, 0, sizeof(metadata));
    }
    metadata.normalSize = imageSize;
    metadata.normalCrc = BLCrc32((const uint8_t *)APP_START_ADDRESS, imageSize);
    metadata.sequence++;
    return BLMetadataWrite(&metadata);
}

uint32_t BLRestoreRollbackImage(void)
{
    BLImageMetadata metadata;
    uint32_t copied = 0U;

    if ((BLMetadataRead(&metadata) != 0U) ||
        (BLRangeIsValid(ROLLBACK_START_ADDRESS, metadata.rollbackSize,
                        ROLLBACK_START_ADDRESS, ROLLBACK_SIZE_BYTES) == 0U) ||
        (BLCrc32((const uint8_t *)ROLLBACK_START_ADDRESS, metadata.rollbackSize) !=
         metadata.rollbackCrc))
    {
        return 1U;
    }
    if (Fapi_BlockErase(APP_START_ADDRESS, metadata.rollbackSize) != 0U)
    {
        return 1U;
    }
    while (copied < metadata.rollbackSize)
    {
        uint32_t chunk = metadata.rollbackSize - copied;
        if (chunk > BL_COPY_CHUNK_SIZE)
        {
            chunk = BL_COPY_CHUNK_SIZE;
        }
        if (Fapi_BlockProgram(APP_START_ADDRESS + copied,
                              ROLLBACK_START_ADDRESS + copied, chunk) != 0U)
        {
            return 1U;
        }
        copied += chunk;
    }
    if (BLCrc32((const uint8_t *)APP_START_ADDRESS, metadata.rollbackSize) !=
        metadata.rollbackCrc)
    {
        return 1U;
    }
    metadata.normalSize = metadata.rollbackSize;
    metadata.normalCrc = metadata.rollbackCrc;
    metadata.sequence++;
    if (BLMetadataWrite(&metadata) != 0U)
    {
        return 1U;
    }
    return BLClearBootFlag();
}
