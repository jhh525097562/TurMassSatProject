#ifndef DATA_TRANSFER_H
#define DATA_TRANSFER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#ifndef DATA_TRANSFER_SPI_FLASH_ENABLED
#if defined(FPGA_PROTOCOL_HOST_TEST) || defined(PLATFORM_TMS570)
#define DATA_TRANSFER_SPI_FLASH_ENABLED 1U
#else
#define DATA_TRANSFER_SPI_FLASH_ENABLED 0U
#endif
#endif

/* Two x16 external SRAM buffers; queue state and SPI2 frames stay internal. */
#ifndef DATA_TRANSFER_RAM_CAPACITY
#define DATA_TRANSFER_RAM_CAPACITY (128UL * 1024UL)
#endif

/* Durable pointer granularity; keep old 8 KiB metadata readable. */
#ifndef DATA_TRANSFER_FLASH_SECTOR_SIZE
#define DATA_TRANSFER_FLASH_SECTOR_SIZE (8UL * 1024UL)
#endif

/* Start writing Flash only after a whole staging batch has accumulated. */
#ifndef DATA_TRANSFER_FLASH_COMMIT_SIZE
#define DATA_TRANSFER_FLASH_COMMIT_SIZE DATA_TRANSFER_RAM_CAPACITY
#endif

/* Preserve the original metadata log extent when reducing the data block. */
#define DATA_TRANSFER_FLASH_METADATA_SIZE (64UL * 1024UL)

#ifndef DATA_TRANSFER_FLASH_ERASE_SIZE
/* Logical erase extent; SPI driver adapts to physical 64/256 KiB sectors. */
#define DATA_TRANSFER_FLASH_ERASE_SIZE (256UL * 1024UL)
#endif

#ifndef DATA_TRANSFER_FLASH_PAGE_SIZE
#define DATA_TRANSFER_FLASH_PAGE_SIZE 256UL
#endif

#ifndef DATA_TRANSFER_FLASH_TOTAL_SIZE
#if defined(FPGA_PROTOCOL_HOST_TEST)
#define DATA_TRANSFER_FLASH_TOTAL_SIZE (4UL * DATA_TRANSFER_FLASH_ERASE_SIZE)
#else
#define DATA_TRANSFER_FLASH_TOTAL_SIZE (64UL * 1024UL * 1024UL)
#endif
#endif

#if (DATA_TRANSFER_FLASH_SECTOR_SIZE == 0) || \
    ((DATA_TRANSFER_RAM_CAPACITY % 2) != 0) || \
    (DATA_TRANSFER_FLASH_COMMIT_SIZE == 0) || \
    (DATA_TRANSFER_FLASH_COMMIT_SIZE > DATA_TRANSFER_RAM_CAPACITY) || \
    ((DATA_TRANSFER_FLASH_COMMIT_SIZE % DATA_TRANSFER_FLASH_SECTOR_SIZE) != 0) || \
    ((DATA_TRANSFER_FLASH_SECTOR_SIZE % DATA_TRANSFER_FLASH_PAGE_SIZE) != 0) || \
    ((DATA_TRANSFER_FLASH_ERASE_SIZE % DATA_TRANSFER_FLASH_SECTOR_SIZE) != 0)
#error Invalid data-transfer staging/flash block sizes
#endif

#define DATA_TRANSFER_FLASH_METADATA_START 0UL
#define DATA_TRANSFER_FLASH_DATA_START DATA_TRANSFER_FLASH_ERASE_SIZE

#define DATA_TRANSFER_FRAME_SYNC 0x1ACFFC1DUL
#define DATA_TRANSFER_FRAME_LEN 512U
#define DATA_TRANSFER_FRAME_DATA_LEN 502U
#define DATA_TRANSFER_RECORD_FORMAT_STRING 0x01U
#define DATA_TRANSFER_RECORD_FORMAT_BINARY 0x02U
#define DATA_TRANSFER_AH_VALUE_COUNT 16U
#define DATA_TRANSFER_SWEEP_ANTENNA_COUNT 8U

