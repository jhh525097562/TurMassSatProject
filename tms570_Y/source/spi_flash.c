#include "spi_flash.h"

#include <string.h>

#include "data_transfer.h"

#if !defined(FPGA_PROTOCOL_HOST_TEST)
#include "mibspi.h"
#include "spi.h"
#endif

#define SPI_FLASH_CMD_WRITE_ENABLE 0x06U
#define SPI_FLASH_CMD_READ_JEDEC_ID 0x9FU
#define SPI_FLASH_CMD_READ_STATUS 0x05U
#define SPI_FLASH_CMD_READ_STATUS2 0x35U
#define SPI_FLASH_CMD_CLEAR_STATUS 0x30U
#define SPI_FLASH_CMD_WRITE_DISABLE 0x04U
#define SPI_FLASH_CMD_RELEASE_POWER_DOWN 0xABU
#define SPI_FLASH_CMD_RESET_ENABLE 0x66U
#define SPI_FLASH_CMD_RESET 0x99U
#define SPI_FLASH_CMD_READ_4BYTE 0x13U
#define SPI_FLASH_CMD_PAGE_PROGRAM_4BYTE 0x12U
#define SPI_FLASH_CMD_SECTOR_ERASE_4BYTE 0xDCU
#define SPI_FLASH_STATUS_WIP 0x01U
#define SPI_FLASH_STATUS_ERROR_MASK 0x60U
#define SPI_FLASH_POLL_LIMIT 1000000UL
#define SPI_FLASH_RECOVERY_DELAY 10000UL
#define SPI_FLASH_BAUD_PRESCALE 179U
#define SPI_FLASH_DELAY_VALUE 0x01010101U
/* SPNU499C table 25-2: TI PHASE=1, POLARITY=0 selects SPI mode 0. */
#define SPI_FLASH_FMT0_VALUE (((uint32_t)1U << 24U) | \
                              ((uint32_t)1U << 16U) | \
                              ((uint32_t)SPI_FLASH_BAUD_PRESCALE << 8U) | 8U)
/* The 64 MB device used by both payloads; other geometries need a new driver. */
#define SPI_FLASH_EXPECTED_JEDEC_ID 0x010220UL

static void (*g_spiFlashService)(void);
void SpiFlash_SetServiceCallback(void (*callback)(void))
{
    g_spiFlashService = callback;
}

#if !defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_spiFlashServicing;
static void SpiFlash_Service(void)
{
    if (g_spiFlashService != 0 && g_spiFlashServicing == 0U) {
        g_spiFlashServicing = 1U;
        g_spiFlashService();
        g_spiFlashServicing = 0U;
    }
}
#endif

static int SpiFlash_ValidateIdentity(void)
{
    uint8_t id[3];
    uint32_t attempt;

    for (attempt = 0U; attempt < 3U; attempt++)
    {
        if ((SpiFlash_ReadJedecId(id) != 0) ||
            ((((uint32_t)id[0] << 16U) | ((uint32_t)id[1] << 8U) | id[2]) !=
             SPI_FLASH_EXPECTED_JEDEC_ID))
        {
            return -1;
        }
    }
    return 0;
}

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_spiFlash[DATA_TRANSFER_FLASH_TOTAL_SIZE];
static uint8_t g_spiFlashInitialized;
static int g_spiFlashTestInitResult;
static uint8_t g_spiFlashTestProgramPersists = 1U;
static uint32_t g_spiFlashTestEraseCount;
static uint32_t g_spiFlashTestProgramCount;

static void SpiFlash_TestEnsureInitialized(void)
{
    if (g_spiFlashInitialized == 0U)
    {
        (void)memset(g_spiFlash, 0xFF, sizeof(g_spiFlash));
        g_spiFlashInitialized = 1U;
    }
}

void SpiFlash_TestEraseAll(void)
{
    (void)memset(g_spiFlash, 0xFF, sizeof(g_spiFlash));
    g_spiFlashInitialized = 1U;
    g_spiFlashTestInitResult = 0;
    g_spiFlashTestProgramPersists = 1U;
    g_spiFlashTestEraseCount = 0U;
    g_spiFlashTestProgramCount = 0U;
}

void SpiFlash_TestSetInitResult(int result)
{
    g_spiFlashTestInitResult = result;
}

void SpiFlash_TestSetProgramPersists(uint8_t persists)
{
    g_spiFlashTestProgramPersists = persists;
}

uint32_t SpiFlash_TestGetEraseCount(void)
{
    return g_spiFlashTestEraseCount;
}

