#include "fpga_param_store.h"

#include <string.h>

#if !defined(FPGA_PROTOCOL_HOST_TEST)
#include "reg_flash.h"
#include "system.h"
#include "F021.h"
#endif

#define FPGA_PARAM_MAGIC                 0x46504750UL
#define FPGA_CALIB_MAGIC                 0x43414C42UL
#define FPGA_RESET_COUNT_MAGIC           0x52534554UL
#define FPGA_STORE_VERSION               3U
#define FPGA_STORE_RECORD_SIZE           64U
#define FPGA_RESET_RECORD_SIZE           16U
#define FPGA_PARAM_RECORD_AREA_SIZE      0x00003000UL
#define FPGA_RESET_RECORD_AREA_OFFSET    FPGA_PARAM_RECORD_AREA_SIZE
#define FPGA_PARAM_STORE_SECTOR          2U
#define FPGA_CALIB_STORE_SECTOR          3U
#define FPGA_BOOT_FLAG_STORE_SECTOR      1U
#define FPGA_FAPI_TIMEOUT                10000000UL
#define FPGA_STORE_EMPTY_U32             0xFFFFFFFFUL

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t length;
    uint32_t sequence;
    uint8_t workMode;
    uint8_t rateMode;
    uint8_t slotConfig;
    uint8_t txPower;
    uint32_t centerFreqHz;
    uint8_t rfMask;
    uint8_t reserved[35U];
    uint32_t checksum;
} FpgaParamRecord;

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t length;
    uint32_t sequence;
    uint8_t dcValidMask;
    uint8_t reserved0[3U];
    int16_t dcI[8U];
    int16_t dcQ[8U];
    uint8_t reserved1[12U];
    uint32_t checksum;
} FpgaCalibrationRecord;

typedef struct
{
    uint32_t magic;
    uint32_t sequence;
    uint32_t count;
    uint32_t checksum;
} FpgaResetCountRecord;

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_paramSector[FPGA_PARAM_STORE_BANK7_SECTOR2_SIZE];
static uint8_t g_calibSector[FPGA_CALIB_STORE_BANK7_SECTOR3_SIZE];
static uint8_t g_bootFlagSector[FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_SIZE];
static uint8_t g_storeInitialized;
static uint8_t g_bootFlagSaveFailure;
static uint8_t g_bootFlagReadbackOverride;
static uint8_t g_bootFlagReadbackValue;
static uint8_t g_eraseParamsFailure;

static void StoreEnsureInitialized(void)
{
    if (g_storeInitialized == 0U)
    {
        (void)memset(g_paramSector, 0xFF, sizeof(g_paramSector));
        (void)memset(g_calibSector, 0xFF, sizeof(g_calibSector));
        (void)memset(g_bootFlagSector, 0xFF, sizeof(g_bootFlagSector));
        g_storeInitialized = 1U;
    }
}
#endif

static uint8_t *ParamSector(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    StoreEnsureInitialized();
    return g_paramSector;
#else
    return (uint8_t *)FPGA_PARAM_STORE_BANK7_SECTOR2_BASE;
#endif
}

static uint8_t *CalibrationSector(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    StoreEnsureInitialized();
    return g_calibSector;
#else
    return (uint8_t *)FPGA_CALIB_STORE_BANK7_SECTOR3_BASE;
#endif
}

static uint8_t *BootFlagSector(void)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    StoreEnsureInitialized();
    return g_bootFlagSector;
#else
    return (uint8_t *)FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE;
#endif
}

static uint32_t StoreChecksum(const void *data, uint32_t length)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t sum = 0U;
    uint32_t i;

    for (i = 0U; i < (length - 4U); i++)
    {
        sum = (sum << 5U) - sum + bytes[i];
    }
    return ~sum;
}

static int RecordIsBlank(const void *data, uint32_t length)
{
    const uint32_t *words = (const uint32_t *)data;
    uint32_t i;

    for (i = 0U; i < (length / 4U); i++)
    {
        if (words[i] != FPGA_STORE_EMPTY_U32)
        {
            return 0;
        }
    }
    return 1;
}