/* Independent of FPGA_PROTOCOL_SELF_TEST, which disables TK8710 radio execution. */
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
#define DATA_TRANSFER_ROOT_IO "ROOT_IO spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200\r\n"
#else
#define DATA_TRANSFER_ROOT_IO "ROOT_IO spi1=SLAVE spi2=MASTER uart=LIN_UART baud=115200\r\n"
#endif

    typedef enum
    {
        DATA_TRANSFER_TYPE_RUNTIME_LOG_STATUS = 0x01U,
        DATA_TRANSFER_TYPE_FIRST_USER_INFO = 0x02U,
        DATA_TRANSFER_TYPE_CAPTURE_RAW_DATA = 0x03U,
        DATA_TRANSFER_TYPE_SWEEP_BACKGROUND_NOISE = 0x04U
    } DataTransferRecordType;

    typedef struct
    {
        uint8_t rateMode;
        int16_t rssi;
        uint8_t snr;
        uint16_t dataLen;
        uint32_t frameNo;
        uint32_t userId;
        int32_t freqOffset;
        uint32_t frequencyHz;
        uint64_t pilotPower;
        uint32_t ahData[DATA_TRANSFER_AH_VALUE_COUNT];
    } DataTransferFirstUserInfo;

    typedef struct
    {
        uint8_t rateMode;
        uint8_t antenna;
        uint32_t generation;
        uint32_t bytesPerAntenna;
        uint32_t offset;
        const uint8_t *data;
        uint16_t length;
    } DataTransferCaptureChunk;

    typedef struct
    {
        uint32_t frequencyHz;
        float noiseDbmHz[DATA_TRANSFER_SWEEP_ANTENNA_COUNT];
    } DataTransferSweepPoint;

    typedef struct
    {
        uint8_t sweepMode;
        uint8_t rateMode;
        uint32_t generation;
        uint32_t startFrequencyHz;
        uint32_t endFrequencyHz;
        uint32_t stepFrequencyHz;
        uint32_t totalPoints;
        uint32_t startIndex;
        const DataTransferSweepPoint *points;
        uint16_t pointCount;
    } DataTransferSweepChunk;

    typedef struct
    {
        uint32_t head;
        uint32_t tail;
        uint32_t ramLength;
        uint32_t metadataSequence;
        uint32_t txStartCount;
        uint32_t txFramesBuilt;
        uint32_t txFramesSent;
        uint32_t txSendErrors;
        /* 0=none, 1=unavailable, 2=erase, 3=program, 4=read,
         * 5=data verify, 6=metadata save, 7=nonblank target, 8=invalid state,
         * 9=external SRAM unavailable.
         * 6/7/8 require ClearPending after the underlying fault is resolved. */
        uint32_t flashLastError;
        uint32_t flashLastOffset;
        int32_t lastBuildResult;
        int32_t lastSendResult;
        uint16_t lastFrameLength;
        uint16_t lastPacketSeq;
        uint8_t transmitActive; /* ON latch; may be 1 with pending length 0. */
        uint8_t txFramePending;
        uint8_t ramAvailable;
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
        uint32_t spi2SlaveProcessCount;
        uint32_t spi2SlaveRxReadyCount;
        uint32_t spi2SlavePc2ChangeCount;
        uint32_t spi2SlaveFlg;
        uint32_t spi2SlavePc0;
        uint32_t spi2SlavePc1;
        uint32_t spi2SlavePc2;
        uint32_t spi2SlaveGcr1;
        uint32_t spi2DmaStatus;
        uint32_t spi2DmaPending;
        uint32_t spi2DmaHwEnable;
        uint32_t spi2DmaBtcFlag;
        uint32_t spi2DmaLastRxChecksum;
        uint16_t spi2DmaRxRemaining;
        uint16_t spi2DmaTxRemaining;
        uint8_t spi2DmaLastRxFirst;
        uint8_t spi2DmaLastRxLast;
        uint8_t spi2DmaStarted;
        uint16_t spi2SlaveOffset;
        uint8_t spi2SlaveReady;
#endif
    } DataTransferSnapshot;

    void DataTransfer_Init(void);
    /* Read-only, no lazy init. Full SRAM self-test is safe only with TX off,
     * no RAM data/snapshot, and no active SPI2 DMA. Persisted Flash may remain. */
    uint8_t DataTransfer_CanTestSram(void);
    /* Foreground only: attempts at most one 512-byte SPI2 master frame per call.
     * RX polling is bounded; errors release CS and retain the frame for retry.
     * DATA_TRANSFER_SPI2_SLAVE_TEST instead services the asynchronous DMA slave.
     */
    void DataTransfer_Process(void);
    /* Foreground callback after one complete successful SPI2 frame. The seq is
     * the on-wire B6..B7 value; do not append this log to the data queue. */
    void DataTransfer_LogPacketSent(uint16_t packetSeq);
    int DataTransfer_AppendBytes(uint8_t type, const uint8_t *data, uint16_t length);
    int DataTransfer_AppendAlphabetPattern64K(uint8_t type);
    /* Stops TX, discards pending data and rebuilds the flash metadata journal.
     * Clears a power-loss write block only after saving the empty state.
     * Returns -1 if metadata erase/program/readback fails.
     * Slave test also returns -1 without clearing while DMA or CS is active.
     */
    int DataTransfer_ClearPending(void);
    int DataTransfer_AppendString(uint8_t type, const char *data, uint16_t length);
    int DataTransfer_AppendRuntimeLog(const char *text, uint16_t length);
    int DataTransfer_AppendFirstUserInfo(const DataTransferFirstUserInfo *info);
    int DataTransfer_AppendCaptureRawData(const DataTransferCaptureChunk *chunk);
    int DataTransfer_AppendSweepBackgroundNoise(const DataTransferSweepChunk *chunk);
    /* Enables TX until Stop (or explicit ClearPending/reinitialization).
     * Empty queues stay enabled without sending frames; later records send
     * automatically. Packet sequence continues across idle periods.
     * Repeated Start is idempotent. Transport errors retry the same bytes/seq.
     * Uncertain storage metadata blocks progress until explicit ClearPending;
     * it does not silently clear the enable latch.
     * A new session after Stop begins at sequence zero and replays any window
     * that was not completely sent. Queue/storage APIs are foreground only.
     * Slave test: mode 0, exactly 512 bytes per CS assertion, then a CS-inactive
     * gap for service/rearm (also after idle/abort). No unpaced back-to-back
     * clocks. Start returns -1 if a previous DMA stop is still draining.
     */
    int DataTransfer_StartTransmit(void);
    /* Discards the retry frame/window without consuming pending data.
     * Slave reset is deferred to Process until DMA stops and CS is inactive.
     */
    void DataTransfer_StopTransmit(void);
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    /* ISR-safe; latch only ESM group 1 channels 5/13, even after SR1 is cleared. */
    void DataTransfer_NotifyDmaEsmError(uint32_t channel);
