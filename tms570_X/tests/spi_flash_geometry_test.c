/* Exercise the production SPI5 driver and real queue. Only the wire peripheral
 * is mocked: 20BA20 erases 64 KiB per DC command; 010220 erases 256 KiB. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data_transfer.h"
#include "spi_flash.h"
#include "resource_usage.h"
#include "mibspi.h"
#include "spi.h"

static mibspiBASE_t registers;
static spiBASE_t spiRegisters;
#undef mibspiREG5
#undef spiREG5
#define mibspiREG5 (&registers)
#define spiREG5 (&spiRegisters)
#undef FPGA_PROTOCOL_HOST_TEST
#include "../source/spi_flash.c"
#define FPGA_PROTOCOL_HOST_TEST 1

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t flashMemory[DATA_TRANSFER_FLASH_TOTAL_SIZE];
static uint8_t chipId[3], writeEnabled;
static uint32_t physicalEraseSize, eraseCount, watchdogFeeds;
static int failId, failErase = -1;

void ExternalWatchdog_Process(uint32_t nowMs)
{
    (void)nowMs;
    ++watchdogFeeds;
}

void SpiFlash_TestEraseAll(void)
{
    memset(flashMemory, 0xFF, sizeof(flashMemory));
    writeEnabled = 0U;
    eraseCount = 0U;
    failId = 0;
    failErase = -1;
}

uint32 spiTransmitAndReceiveData(spiBASE_t *spi, spiDAT1_t *config,
                                uint32 count, uint16 *tx, uint16 *rx)
{
    uint32_t address = 0U, i;
    CHECK(spi == spiREG5 && config->CSNR == SPI_CS_0);
    CHECK(config->CS_HOLD && config->DFSEL == SPI_FMT_0);
    memset(rx, 0, count * sizeof(*rx));
    if (count >= 5U)
        address = ((uint32_t)tx[1] << 24) | ((uint32_t)tx[2] << 16) |
                  ((uint32_t)tx[3] << 8) | tx[4];
    switch (tx[0]) {
    case 0x9F:
        if (failId) return 1U;
        CHECK(count == 4U);
        for (i = 0U; i < 3U; ++i) rx[i + 1U] = chipId[i];
        break;
    case 0x05:
        CHECK(count == 2U);
        rx[1] = writeEnabled ? 2U : 0U;
        break;
    case 0x06:
        CHECK(count == 1U);
        writeEnabled = 1U;
        break;
    case 0xDC:
        CHECK(count == 5U && writeEnabled);
        writeEnabled = 0U;
        if (failErase == 0) return 1U;
        if (failErase > 0) --failErase;
        address -= address % physicalEraseSize;
        CHECK(address <= sizeof(flashMemory) - physicalEraseSize);
        memset(flashMemory + address, 0xFF, physicalEraseSize);
        ++eraseCount;
        break;
    case 0x12:
        CHECK(writeEnabled && count > 5U && count <= 261U);
        CHECK(address <= sizeof(flashMemory) - (count - 5U));
        CHECK(address % 256U + count - 5U <= 256U);
        for (i = 5U; i < count; ++i) flashMemory[address + i - 5U] &= (uint8_t)tx[i];
        writeEnabled = 0U;
        break;
    case 0x13:
        CHECK(count > 5U && count <= 261U);
        CHECK(address <= sizeof(flashMemory) - (count - 5U));
        for (i = 5U; i < count; ++i) rx[i] = flashMemory[address + i - 5U];
        break;
    default:
        CHECK(0);
    }
    return 0U;
}

static void SelectChip(uint32_t id, uint32_t eraseSize)
{
    chipId[0] = (uint8_t)(id >> 16);
    chipId[1] = (uint8_t)(id >> 8);
    chipId[2] = (uint8_t)id;
    physicalEraseSize = eraseSize;
    DataTransfer_TestReset();
    CHECK(SpiFlash_Init() == 0);
}

static uint8_t ExpectedByte(uint32_t position)
{
    uint32_t record = (position % 66560U) / 520U;
    uint32_t offset = position % 520U;
    if (offset < 4U || offset == 7U) return 0U;
    if (offset == 4U || offset == 6U) return 2U;
    if (offset == 5U) return 0x7EU;
    return (uint8_t)('A' + (record * 512U + offset - 8U) % 26U);
}

static void CheckData(uint32_t length)
{
    uint8_t data[509];
    uint32_t offset, i, n;
    for (offset = 0U; offset < length; offset += n) {
        n = length - offset;
        if (n > sizeof(data)) n = sizeof(data);
        CHECK(DataTransfer_ReadPending(offset, data, n) == n);
        for (i = 0U; i < n; ++i) CHECK(data[i] == ExpectedByte(offset + i));
    }
}

static void RepeatedAtFill(uint32_t id, uint32_t eraseSize)
{
    DataTransferSnapshot dt;
    ResourceUsageSnapshot usage;
    uint32_t attempt;
    SelectChip(id, eraseSize);
    /* Previous runs left programmed data beyond the first 64 KiB. DTCLEAR
     * clears metadata, not the entire data area. Every reused block matters. */
    memset(flashMemory + DATA_TRANSFER_FLASH_DATA_START, 0,
           sizeof(flashMemory) - DATA_TRANSFER_FLASH_DATA_START);
    CHECK(DataTransfer_ClearPending() == 0);
    for (attempt = 1U; attempt <= 16U; ++attempt) {
        int result = DataTransfer_AppendAlphabetPattern64K(0x7EU);
        DataTransfer_GetSnapshot(&dt);
        if (result != 0)
            fprintf(stderr, "fill=%u result=%d head=%08X flashErr=%u flashOff=%u\n",
                    attempt, result, dt.head, dt.flashLastError, dt.flashLastOffset);
        CHECK(result == 0);
        ResourceUsage_GetSnapshot(&usage);
        CHECK(usage.flashValid && usage.flashCapacityBytes == 66838528U);
        CHECK(usage.flashPendingBytes == (attempt * 66560U / DATA_TRANSFER_FLASH_COMMIT_SIZE) * DATA_TRANSFER_FLASH_COMMIT_SIZE);
        CHECK(dt.ramLength == attempt * 66560U % DATA_TRANSFER_FLASH_COMMIT_SIZE && !dt.transmitActive);
        CHECK(DataTransfer_GetPendingLength() == attempt * 66560U);
        if (attempt <= 11U) CHECK(usage.flashPercent == 0U);
        if (attempt >= 12U) CHECK(usage.flashPercent == 1U);
    }
    CheckData(16U * 66560U);
    DataTransfer_TestWarmReset();
    /* Only whole 520-byte records survive the loss of SRAM. */
    CHECK(DataTransfer_GetPendingLength() == (8U * DATA_TRANSFER_FLASH_COMMIT_SIZE / 520U) * 520U);
    CheckData((8U * DATA_TRANSFER_FLASH_COMMIT_SIZE / 520U) * 520U);
    CHECK(DataTransfer_ClearPending() == 0);
    ResourceUsage_GetSnapshot(&usage);
    CHECK(usage.flashValid && !usage.flashPendingBytes && !usage.flashPercent);
    CHECK(DataTransfer_AppendAlphabetPattern64K(0x7EU) == 0);
    CHECK(DataTransfer_AppendAlphabetPattern64K(0x7EU) == 0);
    CheckData(2U * 66560U);
    printf("PASS %06X: repeated AT fills, old data, 64/256 KiB boundaries, 1%% usage, reset, clear/reuse\n", id);
}