static int ParamRecordIsValid(const FpgaParamRecord *record)
{
    return ((record->magic == FPGA_PARAM_MAGIC) &&
            (record->version == FPGA_STORE_VERSION) &&
            (record->length == sizeof(FpgaStoredParams)) &&
            (record->checksum == StoreChecksum(record, sizeof(*record)))) ? 1 : 0;
}

static int CalibrationRecordIsValid(const FpgaCalibrationRecord *record)
{
    return ((record->magic == FPGA_CALIB_MAGIC) &&
            (record->version == FPGA_STORE_VERSION) &&
            (record->length == 36U) &&
            (record->checksum == StoreChecksum(record, sizeof(*record)))) ? 1 : 0;
}

static int ResetRecordIsValid(const FpgaResetCountRecord *record)
{
    return ((record->magic == FPGA_RESET_COUNT_MAGIC) &&
            (record->checksum == StoreChecksum(record, sizeof(*record)))) ? 1 : 0;
}

static const FpgaParamRecord *FindLatestParam(uint32_t *nextOffset, uint32_t *nextSequence)
{
    const uint8_t *sector = ParamSector();
    const FpgaParamRecord *latest = 0;
    uint32_t offset;

    *nextOffset = FPGA_STORE_EMPTY_U32;
    *nextSequence = 1U;
    for (offset = 0U; offset < FPGA_PARAM_RECORD_AREA_SIZE; offset += FPGA_STORE_RECORD_SIZE)
    {
        const FpgaParamRecord *record = (const FpgaParamRecord *)&sector[offset];
        if (RecordIsBlank(record, sizeof(*record)) != 0)
        {
            if (*nextOffset == FPGA_STORE_EMPTY_U32)
            {
                *nextOffset = offset;
            }
        }
        else if ((ParamRecordIsValid(record) != 0) &&
                 ((latest == 0) || (record->sequence >= latest->sequence)))
        {
            latest = record;
            *nextSequence = record->sequence + 1U;
        }
    }
    return latest;
}

static const FpgaCalibrationRecord *FindLatestCalibration(uint32_t *nextOffset,
                                                           uint32_t *nextSequence)
{
    const uint8_t *sector = CalibrationSector();
    const FpgaCalibrationRecord *latest = 0;
    uint32_t offset;

    *nextOffset = FPGA_STORE_EMPTY_U32;
    *nextSequence = 1U;
    for (offset = 0U; offset < FPGA_CALIB_STORE_BANK7_SECTOR3_SIZE; offset += FPGA_STORE_RECORD_SIZE)
    {
        const FpgaCalibrationRecord *record = (const FpgaCalibrationRecord *)&sector[offset];
        if (RecordIsBlank(record, sizeof(*record)) != 0)
        {
            if (*nextOffset == FPGA_STORE_EMPTY_U32)
            {
                *nextOffset = offset;
            }
        }
        else if ((CalibrationRecordIsValid(record) != 0) &&
                 ((latest == 0) || (record->sequence >= latest->sequence)))
        {
            latest = record;
            *nextSequence = record->sequence + 1U;
        }
    }
    return latest;
}

static const FpgaResetCountRecord *FindLatestResetCount(uint32_t *nextOffset,
                                                        uint32_t *nextSequence)
{
    const uint8_t *sector = ParamSector();
    const FpgaResetCountRecord *latest = 0;
    uint32_t offset;

    *nextOffset = FPGA_STORE_EMPTY_U32;
    *nextSequence = 1U;
    for (offset = FPGA_RESET_RECORD_AREA_OFFSET;
         offset < FPGA_PARAM_STORE_BANK7_SECTOR2_SIZE;
         offset += FPGA_RESET_RECORD_SIZE)
    {
        const FpgaResetCountRecord *record = (const FpgaResetCountRecord *)&sector[offset];
        if (RecordIsBlank(record, sizeof(*record)) != 0)
        {
            if (*nextOffset == FPGA_STORE_EMPTY_U32)
            {
                *nextOffset = offset;
            }
        }
        else if ((ResetRecordIsValid(record) != 0) &&
                 ((latest == 0) || (record->sequence >= latest->sequence)))
        {
            latest = record;
            *nextSequence = record->sequence + 1U;
        }
    }
    return latest;
}

#if !defined(FPGA_PROTOCOL_HOST_TEST)
Fapi_StatusType Fapi_serviceWatchdogTimer(void)
{
    return Fapi_Status_Success;
}