#endif
    /* Record time remains UTC seconds from 2009-01-01. */
    void DataTransfer_SetUtcTime(uint32_t utcSeconds, uint16_t milliseconds);
    void DataTransfer_SetUtcSeconds(uint32_t utcSeconds);
    uint32_t DataTransfer_GetPendingLength(void);
    /* Read-only: no Flash I/O or lazy initialization. Invalid/unavailable = -1. */
    int DataTransfer_GetFlashUsage(uint32_t *used, uint32_t *capacity);
    uint32_t DataTransfer_ReadPending(uint32_t offset, uint8_t *data, uint32_t length);
    void DataTransfer_GetSnapshot(DataTransferSnapshot *snapshot);

#if defined(FPGA_PROTOCOL_HOST_TEST)
    void DataTransfer_TestReset(void);
    void DataTransfer_TestResetRuntimeOnly(void);
    void DataTransfer_TestWarmReset(void);
    void DataTransfer_TestSetTimestamp(uint32_t timestamp);
    void DataTransfer_TestSetTimeUs(uint64_t timeUs);
    void DataTransfer_TestSetSramAvailable(uint8_t available);
    uint32_t DataTransfer_TestCopyRamBuffer(uint8_t *dest, uint32_t capacity);
    void DataTransfer_TestReadFlash(uint32_t address, uint8_t *dest, uint32_t length);
#if defined(DATA_TRANSFER_SPI2_SLAVE_TEST)
    int DataTransfer_TestCopyArmedFrame(uint8_t *frame);
    /* Status inputs only. Process runs the real lifecycle. BTC bits: RX=2, TX=3. */
    void DataTransfer_TestSetSpi2Status(uint16_t received, uint32_t btcFlags,
                                       uint8_t error, uint8_t busy, uint8_t csActive);
    void DataTransfer_TestSetEsmGroup1Status(uint32_t status);
    uint32_t DataTransfer_TestGetEsmGroup1Status(void);
#else
    /* Mock only the synchronous hardware sender. Copy captures its last
     * attempted frame, including failures; count detects a new send attempt.
     * Result persists until changed: 0 success, -1 SPI error, -2 RX timeout.
     */
    int DataTransfer_TestCopyLastFrame(uint8_t *frame);
    void DataTransfer_TestSetSendResult(int result);
    uint32_t DataTransfer_TestGetSendCount(void);
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* DATA_TRANSFER_H */