uint32_t SpiFlash_TestGetProgramCount(void)
{
    return g_spiFlashTestProgramCount;
}

int SpiFlash_Init(void)
{
    SpiFlash_TestEnsureInitialized();
    return (g_spiFlashTestInitResult != 0) ? g_spiFlashTestInitResult :
                                            SpiFlash_ValidateIdentity();
}

int SpiFlash_ReadJedecId(uint8_t id[3])
{
    if (id == 0)
    {
        return -1;
    }
    id[0] = 0x01U;
    id[1] = 0x02U;
    id[2] = 0x20U;
    return 0;
}

int SpiFlash_ReadStatusRegisters(uint8_t *sr1, uint8_t *sr2)
{
    if ((sr1 == 0) || (sr2 == 0))
    {
        return -1;
    }
    *sr1 = 0U;
    *sr2 = 0U;
    return 0;
}

int SpiFlash_Read(uint32_t address, uint8_t *data, uint32_t length)
{
    SpiFlash_TestEnsureInitialized();
    if ((data == 0) || (address > DATA_TRANSFER_FLASH_TOTAL_SIZE) ||
        (length > (DATA_TRANSFER_FLASH_TOTAL_SIZE - address)))
    {
        return -1;
    }
    (void)memcpy(data, &g_spiFlash[address], length);
    return 0;
}

int SpiFlash_EraseSector(uint32_t address)
{
    SpiFlash_TestEnsureInitialized();
    g_spiFlashTestEraseCount++;
    if (((address % DATA_TRANSFER_FLASH_ERASE_SIZE) != 0U) ||
        (address > (DATA_TRANSFER_FLASH_TOTAL_SIZE - DATA_TRANSFER_FLASH_ERASE_SIZE)))
    {
        return -1;
    }
    (void)memset(&g_spiFlash[address], 0xFF, DATA_TRANSFER_FLASH_ERASE_SIZE);
    return 0;
}

int SpiFlash_PageProgram(uint32_t address, const uint8_t *data, uint32_t length)
{
    uint32_t i;

    SpiFlash_TestEnsureInitialized();
    g_spiFlashTestProgramCount++;
    if ((data == 0) || (length == 0U) ||
        (length > DATA_TRANSFER_FLASH_PAGE_SIZE) ||
        (address >= DATA_TRANSFER_FLASH_TOTAL_SIZE) ||
        (length > (DATA_TRANSFER_FLASH_TOTAL_SIZE - address)) ||
        ((address % DATA_TRANSFER_FLASH_PAGE_SIZE) >
         (DATA_TRANSFER_FLASH_PAGE_SIZE - length)))
    {
        return -1;
    }
    if (g_spiFlashTestProgramPersists == 0U)
    {
        return 0;
    }
    for (i = 0U; i < length; i++)
    {
        g_spiFlash[address + i] &= data[i];
    }
    return 0;
}
#else
static void SpiFlash_WriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static uint32_t SpiFlash_Transfer(const uint8_t *tx, uint8_t *rx, uint32_t length)
{
    uint32_t i, wait, value;

    if ((tx == 0) || !length || g_spiFlashServicing != 0U ||
        (length > (DATA_TRANSFER_FLASH_PAGE_SIZE + 5U)))
    {
        return 1U;
    }

    /* Same DAT1 sequence as HALCoGen polling, with a bounded byte wait.
     * CS stays asserted through service gaps; callbacks use CAN/GIO only. */
    SpiFlash_Service();
    for (i = 0U; i < length; i++) {
        if ((spiREG5->FLG & 0xFFU) != 0U) return 1U;
        spiREG5->DAT1 = ((uint32_t)SPI_CS_0 << 16U) | 0x04000000U |
                       ((i + 1U < length) ? 0x10000000U : 0U) | tx[i];
        wait = SPI_FLASH_POLL_LIMIT;
        while ((spiREG5->FLG & 0x100U) == 0U) {
            if (--wait == 0U) return 1U;
        }
        value = spiREG5->BUF;
        if (rx != 0) rx[i] = (uint8_t)value;
        if (((i + 1U) % 32U) == 0U) SpiFlash_Service();
    }
    SpiFlash_Service();
    if ((spiREG5->FLG & 0xFFU) != 0U) return 1U;
    return 0U;
}

static int SpiFlash_WriteEnable(void)
{
    uint8_t tx[1] = {SPI_FLASH_CMD_WRITE_ENABLE};

    return (SpiFlash_Transfer(tx, 0, sizeof(tx)) == 0U) ? 0 : -1;
}