static void AllowBlankEepromReads(void)
{
    flashWREG->FSMWRENA = 0x5U;
    flashWREG->EECTRL1 |= 0x00000020U;
    flashWREG->FSMWRENA = 0xAU;
}

static int WaitForFsm(void)
{
    uint32_t timeout = FPGA_FAPI_TIMEOUT;

    while ((FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) && (timeout > 0U))
    {
        timeout--;
    }
    return ((timeout > 0U) && (FAPI_GET_FSM_STATUS == Fapi_Status_Success)) ? 0 : -1;
}

static int FapiInitSector(uint32_t sector)
{
    if ((Fapi_initializeFlashBanks((uint32_t)HCLK_FREQ) != Fapi_Status_Success) ||
        (Fapi_setActiveFlashBank(Fapi_FlashBank7) != Fapi_Status_Success) ||
        (Fapi_enableEepromBankSectors((uint32_t)1U << sector, 0U) != Fapi_Status_Success))
    {
        return -1;
    }
    AllowBlankEepromReads();
    return WaitForFsm();
}

static int EraseSector(uint32_t address, uint32_t sector)
{
    if ((FapiInitSector(sector) != 0) ||
        (Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,
                                           (uint32_t *)address) != Fapi_Status_Success))
    {
        return -1;
    }
    if (WaitForFsm() != 0)
    {
        return -1;
    }
    Fapi_flushPipeline();
    return 0;
}

static int ProgramBytes(uint32_t address, const void *data, uint32_t size, uint32_t sector)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t written = 0U;

    if (FapiInitSector(sector) != 0)
    {
        return -1;
    }
    while (written < size)
    {
        uint32_t chunk = size - written;
        if (chunk > 16U)
        {
            chunk = 16U;
        }
        if ((Fapi_issueProgrammingCommand((uint32_t *)(address + written),
                                          (uint8_t *)&bytes[written], chunk,
                                          0, 0, Fapi_AutoEccGeneration) != Fapi_Status_Success) ||
            (WaitForFsm() != 0))
        {
            return -1;
        }
        written += chunk;
    }
    Fapi_flushPipeline();
    return (memcmp((const void *)address, data, size) == 0) ? 0 : -1;
}
#endif

static void BuildParamRecord(const FpgaStoredParams *params, uint32_t sequence,
                             FpgaParamRecord *record)
{
    (void)memset(record, 0xFF, sizeof(*record));
    record->magic = FPGA_PARAM_MAGIC;
    record->version = FPGA_STORE_VERSION;
    record->length = sizeof(FpgaStoredParams);
    record->sequence = sequence;
    record->workMode = params->workMode;
    record->rateMode = params->rateMode;
    record->slotConfig = params->slotConfig;
    record->txPower = params->txPower;
    record->centerFreqHz = params->centerFreqHz;
    record->rfMask = params->rfMask;
    record->checksum = StoreChecksum(record, sizeof(*record));
}

static int ParamRecordMatches(const FpgaParamRecord *record,
                              const FpgaStoredParams *params)
{
    return ((record->workMode == params->workMode) &&
            (record->rateMode == params->rateMode) &&
            (record->slotConfig == params->slotConfig) &&
            (record->txPower == params->txPower) &&
            (record->centerFreqHz == params->centerFreqHz) &&
            (record->rfMask == params->rfMask)) ? 1 : 0;
}

static void BuildCalibrationRecord(const FpgaStoredParams *params, uint32_t sequence,
                                   FpgaCalibrationRecord *record)
{
    (void)memset(record, 0xFF, sizeof(*record));
    record->magic = FPGA_CALIB_MAGIC;
    record->version = FPGA_STORE_VERSION;
    record->length = 36U;
    record->sequence = sequence;
    record->dcValidMask = params->dcValidMask;
    (void)memcpy(record->dcI, params->dcI, sizeof(record->dcI));
    (void)memcpy(record->dcQ, params->dcQ, sizeof(record->dcQ));
    record->checksum = StoreChecksum(record, sizeof(*record));
}

