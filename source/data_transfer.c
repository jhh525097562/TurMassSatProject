#if defined(PLATFORM_TMS570)
#include "resource_usage.h"
#else
#define ResourceUsage_BeginBusy() ((void)0)
#define ResourceUsage_EndBusy() ((void)0)
#endif
#include "data_transfer.h"
#include "external_sram.h"

#include <string.h>

#include "spi_flash.h"
#include "tx_frame_log.h"

#if !defined(FPGA_PROTOCOL_HOST_TEST)
#include "spi.h"
#include "tk8710_hal.h"
#include "tk8710_tms570.h"
#include "external_watchdog.h"
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
#include "reg_esm.h"
#include "sys_dma.h"
#endif
#endif

#define DATA_TRANSFER_METADATA_MAGIC 0x44545846UL
#define DATA_TRANSFER_METADATA_VERSION 2U
#define DATA_TRANSFER_METADATA_V1_LEN 24U
#define DATA_TRANSFER_FLASH_MAX_GAPS 24U
#define DATA_TRANSFER_METADATA_LEN (32U + 8U * DATA_TRANSFER_FLASH_MAX_GAPS)
#if DATA_TRANSFER_METADATA_LEN > DATA_TRANSFER_FLASH_PAGE_SIZE
#error Data transfer metadata must fit in one Flash page
#endif
#define DATA_TRANSFER_RECORD_HEADER_LEN 8U
#define DATA_TRANSFER_RUNTIME_MAGIC 0x44545254UL
#define DATA_TRANSFER_PAYLOAD_VERSION 1U
#define DATA_TRANSFER_FIRST_USER_PAYLOAD_LEN 96U
#define DATA_TRANSFER_CAPTURE_HEADER_LEN 20U
#define DATA_TRANSFER_SWEEP_HEADER_LEN 32U
#define DATA_TRANSFER_SWEEP_POINT_LEN 36U
#define DATA_TRANSFER_SPI2_WAIT_LIMIT 100000UL
#define DATA_TRANSFER_ALPHABET_PATTERN_TOTAL (64UL * 1024UL)
#define DATA_TRANSFER_ALPHABET_PATTERN_CHUNK 512U

#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
#define DATA_TRANSFER_SPI2_IDLE_BYTE 0xFFU
#define DATA_TRANSFER_SPI2_DMA_RX_CHANNEL 2U
#define DATA_TRANSFER_SPI2_DMA_TX_CHANNEL 3U
#define DATA_TRANSFER_SPI2_DMA_RX_REQUEST 2U
#define DATA_TRANSFER_SPI2_DMA_TX_REQUEST 3U
#define DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK \
    (((uint32_t)1U << DATA_TRANSFER_SPI2_DMA_RX_CHANNEL) | \
     ((uint32_t)1U << DATA_TRANSFER_SPI2_DMA_TX_CHANNEL))
#define DATA_TRANSFER_SPI2_DMA_REQUEST_ENABLE ((uint32_t)1U << 16U)
#define DATA_TRANSFER_SPI2_DMA_PORT_B_ASSIGNMENT 4U
#define DATA_TRANSFER_SPI2_DMA_PORT_B_BYPASS ((uint32_t)1U << 18U)
#define DATA_TRANSFER_SPI2_DMA_COUNT_MASK 0x1FFFU
#define DATA_TRANSFER_DMA_ESM_ERROR_MASK (((uint32_t)1U << 5U) | ((uint32_t)1U << 13U))
#endif

#if DATA_TRANSFER_SPI_FLASH_ENABLED
typedef struct
{
    uint32_t start;
    uint32_t end;
} DataTransferFlashGap;

typedef struct
{
    /* Offsets are measured from the sector-aligned physical tail. */
    uint32_t headPartial;
    uint32_t gapCount;
    DataTransferFlashGap gap[DATA_TRANSFER_FLASH_MAX_GAPS];
} DataTransferFlashLayout;
#endif

typedef struct
{
    uint32_t runtimeMagic;
    uint32_t head;
    uint32_t tail;
    uint32_t metadataSequence;
    uint32_t metadataNext;
    uint32_t ramLength;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    DataTransferFlashLayout flashLayout;
    uint32_t ramContinuation; /* Bytes to the first record boundary after head. */
    uint32_t appendRemaining; /* Bytes of the current record still to copy. */
    uint32_t appendCopied;
#endif
    uint32_t utcBaseSeconds;
    uint64_t utcSyncLocalUs;
    uint16_t utcBaseMilliseconds;
    uint32_t txFlashRead;
    uint32_t txFlashEnd;
    uint32_t txRamLength;
    uint32_t txRamRead;
    uint32_t txStartTail;
    uint32_t txStartHead;
    uint32_t txStartRamLength;
    uint32_t txStartCount;
    uint32_t txFramesBuilt;
    uint32_t txFramesSent;
    uint32_t txSendErrors;
    uint32_t flashLastError;
    uint32_t flashLastOffset;
    int32_t lastBuildResult;
    int32_t lastSendResult;
    uint16_t txPacketSeq;
    uint16_t lastFrameLength;
    uint16_t lastPacketSeq;
    uint8_t initialized;
    uint8_t transmitActive; /* CMD_09 ON latch, including an empty queue. */
    uint8_t utcValid;
    uint8_t flashAvailable;
    uint8_t storageBlocked; /* Uncertain flash state: require explicit ClearPending. */
    uint8_t txFrame[DATA_TRANSFER_FRAME_LEN];
    uint8_t txFramePending;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    uint32_t slaveTxWords[DATA_TRANSFER_FRAME_LEN];
    volatile uint32_t slaveRxWords[DATA_TRANSFER_FRAME_LEN];
#endif
    uint32_t slaveProcessCount;
    uint32_t slaveRxReadyCount;
    uint32_t slavePc2ChangeCount;
    uint32_t slaveLastPc2;
    uint32_t slaveLastFlg;
    uint32_t slaveLastPc0;
    uint32_t slaveLastPc1;
    uint32_t slaveLastGcr1;
    uint32_t slaveDmaStatus;
    uint32_t slaveDmaPending;
    uint32_t slaveDmaHwEnable;
    uint32_t slaveDmaBtcFlag;
    uint32_t slaveDmaErrorEpoch;
    uint32_t slaveLastRxChecksum;
    uint16_t slaveDmaRxRemaining;
    uint16_t slaveDmaTxRemaining;
    uint16_t slaveLastTransferred;
    uint8_t slaveLastRxFirst;
    uint8_t slaveLastRxLast;
    uint8_t slaveDmaStarted;
    uint8_t slaveDmaError;
    uint16_t slaveOffset;
    uint8_t slaveFrameReady;
    uint8_t slaveNeedsReset;
    int8_t slaveResult;
#endif
} DataTransferContext;

/* Small state, frames and DMA words remain in internal .bss. External NOINIT
 * buffers are accessed only after SRAM self-test; stale bytes have no length. */
static DataTransferContext g_dataTransfer;
/* The C runtime clears both the context and this guard on every boot. */
static uint8_t g_dataTransferInitialized;

#if defined(__TI_COMPILER_VERSION__)
#pragma DATA_SECTION(g_dataTransferRam, ".tk8710_sram")
#pragma DATA_SECTION(g_dataTransferTxRam, ".tk8710_sram")
#pragma DATA_ALIGN(g_dataTransferRam, 4)
#pragma DATA_ALIGN(g_dataTransferTxRam, 4)
#endif
static ExternalSramWord g_dataTransferRam[DATA_TRANSFER_RAM_CAPACITY / 2U];
static ExternalSramWord g_dataTransferTxRam[DATA_TRANSFER_RAM_CAPACITY / 2U];

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_testSramAvailable = 1U;
#endif

static uint8_t DataTransferRamAvailable(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    return g_testSramAvailable;
#else
    return TK8710Tms570SramIsAvailable();
#endif
}

static uint8_t DataTransferRequireRam(void)
{
    if (DataTransferRamAvailable() == 0U) {
        g_dataTransfer.flashLastError = 9U;
        g_dataTransfer.flashLastOffset = 0U;
        return 0U;
    }
    if (g_dataTransfer.flashLastError == 9U) g_dataTransfer.flashLastError = 0U;
    return 1U;
}

static void DataTransferRamService(uint32_t offset)
{
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    if ((offset & 1023U) == 0U) ExternalWatchdog_Process(TK8710GetTickMs());
#else
    (void)offset;
#endif
}

static void DataTransferRamWrite(ExternalSramWord *ram, uint32_t offset,
                                 const uint8_t *data, uint32_t length)
{
    uint32_t copied = 0U;
    if ((length != 0U) && ((offset & 1U) != 0U)) {
        ExternalSram_WriteByte(ram, offset++, data[copied++]);
    }
    while ((length - copied) >= 2U) {
        ram[offset / 2U].value = (uint16_t)((uint16_t)data[copied] |
                                         ((uint16_t)data[copied + 1U] << 8U));
        DataTransferRamService(offset);
        offset += 2U;
        copied += 2U;
    }
    if (copied < length) ExternalSram_WriteByte(ram, offset, data[copied]);
}

static void DataTransferRamRead(uint8_t *data, const ExternalSramWord *ram,
                                uint32_t offset, uint32_t length)
{
    uint32_t i;
    for (i = 0U; i < length; ++i) {
        data[i] = ExternalSram_ReadByte(ram, offset + i);
        DataTransferRamService(i);
    }
}

/* Destination starts at zero; source may overlap at a higher byte offset. */
static void DataTransferRamMove(ExternalSramWord *dest, const ExternalSramWord *source,
                                uint32_t offset, uint32_t length)
{
    uint32_t i;
    for (i = 0U; i + 1U < length; i += 2U) {
        uint16_t value;
        if ((offset & 1U) == 0U) value = source[(offset + i) / 2U].value;
        else value = (uint16_t)((uint16_t)ExternalSram_ReadByte(source, offset + i) |
                               ((uint16_t)ExternalSram_ReadByte(source, offset + i + 1U) << 8U));
        dest[i / 2U].value = value;
        DataTransferRamService(i);
    }
    if (i < length) ExternalSram_WriteByte(dest, i, ExternalSram_ReadByte(source, offset + i));
}

#if defined(__TI_COMPILER_VERSION__)
#pragma WEAK(DataTransfer_LogPacketSent)
void DataTransfer_LogPacketSent(uint16_t packetSeq)
#elif defined(__GNUC__)
__attribute__((weak)) void DataTransfer_LogPacketSent(uint16_t packetSeq)
#else
void DataTransfer_LogPacketSent(uint16_t packetSeq)
#endif
{
    (void)packetSeq;
}
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
/* Only the ESM callback advances this counter; foreground never clears it. */
static volatile uint32_t g_dataTransferDmaErrorEpoch;
#endif

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint64_t g_testTimeUs;
static struct
{
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    uint16_t received;
    uint32_t btcFlags;
    uint32_t esmGroup1Status;
    uint8_t error;
    uint8_t busy;
    uint8_t csActive;
#else
    int sendResult;
    uint32_t sendCount;
    uint8_t frame[DATA_TRANSFER_FRAME_LEN];
#endif
} g_testSpi2;
#endif

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint32_t DataTransferReadBe32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}
#endif

static void DataTransferWriteBe16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

static void DataTransferWriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static void DataTransferWriteBe64(uint8_t *data, uint64_t value)
{
    DataTransferWriteBe32(&data[0], (uint32_t)(value >> 32U));
    DataTransferWriteBe32(&data[4], (uint32_t)value);
}