static int SpiFlash_ReadStatus(uint8_t *status)
{
    uint8_t tx[2] = {SPI_FLASH_CMD_READ_STATUS, 0U};
    uint8_t rx[2];

    if ((status == 0) || (SpiFlash_Transfer(tx, rx, sizeof(tx)) != 0U))
    {
        return -1;
    }
    *status = rx[1];
    return 0;
}

static int SpiFlash_ClearStatusAndDisableWrites(void)
{
    uint8_t tx[1] = {SPI_FLASH_CMD_CLEAR_STATUS};

    if (SpiFlash_Transfer(tx, 0, sizeof(tx)) != 0U)
    {
        return -1;
    }
    tx[0] = SPI_FLASH_CMD_WRITE_DISABLE;
    return (SpiFlash_Transfer(tx, 0, sizeof(tx)) == 0U) ? 0 : -1;
}

static void SpiFlash_RecoveryDelay(void)
{
    volatile uint32_t remaining = SPI_FLASH_RECOVERY_DELAY;

    while (remaining != 0U)
    {
        remaining--;
    }
}

static int SpiFlash_RecoverInterface(void)
{
    uint8_t tx[1] = {SPI_FLASH_CMD_RELEASE_POWER_DOWN};

    if (SpiFlash_Transfer(tx, 0, sizeof(tx)) != 0U)
    {
        return -1;
    }
    SpiFlash_RecoveryDelay();
    tx[0] = SPI_FLASH_CMD_RESET_ENABLE;
    if (SpiFlash_Transfer(tx, 0, sizeof(tx)) != 0U)
    {
        return -1;
    }
    tx[0] = SPI_FLASH_CMD_RESET;
    if (SpiFlash_Transfer(tx, 0, sizeof(tx)) != 0U)
    {
        return -1;
    }
    SpiFlash_RecoveryDelay();
    return SpiFlash_ClearStatusAndDisableWrites();
}

int SpiFlash_ReadJedecId(uint8_t id[3])
{
    uint8_t tx[4] = {SPI_FLASH_CMD_READ_JEDEC_ID, 0U, 0U, 0U};
    uint8_t rx[4];

    if (id == 0)
    {
        return -1;
    }
    if (SpiFlash_Transfer(tx, rx, sizeof(tx)) != 0U)
    {
        return -1;
    }
    id[0] = rx[1];
    id[1] = rx[2];
    id[2] = rx[3];
    return 0;
}

int SpiFlash_ReadStatusRegisters(uint8_t *sr1, uint8_t *sr2)
{
    uint8_t tx1[2] = {SPI_FLASH_CMD_READ_STATUS, 0U};
    uint8_t tx2[2] = {SPI_FLASH_CMD_READ_STATUS2, 0U};
    uint8_t rx[2];

    if ((sr1 == 0) || (sr2 == 0))
    {
        return -1;
    }
    if (SpiFlash_Transfer(tx1, rx, sizeof(tx1)) != 0U)
    {
        return -1;
    }
    *sr1 = rx[1];
    if (SpiFlash_Transfer(tx2, rx, sizeof(tx2)) != 0U)
    {
        return -1;
    }
    *sr2 = rx[1];
    return 0;
}

static int SpiFlash_WaitReady(void)
{
    uint32_t i;
    uint8_t status = 0U;

    for (i = 0U; i < SPI_FLASH_POLL_LIMIT; i++)
    {
        if (SpiFlash_ReadStatus(&status) != 0)
        {
            return -1;
        }
        if (status == 0xFFU)
        {
            return -1;
        }
        if ((status & SPI_FLASH_STATUS_ERROR_MASK) != 0U)
        {
            return -1;
        }
        if ((status & SPI_FLASH_STATUS_WIP) == 0U)
        {
            return 0;
        }
    }
    return -1;
}