static int SaveCalibration(const FpgaStoredParams *params)
{
    FpgaCalibrationRecord record;
    const FpgaCalibrationRecord *latest;
    uint32_t offset;
    uint32_t sequence;

    latest = FindLatestCalibration(&offset, &sequence);
    if ((latest != 0) && (latest->dcValidMask == params->dcValidMask) &&
        (memcmp(latest->dcI, params->dcI, sizeof(latest->dcI)) == 0) &&
        (memcmp(latest->dcQ, params->dcQ, sizeof(latest->dcQ)) == 0))
    {
        return 0;
    }
    if (offset == FPGA_STORE_EMPTY_U32)
    {
#if defined(FPGA_PROTOCOL_HOST_TEST)
        (void)memset(g_calibSector, 0xFF, sizeof(g_calibSector));
#else
        if (EraseSector(FPGA_CALIB_STORE_BANK7_SECTOR3_BASE, FPGA_CALIB_STORE_SECTOR) != 0)
        {
            return -1;
        }
#endif
        offset = 0U;
    }
    BuildCalibrationRecord(params, sequence, &record);
#if defined(FPGA_PROTOCOL_HOST_TEST)
    (void)memcpy(&g_calibSector[offset], &record, sizeof(record));
    return 0;
#else
    return ProgramBytes(FPGA_CALIB_STORE_BANK7_SECTOR3_BASE + offset, &record,
                        sizeof(record), FPGA_CALIB_STORE_SECTOR);
#endif
}

int FpgaParamStore_LoadCalibration(FpgaStoredParams *params)
{
    const FpgaCalibrationRecord *calibration;
    uint32_t offset;
    uint32_t sequence;

    if (params == 0)
    {
        return -1;
    }
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    AllowBlankEepromReads();
#endif
    calibration = FindLatestCalibration(&offset, &sequence);
    if (calibration == 0)
    {
        return -1;
    }
    params->dcValidMask = calibration->dcValidMask;
    (void)memcpy(params->dcI, calibration->dcI, sizeof(params->dcI));
    (void)memcpy(params->dcQ, calibration->dcQ, sizeof(params->dcQ));
    return 0;
}

int FpgaParamStore_Load(FpgaStoredParams *params)
{
    const FpgaParamRecord *param;
    uint32_t offset;
    uint32_t sequence;

    if (params == 0)
    {
        return -1;
    }
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    AllowBlankEepromReads();
#endif
    param = FindLatestParam(&offset, &sequence);
    if (param == 0)
    {
        return -1;
    }
    (void)memset(params, 0, sizeof(*params));
    params->workMode = param->workMode;
    params->rateMode = param->rateMode;
    params->slotConfig = param->slotConfig;
    params->txPower = param->txPower;
    params->centerFreqHz = param->centerFreqHz;
    params->rfMask = param->rfMask;

    (void)FpgaParamStore_LoadCalibration(params);
    return 0;
}

int FpgaParamStore_ParamsAreCorrupt(void)
{
    const uint8_t *paramSector = ParamSector();
    const uint8_t *calibSector = CalibrationSector();
    uint32_t offset;
    uint32_t sequence;
    int paramNonBlank = 0;
    int calibNonBlank = 0;
    uint32_t i;

#if !defined(FPGA_PROTOCOL_HOST_TEST)
    AllowBlankEepromReads();
#endif
    for (i = 0U; i < FPGA_PARAM_RECORD_AREA_SIZE; i += FPGA_STORE_RECORD_SIZE)
    {
        if (RecordIsBlank(&paramSector[i], FPGA_STORE_RECORD_SIZE) == 0)
        {
            paramNonBlank = 1;
            break;
        }
    }
    for (i = 0U; i < FPGA_CALIB_STORE_BANK7_SECTOR3_SIZE; i += FPGA_STORE_RECORD_SIZE)
    {
        if (RecordIsBlank(&calibSector[i], FPGA_STORE_RECORD_SIZE) == 0)
        {
            calibNonBlank = 1;
            break;
        }
    }
    if ((paramNonBlank != 0) && (FindLatestParam(&offset, &sequence) == 0))
    {
        return 1;
    }
    if ((calibNonBlank != 0) && (FindLatestCalibration(&offset, &sequence) == 0))
    {
        return 1;
    }
    return 0;
}