static void EraseBoundaries(void)
{
    static const uint32_t addresses[] = {0U, 0x40000U, 0x2040000U, 0x3FC0000U};
    uint32_t k, i, address;
    SelectChip(0x20BA20U, 65536U);
    for (k = 0U; k < sizeof(addresses) / sizeof(addresses[0]); ++k) {
        address = addresses[k];
        memset(flashMemory, 0x27, sizeof(flashMemory));
        CHECK(SpiFlash_EraseSector(address) == 0);
        for (i = 0U; i < 262144U; ++i) CHECK(flashMemory[address + i] == 0xFFU);
        if (address) CHECK(flashMemory[address - 1U] == 0x27U);
        if (address + 262144U < sizeof(flashMemory)) CHECK(flashMemory[address + 262144U] == 0x27U);
    }
    k = eraseCount;
    CHECK(SpiFlash_EraseSector(0x50000U) == -1);
    CHECK(SpiFlash_EraseSector(0x4000000U) == -1);
    CHECK(SpiFlash_EraseSector(0xFFFFFFFCU) == -1);
    CHECK(eraseCount == k);
    failErase = 1;
    CHECK(SpiFlash_EraseSector(0x40000U) == -1 && eraseCount == k + 1U);
    failErase = -1;
    failId = 1;
    CHECK(SpiFlash_EraseSector(0x40000U) == -1 && eraseCount == k + 1U);
    failId = 0;
    chipId[0] = 0xFFU; /* Unknown geometry must not issue erase commands. */
    CHECK(SpiFlash_EraseSector(0x40000U) == -1 && eraseCount == k + 1U);
    puts("PASS physical erase extent, adjacent data, >16 MiB/final addresses, invalid range and I/O failure");
}

int main(void)
{
    RepeatedAtFill(0x20BA20U, 65536U);
    RepeatedAtFill(0x010220U, 262144U);
    EraseBoundaries();
    return 0;
}