static void DataTransferWriteFloatBe32(uint8_t *data, float value)
{
    uint32_t bits;

    (void)memcpy(&bits, &value, sizeof(bits));
    DataTransferWriteBe32(data, bits);
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint32_t DataTransferChecksum32(const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint32_t sum = 0U;

    for (i = 0U; i < length; i++)
    {
        sum = (sum << 5U) - sum + data[i];
    }
    return ~sum;
}
#endif

static uint16_t DataTransferFrameChecksum(const uint8_t *frame)
{
    uint32_t i;
    uint32_t sum = 0U;

    for (i = 0U; i < (DATA_TRANSFER_FRAME_LEN - 2U); i += 2U)
    {
        sum += ((uint16_t)frame[i] << 8U) | frame[i + 1U];
    }
    return (uint16_t)sum;
}

static uint64_t DataTransferLocalTimeUs(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    return g_testTimeUs;
#else
    return TK8710GetTimeUs();
#endif
}

static uint32_t DataTransferNowSeconds(void)
{
    uint64_t localUs = DataTransferLocalTimeUs();
    uint64_t seconds;

    if (g_dataTransfer.utcValid != 0U)
    {
        seconds = (uint64_t)g_dataTransfer.utcBaseSeconds +
                  ((localUs - g_dataTransfer.utcSyncLocalUs) +
                   (uint64_t)g_dataTransfer.utcBaseMilliseconds * 1000ULL) / 1000000ULL;
    }
    else
    {
        seconds = localUs / 1000000ULL;
    }
    return (seconds > UINT32_MAX) ? UINT32_MAX : (uint32_t)seconds;
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint32_t DataTransferAdvanceSector(uint32_t address)
{
    address += DATA_TRANSFER_FLASH_SECTOR_SIZE;
    if (address >= DATA_TRANSFER_FLASH_TOTAL_SIZE)
    {
        address = DATA_TRANSFER_FLASH_DATA_START;
    }
    return address;
}
#endif

static void DataTransferSetEmptyPending(void)
{
    g_dataTransfer.head = DATA_TRANSFER_FLASH_DATA_START;
    g_dataTransfer.tail = DATA_TRANSFER_FLASH_DATA_START;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    g_dataTransfer.flashLayout.headPartial = 0U;
    g_dataTransfer.flashLayout.gapCount = 0U;
    g_dataTransfer.ramContinuation = 0U;
    g_dataTransfer.appendRemaining = 0U;
    g_dataTransfer.appendCopied = 0U;
#endif
}

static void DataTransferSetEmptyState(void)
{
    g_dataTransfer.metadataSequence = 0U;
    g_dataTransfer.metadataNext = 0U;
    DataTransferSetEmptyPending();
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint32_t DataTransferFlashDistance(uint32_t from, uint32_t to)
{
    if (to >= from) return to - from;
    return (DATA_TRANSFER_FLASH_TOTAL_SIZE - from) + (to - DATA_TRANSFER_FLASH_DATA_START);
}

static uint32_t DataTransferFlashAddress(uint32_t tail, uint32_t offset)
{
    if (offset < DATA_TRANSFER_FLASH_TOTAL_SIZE - tail) return tail + offset;
    return DATA_TRANSFER_FLASH_DATA_START + (offset - (DATA_TRANSFER_FLASH_TOTAL_SIZE - tail));
}

static uint8_t DataTransferAddressInDataRegion(uint32_t address)
{
    return ((address >= DATA_TRANSFER_FLASH_DATA_START) &&
            (address < DATA_TRANSFER_FLASH_TOTAL_SIZE) &&
            ((address % DATA_TRANSFER_FLASH_SECTOR_SIZE) == 0U))
               ? 1U
               : 0U;
}

static void DataTransferBuildMetadata(uint8_t *record)
{
    const DataTransferFlashLayout *layout = &g_dataTransfer.flashLayout;
    uint32_t i;

    (void)memset(record, 0xFF, DATA_TRANSFER_METADATA_LEN);
    DataTransferWriteBe32(&record[0], DATA_TRANSFER_METADATA_MAGIC);
    DataTransferWriteBe16(&record[4], DATA_TRANSFER_METADATA_VERSION);
    DataTransferWriteBe16(&record[6], DATA_TRANSFER_METADATA_LEN);
    DataTransferWriteBe32(&record[8], g_dataTransfer.metadataSequence);
    DataTransferWriteBe32(&record[12], g_dataTransfer.head);
    DataTransferWriteBe32(&record[16], g_dataTransfer.tail);
    DataTransferWriteBe32(&record[20], layout->headPartial);
    DataTransferWriteBe32(&record[24], layout->gapCount);
    for (i = 0U; i < layout->gapCount; ++i) {
        DataTransferWriteBe32(&record[28U + i * 8U], layout->gap[i].start);
        DataTransferWriteBe32(&record[32U + i * 8U], layout->gap[i].end);
    }
    DataTransferWriteBe32(&record[DATA_TRANSFER_METADATA_LEN - 4U],
                          DataTransferChecksum32(record, DATA_TRANSFER_METADATA_LEN - 4U));
}

static uint8_t DataTransferMetadataIsBlank(const uint8_t *record)
{
    uint32_t i;

    for (i = 0U; i < DATA_TRANSFER_METADATA_LEN; i++)
    {
        if (record[i] != 0xFFU)
        {
            return 0U;
        }
    }
    return 1U;
}

static uint8_t DataTransferDecodeMetadata(const uint8_t *record, uint8_t *legacy)
{
    uint32_t format = (uint32_t)record[4] << 8U | record[5];
    uint32_t length = (uint32_t)record[6] << 8U | record[7];
    uint32_t head = DataTransferReadBe32(&record[12]);
    uint32_t tail = DataTransferReadBe32(&record[16]);
    uint32_t count = 0U;
    uint32_t partial = 0U;
    uint32_t i, end = 0U, span;

    if (DataTransferReadBe32(record) != DATA_TRANSFER_METADATA_MAGIC ||
        DataTransferAddressInDataRegion(head) == 0U ||
        DataTransferAddressInDataRegion(tail) == 0U) return 0U;
    if (!((format == 1U && length == DATA_TRANSFER_METADATA_V1_LEN) ||
          (format == DATA_TRANSFER_METADATA_VERSION && length == DATA_TRANSFER_METADATA_LEN)))
        return 0U;
    if (DataTransferReadBe32(&record[length - 4U]) != DataTransferChecksum32(record, length - 4U))
        return 0U;
    if (format == DATA_TRANSFER_METADATA_VERSION) {
        span = DataTransferFlashDistance(tail, head);
        partial = DataTransferReadBe32(&record[20]);
        count = DataTransferReadBe32(&record[24]);
        if (count > DATA_TRANSFER_FLASH_MAX_GAPS || partial > span ||
            partial >= DATA_TRANSFER_RECORD_HEADER_LEN + 0xFFFFUL) return 0U;
        for (i = 0U; i < count; ++i) {
            uint32_t start = DataTransferReadBe32(&record[28U + i * 8U]);
            if (start < end) return 0U;
            end = DataTransferReadBe32(&record[32U + i * 8U]);
            if (end <= start || end > span - partial ||
                (start != 0U && (end % DATA_TRANSFER_FLASH_SECTOR_SIZE) != 0U))
                return 0U;
        }
    }
    g_dataTransfer.head = head;
    g_dataTransfer.tail = tail;
    g_dataTransfer.metadataSequence = DataTransferReadBe32(&record[8]);
    g_dataTransfer.flashLayout.headPartial = partial;
    g_dataTransfer.flashLayout.gapCount = count;
    for (i = 0U; i < count; ++i) {
        g_dataTransfer.flashLayout.gap[i].start = DataTransferReadBe32(&record[28U + i * 8U]);
        g_dataTransfer.flashLayout.gap[i].end = DataTransferReadBe32(&record[32U + i * 8U]);
    }
    *legacy = (format == 1U) ? 1U : 0U;
    return 1U;
}

static void DataTransferRecoverRecords(uint8_t legacy);

static void DataTransferLoadMetadata(void)
{
    uint8_t record[DATA_TRANSFER_METADATA_LEN];
    uint32_t offset;
    uint8_t legacy = 0U;

    DataTransferSetEmptyState();
    for (offset = DATA_TRANSFER_FLASH_METADATA_START;
         (offset + DATA_TRANSFER_METADATA_LEN) <= DATA_TRANSFER_FLASH_METADATA_SIZE;
         offset += DATA_TRANSFER_FLASH_PAGE_SIZE)
    {
        if (SpiFlash_Read(offset, record, sizeof(record)) != 0)
        {
            g_dataTransfer.storageBlocked = 1U;
            g_dataTransfer.flashLastError = 8U;
            g_dataTransfer.flashLastOffset = offset;
            break;
        }
        if (DataTransferMetadataIsBlank(record) != 0U)
        {
            g_dataTransfer.metadataNext = offset;
            break;
        }
        /* Never program a partially written metadata page again. */
        g_dataTransfer.metadataNext = offset + DATA_TRANSFER_FLASH_PAGE_SIZE;
        if (DataTransferDecodeMetadata(record, &legacy) != 0U)
        {
            /* A later committed record supersedes an earlier torn one. */
            g_dataTransfer.storageBlocked = 0U;
            g_dataTransfer.flashLastError = 0U;
            g_dataTransfer.flashLastOffset = 0U;
        }
        else
        {
            g_dataTransfer.storageBlocked = 1U;
            g_dataTransfer.flashLastError = 8U;
            g_dataTransfer.flashLastOffset = offset;
        }
    }
    DataTransferRecoverRecords(legacy);
}
#endif

static uint8_t DataTransferQueueIsValid(void)
{
    if (g_dataTransfer.ramLength > DATA_TRANSFER_RAM_CAPACITY)
    {
        return 0U;
    }
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if ((DataTransferAddressInDataRegion(g_dataTransfer.head) == 0U) ||
        (DataTransferAddressInDataRegion(g_dataTransfer.tail) == 0U))
    {
        return 0U;
    }
#endif
    return 1U;
}

static int DataTransferSaveMetadata(void)
{
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    uint8_t record[DATA_TRANSFER_METADATA_LEN];
    uint8_t verify[DATA_TRANSFER_METADATA_LEN];
    uint32_t address;

    if ((DataTransferQueueIsValid() == 0U) ||
        (g_dataTransfer.metadataNext > DATA_TRANSFER_FLASH_METADATA_SIZE) ||
        ((g_dataTransfer.metadataNext % DATA_TRANSFER_FLASH_PAGE_SIZE) != 0U))
    {
        g_dataTransfer.storageBlocked = 1U;
        g_dataTransfer.flashLastError = 8U;
        return -1;
    }
    if ((g_dataTransfer.metadataNext + DATA_TRANSFER_METADATA_LEN) > DATA_TRANSFER_FLASH_METADATA_SIZE)
    {
        if (SpiFlash_EraseSector(DATA_TRANSFER_FLASH_METADATA_START) != 0)
        {
            g_dataTransfer.storageBlocked = 1U;
            g_dataTransfer.flashLastError = 6U;
            return -1;
        }
        g_dataTransfer.metadataNext = DATA_TRANSFER_FLASH_METADATA_START;
    }
    g_dataTransfer.metadataSequence++;
    DataTransferBuildMetadata(record);
    address = g_dataTransfer.metadataNext;
    g_dataTransfer.metadataNext += DATA_TRANSFER_FLASH_PAGE_SIZE;
    if ((SpiFlash_PageProgram(address, record, sizeof(record)) != 0) ||
        (SpiFlash_Read(address, verify, sizeof(verify)) != 0) ||
        (memcmp(record, verify, sizeof(record)) != 0))
    {
        g_dataTransfer.storageBlocked = 1U;
        g_dataTransfer.flashLastError = 6U;
        return -1;
    }
    g_dataTransfer.storageBlocked = 0U;
#endif
    return 0;
}

static void DataTransferEnsureInitialized(void)
{
    if ((g_dataTransferInitialized == 0U) ||
        (g_dataTransfer.runtimeMagic != DATA_TRANSFER_RUNTIME_MAGIC) ||
        (g_dataTransfer.initialized == 0U))
    {
        DataTransfer_Init();
    }
}

static uint8_t DataTransferIsInitialized(void)
{
    return ((g_dataTransferInitialized != 0U) &&
            (g_dataTransfer.runtimeMagic == DATA_TRANSFER_RUNTIME_MAGIC) &&
            (g_dataTransfer.initialized != 0U)) ? 1U : 0U;
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
/* Locate a run of useful data, skipping discarded fragments and the ring
 * wrap. Offsets are physical until they reach this helper. */
static uint32_t DataTransferFlashRun(uint32_t *offset, uint32_t limit)
{
    const DataTransferFlashLayout *layout = &g_dataTransfer.flashLayout;
    uint32_t i, address;
    for (i = 0U; (i < layout->gapCount) && (*offset < limit); ++i) {
        const DataTransferFlashGap *gap = &layout->gap[i];
        if (*offset < gap->start) {
            if (limit > gap->start) limit = gap->start;
            break;
        }
        if (*offset < gap->end) *offset = gap->end;
    }
    if (*offset >= limit) {
        *offset = limit;
        return 0U;
    }
    address = DataTransferFlashAddress(g_dataTransfer.tail, *offset);
    return (limit - *offset < DATA_TRANSFER_FLASH_TOTAL_SIZE - address)
        ? limit - *offset : DATA_TRANSFER_FLASH_TOTAL_SIZE - address;
}

/* Walk record headers only. Cache a page so short records need no separate
 * SPI transaction per header. Used for legacy migration and before eviction. */
static int DataTransferFindBoundary(uint32_t target, uint32_t limit, uint32_t *pos)
{
    uint8_t page[DATA_TRANSFER_FLASH_PAGE_SIZE];
    uint8_t header[DATA_TRANSFER_RECORD_HEADER_LEN];
    uint32_t cached = DATA_TRANSFER_FLASH_TOTAL_SIZE;
    uint32_t offset = 0U;
    while (offset < target) {
        uint32_t run = DataTransferFlashRun(&offset, limit);
        uint32_t half = offset;
        uint32_t i;
        uint32_t length;
        if (offset >= target || run == 0U) break;
        if (limit - offset < sizeof(header)) break;
        for (i = 0U; i < sizeof(header); ++i) {
            uint32_t address;
            uint32_t base;
            if (DataTransferFlashRun(&half, limit) == 0U || half != offset + i) return -2;
            address = DataTransferFlashAddress(g_dataTransfer.tail, half++);
            base = address - (address % DATA_TRANSFER_FLASH_PAGE_SIZE);
            if (base != cached) {
                if (SpiFlash_Read(base, page, sizeof(page)) != 0) return -1;
                cached = base;
                DataTransferRamService(0U);
            }
            header[i] = page[address - base];
        }
        if (header[4] != DATA_TRANSFER_RECORD_FORMAT_STRING &&
            header[4] != DATA_TRANSFER_RECORD_FORMAT_BINARY) return -2;
        length = sizeof(header) + ((uint32_t)header[6] << 8U) + header[7];
        if (length > limit - offset) break;
        offset += length;
    }
    *pos = offset;
    return 0;
}

/* Translate the surviving ranges to a new aligned tail. The first range
 * may begin with a continuation of the evicted record. */
static void DataTransferMoveTail(uint32_t shift, uint32_t firstRecord)
{
    DataTransferFlashLayout *layout = &g_dataTransfer.flashLayout;
    uint32_t first = 0U, i, count, leading;
    if (firstRecord > shift && layout->gapCount == DATA_TRANSFER_FLASH_MAX_GAPS &&
        firstRecord < layout->gap[0].end) {
        /* If no older gap was retired, retire through the first gap. */
        shift = layout->gap[0].end;
        firstRecord = shift;
    }
    while (first < layout->gapCount && layout->gap[first].end <= firstRecord) ++first;
    leading = (firstRecord > shift) ? 1U : 0U;
    count = layout->gapCount - first;
    (void)memmove(&layout->gap[leading], &layout->gap[first], count * sizeof(layout->gap[0]));
    for (i = leading; i < leading + count; ++i) {
        layout->gap[i].start -= shift;
        layout->gap[i].end -= shift;
    }
    if (firstRecord > shift) {
        layout->gap[0].start = 0U;
        layout->gap[0].end = firstRecord - shift;
    }
    layout->gapCount = leading + count;
    g_dataTransfer.tail = DataTransferFlashAddress(g_dataTransfer.tail, shift);
}

static void DataTransferDiscardFragment(uint32_t span)
{
    DataTransferFlashLayout *layout = &g_dataTransfer.flashLayout;
    uint32_t count = layout->gapCount;
    uint32_t start = span - layout->headPartial;
    if (layout->headPartial == 0U) return;
    if ((count != 0U) && (layout->gap[count - 1U].end == start)) {
        layout->gap[count - 1U].end = span;
    } else {
        if (count == DATA_TRANSFER_FLASH_MAX_GAPS) {
            uint32_t shift = layout->gap[0].end;
            /* Recovery gaps end at a physical head. A leading tail trim
             * may end between blocks, so retire through the next gap. */
            if ((shift % DATA_TRANSFER_FLASH_SECTOR_SIZE) != 0U)
                shift = layout->gap[1].end;
            DataTransferMoveTail(shift, shift);
            start -= shift;
            span -= shift;
            count = layout->gapCount;
        }
        layout->gap[count].start = start;
        layout->gap[count].end = span;
        layout->gapCount = count + 1U;
    }
    layout->headPartial = 0U;
}

static void DataTransferRecoverRecords(uint8_t legacy)
{
    uint32_t span = DataTransferFlashDistance(g_dataTransfer.tail, g_dataTransfer.head);
    if (legacy != 0U && span != 0U) {
        uint32_t boundary;
        int result = DataTransferFindBoundary(span, span, &boundary);
        if (result == -1) {
            g_dataTransfer.storageBlocked = 1U;
            g_dataTransfer.flashLastError = 4U;
            g_dataTransfer.flashLastOffset = g_dataTransfer.tail;
            boundary = 0U;
        } else if (result != 0) {
            /* A legacy tail can point inside a record after ring eviction.
             * Its layout has no trustworthy record boundary. */
            boundary = 0U;
        }
        g_dataTransfer.flashLayout.headPartial = span - boundary;
    }
    DataTransferDiscardFragment(span);
}

static int DataTransferRetireFlash(uint32_t nextTail)
{
    uint32_t tail = g_dataTransfer.tail;
    uint32_t span = DataTransferFlashDistance(tail, g_dataTransfer.head);
    uint32_t shift = DataTransferFlashDistance(tail, nextTail);
    uint32_t limit = span - g_dataTransfer.flashLayout.headPartial;
    uint32_t boundary;
    DataTransferFlashLayout layout = g_dataTransfer.flashLayout;
    if (shift > span) return -1;
    if (shift > limit) {
        /* A record started in the retired region and continues into RAM.
         * Its bytes will no longer be usable. */
        return -1;
    }
    if (DataTransferFindBoundary(shift, limit, &boundary) != 0 || boundary < shift) {
        g_dataTransfer.flashLastError = 4U;
        g_dataTransfer.flashLastOffset = tail;
        return -1;
    }
    DataTransferMoveTail(shift, boundary);
    if (DataTransferSaveMetadata() != 0) {
        g_dataTransfer.tail = tail;
        g_dataTransfer.flashLayout = layout;
        return -1;
    }
    return 0;
}

static int DataTransferFlushSector(uint32_t ramOffset, uint32_t headPartial)
{
    uint8_t verify[DATA_TRANSFER_FLASH_PAGE_SIZE];
    uint32_t offset;
    uint32_t chunk;
    uint32_t nextHead;
    uint32_t eraseAddress;
    uint32_t oldHead;
    uint32_t oldPartial;
    uint32_t i;

    if ((DataTransferQueueIsValid() == 0U) || (g_dataTransfer.storageBlocked != 0U))
    {
        return -1;
    }
    if ((ramOffset > g_dataTransfer.ramLength) ||
        (g_dataTransfer.ramLength - ramOffset < DATA_TRANSFER_FLASH_SECTOR_SIZE))
    {
        return -1;
    }
    g_dataTransfer.flashLastError = 0U;
    g_dataTransfer.flashLastOffset = 0U;
    if (g_dataTransfer.flashAvailable == 0U)
    {
        g_dataTransfer.flashLastError = 1U;
        return -1;
    }
    eraseAddress = g_dataTransfer.head - (g_dataTransfer.head % DATA_TRANSFER_FLASH_ERASE_SIZE);
    if ((g_dataTransfer.head % DATA_TRANSFER_FLASH_ERASE_SIZE) == 0U)
    {
        /* Ring wrap can leave older unread blocks in this physical sector.
         * Retire ALL of them before erasing, not just one logical 8 KiB block.
         * Persist this first so a reset cannot expose erased bytes as pending. */
        if ((g_dataTransfer.head != g_dataTransfer.tail) &&
            ((g_dataTransfer.tail / DATA_TRANSFER_FLASH_ERASE_SIZE) ==
             (eraseAddress / DATA_TRANSFER_FLASH_ERASE_SIZE)))
        {
            uint32_t nextTail = eraseAddress + DATA_TRANSFER_FLASH_ERASE_SIZE;
            if (nextTail >= DATA_TRANSFER_FLASH_TOTAL_SIZE)
                nextTail = DATA_TRANSFER_FLASH_DATA_START;
            if (DataTransferRetireFlash(nextTail) != 0) return -1;
        }
        if (SpiFlash_EraseSector(eraseAddress) != 0)
        {
            g_dataTransfer.flashLastError = 2U;
            return -1;
        }
    }
    /* A reset may leave data programmed at the old head without committed
     * metadata. Do not write new data over it or erase neighbouring records.
     * Fail closed; AT+DTCLEAR explicitly abandons the queue and restarts it. */
    nextHead = DataTransferAdvanceSector(g_dataTransfer.head);
    if (nextHead == g_dataTransfer.tail &&
        DataTransferRetireFlash(DataTransferAdvanceSector(g_dataTransfer.tail)) != 0)
        return -1;
    for (offset = 0U; offset < DATA_TRANSFER_FLASH_SECTOR_SIZE; offset += DATA_TRANSFER_FLASH_PAGE_SIZE)
    {
        if (SpiFlash_Read(g_dataTransfer.head + offset, verify, sizeof(verify)) != 0)
        {
            g_dataTransfer.flashLastError = 4U;
            g_dataTransfer.flashLastOffset = offset;
            return -1;
        }
        for (i = 0U; i < sizeof(verify); i++)
        {
            if (verify[i] != 0xFFU)
            {
                g_dataTransfer.storageBlocked = 1U;
                g_dataTransfer.flashLastError = 7U;
                g_dataTransfer.flashLastOffset = offset + i;
                return -1;
            }
        }
    }
    for (offset = 0U; offset < DATA_TRANSFER_FLASH_SECTOR_SIZE; offset += DATA_TRANSFER_FLASH_PAGE_SIZE)
    {
        chunk = DATA_TRANSFER_FLASH_SECTOR_SIZE - offset;
        if (chunk > DATA_TRANSFER_FLASH_PAGE_SIZE)
        {
            chunk = DATA_TRANSFER_FLASH_PAGE_SIZE;
        }
        DataTransferRamRead(verify, g_dataTransferRam, ramOffset + offset, chunk);
        if (SpiFlash_PageProgram(g_dataTransfer.head + offset, verify, chunk) != 0)
        {
            g_dataTransfer.flashLastError = 3U;
            g_dataTransfer.flashLastOffset = offset;
            return -1;
        }
        if (SpiFlash_Read(g_dataTransfer.head + offset, verify, chunk) != 0)
        {
            g_dataTransfer.flashLastError = 4U;
            g_dataTransfer.flashLastOffset = offset;
            return -1;
        }
        for (i = 0U; i < chunk; ++i) {
            if (verify[i] != ExternalSram_ReadByte(g_dataTransferRam, ramOffset + offset + i)) {
                g_dataTransfer.flashLastError = 5U;
                g_dataTransfer.flashLastOffset = offset + i;
                return -1;
            }
        }
    }
    oldHead = g_dataTransfer.head;
    oldPartial = g_dataTransfer.flashLayout.headPartial;
    g_dataTransfer.head = nextHead;
    g_dataTransfer.flashLayout.headPartial = headPartial;
    if (DataTransferSaveMetadata() != 0)
    {
        g_dataTransfer.head = oldHead;
        g_dataTransfer.flashLayout.headPartial = oldPartial;
        g_dataTransfer.flashLastError = 6U;
        return -1;
    }
    return 0;
}

static int DataTransferFlushBatch(void)
{
    uint32_t committed = 0U;
    uint32_t recordEnd = g_dataTransfer.ramContinuation;
    uint32_t continuation = recordEnd;
    int result = 0;
    if (g_dataTransfer.ramLength != DATA_TRANSFER_FLASH_COMMIT_SIZE) return -1;
    /* A full 128 KiB buffer starts this loop. Keep 8 KiB durable pointer
     * updates so old queues, erase boundaries and interrupted writes remain
     * compatible. Never remove bytes whose metadata was not verified. */
    while (committed < DATA_TRANSFER_FLASH_COMMIT_SIZE) {
        uint32_t blockEnd = committed + DATA_TRANSFER_FLASH_SECTOR_SIZE;
        uint32_t partial = 0U;
        if (recordEnd > blockEnd) {
            partial = g_dataTransfer.flashLayout.headPartial + DATA_TRANSFER_FLASH_SECTOR_SIZE;
        }
        while (recordEnd < blockEnd) {
            uint32_t start = recordEnd;
            if ((g_dataTransfer.ramLength - start) < DATA_TRANSFER_RECORD_HEADER_LEN) {
                /* The in-flight record's header straddles the write boundary. */
                recordEnd = g_dataTransfer.ramLength + g_dataTransfer.appendRemaining;
            } else {
                uint32_t length = (uint32_t)ExternalSram_ReadByte(g_dataTransferRam, start + 6U) << 8U;
                length |= ExternalSram_ReadByte(g_dataTransferRam, start + 7U);
                recordEnd = start + DATA_TRANSFER_RECORD_HEADER_LEN + length;
            }
            if (recordEnd > blockEnd) partial = blockEnd - start;
        }
        result = DataTransferFlushSector(committed, partial);
        if (result != 0) break;
        committed = blockEnd;
        continuation = recordEnd - committed;
    }
    g_dataTransfer.ramContinuation = continuation;
    if (committed != 0U) {
        g_dataTransfer.ramLength -= committed;
        DataTransferRamMove(g_dataTransferRam, g_dataTransferRam,
                            committed, g_dataTransfer.ramLength);
    }
    return result;
}
#endif

static uint32_t DataTransferRamLimit(void)
{
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (g_dataTransfer.flashAvailable != 0U)
    {
        return DATA_TRANSFER_FLASH_COMMIT_SIZE;
    }
#endif
    return DATA_TRANSFER_RAM_CAPACITY;
}

static int DataTransferAppendRaw(const uint8_t *data, uint32_t length)
{
    uint32_t chunk;
    uint32_t copied = 0U;
    uint32_t ramLimit;

    while (copied < length)
    {
        ramLimit = DataTransferRamLimit();
        if (g_dataTransfer.ramLength >= ramLimit)
        {
            return -1;
        }
        chunk = ramLimit - g_dataTransfer.ramLength;
        if (chunk > (length - copied))
        {
            chunk = length - copied;
        }
        DataTransferRamWrite(g_dataTransferRam, g_dataTransfer.ramLength, &data[copied], chunk);
        g_dataTransfer.ramLength += chunk;
        copied += chunk;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
        g_dataTransfer.appendRemaining -= chunk;
        g_dataTransfer.appendCopied += chunk;
        if ((g_dataTransfer.flashAvailable != 0U) &&
            (g_dataTransfer.ramLength == DATA_TRANSFER_FLASH_COMMIT_SIZE))
        {
            if (DataTransferFlushBatch() != 0)
            {
                return -1;
            }
        }
#endif
    }
    return 0;
}

static int DataTransferFinishAppend(int result)
{
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (result != 0 && g_dataTransfer.appendRemaining != 0U) {
        uint32_t copied = g_dataTransfer.appendCopied;
        if (copied > g_dataTransfer.ramLength) {
            DataTransferDiscardFragment(DataTransferFlashDistance(g_dataTransfer.tail, g_dataTransfer.head));
            g_dataTransfer.ramLength = 0U;
            g_dataTransfer.ramContinuation = 0U;
        } else {
            g_dataTransfer.ramLength -= copied;
        }
    }
    g_dataTransfer.appendRemaining = 0U;
    g_dataTransfer.appendCopied = 0U;
#endif
    return result;
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint32_t DataTransferFlashSpan(void)
{
    return DataTransferFlashDistance(g_dataTransfer.tail, g_dataTransfer.head);
}
#endif

static uint32_t DataTransferPersistedLength(void)
{
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    uint32_t length = DataTransferFlashSpan();
    uint32_t i;
    for (i = 0U; i < g_dataTransfer.flashLayout.gapCount; ++i) {
        const DataTransferFlashGap *gap = &g_dataTransfer.flashLayout.gap[i];
        length -= gap->end - gap->start;
    }
    return length;
#else
    return 0U;
#endif
}

static int DataTransferReadTransmitBytes(uint8_t *dest, uint32_t capacity)
{
    uint32_t copied = 0U;
    uint32_t chunk;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    uint32_t flashReadBefore = g_dataTransfer.txFlashRead;
#endif

    if ((g_dataTransfer.txRamLength > DATA_TRANSFER_RAM_CAPACITY) ||
        (g_dataTransfer.txRamRead > g_dataTransfer.txRamLength))
    {
        return -1;
    }
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (g_dataTransfer.txFlashRead > g_dataTransfer.txFlashEnd ||
        g_dataTransfer.txFlashEnd > DataTransferFlashSpan())
    {
        return -1;
    }

    while (copied < capacity)
    {
        uint32_t address;
        chunk = DataTransferFlashRun(&g_dataTransfer.txFlashRead, g_dataTransfer.txFlashEnd);
        if (chunk == 0U)
        {
            break;
        }
        if (chunk > (capacity - copied))
        {
            chunk = capacity - copied;
        }
        address = DataTransferFlashAddress(g_dataTransfer.tail, g_dataTransfer.txFlashRead);
        if (SpiFlash_Read(address, &dest[copied], chunk) != 0)
        {
            /* A frame may span the ring end: retry from its first byte. */
            g_dataTransfer.flashLastError = 4U;
            g_dataTransfer.flashLastOffset = address;
            g_dataTransfer.txFlashRead = flashReadBefore;
            return -1;
        }
        g_dataTransfer.txFlashRead += chunk;
        copied += chunk;
    }
#endif

    if ((copied < capacity) && (g_dataTransfer.txRamRead < g_dataTransfer.txRamLength))
    {
        chunk = g_dataTransfer.txRamLength - g_dataTransfer.txRamRead;
        if (chunk > (capacity - copied))
        {
            chunk = capacity - copied;
        }
        DataTransferRamRead(&dest[copied], g_dataTransferTxRam, g_dataTransfer.txRamRead, chunk);
        g_dataTransfer.txRamRead += chunk;
        copied += chunk;
    }
    return (int)copied;
}

static int DataTransferCommitTransmitCleanup(void)
{
    uint32_t oldTail;
    uint32_t remaining;

    if (g_dataTransfer.txFramePending != 0U)
    {
        return 0;
    }

    if (g_dataTransfer.txStartTail != g_dataTransfer.txStartHead)
    {
        oldTail = g_dataTransfer.tail;
        g_dataTransfer.tail = g_dataTransfer.txStartHead;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
        {
            DataTransferFlashLayout oldLayout = g_dataTransfer.flashLayout;
            g_dataTransfer.flashLayout.headPartial = 0U;
            g_dataTransfer.flashLayout.gapCount = 0U;
            if (DataTransferSaveMetadata() != 0) {
                g_dataTransfer.tail = oldTail;
                g_dataTransfer.flashLayout = oldLayout;
                return -1;
            }
            g_dataTransfer.ramContinuation = 0U;
        }
#else
        if (DataTransferSaveMetadata() != 0)
        {
            g_dataTransfer.tail = oldTail;
            return -1;
        }
#endif
    }

    if (g_dataTransfer.txStartRamLength != 0U)
    {
        if (g_dataTransfer.ramLength > g_dataTransfer.txStartRamLength)
        {
            remaining = g_dataTransfer.ramLength - g_dataTransfer.txStartRamLength;
            DataTransferRamMove(g_dataTransferRam, g_dataTransferRam,
                                g_dataTransfer.txStartRamLength, remaining);
            g_dataTransfer.ramLength = remaining;
        }
        else
        {
            g_dataTransfer.ramLength = 0U;
        }
    }
    return 0;
}

static void DataTransferLoadTransmitWindow(uint8_t resetSession)
{
    g_dataTransfer.txFlashRead = 0U;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    g_dataTransfer.txFlashEnd = DataTransferFlashSpan();
#endif
    g_dataTransfer.txRamLength = g_dataTransfer.ramLength;
    g_dataTransfer.txRamRead = 0U;
    g_dataTransfer.txStartTail = g_dataTransfer.tail;
    g_dataTransfer.txStartHead = g_dataTransfer.head;
    g_dataTransfer.txStartRamLength = g_dataTransfer.ramLength;
    if (resetSession != 0U)
    {
        g_dataTransfer.txPacketSeq = 0U;
        g_dataTransfer.txStartCount++;
    }
    g_dataTransfer.lastBuildResult = 0;
    g_dataTransfer.txFramePending = 0U;
    g_dataTransfer.lastFrameLength = 0U;
    g_dataTransfer.lastPacketSeq = 0U;
    if (g_dataTransfer.txRamLength != 0U)
    {
        DataTransferRamMove(g_dataTransferTxRam, g_dataTransferRam, 0U, g_dataTransfer.txRamLength);
    }
}

static void DataTransferClearTransmitWindow(void)
{
    g_dataTransfer.txFlashRead = 0U;
    g_dataTransfer.txFlashEnd = 0U;
    g_dataTransfer.txRamLength = 0U;
    g_dataTransfer.txRamRead = 0U;
    g_dataTransfer.txStartTail = g_dataTransfer.tail;
    g_dataTransfer.txStartHead = g_dataTransfer.tail;
    g_dataTransfer.txStartRamLength = 0U;
}

#if DATA_TRANSFER_SPI_FLASH_ENABLED
static uint8_t DataTransferHasTransmitWindow(void)
{
    /* A snapshot still owns queued bytes until successful TX cleanup. */
    return (uint8_t)((g_dataTransfer.txFramePending != 0U) ||
                     (g_dataTransfer.txStartTail != g_dataTransfer.txStartHead) ||
                     (g_dataTransfer.txStartRamLength != 0U));
}
#endif

static int DataTransferBuildNextFrame(uint8_t *frame)
{
    int length;
    uint16_t checksum;
    uint8_t reloaded = 0U;

    if ((frame == 0) || (g_dataTransfer.transmitActive == 0U))
    {
        g_dataTransfer.lastBuildResult = 0;
        return 0;
    }

    if ((DataTransferQueueIsValid() == 0U) || (g_dataTransfer.storageBlocked != 0U))
    {
        /* Preserve ON, but do not retry writes against uncertain metadata. */
        g_dataTransfer.lastBuildResult = -1;
        g_dataTransfer.lastFrameLength = 0U;
        return -1;
    }

    (void)memset(frame, 0x5A, DATA_TRANSFER_FRAME_LEN);
read_again:
    length = DataTransferReadTransmitBytes(&frame[8], DATA_TRANSFER_FRAME_DATA_LEN);
    if (length < 0)
    {
        g_dataTransfer.lastBuildResult = -1;
        g_dataTransfer.lastFrameLength = 0U;
        return -1;
    }
    if (length == 0)
    {
        g_dataTransfer.lastBuildResult = 0;
        g_dataTransfer.lastFrameLength = 0U;
        if (DataTransferCommitTransmitCleanup() != 0)
        {
            g_dataTransfer.lastBuildResult = -1;
            return -1;
        }
        DataTransferClearTransmitWindow();
        if ((reloaded == 0U) && (DataTransfer_GetPendingLength() != 0U))
        {
            reloaded = 1U;
            DataTransferLoadTransmitWindow(0U);
            goto read_again;
        }
        /* No empty frames: retain ON and wait for the next queued record. */
        return 0;
    }

    DataTransferWriteBe32(&frame[0], DATA_TRANSFER_FRAME_SYNC);
    DataTransferWriteBe16(&frame[4], (uint16_t)length);
    g_dataTransfer.lastPacketSeq = g_dataTransfer.txPacketSeq;
    DataTransferWriteBe16(&frame[6], g_dataTransfer.lastPacketSeq);
    checksum = DataTransferFrameChecksum(frame);
    DataTransferWriteBe16(&frame[DATA_TRANSFER_FRAME_LEN - 2U], checksum);
    g_dataTransfer.txFramesBuilt++;
    g_dataTransfer.lastBuildResult = 1;
    g_dataTransfer.lastFrameLength = (uint16_t)length;
    return 1;
}

#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
void DataTransfer_NotifyDmaEsmError(uint32_t channel)
{
    if ((channel == 5U) || (channel == 13U))
    {
        g_dataTransferDmaErrorEpoch++;
    }
}

static uint8_t DataTransferPollSpi2DmaError(void)
{
    uint32_t status;
    uint32_t epoch;

#if defined(FPGA_PROTOCOL_HOST_TEST)
    status = g_testSpi2.esmGroup1Status & DATA_TRANSFER_DMA_ESM_ERROR_MASK;
#else
    /* LS3137 reports DMA bus errors through ESM, never through BERFLAG. */
    status = esmREG->SR1[0U] & DATA_TRANSFER_DMA_ESM_ERROR_MASK;
#endif
    /* Read the ISR counter AFTER SR1: the ISR clears SR1 before its callback. */
    epoch = g_dataTransferDmaErrorEpoch;
    if ((status != 0U) || (epoch != g_dataTransfer.slaveDmaErrorEpoch))
    {
        g_dataTransfer.slaveDmaError = 1U;
    }
    g_dataTransfer.slaveDmaErrorEpoch = epoch;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    g_testSpi2.esmGroup1Status &= ~status;
#else
    esmREG->SR1[0U] = status;
#endif
    return g_dataTransfer.slaveDmaError;
}

static void DataTransferStopSpi2SlaveDma(void)
{
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    spiREG2->INT0 &= ~DATA_TRANSFER_SPI2_DMA_REQUEST_ENABLE;
    dmaREG->HWCHENAR = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
    dmaREG->SWCHENAR = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
#endif
}

static uint8_t DataTransferSpi2SlaveDmaStopped(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    return (g_testSpi2.busy == 0U) ? 1U : 0U;
#else
    /* Disable takes effect at an arbitration boundary. Never reset SPI or
     * rewrite DMA packets/buffers until enables, active channels and bus clear.
     */
    if (((dmaREG->HWCHENAS | dmaREG->SWCHENAS) &
         DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK) != 0U)
    {
        return 0U;
    }
    return (((dmaREG->DMASTAT & DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK) == 0U) &&
            ((dmaREG->GCTRL & DMA_GCTRL_BUSBUSY) == 0U)) ? 1U : 0U;
#endif
}

static uint8_t DataTransferSpi2SlaveCsInactive(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    return (g_testSpi2.csActive == 0U) ? 1U : 0U;
#else
    return ((spiREG2->PC2 & 1U) != 0U) ? 1U : 0U; /* nSCS[0] */
#endif
}

#if !defined(FPGA_PROTOCOL_HOST_TEST)
static uint16_t DataTransferSpi2DmaRemaining(uint32_t channel)
{
    uint32_t remaining;

    /* WCP is loaded by hardware only after the first request is accepted. */
    if ((dmaRAMREG->WCP[channel].CSADDR == 0U) &&
        (dmaRAMREG->WCP[channel].CDADDR == 0U))
    {
        return DATA_TRANSFER_FRAME_LEN;
    }
    remaining = dmaRAMREG->WCP[channel].CTCOUNT;
    return (uint16_t)((remaining >> 16U) & DATA_TRANSFER_SPI2_DMA_COUNT_MASK);
}

static void DataTransferConfigSpi2DmaPacket(uint32_t channel,
                                           uint32_t request,
                                           uint32_t source,
                                           uint32_t destination,
                                           uint32_t sourceMode,
                                           uint32_t destinationMode)
{
    g_dmaCTRL packet;

    (void)memset(&packet, 0, sizeof(packet));
    packet.SADD = source;
    packet.DADD = destination;
    packet.FRCNT = DATA_TRANSFER_FRAME_LEN;
    packet.ELCNT = 1U;
    packet.PORTASGN = DATA_TRANSFER_SPI2_DMA_PORT_B_ASSIGNMENT;
    packet.RDSIZE = ACCESS_32_BIT;
    packet.WRSIZE = ACCESS_32_BIT;
    packet.TTYPE = FRAME_TRANSFER;
    packet.ADDMODERD = sourceMode;
    packet.ADDMODEWR = destinationMode;
    packet.AUTOINIT = AUTOINIT_OFF;
    dmaReqAssign(channel, request);
    dmaSetCtrlPacket(channel, packet);
    dmaSetPriority(channel, HIGHPRIORITY);
}

static void DataTransferConfigureSpi2SlaveDma(void)
{
    DataTransferConfigSpi2DmaPacket(
        DATA_TRANSFER_SPI2_DMA_RX_CHANNEL, DATA_TRANSFER_SPI2_DMA_RX_REQUEST,
        (uint32_t)&spiREG2->BUF, (uint32_t)g_dataTransfer.slaveRxWords,
        ADDR_FIXED, ADDR_INC1);
    DataTransferConfigSpi2DmaPacket(
        DATA_TRANSFER_SPI2_DMA_TX_CHANNEL, DATA_TRANSFER_SPI2_DMA_TX_REQUEST,
        (uint32_t)g_dataTransfer.slaveTxWords, (uint32_t)&spiREG2->DAT1,
        ADDR_INC1, ADDR_FIXED);
    /* SPI registers are single-word endpoints; bypass the four-deep DMA FIFO. */
    dmaREG->PTCRL |= DATA_TRANSFER_SPI2_DMA_PORT_B_BYPASS;
}

static void DataTransferConfigSpi2Slave(void)
{
    /* Only with DMA quiescent and CS inactive; discard stale TX/shifter state. */
    spiREG2->GCR1 &= 0xFEFFFFFFU;
    spiREG2->GCR0 = 0U;
    spiREG2->GCR0 = 1U;
    spiREG2->GCR1 = (spiREG2->GCR1 & 0xFFFFFFFCU); /* slave, external clock */
    spiREG2->INT0 = 0U;
    spiREG2->DELAY = 0U;
    spiREG2->FMT0 = SPI2_FMT0_CONFIGVALUE; /* Mode 0, external clock. */
    spiREG2->FMT1 = spiREG2->FMT0;
    spiREG2->FMT2 = spiREG2->FMT0;
    spiREG2->FMT3 = spiREG2->FMT0;
    spiREG2->DEF = SPI_CS_NONE;
    spiREG2->LVL = 0U;
    spiREG2->FLG |= 0xFFFFU;
    spiREG2->PC3 = 0x00000803U;
    spiREG2->PC1 = 0x00000800U; /* Only SOMI is an output. */
    spiREG2->PC6 = 0U;
    spiREG2->PC8 = 0x00000F03U;
    spiREG2->PC7 = 0U;
    spiREG2->PC0 = 0x00000F03U;
    spiREG2->GCR1 = (spiREG2->GCR1 & 0xFEFFFFFFU) | 0x01000000U;
    g_dataTransfer.slaveLastPc2 = spiREG2->PC2;
    g_dataTransfer.slaveLastFlg = spiREG2->FLG;
    g_dataTransfer.slaveLastPc0 = spiREG2->PC0;
    g_dataTransfer.slaveLastPc1 = spiREG2->PC1;
    g_dataTransfer.slaveLastGcr1 = spiREG2->GCR1;
}

static void DataTransferPrimeSpi2SlaveIdle(void)
{
    spiREG2->DAT1 = ((uint32_t)SPI_FMT_0 << 24U) |
                   ((uint32_t)SPI_CS_0 << 16U) | DATA_TRANSFER_SPI2_IDLE_BYTE;
}
#endif

static void DataTransferArmSpi2SlaveDma(void)
{
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    uint32_t i;

    DataTransferConfigSpi2Slave();
    for (i = 0U; i < DATA_TRANSFER_FRAME_LEN; i++)
    {
        g_dataTransfer.slaveTxWords[i] = ((uint32_t)SPI_FMT_0 << 24U) |
            ((uint32_t)SPI_CS_0 << 16U) | (uint32_t)g_dataTransfer.txFrame[i];
        g_dataTransfer.slaveRxWords[i] = 0U;
    }
    DataTransferConfigureSpi2SlaveDma();
    dmaREG->FTCFLAG = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
    dmaREG->LFSFLAG = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
    dmaREG->HBCFLAG = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
    dmaREG->BTCFLAG = DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK;
    spiREG2->FLG |= 0xFFFFU;
#else
    g_testSpi2.received = 0U;
    g_testSpi2.btcFlags = 0U;
    g_testSpi2.error = 0U;
#endif
    g_dataTransfer.slaveDmaBtcFlag = 0U;
    g_dataTransfer.slaveOffset = 0U;
    g_dataTransfer.slaveDmaRxRemaining = DATA_TRANSFER_FRAME_LEN;
    g_dataTransfer.slaveDmaTxRemaining = DATA_TRANSFER_FRAME_LEN;
    g_dataTransfer.slaveLastTransferred = 0U;
    g_dataTransfer.slaveDmaStarted = 0U;
    g_dataTransfer.slaveDmaError = 0U;
    g_dataTransfer.slaveFrameReady = 1U;
    g_dataTransfer.slaveResult = 0;
    g_dataTransfer.slaveNeedsReset = 0U;
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    /* Enabling SPI DMA creates the first TX request; both channels must be ready. */
    dmaSetChEnable(DATA_TRANSFER_SPI2_DMA_RX_CHANNEL, DMA_HW);
    dmaSetChEnable(DATA_TRANSFER_SPI2_DMA_TX_CHANNEL, DMA_HW);
    spiREG2->INT0 |= DATA_TRANSFER_SPI2_DMA_REQUEST_ENABLE;
#endif
}

#if !defined(FPGA_PROTOCOL_HOST_TEST)
static void DataTransferCaptureSpi2SlaveRxDiagnostics(void)
{
    uint32_t checksum = 0U;
    uint32_t i;

    for (i = 0U; i < DATA_TRANSFER_FRAME_LEN; i++)
    {
        checksum += (uint8_t)g_dataTransfer.slaveRxWords[i];
    }
    g_dataTransfer.slaveLastRxFirst = (uint8_t)g_dataTransfer.slaveRxWords[0];
    g_dataTransfer.slaveLastRxLast =
        (uint8_t)g_dataTransfer.slaveRxWords[DATA_TRANSFER_FRAME_LEN - 1U];
    g_dataTransfer.slaveLastRxChecksum = checksum & 0xFFFFU;
}
#endif

static int DataTransferPollSpi2Slave(void)
{
    uint16_t transferred;
    uint8_t error;
    uint8_t dmaError = DataTransferPollSpi2DmaError();
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    uint32_t ftcFlag;
    uint32_t pc2 = spiREG2->PC2;

    if (pc2 != g_dataTransfer.slaveLastPc2)
    {
        g_dataTransfer.slavePc2ChangeCount++;
        g_dataTransfer.slaveLastPc2 = pc2;
    }
    g_dataTransfer.slaveLastFlg = spiREG2->FLG;
    g_dataTransfer.slaveLastPc0 = spiREG2->PC0;
    g_dataTransfer.slaveLastPc1 = spiREG2->PC1;
    g_dataTransfer.slaveLastGcr1 = spiREG2->GCR1;
    g_dataTransfer.slaveDmaStatus = dmaREG->DMASTAT;
    g_dataTransfer.slaveDmaPending = dmaREG->PEND;
    g_dataTransfer.slaveDmaHwEnable = dmaREG->HWCHENAS;
    if (g_dataTransfer.slaveFrameReady == 0U)
    {
        return 0;
    }
    g_dataTransfer.slaveDmaBtcFlag = dmaREG->BTCFLAG;
    error = ((spiREG2->FLG & 0x000000FFU) != 0U) ? 1U : 0U;
    ftcFlag = dmaREG->FTCFLAG;
    if ((ftcFlag & ((uint32_t)1U << DATA_TRANSFER_SPI2_DMA_RX_CHANNEL)) != 0U)
    {
        g_dataTransfer.slaveDmaStarted = 1U;
    }
    g_dataTransfer.slaveDmaRxRemaining = (g_dataTransfer.slaveDmaStarted != 0U)
        ? DataTransferSpi2DmaRemaining(DATA_TRANSFER_SPI2_DMA_RX_CHANNEL)
        : DATA_TRANSFER_FRAME_LEN;
    g_dataTransfer.slaveDmaTxRemaining =
        ((ftcFlag & ((uint32_t)1U << DATA_TRANSFER_SPI2_DMA_TX_CHANNEL)) != 0U)
        ? DataTransferSpi2DmaRemaining(DATA_TRANSFER_SPI2_DMA_TX_CHANNEL)
        : DATA_TRANSFER_FRAME_LEN;
#else
    if (g_dataTransfer.slaveFrameReady == 0U)
    {
        return 0;
    }
    error = g_testSpi2.error;
    g_dataTransfer.slaveDmaBtcFlag = g_testSpi2.btcFlags;
    g_dataTransfer.slaveDmaStarted = (g_testSpi2.received != 0U) ? 1U : 0U;
    g_dataTransfer.slaveDmaRxRemaining = DATA_TRANSFER_FRAME_LEN - g_testSpi2.received;
    g_dataTransfer.slaveDmaTxRemaining =
        ((g_testSpi2.btcFlags & ((uint32_t)1U << DATA_TRANSFER_SPI2_DMA_TX_CHANNEL)) != 0U)
        ? 0U : DATA_TRANSFER_FRAME_LEN;
#endif
    transferred = (uint16_t)(DATA_TRANSFER_FRAME_LEN - g_dataTransfer.slaveDmaRxRemaining);
    g_dataTransfer.slaveOffset = transferred;
    if (transferred > g_dataTransfer.slaveLastTransferred)
    {
        g_dataTransfer.slaveRxReadyCount += transferred - g_dataTransfer.slaveLastTransferred;
        g_dataTransfer.slaveLastTransferred = transferred;
    }
    if ((error != 0U) || (dmaError != 0U))
    {
        return -1;
    }
    /* RX must have started and BOTH BTC bits must be set. WCP counts can lag
     * the final in-flight transfer on LS3137; they are diagnostic only.
     */
    if ((g_dataTransfer.slaveDmaStarted != 0U) &&
        ((g_dataTransfer.slaveDmaBtcFlag & DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK) ==
         DATA_TRANSFER_SPI2_DMA_CHANNEL_MASK))
    {
        return 1;
    }
    if ((g_dataTransfer.slaveDmaStarted != 0U) &&
        (DataTransferSpi2SlaveCsInactive() != 0U))
    {
        return -2; /* Early CS release: recheck BTC after DMA has stopped. */
    }
    return 0;
}

static void DataTransferProcessSpi2SlaveWork(int result)
{
    if (g_dataTransfer.slaveFrameReady != 0U)
    {
        if (g_dataTransfer.slaveResult == 0)
        {
            if (result == 0)
            {
                return; /* Armed without clocks is normal, with no timeout. */
            }
            g_dataTransfer.slaveResult = (int8_t)result;
            DataTransferStopSpi2SlaveDma();
        }
        if (DataTransferSpi2SlaveDmaStopped() == 0U)
        {
            return;
        }
        result = DataTransferPollSpi2Slave();
        if ((result == -1) || (g_dataTransfer.slaveResult == -2))
        {
            g_dataTransfer.slaveResult = (result == 1) ? 1 : -1;
        }
        if (DataTransferSpi2SlaveCsInactive() == 0U)
        {
            return;
        }
        result = (g_dataTransfer.slaveResult == 1) ? 0 : -1;
        if (result == 0)
        {
#if !defined(FPGA_PROTOCOL_HOST_TEST)
            DataTransferCaptureSpi2SlaveRxDiagnostics();
#endif
            if (g_dataTransfer.slaveLastTransferred < DATA_TRANSFER_FRAME_LEN)
            {
                g_dataTransfer.slaveRxReadyCount +=
                    DATA_TRANSFER_FRAME_LEN - g_dataTransfer.slaveLastTransferred;
                g_dataTransfer.slaveLastTransferred = DATA_TRANSFER_FRAME_LEN;
            }
            TxFrameLog_Capture(TX_FRAME_LOG_DT, g_dataTransfer.txFrame,
                               DATA_TRANSFER_FRAME_LEN, g_dataTransfer.lastPacketSeq);
            g_dataTransfer.txFramesSent++;
            g_dataTransfer.txPacketSeq++;
            g_dataTransfer.txFramePending = 0U;
        }
        else
        {
            g_dataTransfer.txSendErrors++;
        }
        g_dataTransfer.lastSendResult = (int32_t)result;
        g_dataTransfer.slaveFrameReady = 0U;
        g_dataTransfer.slaveResult = 0;
        g_dataTransfer.slaveOffset = 0U;
        g_dataTransfer.slaveDmaRxRemaining = 0U;
        g_dataTransfer.slaveDmaTxRemaining = 0U;
        g_dataTransfer.slaveDmaStarted = 0U;
        g_dataTransfer.slaveNeedsReset = 1U;
        if (result != 0)
        {
            /* Cursors are past this pending frame. Retry identical bytes/sequence. */
            DataTransferArmSpi2SlaveDma();
            return;
        }
    }
    /* Exactly 512 bytes per CS assertion, then a gap for service/rearm. A CS
     * sample cannot protect against an unpaced assertion during this code.
     */
    if ((DataTransferSpi2SlaveDmaStopped() == 0U) ||
        (DataTransferSpi2SlaveCsInactive() == 0U))
    {
        return;
    }
    if ((g_dataTransfer.transmitActive != 0U) &&
        (DataTransferBuildNextFrame(g_dataTransfer.txFrame) == 1))
    {
        g_dataTransfer.txFramePending = 1U;
        DataTransferArmSpi2SlaveDma();
        return;
    }
    if (g_dataTransfer.slaveNeedsReset != 0U)
    {
#if !defined(FPGA_PROTOCOL_HOST_TEST)
        DataTransferConfigSpi2Slave();
        DataTransferPrimeSpi2SlaveIdle();
#endif
        g_dataTransfer.slaveNeedsReset = 0U;
    }
}
static void DataTransferProcessSpi2Slave(void)
{
    int result;
    int busy;
    g_dataTransfer.slaveProcessCount++;
    result = DataTransferPollSpi2Slave();
    busy = ((g_dataTransfer.slaveFrameReady != 0U) &&
            ((result != 0) || (g_dataTransfer.slaveResult != 0))) ||
           (g_dataTransfer.slaveNeedsReset != 0U) ||
           ((g_dataTransfer.slaveFrameReady == 0U) &&
            (g_dataTransfer.transmitActive != 0U) &&
            ((g_dataTransfer.head != g_dataTransfer.tail) ||
             (g_dataTransfer.ramLength != 0U) || (g_dataTransfer.txRamLength != 0U)));
    if (busy) ResourceUsage_BeginBusy();
    DataTransferProcessSpi2SlaveWork(result);
    if (busy) ResourceUsage_EndBusy();
}
#else
#if !defined(FPGA_PROTOCOL_HOST_TEST)
static void DataTransferConfigSpi2Master(void)
{
    /* Match the generated SPI2 master settings without resetting SPI4/SPI5. */
    spiREG2->GCR1 &= 0xFEFFFFFFU;
    spiREG2->GCR0 = 0U;
    spiREG2->GCR0 = 1U;
    spiREG2->GCR1 = (spiREG2->GCR1 & 0xFFFFFFFCU) | 0x3U;
    spiREG2->INT0 = 0U;
    spiREG2->DELAY = 0U;
    /* TI phase 1, polarity 0: Mode 0, 80 MHz / 157, MSB first. */
    spiREG2->FMT0 = SPI2_FMT0_CONFIGVALUE;
    spiREG2->FMT1 = spiREG2->FMT0;
    spiREG2->FMT2 = spiREG2->FMT0;
    spiREG2->FMT3 = spiREG2->FMT0;
    spiREG2->DEF = SPI_CS_NONE;
    spiREG2->LVL = 0U;
    spiREG2->FLG |= 0xFFFFU;
    spiREG2->PC3 = (uint32_t)((uint32_t)1U << 0U) |
                  (uint32_t)((uint32_t)1U << 1U) |
                  (uint32_t)((uint32_t)0U << 8U) |
                  (uint32_t)((uint32_t)0U << 9U) |
                  (uint32_t)((uint32_t)0U << 10U) |
                  (uint32_t)((uint32_t)0U << 11U);
    spiREG2->PC1 = (uint32_t)((uint32_t)1U << 0U) |
                  (uint32_t)((uint32_t)1U << 1U) |
                  (uint32_t)((uint32_t)0U << 8U) |
                  (uint32_t)((uint32_t)1U << 9U) |
                  (uint32_t)((uint32_t)1U << 10U) |
                  (uint32_t)((uint32_t)0U << 11U);
    spiREG2->PC6 = 0U;
    spiREG2->PC8 = (uint32_t)((uint32_t)1U << 0U) |
                  (uint32_t)((uint32_t)1U << 1U) |
                  (uint32_t)((uint32_t)1U << 8U) |
                  (uint32_t)((uint32_t)1U << 9U) |
                  (uint32_t)((uint32_t)1U << 10U) |
                  (uint32_t)((uint32_t)1U << 11U);
    spiREG2->PC7 = 0U;
    spiREG2->PC0 = (uint32_t)((uint32_t)1U << 0U) |
                  (uint32_t)((uint32_t)1U << 1U) |
                  (uint32_t)((uint32_t)1U << 8U) |
                  (uint32_t)((uint32_t)1U << 9U) |
                  (uint32_t)((uint32_t)1U << 10U) |
                  (uint32_t)((uint32_t)1U << 11U);
    spiREG2->GCR1 = (spiREG2->GCR1 & 0xFEFFFFFFU) | 0x01000000U;
}

static int DataTransferWaitSpi2MasterRxReady(void)
{
    uint32_t guard = DATA_TRANSFER_SPI2_WAIT_LIMIT;
    uint32_t status;

    do
    {
        status = spiREG2->FLG;
        if ((status & 0x000000FFU) != 0U)
        {
            return -1;
        }
        if ((status & 0x00000100U) != 0U)
        {
            return 0;
        }
        guard--;
    } while (guard != 0U);
    return -2;
}
#endif

static int DataTransferSendSpi2MasterFrame(const uint8_t *frame)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    (void)memcpy(g_testSpi2.frame, frame, DATA_TRANSFER_FRAME_LEN);
    g_testSpi2.sendCount++;
    return g_testSpi2.sendResult;
#else
    uint32_t i;
    uint32_t chipSelectHold;
    volatile uint32_t received;
    int result = 0;

    for (i = 0U; i < DATA_TRANSFER_FRAME_LEN; i++)
    {
        if ((spiREG2->FLG & 0x000000FFU) != 0U)
        {
            result = -1;
            break;
        }
        chipSelectHold = (i < (DATA_TRANSFER_FRAME_LEN - 1U)) ? 0x10000000U : 0U;
        spiREG2->DAT1 = ((uint32_t)SPI_FMT_0 << 24U) |
                       ((uint32_t)SPI_CS_0 << 16U) |
                       chipSelectHold | frame[i];
        result = DataTransferWaitSpi2MasterRxReady();
        if (result != 0)
        {
            break;
        }
        received = spiREG2->BUF;
        (void)received;
    }
    if ((result == 0) && ((spiREG2->FLG & 0x000000FFU) != 0U))
    {
        result = -1;
    }
    if (result != 0)
    {
        /* Abort held CS without clocking an extra byte, then discard stale RX
         * and any partial TX word before the next complete-frame retry.
         */
        spiREG2->PC4 = 1U;
        spiREG2->PC0 &= ~1U;
        DataTransferConfigSpi2Master();
    }
    return result;
#endif
}
#endif /* DATA_TRANSFER_SPI2_SLAVE_TEST */

void DataTransfer_Init(void)
{
    if (DataTransferIsInitialized() != 0U)
    {
        return;
    }
    g_dataTransferInitialized = 0U;
    g_dataTransfer.runtimeMagic = 0U;
    g_dataTransfer.initialized = 0U;
    g_dataTransfer.flashAvailable = 0U;
    g_dataTransfer.storageBlocked = 0U;
    g_dataTransfer.flashLastError = 0U;
    g_dataTransfer.flashLastOffset = 0U;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (SpiFlash_Init() != 0)
    {
        DataTransferSetEmptyState();
        g_dataTransfer.flashAvailable = 0U;
    }
    else
    {
        DataTransferLoadMetadata();
        g_dataTransfer.flashAvailable = 1U;
    }
#else
    DataTransferSetEmptyState();
#endif
    g_dataTransfer.ramLength = 0U;
    g_dataTransfer.utcBaseSeconds = 0U;
    g_dataTransfer.utcSyncLocalUs = 0U;
    g_dataTransfer.utcBaseMilliseconds = 0U;
    g_dataTransfer.txFlashRead = 0U;
    g_dataTransfer.txFlashEnd = 0U;
    g_dataTransfer.txRamLength = 0U;
    g_dataTransfer.txRamRead = 0U;
    g_dataTransfer.txStartTail = 0U;
    g_dataTransfer.txStartHead = 0U;
    g_dataTransfer.txStartRamLength = 0U;
    g_dataTransfer.txStartCount = 0U;
    g_dataTransfer.txFramesBuilt = 0U;
    g_dataTransfer.txFramesSent = 0U;
    g_dataTransfer.txSendErrors = 0U;
    g_dataTransfer.lastBuildResult = 0;
    g_dataTransfer.lastSendResult = 0;
    g_dataTransfer.txPacketSeq = 0U;
    g_dataTransfer.lastFrameLength = 0U;
    g_dataTransfer.lastPacketSeq = 0U;
    g_dataTransfer.transmitActive = 0U;
    g_dataTransfer.txFramePending = 0U;
    g_dataTransfer.utcValid = 0U;
    g_dataTransfer.initialized = 1U;
    g_dataTransfer.runtimeMagic = DATA_TRANSFER_RUNTIME_MAGIC;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    g_dataTransfer.slaveProcessCount = 0U;
    g_dataTransfer.slaveRxReadyCount = 0U;
    g_dataTransfer.slavePc2ChangeCount = 0U;
    g_dataTransfer.slaveLastPc2 = 0U;
    g_dataTransfer.slaveLastFlg = 0U;
    g_dataTransfer.slaveLastPc0 = 0U;
    g_dataTransfer.slaveLastPc1 = 0U;
    g_dataTransfer.slaveLastGcr1 = 0U;
    g_dataTransfer.slaveDmaStatus = 0U;
    g_dataTransfer.slaveDmaPending = 0U;
    g_dataTransfer.slaveDmaHwEnable = 0U;
    g_dataTransfer.slaveDmaBtcFlag = 0U;
    g_dataTransfer.slaveDmaErrorEpoch = 0U;
    g_dataTransfer.slaveLastRxChecksum = 0U;
    g_dataTransfer.slaveDmaRxRemaining = 0U;
    g_dataTransfer.slaveDmaTxRemaining = 0U;
    g_dataTransfer.slaveLastTransferred = 0U;
    g_dataTransfer.slaveLastRxFirst = 0U;
    g_dataTransfer.slaveLastRxLast = 0U;
    g_dataTransfer.slaveDmaStarted = 0U;
    g_dataTransfer.slaveDmaError = 0U;
    g_dataTransfer.slaveFrameReady = 0U;
    g_dataTransfer.slaveOffset = 0U;
    g_dataTransfer.slaveResult = 0;
    g_dataTransfer.slaveNeedsReset = 1U;
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    /* Release reset for PC2 sampling; keep communication disabled and slave. */
    spiREG2->GCR0 = 1U;
    spiREG2->GCR1 &= 0xFEFFFFFCU;
#endif
    DataTransferStopSpi2SlaveDma();
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    /* Startup initializes DMA RAM but leaves the controller disabled. */
    dmaEnable();
#endif
    DataTransferProcessSpi2Slave();
#else
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    DataTransferConfigSpi2Master();
#endif
#endif
    /* Runtime logging must not append or trigger lazy init during setup. */
    g_dataTransferInitialized = 1U;
}

static void DataTransfer_ProcessWork(void)
{
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    uint32_t sentBefore;
    uint16_t packetSeq;

    DataTransferEnsureInitialized();
    sentBefore = g_dataTransfer.txFramesSent;
    packetSeq = g_dataTransfer.txPacketSeq;
    DataTransferProcessSpi2Slave();
    /* Rearm first; printing must not delay preparation of the next DMA frame. */
    if (g_dataTransfer.txFramesSent != sentBefore)
    {
        DataTransfer_LogPacketSent(packetSeq);
    }
#else
    int result;

    DataTransferEnsureInitialized();
    if (g_dataTransfer.transmitActive == 0U)
    {
        return;
    }
    if (g_dataTransfer.txFramePending == 0U)
    {
        if (DataTransferBuildNextFrame(g_dataTransfer.txFrame) != 1)
        {
            return;
        }
        g_dataTransfer.txFramePending = 1U;
    }
    result = DataTransferSendSpi2MasterFrame(g_dataTransfer.txFrame);
    g_dataTransfer.lastSendResult = (int32_t)result;
    if (result != 0)
    {
        /* The cursors point past this frame; keep it for an identical retry. */
        g_dataTransfer.txSendErrors++;
        return;
    }
    TxFrameLog_Capture(TX_FRAME_LOG_DT, g_dataTransfer.txFrame,
                       DATA_TRANSFER_FRAME_LEN, g_dataTransfer.lastPacketSeq);
    g_dataTransfer.txFramesSent++;
    g_dataTransfer.txPacketSeq++;
    g_dataTransfer.txFramePending = 0U;
    DataTransfer_LogPacketSent(g_dataTransfer.lastPacketSeq);
    if ((g_dataTransfer.txFlashRead == g_dataTransfer.txFlashEnd) &&
        (g_dataTransfer.txRamRead == g_dataTransfer.txRamLength))
    {
        if (DataTransferCommitTransmitCleanup() != 0)
        {
            g_dataTransfer.lastBuildResult = -1;
            return;
        }
        DataTransferClearTransmitWindow();
    }
#endif
}

void DataTransfer_Process(void)
{
    int busy = (
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
        0
#else
        g_dataTransfer.transmitActive != 0U &&
        (g_dataTransfer.txFramePending != 0U || g_dataTransfer.head != g_dataTransfer.tail ||
         g_dataTransfer.ramLength != 0U || g_dataTransfer.txRamLength != 0U)
#endif
    );
    if (DataTransferRequireRam() == 0U) return;
    if (busy) ResourceUsage_BeginBusy();
    DataTransfer_ProcessWork();
    if (busy) ResourceUsage_EndBusy();
}

static int DataTransferAppendRecord(uint8_t format, uint8_t type,
                                    const uint8_t *data, uint16_t length)
{
    uint8_t header[DATA_TRANSFER_RECORD_HEADER_LEN];
    uint32_t recordLength = (uint32_t)DATA_TRANSFER_RECORD_HEADER_LEN +
                            (uint32_t)length;
    uint32_t ramLimit;

    if ((data == 0) && (length != 0U))
    {
        return -1;
    }
    DataTransferEnsureInitialized();
    ramLimit = DataTransferRamLimit();
    if (DataTransferRequireRam() == 0U) return -1;
    if ((DataTransferQueueIsValid() == 0U) ||
        (g_dataTransfer.ramLength > ramLimit) || (g_dataTransfer.storageBlocked != 0U))
    {
        return -1;
    }
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    /* An exact fill would flush the RAM snapshot underneath TX cleanup. */
    if (((g_dataTransfer.flashAvailable == 0U) &&
         (recordLength > (ramLimit - g_dataTransfer.ramLength))) ||
        ((g_dataTransfer.flashAvailable != 0U) &&
         (DataTransferHasTransmitWindow() != 0U) &&
         (recordLength >= (ramLimit - g_dataTransfer.ramLength))))
    {
        return -1;
    }
#else
    if (recordLength >
        (ramLimit - g_dataTransfer.ramLength))
    {
        return -1;
    }
#endif
    DataTransferWriteBe32(&header[0], DataTransferNowSeconds());
    header[4] = format;
    header[5] = type;
    DataTransferWriteBe16(&header[6], length);
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    g_dataTransfer.appendRemaining = recordLength;
#endif
    if (DataTransferAppendRaw(header, sizeof(header)) != 0)
    {
        return DataTransferFinishAppend(-1);
    }
    if (length != 0U)
    {
        return DataTransferFinishAppend(DataTransferAppendRaw(data, length));
    }
    return DataTransferFinishAppend(0);
}

static int DataTransferAppendStructuredHeader(uint8_t type, uint16_t length)
{
    uint8_t header[DATA_TRANSFER_RECORD_HEADER_LEN];
    uint32_t recordLength = (uint32_t)DATA_TRANSFER_RECORD_HEADER_LEN +
                            (uint32_t)length;
    uint32_t ramLimit;

    DataTransferEnsureInitialized();
    ramLimit = DataTransferRamLimit();
    if (DataTransferRequireRam() == 0U) return -1;
    if ((DataTransferQueueIsValid() == 0U) ||
        (g_dataTransfer.ramLength > ramLimit) || (g_dataTransfer.storageBlocked != 0U))
    {
        return -1;
    }
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (((g_dataTransfer.flashAvailable == 0U) &&
         (recordLength > (ramLimit - g_dataTransfer.ramLength))) ||
        ((g_dataTransfer.flashAvailable != 0U) &&
         (DataTransferHasTransmitWindow() != 0U) &&
         (recordLength >= (ramLimit - g_dataTransfer.ramLength))))
    {
        return -1;
    }
#else
    if (recordLength >
        (ramLimit - g_dataTransfer.ramLength))
    {
        return -1;
    }
#endif
    DataTransferWriteBe32(&header[0], DataTransferNowSeconds());
    header[4] = DATA_TRANSFER_RECORD_FORMAT_BINARY;
    header[5] = type;
    DataTransferWriteBe16(&header[6], length);
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    g_dataTransfer.appendRemaining = recordLength;
#endif
    if (DataTransferAppendRaw(header, sizeof(header)) != 0) return DataTransferFinishAppend(-1);
    return 0;
}

int DataTransfer_AppendBytes(uint8_t type, const uint8_t *data, uint16_t length)
{
    int result;
    ResourceUsage_BeginBusy();
    result = DataTransferAppendRecord(DATA_TRANSFER_RECORD_FORMAT_BINARY, type, data, length);
    ResourceUsage_EndBusy();
    return result;
}

int DataTransfer_AppendAlphabetPattern64K(uint8_t type)
{
    uint8_t chunk[DATA_TRANSFER_ALPHABET_PATTERN_CHUNK];
    uint32_t offset;
    uint32_t i;

    for (offset = 0U; offset < DATA_TRANSFER_ALPHABET_PATTERN_TOTAL;
         offset += DATA_TRANSFER_ALPHABET_PATTERN_CHUNK)
    {
        for (i = 0U; i < DATA_TRANSFER_ALPHABET_PATTERN_CHUNK; i++)
        {
            chunk[i] = (uint8_t)('A' + ((offset + i) % 26U));
        }
        if (DataTransfer_AppendBytes(type, chunk,
                                     DATA_TRANSFER_ALPHABET_PATTERN_CHUNK) != 0)
        {
            return -1;
        }
    }
    return 0;
}

int DataTransfer_ClearPending(void)
{
    DataTransferEnsureInitialized();
    DataTransfer_StopTransmit();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    if ((DataTransferSpi2SlaveDmaStopped() == 0U) ||
        (DataTransferSpi2SlaveCsInactive() == 0U))
    {
        return -1; /* Queue remains intact; retry after quiescence. */
    }
#endif
    g_dataTransfer.ramLength = 0U;
    g_dataTransfer.txFlashRead = 0U;
    g_dataTransfer.txFlashEnd = 0U;
    g_dataTransfer.txRamLength = 0U;
    g_dataTransfer.txRamRead = 0U;
    g_dataTransfer.transmitActive = 0U;
    DataTransferSetEmptyPending();
    DataTransferClearTransmitWindow();
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    if (g_dataTransfer.flashAvailable != 0U)
    {
        /* Explicit abandonment also cleans a partly erased/written journal.
         * Otherwise an apparently blank first page could hide stale pages. */
        if (SpiFlash_EraseSector(DATA_TRANSFER_FLASH_METADATA_START) != 0)
        {
            g_dataTransfer.storageBlocked = 1U;
            g_dataTransfer.flashLastError = 6U;
            return -1;
        }
        g_dataTransfer.metadataNext = DATA_TRANSFER_FLASH_METADATA_START;
        g_dataTransfer.metadataSequence = 0U;
        if (DataTransferSaveMetadata() != 0)
        {
            return -1;
        }
    }
#endif
    g_dataTransfer.storageBlocked = 0U;
    g_dataTransfer.flashLastError = 0U;
    g_dataTransfer.flashLastOffset = 0U;
    return 0;
}

int DataTransfer_AppendString(uint8_t type, const char *data, uint16_t length)
{
    return DataTransferAppendRecord(DATA_TRANSFER_RECORD_FORMAT_STRING, type,
                                    (const uint8_t *)data, length);
}

int DataTransfer_AppendRuntimeLog(const char *text, uint16_t length)
{
    if ((text == 0) || (length == 0U) ||
        (DataTransferIsInitialized() == 0U))
    {
        return -1;
    }
    return DataTransferAppendRecord(DATA_TRANSFER_RECORD_FORMAT_STRING,
                                    DATA_TRANSFER_TYPE_RUNTIME_LOG_STATUS,
                                    (const uint8_t *)text, length);
}

int DataTransfer_AppendFirstUserInfo(const DataTransferFirstUserInfo *info)
{
    uint8_t payload[DATA_TRANSFER_FIRST_USER_PAYLOAD_LEN];
    uint32_t i;

    if (info == 0)
    {
        return -1;
    }
    (void)memset(payload, 0, sizeof(payload));
    payload[0] = DATA_TRANSFER_PAYLOAD_VERSION;
    payload[1] = info->rateMode;
    DataTransferWriteBe16(&payload[2], (uint16_t)info->rssi);
    payload[4] = info->snr;
    DataTransferWriteBe16(&payload[6], info->dataLen);
    DataTransferWriteBe32(&payload[8], info->frameNo);
    DataTransferWriteBe32(&payload[12], info->userId);
    DataTransferWriteBe32(&payload[16], (uint32_t)info->freqOffset);
    DataTransferWriteBe32(&payload[20], info->frequencyHz);
    DataTransferWriteBe64(&payload[24], info->pilotPower);
    for (i = 0U; i < DATA_TRANSFER_AH_VALUE_COUNT; i++)
    {
        DataTransferWriteBe32(&payload[32U + (i * 4U)], info->ahData[i]);
    }
    return DataTransferAppendRecord(DATA_TRANSFER_RECORD_FORMAT_BINARY,
                                    DATA_TRANSFER_TYPE_FIRST_USER_INFO,
                                    payload, sizeof(payload));
}

int DataTransfer_AppendCaptureRawData(const DataTransferCaptureChunk *chunk)
{
    uint8_t header[DATA_TRANSFER_CAPTURE_HEADER_LEN];
    uint32_t payloadLength;

    if ((chunk == 0) || (chunk->antenna >= 8U) ||
        ((chunk->data == 0) && (chunk->length != 0U)) ||
        (chunk->offset > chunk->bytesPerAntenna) ||
        ((uint32_t)chunk->length >
         (chunk->bytesPerAntenna - chunk->offset)))
    {
        return -1;
    }
    payloadLength = DATA_TRANSFER_CAPTURE_HEADER_LEN + chunk->length;
    if (payloadLength > 0xFFFFU)
    {
        return -1;
    }
    (void)memset(header, 0, sizeof(header));
    header[0] = DATA_TRANSFER_PAYLOAD_VERSION;
    header[1] = chunk->rateMode;
    header[2] = chunk->antenna;
    header[3] = 1U;
    DataTransferWriteBe32(&header[4], chunk->generation);
    DataTransferWriteBe32(&header[8], chunk->bytesPerAntenna);
    DataTransferWriteBe32(&header[12], chunk->offset);
    DataTransferWriteBe16(&header[16], chunk->length);
    if (DataTransferAppendStructuredHeader(
            DATA_TRANSFER_TYPE_CAPTURE_RAW_DATA,
            (uint16_t)payloadLength) != 0)
    {
        return -1;
    }
    if (DataTransferAppendRaw(header, sizeof(header)) != 0)
    {
        return DataTransferFinishAppend(-1);
    }
    return DataTransferFinishAppend((chunk->length == 0U) ? 0 : DataTransferAppendRaw(chunk->data, chunk->length));
}

int DataTransfer_AppendSweepBackgroundNoise(const DataTransferSweepChunk *chunk)
{
    uint8_t header[DATA_TRANSFER_SWEEP_HEADER_LEN];
    uint8_t point[DATA_TRANSFER_SWEEP_POINT_LEN];
    uint32_t payloadLength;
    uint32_t pointIndex;
    uint32_t antenna;

    if ((chunk == 0) ||
        ((chunk->points == 0) && (chunk->pointCount != 0U)) ||
        (chunk->startIndex > chunk->totalPoints) ||
        ((uint32_t)chunk->pointCount >
         (chunk->totalPoints - chunk->startIndex)))
    {
        return -1;
    }
    payloadLength = DATA_TRANSFER_SWEEP_HEADER_LEN +
                    ((uint32_t)chunk->pointCount *
                     DATA_TRANSFER_SWEEP_POINT_LEN);
    if (payloadLength > 0xFFFFU)
    {
        return -1;
    }
    (void)memset(header, 0, sizeof(header));
    header[0] = DATA_TRANSFER_PAYLOAD_VERSION;
    header[1] = chunk->sweepMode;
    header[2] = chunk->rateMode;
    header[3] = DATA_TRANSFER_SWEEP_ANTENNA_COUNT;
    DataTransferWriteBe32(&header[4], chunk->generation);
    DataTransferWriteBe32(&header[8], chunk->startFrequencyHz);
    DataTransferWriteBe32(&header[12], chunk->endFrequencyHz);
    DataTransferWriteBe32(&header[16], chunk->stepFrequencyHz);
    DataTransferWriteBe32(&header[20], chunk->totalPoints);
    DataTransferWriteBe32(&header[24], chunk->startIndex);
    DataTransferWriteBe16(&header[28], chunk->pointCount);
    if (DataTransferAppendStructuredHeader(
            DATA_TRANSFER_TYPE_SWEEP_BACKGROUND_NOISE,
            (uint16_t)payloadLength) != 0)
    {
        return -1;
    }
    if (DataTransferAppendRaw(header, sizeof(header)) != 0)
    {
        return DataTransferFinishAppend(-1);
    }
    for (pointIndex = 0U; pointIndex < chunk->pointCount; pointIndex++)
    {
        DataTransferWriteBe32(&point[0],
                              chunk->points[pointIndex].frequencyHz);
        for (antenna = 0U; antenna < DATA_TRANSFER_SWEEP_ANTENNA_COUNT;
             antenna++)
        {
            DataTransferWriteFloatBe32(
                &point[4U + (antenna * 4U)],
                chunk->points[pointIndex].noiseDbmHz[antenna]);
        }
        if (DataTransferAppendRaw(point, sizeof(point)) != 0)
        {
            return DataTransferFinishAppend(-1);
        }
    }
    return DataTransferFinishAppend(0);
}

int DataTransfer_StartTransmit(void)
{
    DataTransferEnsureInitialized();
    if (DataTransferRequireRam() == 0U) return -1;
    if ((DataTransferQueueIsValid() == 0U) || (g_dataTransfer.storageBlocked != 0U))
    {
        return -1;
    }
    if (g_dataTransfer.transmitActive != 0U)
    {
        return 0;
    }
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransferStopSpi2SlaveDma();
    if (DataTransferSpi2SlaveDmaStopped() == 0U)
    {
        return -1; /* Previous stop still draining; leave buffers intact. */
    }
    g_dataTransfer.slaveFrameReady = 0U;
    g_dataTransfer.slaveResult = 0;
    g_dataTransfer.slaveNeedsReset = 1U;
#endif
    DataTransferLoadTransmitWindow(1U);
    g_dataTransfer.transmitActive = 1U;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransferProcessSpi2Slave();
#endif
    return 0;
}

uint8_t DataTransfer_CanTestSram(void)
{
    /* Startup must not initialize/probe Flash merely to test SRAM. */
    if (g_dataTransferInitialized == 0U) return 1U;
    if ((g_dataTransfer.transmitActive != 0U) || (g_dataTransfer.ramLength != 0U) ||
        (g_dataTransfer.txRamLength != 0U) || (g_dataTransfer.txFramePending != 0U)) return 0U;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    if ((DataTransferSpi2SlaveDmaStopped() == 0U) ||
        (DataTransferSpi2SlaveCsInactive() == 0U)) return 0U;
#endif
    return 1U;
}

void DataTransfer_StopTransmit(void)
{
    DataTransferEnsureInitialized();
    g_dataTransfer.transmitActive = 0U;
    g_dataTransfer.txFramePending = 0U;
    DataTransferClearTransmitWindow();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    DataTransferStopSpi2SlaveDma();
    g_dataTransfer.slaveFrameReady = 0U;
    g_dataTransfer.slaveResult = 0;
    g_dataTransfer.slaveNeedsReset = 1U;
    g_dataTransfer.slaveOffset = 0U;
    g_dataTransfer.slaveDmaRxRemaining = 0U;
    g_dataTransfer.slaveDmaTxRemaining = 0U;
    g_dataTransfer.slaveDmaStarted = 0U;
    DataTransferProcessSpi2Slave();
#endif
}

void DataTransfer_SetUtcTime(uint32_t utcSeconds, uint16_t milliseconds)
{
    if (milliseconds > 999U) return;
    DataTransferEnsureInitialized();
    g_dataTransfer.utcBaseSeconds = utcSeconds;
    g_dataTransfer.utcBaseMilliseconds = milliseconds;
    g_dataTransfer.utcSyncLocalUs = DataTransferLocalTimeUs();
    g_dataTransfer.utcValid = 1U;
}

void DataTransfer_SetUtcSeconds(uint32_t utcSeconds)
{
    DataTransfer_SetUtcTime(utcSeconds, 0U);
}

uint32_t DataTransfer_GetPendingLength(void)
{
    DataTransferEnsureInitialized();
    if (DataTransferQueueIsValid() == 0U)
    {
        return 0U;
    }
    return DataTransferPersistedLength() + g_dataTransfer.ramLength;
}

uint32_t DataTransfer_ReadPending(uint32_t offset, uint8_t *data, uint32_t length)
{
    uint32_t total;
    uint32_t flashLen;
    uint32_t copied = 0U;
    uint32_t chunk;
    if ((data == 0) || (length == 0U))
    {
        return 0U;
    }
    DataTransferEnsureInitialized();
    total = DataTransfer_GetPendingLength();
    if (DataTransferRequireRam() == 0U) return 0U;
    if (offset >= total)
    {
        return 0U;
    }
    if (length > (total - offset))
    {
        length = total - offset;
    }

    flashLen = 0U;
#if DATA_TRANSFER_SPI_FLASH_ENABLED
    flashLen = DataTransferPersistedLength();
    if (offset < flashLen)
    {
        uint32_t physical = offset;
        uint32_t i;
        const DataTransferFlashLayout *layout = &g_dataTransfer.flashLayout;
        for (i = 0U; i < layout->gapCount && physical >= layout->gap[i].start; ++i) {
            physical += layout->gap[i].end - layout->gap[i].start;
        }
        while (copied < length) {
            uint32_t address;
            chunk = DataTransferFlashRun(&physical, DataTransferFlashSpan());
            if (chunk == 0U) break;
            if (chunk > length - copied) chunk = length - copied;
            address = DataTransferFlashAddress(g_dataTransfer.tail, physical);
            if (SpiFlash_Read(address, &data[copied], chunk) != 0)
            {
                return copied;
            }
            copied += chunk;
            physical += chunk;
        }
    }
#endif

    if (copied < length)
    {
        uint32_t ramOffset = offset + copied - flashLen;
        chunk = length - copied;
        if (chunk > (g_dataTransfer.ramLength - ramOffset))
        {
            chunk = g_dataTransfer.ramLength - ramOffset;
        }
        DataTransferRamRead(&data[copied], g_dataTransferRam, ramOffset, chunk);
        copied += chunk;
    }
    return copied;
}

int DataTransfer_GetFlashUsage(uint32_t *used, uint32_t *capacity)
{
    if ((used == 0) || (capacity == 0)) return -1;
    *used = 0U;
    /* head == tail means empty, so one logical block must stay unoccupied. */
    *capacity = DATA_TRANSFER_FLASH_TOTAL_SIZE - DATA_TRANSFER_FLASH_DATA_START -
                DATA_TRANSFER_FLASH_SECTOR_SIZE;
    if ((DataTransferIsInitialized() == 0U) ||
        (g_dataTransfer.flashAvailable == 0U) ||
        (g_dataTransfer.storageBlocked != 0U) || (DataTransferQueueIsValid() == 0U))
        return -1;
    *used = DataTransferFlashSpan();
    return (*used <= *capacity) ? 0 : -1;
}

void DataTransfer_GetSnapshot(DataTransferSnapshot *snapshot)
{
    if (snapshot == 0)
    {
        return;
    }
    snapshot->head = g_dataTransfer.head;
    snapshot->tail = g_dataTransfer.tail;
    snapshot->ramLength = g_dataTransfer.ramLength;
    snapshot->metadataSequence = g_dataTransfer.metadataSequence;
    snapshot->txStartCount = g_dataTransfer.txStartCount;
    snapshot->txFramesBuilt = g_dataTransfer.txFramesBuilt;
    snapshot->txFramesSent = g_dataTransfer.txFramesSent;
    snapshot->txSendErrors = g_dataTransfer.txSendErrors;
    snapshot->flashLastError = g_dataTransfer.flashLastError;
    snapshot->flashLastOffset = g_dataTransfer.flashLastOffset;
    snapshot->lastBuildResult = g_dataTransfer.lastBuildResult;
    snapshot->lastSendResult = g_dataTransfer.lastSendResult;
    snapshot->lastFrameLength = g_dataTransfer.lastFrameLength;
    snapshot->lastPacketSeq = g_dataTransfer.lastPacketSeq;
    snapshot->transmitActive = g_dataTransfer.transmitActive;
    snapshot->txFramePending = g_dataTransfer.txFramePending;
    snapshot->ramAvailable = DataTransferRamAvailable();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    snapshot->spi2SlaveProcessCount = g_dataTransfer.slaveProcessCount;
    snapshot->spi2SlaveRxReadyCount = g_dataTransfer.slaveRxReadyCount;
    snapshot->spi2SlavePc2ChangeCount = g_dataTransfer.slavePc2ChangeCount;
    snapshot->spi2SlaveFlg = g_dataTransfer.slaveLastFlg;
    snapshot->spi2SlavePc0 = g_dataTransfer.slaveLastPc0;
    snapshot->spi2SlavePc1 = g_dataTransfer.slaveLastPc1;
    snapshot->spi2SlavePc2 = g_dataTransfer.slaveLastPc2;
    snapshot->spi2SlaveGcr1 = g_dataTransfer.slaveLastGcr1;
    snapshot->spi2DmaStatus = g_dataTransfer.slaveDmaStatus;
    snapshot->spi2DmaPending = g_dataTransfer.slaveDmaPending;
    snapshot->spi2DmaHwEnable = g_dataTransfer.slaveDmaHwEnable;
    snapshot->spi2DmaBtcFlag = g_dataTransfer.slaveDmaBtcFlag;
    snapshot->spi2DmaLastRxChecksum = g_dataTransfer.slaveLastRxChecksum;
    snapshot->spi2DmaRxRemaining = g_dataTransfer.slaveDmaRxRemaining;
    snapshot->spi2DmaTxRemaining = g_dataTransfer.slaveDmaTxRemaining;
    snapshot->spi2DmaLastRxFirst = g_dataTransfer.slaveLastRxFirst;
    snapshot->spi2DmaLastRxLast = g_dataTransfer.slaveLastRxLast;
    snapshot->spi2DmaStarted = g_dataTransfer.slaveDmaStarted;
    snapshot->spi2SlaveOffset = g_dataTransfer.slaveOffset;
    snapshot->spi2SlaveReady = g_dataTransfer.slaveFrameReady;
#endif
}

#if defined(FPGA_PROTOCOL_HOST_TEST)
void DataTransfer_TestResetRuntimeOnly(void)
{
    uint64_t timestamp = g_testTimeUs;

    (void)memset(&g_dataTransfer, 0, sizeof(g_dataTransfer));
    (void)memset(&g_testSpi2, 0, sizeof(g_testSpi2));
    g_dataTransferInitialized = 0U;
    g_testTimeUs = timestamp;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    g_dataTransferDmaErrorEpoch = 0U;
#endif
}

void DataTransfer_TestReset(void)
{
    g_testSramAvailable = 1U;
    (void)memset(&g_dataTransfer, 0, sizeof(g_dataTransfer));
    (void)memset(&g_testSpi2, 0, sizeof(g_testSpi2));
    g_dataTransferInitialized = 0U;
    g_testTimeUs = 0U;
    SpiFlash_TestEraseAll();
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    g_dataTransferDmaErrorEpoch = 0U;
#endif
}

void DataTransfer_TestWarmReset(void)
{
    /* Model C-runtime/peripheral reset; only SPI flash retains queue data. */
    (void)memset(&g_dataTransfer, 0, sizeof(g_dataTransfer));
    g_dataTransferInitialized = 0U;
    g_testTimeUs = 0U;
    (void)memset(&g_testSpi2, 0, sizeof(g_testSpi2));
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    g_dataTransferDmaErrorEpoch = 0U;
#endif
}

void DataTransfer_TestSetTimestamp(uint32_t timestamp)
{
    g_testTimeUs = (uint64_t)timestamp * 1000000ULL;
}

void DataTransfer_TestSetTimeUs(uint64_t timeUs)
{
    g_testTimeUs = timeUs;
}

void DataTransfer_TestSetSramAvailable(uint8_t available)
{
    g_testSramAvailable = available;
}

uint32_t DataTransfer_TestCopyRamBuffer(uint8_t *dest, uint32_t capacity)
{
    uint32_t copyLen = g_dataTransfer.ramLength;
    if (DataTransferRamAvailable() == 0U) return 0U;

    if ((dest != 0) && (capacity != 0U))
    {
        if (copyLen > capacity)
        {
            copyLen = capacity;
        }
        DataTransferRamRead(dest, g_dataTransferRam, 0U, copyLen);
    }
    return g_dataTransfer.ramLength;
}

void DataTransfer_TestReadFlash(uint32_t address, uint8_t *dest, uint32_t length)
{
    (void)SpiFlash_Read(address, dest, length);
}

#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
int DataTransfer_TestCopyArmedFrame(uint8_t *frame)
{
    if ((frame == 0) || (g_dataTransfer.slaveFrameReady == 0U))
    {
        return 0;
    }
    (void)memcpy(frame, g_dataTransfer.txFrame, DATA_TRANSFER_FRAME_LEN);
    return 1;
}

void DataTransfer_TestSetSpi2Status(uint16_t received, uint32_t btcFlags,
                                   uint8_t error, uint8_t busy, uint8_t csActive)
{
    g_testSpi2.received = (received > DATA_TRANSFER_FRAME_LEN)
        ? DATA_TRANSFER_FRAME_LEN : received;
    g_testSpi2.btcFlags = btcFlags;
    g_testSpi2.error = error;
    g_testSpi2.busy = busy;
    g_testSpi2.csActive = csActive;
}

void DataTransfer_TestSetEsmGroup1Status(uint32_t status)
{
    g_testSpi2.esmGroup1Status = status;
}

uint32_t DataTransfer_TestGetEsmGroup1Status(void)
{
    return g_testSpi2.esmGroup1Status;
}
#else
int DataTransfer_TestCopyLastFrame(uint8_t *frame)
{
    if ((frame == 0) || (g_testSpi2.sendCount == 0U))
    {
        return 0;
    }
    (void)memcpy(frame, g_testSpi2.frame, DATA_TRANSFER_FRAME_LEN);
    return 1;
}

void DataTransfer_TestSetSendResult(int result)
{
    g_testSpi2.sendResult = result;
}

uint32_t DataTransfer_TestGetSendCount(void)
{
    return g_testSpi2.sendCount;
}
#endif
#endif