int FpgaParamStore_EraseParams(void)
{
    FpgaResetCountRecord resetCopy;
    const FpgaResetCountRecord *reset;
    uint32_t offset;
    uint32_t sequence;

    reset = FindLatestResetCount(&offset, &sequence);
    if (reset != 0)
    {
        resetCopy = *reset;
    }
#if defined(FPGA_PROTOCOL_HOST_TEST)
    StoreEnsureInitialized();
    if (g_eraseParamsFailure != 0U)
    {
        return -1;
    }
    (void)memset(g_paramSector, 0xFF, sizeof(g_paramSector));
    if (reset != 0)
    {
        (void)memcpy(&g_paramSector[FPGA_RESET_RECORD_AREA_OFFSET],
                     &resetCopy, sizeof(resetCopy));
    }
    return 0;
#else
    if (EraseSector(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE, FPGA_PARAM_STORE_SECTOR) != 0)
    {
        return -1;
    }
    if (reset == 0)
    {
        return 0;
    }
    return ProgramBytes(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE +
                        FPGA_RESET_RECORD_AREA_OFFSET,
                        &resetCopy, sizeof(resetCopy), FPGA_PARAM_STORE_SECTOR);
#endif
}

int FpgaParamStore_Save(const FpgaStoredParams *params)
{
    FpgaParamRecord record;
    FpgaResetCountRecord resetCopy;
    const FpgaParamRecord *latest;
    const FpgaResetCountRecord *reset;
    uint32_t offset;
    uint32_t sequence;
    uint32_t resetOffset;
    uint32_t resetSequence;
    int sectorErased = 0;

    if (params == 0)
    {
        return -1;
    }
    latest = FindLatestParam(&offset, &sequence);
    if ((latest != 0) && (ParamRecordMatches(latest, params) != 0))
    {
        return SaveCalibration(params);
    }
    reset = FindLatestResetCount(&resetOffset, &resetSequence);
    if (reset != 0)
    {
        resetCopy = *reset;
    }
    if (offset == FPGA_STORE_EMPTY_U32)
    {
#if defined(FPGA_PROTOCOL_HOST_TEST)
        (void)memset(g_paramSector, 0xFF, sizeof(g_paramSector));
#else
        if (EraseSector(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE, FPGA_PARAM_STORE_SECTOR) != 0)
        {
            return -1;
        }
#endif
        offset = 0U;
        sectorErased = 1;
    }
    BuildParamRecord(params, sequence, &record);
#if defined(FPGA_PROTOCOL_HOST_TEST)
    (void)memcpy(&g_paramSector[offset], &record, sizeof(record));
    if ((sectorErased != 0) && (reset != 0))
    {
        (void)memcpy(&g_paramSector[FPGA_RESET_RECORD_AREA_OFFSET], &resetCopy, sizeof(resetCopy));
    }
#else
    if (ProgramBytes(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE + offset, &record,
                     sizeof(record), FPGA_PARAM_STORE_SECTOR) != 0)
    {
        return -1;
    }
    if ((sectorErased != 0) && (reset != 0) &&
        (ProgramBytes(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE + FPGA_RESET_RECORD_AREA_OFFSET,
                      &resetCopy, sizeof(resetCopy), FPGA_PARAM_STORE_SECTOR) != 0))
    {
        return -1;
    }
#endif
    return SaveCalibration(params);
}

int FpgaParamStore_LoadBootFlag(uint8_t *flag)
{
    if (flag == 0)
    {
        return -1;
    }
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    AllowBlankEepromReads();
#else
    if (g_bootFlagReadbackOverride != 0U)
    {
        *flag = g_bootFlagReadbackValue;
        return 0;
    }
#endif
    *flag = BootFlagSector()[0];
    return 0;
}

int FpgaParamStore_SaveBootFlag(uint8_t flag)
{
#if defined(FPGA_PROTOCOL_HOST_TEST)
    StoreEnsureInitialized();
    if (g_bootFlagSaveFailure != 0U)
    {
        return -1;
    }
    (void)memset(g_bootFlagSector, 0xFF, sizeof(g_bootFlagSector));
    g_bootFlagSector[0] = flag;
    return 0;
#else
    uint8_t data[8U];
    if (EraseSector(FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE,
                    FPGA_BOOT_FLAG_STORE_SECTOR) != 0)
    {
        return -1;
    }
    if (flag == 0xFFU)
    {
        return 0;
    }
    (void)memset(data, 0xFF, sizeof(data));
    data[0] = flag;
    return ProgramBytes(FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE, data,
                        sizeof(data), FPGA_BOOT_FLAG_STORE_SECTOR);
#endif
}