int SpiFlash_Init(void)
{
    int waitResult;

    mibspiREG5->GCR0 = 0U;
    mibspiREG5->GCR0 = 1U;
    mibspiREG5->MIBSPIE = 0U;
    mibspiREG5->GCR1 = (mibspiREG5->GCR1 & 0xFFFFFFFCU) |
                       ((uint32_t)1U << 1U) | 1U;
    mibspiREG5->DELAY = SPI_FLASH_DELAY_VALUE;
    mibspiREG5->FMT0 = SPI_FLASH_FMT0_VALUE;
    mibspiREG5->FMT1 = SPI_FLASH_FMT0_VALUE;
    mibspiREG5->FMT2 = SPI_FLASH_FMT0_VALUE;
    mibspiREG5->FMT3 = SPI_FLASH_FMT0_VALUE;
    mibspiREG5->DEF = CS_NONE;
    mibspiREG5->PC3 = (uint32_t)1U << 0U;
    mibspiREG5->PC1 = ((uint32_t)1U << 0U) |
                      ((uint32_t)1U << 9U) |
                      ((uint32_t)1U << 10U);
    mibspiREG5->PC0 = ((uint32_t)1U << 0U) |
                      ((uint32_t)1U << 9U) |
                      ((uint32_t)1U << 10U) |
                       ((uint32_t)1U << 11U);
    mibspiREG5->GCR1 = (mibspiREG5->GCR1 & 0xFEFFFFFFU) | 0x01000000U;
    waitResult = SpiFlash_WaitReady();
    if (waitResult != 0)
    {
        if ((SpiFlash_RecoverInterface() != 0) || (SpiFlash_WaitReady() != 0))
        {
            return -1;
        }
    }
    return SpiFlash_ValidateIdentity();
}

int SpiFlash_Read(uint32_t address, uint8_t *data, uint32_t length)
{
    uint8_t tx[DATA_TRANSFER_FLASH_PAGE_SIZE + 5U];
    uint8_t rx[DATA_TRANSFER_FLASH_PAGE_SIZE + 5U];
    uint32_t chunk;
    uint32_t done = 0U;

    if ((data == 0) || (address > DATA_TRANSFER_FLASH_TOTAL_SIZE) ||
        (length > (DATA_TRANSFER_FLASH_TOTAL_SIZE - address)))
    {
        return -1;
    }

    while (done < length)
    {
        chunk = length - done;
        if (chunk > DATA_TRANSFER_FLASH_PAGE_SIZE)
        {
            chunk = DATA_TRANSFER_FLASH_PAGE_SIZE;
        }
        (void)memset(tx, 0, sizeof(tx));
        tx[0] = SPI_FLASH_CMD_READ_4BYTE;
        SpiFlash_WriteBe32(&tx[1], address + done);
        if (SpiFlash_Transfer(tx, rx, chunk + 5U) != 0U)
        {
            return -1;
        }
        (void)memcpy(&data[done], &rx[5], chunk);
        done += chunk;
    }
    return 0;
}

int SpiFlash_EraseSector(uint32_t address)
{
    uint8_t tx[5];
    if (((address % DATA_TRANSFER_FLASH_ERASE_SIZE) != 0U) ||
        (address > (DATA_TRANSFER_FLASH_TOTAL_SIZE - DATA_TRANSFER_FLASH_ERASE_SIZE)))
    {
        return -1;
    }
    if ((SpiFlash_WaitReady() != 0) || (SpiFlash_WriteEnable() != 0))
    {
        return -1;
    }
    tx[0] = SPI_FLASH_CMD_SECTOR_ERASE_4BYTE;
    SpiFlash_WriteBe32(&tx[1], address);
    if ((SpiFlash_Transfer(tx, 0, sizeof(tx)) != 0U) ||
        (SpiFlash_WaitReady() != 0))
    {
        return -1;
    }
    return 0;
}

int SpiFlash_PageProgram(uint32_t address, const uint8_t *data, uint32_t length)
{
    uint8_t tx[DATA_TRANSFER_FLASH_PAGE_SIZE + 5U];

    if ((data == 0) || (length == 0U) ||
        (length > DATA_TRANSFER_FLASH_PAGE_SIZE) ||
        (address >= DATA_TRANSFER_FLASH_TOTAL_SIZE) ||
        (length > (DATA_TRANSFER_FLASH_TOTAL_SIZE - address)) ||
        ((address % DATA_TRANSFER_FLASH_PAGE_SIZE) >
         (DATA_TRANSFER_FLASH_PAGE_SIZE - length)))
    {
        return -1;
    }
    if ((SpiFlash_WaitReady() != 0) || (SpiFlash_WriteEnable() != 0))
    {
        return -1;
    }
    tx[0] = SPI_FLASH_CMD_PAGE_PROGRAM_4BYTE;
    SpiFlash_WriteBe32(&tx[1], address);
    (void)memcpy(&tx[5], data, length);
    if (SpiFlash_Transfer(tx, 0, length + 5U) != 0U)
    {
        return -1;
    }
    return SpiFlash_WaitReady();
}
#endif