int FpgaParamStore_LoadResetCount(uint32_t *count)
{
    const FpgaResetCountRecord *record;
    uint32_t offset;
    uint32_t sequence;

    if (count == 0)
    {
        return -1;
    }
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    AllowBlankEepromReads();
#endif
    record = FindLatestResetCount(&offset, &sequence);
    *count = (record != 0) ? record->count : 0U;
    return 0;
}

int FpgaParamStore_SaveResetCount(uint32_t count)
{
    FpgaResetCountRecord record;
    FpgaParamRecord paramCopy;
    const FpgaParamRecord *param;
    uint32_t offset;
    uint32_t sequence;
    uint32_t paramOffset;
    uint32_t paramSequence;

    param = FindLatestParam(&paramOffset, &paramSequence);
    if (param != 0)
    {
        paramCopy = *param;
    }
    (void)FindLatestResetCount(&offset, &sequence);
    if (offset == FPGA_STORE_EMPTY_U32)
    {
#if defined(FPGA_PROTOCOL_HOST_TEST)
        (void)memset(g_paramSector, 0xFF, sizeof(g_paramSector));
#else
        if (EraseSector(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE, FPGA_PARAM_STORE_SECTOR) != 0)
        {
            return -1;
        }
#endif
        if (param != 0)
        {
#if defined(FPGA_PROTOCOL_HOST_TEST)
            (void)memcpy(g_paramSector, &paramCopy, sizeof(paramCopy));
#else
            if (ProgramBytes(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE, &paramCopy,
                             sizeof(paramCopy), FPGA_PARAM_STORE_SECTOR) != 0)
            {
                return -1;
            }
#endif
        }
        offset = FPGA_RESET_RECORD_AREA_OFFSET;
    }
    record.magic = FPGA_RESET_COUNT_MAGIC;
    record.sequence = sequence;
    record.count = count;
    record.checksum = StoreChecksum(&record, sizeof(record));
#if defined(FPGA_PROTOCOL_HOST_TEST)
    (void)memcpy(&g_paramSector[offset], &record, sizeof(record));
    return 0;
#else
    return ProgramBytes(FPGA_PARAM_STORE_BANK7_SECTOR2_BASE + offset, &record,
                        sizeof(record), FPGA_PARAM_STORE_SECTOR);
#endif
}

#if defined(FPGA_PROTOCOL_HOST_TEST)
void FpgaParamStore_TestErase(void)
{
    g_storeInitialized = 1U;
    (void)memset(g_paramSector, 0xFF, sizeof(g_paramSector));
    (void)memset(g_calibSector, 0xFF, sizeof(g_calibSector));
    (void)memset(g_bootFlagSector, 0xFF, sizeof(g_bootFlagSector));
    g_bootFlagSaveFailure = 0U;
    g_bootFlagReadbackOverride = 0U;
    g_bootFlagReadbackValue = 0xFFU;
    g_eraseParamsFailure = 0U;
}

uint32_t FpgaParamStore_TestGetParamSequence(void)
{
    uint32_t offset;
    uint32_t sequence;

    (void)FindLatestParam(&offset, &sequence);
    return sequence - 1U;
}

uint32_t FpgaParamStore_TestGetCalibrationSequence(void)
{
    uint32_t offset;
    uint32_t sequence;

    (void)FindLatestCalibration(&offset, &sequence);
    return sequence - 1U;
}

void FpgaParamStore_TestCorrupt(void)
{
    StoreEnsureInitialized();
    (void)memset(g_paramSector, 0x00, FPGA_STORE_RECORD_SIZE);
}

void FpgaParamStore_TestSetBootFlagSaveFailure(uint8_t enabled)
{
    g_bootFlagSaveFailure = enabled;
}

void FpgaParamStore_TestSetBootFlagReadback(uint8_t enabled, uint8_t value)
{
    g_bootFlagReadbackOverride = enabled;
    g_bootFlagReadbackValue = value;
}

void FpgaParamStore_TestSetEraseParamsFailure(uint8_t enabled)
{
    g_eraseParamsFailure = enabled;
}
#endif
