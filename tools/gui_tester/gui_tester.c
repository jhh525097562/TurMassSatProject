#define WIN32_LEAN_AND_MEAN

#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <wchar.h>

#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#endif

#define APP_TITLE "Miaoyue CAN/RS422 Payload Tool"
#define REPORT_TOOL_VERSION "miaoyue_can_rs422_gui v0.1"
#define REPORT_TEST_VERSION "载荷基带软件测试报告_v0.1自动报告"
#define REPORT_CAN_TELEMETRY_ITEM "CAN遥测读取"
#define REPORT_CAN_ADAPTER_MISSING_DETAIL "CAN适配器未配置"
#define REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL "打开CAN适配器失败"
#define REPORT_CAN_LINK_ANOMALY_ITEM "CAN链路异常"
#define REPORT_RS422_LINK_ANOMALY_ITEM "RS422数传异常"
#define DEFAULT_UART_BAUD 921600U
#define RC_LEN 10U
#define SPI1_PAGE_LEN 128U
#define TM_LEN 200U
#define DT_FRAME_SYNC 0x1ACFFC1DUL
#define DT_FRAME_LEN 896U
#define DT_FRAME_DATA_LEN 883U
#define DT_FRAME_PAYLOAD_OFFSET 12U
#define DT_FRAME_CHECKSUM_OFFSET 895U
#define DT_RECORD_HEADER_LEN 8U
#define DT_FORMAT_STRING 0x01U
#define DT_FORMAT_BINARY 0x02U
#define DT_SMOKE_FORMAT_HEX "--hex"
#define DT_SMOKE_PATTERN_495 "--pattern495"
#define MAX_SPI_DEVICES 16
#define LOG_MAX_CHARS 60000
#define LOG_EDIT_TEXT_LIMIT (LOG_MAX_CHARS + 8192)
#define FIXED_SPI2_DELAY_MS 1
#define SPI2_IDLE_DELAY_MS 20
#define SPI2_CAPTURE_TIMEOUT_MS 3000U
#define SPI2_CAPTURE_IDLE_TIMEOUT_MS 2000U
#define SPI2_CAPTURE_MAX_FRAMES 140000U
#define SPI2_CAPTURE_ARM_DELAY_MS 100U
#define SPI2_KEEP_DEVICE_OPEN 1
#define REPORT_UART_WAIT_TIMEOUT_MS 3000U
#define REPORT_TELEMETRY_VERIFY_TIMEOUT_MS 5000U
#define REPORT_DETAIL_AT_SUMMARY_CHARS 96U
#define CMD_PARAMS_WIDTH 192
#define CMD_SEND_X 970
#define CMD_HINT_MAX_VISIBLE_CHARS 78U
#define CMD_HINT_Y 66
#define CMD_HINT_H 18
#define LOG_HEADER_Y 92
#define LOG_BUTTON_Y 88
#define LOG_EDIT_TOP 116

#define IDC_SCAN 1001
#define IDC_SPI1_DEVICE 1002
#define IDC_SPI2_DEVICE 1003
#define IDC_SPI1_TOGGLE 1007
#define IDC_SPI2_TOGGLE 1009
#define IDC_CMD_SELECT 1011
#define IDC_CMD_PARAMS 1012
#define IDC_CMD_SEND 1013
#define IDC_SPI1_LOG 1015
#define IDC_SPI2_LOG 1016
#define IDC_SPI1_CLEAR 1017
#define IDC_SPI2_CLEAR 1018
#define IDC_STATUS 1019
#define IDC_UART_PORT 1020
#define IDC_UART_BAUD 1021
#define IDC_REPORT_RUN 1022
#define IDC_LONG_RUN 1023
#define IDC_REPORT_PROGRESS 1024
#define IDC_UPGRADE_SEND 1027
#define IDC_UPGRADE_ENTRY 1028

#define IDT_DEVICE_SCAN 2001

#define WM_APP_LOG_SPI1 (WM_APP + 1)
#define WM_APP_LOG_SPI2 (WM_APP + 2)
#define WM_APP_STATUS   (WM_APP + 3)
#define WM_APP_REFRESH_TOGGLES (WM_APP + 4)
#define WM_APP_UPGRADE_PROGRESS (WM_APP + 5)
#define WM_APP_UPGRADE_COMPLETE (WM_APP + 6)

#define DEVICE_ENTRY_MANUAL 0
#define DEVICE_ENTRY_SN 1
#define GUI_COMMAND_MANUAL_RAW 0xFFU
#define MIAOYUE_GUI_CAN_NODE_ADDRESS 0x15U
#define MIAOYUE_GUI_CAN_BUS_A 0U
#define MIAOYUE_GUI_CAN_BUS_B 1U
#define MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY 512U
#define MIAOYUE_GUI_RS422_FRAME_LEN 896U
#define MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN 884U
#define MIAOYUE_GUI_RS422_METADATA_DELAY_MS 5000U
/* App flash programming blocks RS422 DMA servicing during each data frame. */
#define MIAOYUE_GUI_RS422_FRAME_DELAY_MS 250U
#define MIAOYUE_GUI_SERIAL_DRAIN_TIMEOUT_MS 5000U
#define MIAOYUE_GUI_RS422_SYNC 0x1ACFFC1DUL
#define MIAOYUE_GUI_RS422_METADATA_MAGIC 0x4D595550UL
#define MIAOYUE_GUI_APP_A_ENTRY_ADDRESS 0x00020020UL

typedef enum
{
    dev_can = 3
} dev_type_enum;

typedef enum
{
    ErrNone = 0,
    ErrParam = 1 << 0,
    ErrDisconnect = 1 << 1,
    ErrBusy = 1 << 2,
    ErrWaiting = 1 << 3,
    ErrTimeOut = 1 << 4,
    ErrDataParse = 1 << 5,
    ErrFailACK = 1 << 6
} ErrorType;

typedef int (*MiaoyueGuiRs422FrameSink)(void* user,
                                        const uint8_t* frame,
                                        uint32_t length,
                                        uint32_t frameIndex);

typedef char* (*DevicesScanFn)(int DevType, int* OutCnt);
typedef void* (*DevOpenFn)(int DevType, char* Sn, int Id);
typedef BOOL (*DevCloseFn)(void* DevHandle);
typedef enum
{
    CAN_MODE_NORMAL = 0,
    CAN_MODE_SILENT = 1,
    CAN_MODE_LOOPBACK = 2,
    CAN_MODE_SILENT_LOOPBACK = 3
} CAN_MODE_TYPE;
typedef void (*CANRecvCallbackFun)(void* DevHandle,
                                   uint8_t CanType,
                                   uint8_t Remote,
                                   uint8_t Brs,
                                   uint8_t IdType,
                                   uint32_t Id,
                                   uint16_t TimestampRaw,
                                   uint8_t DataLength,
                                   const uint8_t* Data);
typedef ErrorType (*CANStartFn)(void* DevHandle, CAN_MODE_TYPE Mode);
typedef ErrorType (*CANStopFn)(void* DevHandle);
typedef ErrorType (*CANSendFn)(void* DevHandle,
                               uint8_t CanType,
                               uint8_t Remote,
                               uint8_t Brs,
                               uint8_t IdType,
                               uint32_t Id,
                               uint8_t DataLength,
                               const uint8_t* Data);
typedef ErrorType (*CANRegisterRecvCallbackFn)(void* DevHandle,
                                               CANRecvCallbackFun Callback);
typedef ErrorType (*CANCloseRecvCallbackFn)(void* DevHandle);
typedef ErrorType (*JCANSetNominalSpeedFn)(void* DevHandle, uint8_t val);
typedef ErrorType (*JCANSetTerminalResistanceFn)(void* DevHandle,
                                                 uint8_t Enable);

typedef struct
{
    uint8_t* data;
    uint32_t length;
    uint32_t capacity;
} ByteBuffer;

typedef struct
{
    uint32_t* data;
    uint32_t length;
    uint32_t capacity;
} FrameIndexBuffer;

typedef struct
{
    ByteBuffer pending;
    FrameIndexBuffer pendingFrames;
    uint32_t nextIndex;
    uint32_t lastRecordStartFrame;
    uint32_t lastRecordEndFrame;
    uint32_t lastRecordBytes;
} RecordStream;

typedef struct
{
    int spi1Index;
    int spi2Index;
} DeviceAssignment;

typedef struct
{
    int type;
    int id;
    char sn[64];
    char label[96];
} DeviceEntry;

typedef struct
{
    uint8_t pending;
    uint8_t repeatRemaining;
    uint8_t tx[TM_LEN];
    uint32_t txLength;
    uint8_t isManual;
    uint8_t requestSpi2Capture;
} Spi1CommandQueue;

typedef struct
{
    int spi1X;
    int spi1Y;
    int spi1W;
    int spi1H;
    int spi2X;
    int spi2Y;
    int spi2W;
    int spi2H;
    int statusX;
    int statusY;
    int statusW;
    int statusH;
} MainLayout;

typedef struct
{
    char id[16];
    char item[96];
    char result[32];
    char detail[256];
} ReportRow;

typedef struct
{
    ReportRow rows[96];
    uint32_t count;
    uint32_t pass;
    uint32_t failed;
    uint32_t skip;
} ReportTable;

typedef struct
{
    char uartPort[32];
    char rs422Port[32];
    uint32_t uartBaud;
    uint32_t maxIterations;
    int spi1Index;
    int spi2Index;
    char startTime[32];
    char endTime[32];
} ReportRunConfig;

typedef struct
{
    const char* id;
    const char* item;
} ReportItemDef;

typedef struct
{
    const char* title;
    const ReportItemDef* items;
    uint32_t count;
} ReportSectionDef;

typedef struct
{
    HWND hwnd;
    HWND spi1Log;
    HWND spi2Log;
    HWND status;
    HWND spi1Device;
    HWND spi2Device;
    HWND spi1Toggle;
    HWND spi2Toggle;
    HWND cmdSelect;
    HWND cmdParams;
    HWND cmdHint;
    HWND uartPort;
    HWND uartBaud;
    HWND reportRun;
    HWND longRun;
    HWND reportProgress;
    HWND upgradeSend;
    HWND upgradeEntry;
    DeviceEntry devices[MAX_SPI_DEVICES];
    char deviceSignature[512];
    char uartSignature[512];
    char rs422Signature[512];
    volatile LONG spi1Run;
    volatile LONG spi2Run;
    volatile LONG spi2CaptureRequest;
    volatile LONG spi2ContinuousCapture;
    volatile LONG spi1SuspendForSpi2;
    volatile LONG reportRunActive;
    volatile LONG reportStop;
    volatile LONG longRunActive;
    volatile LONG longRunStop;
    volatile LONG longRunIterations;
    volatile LONG longRunFailures;
    volatile LONG upgradeRunActive;
    HANDLE spi1Thread;
    HANDLE spi2Thread;
    HANDLE reportThread;
    HANDLE longRunThread;
    HANDLE upgradeThread;
    int deviceCount;
} AppState;

static DevicesScanFn g_DevicesScan;
static DevOpenFn g_DevOpen;
static DevCloseFn g_DevClose;
static CANStartFn g_CANStart;
static CANStopFn g_CANStop;
static CANSendFn g_CANSend;
static CANRegisterRecvCallbackFn g_CANRegisterRecvCallback;
static CANCloseRecvCallbackFn g_CANCloseRecvCallback;
static JCANSetNominalSpeedFn g_JCANSetNominalSpeed;
static JCANSetTerminalResistanceFn g_JCANSetTerminalResistance;
static AppState g_app;
static CRITICAL_SECTION g_canRxLock;
static LONG g_canRxLockReady;
static uint32_t g_canRxHead;
static uint32_t g_canRxCount;
static DWORD g_jtoolLoadError;
static char g_jtoolLoadPath[MAX_PATH];

static const ReportItemDef REPORT_RC_ERROR_ITEMS[] = {
    {"RC-ERR-01", "Byte0错误"}, {"RC-ERR-02", "DLC错误-短帧"},
    {"RC-ERR-03", "DLC错误-长帧"}, {"RC-ERR-04", "CAN ID/类型错误"},
    {"RC-ERR-05", "命令/参数异常"}
};

static const ReportItemDef REPORT_TC_ITEMS[] = {
    {"TC-01", "工作模式"}, {"TC-02", "设置速率"},
    {"TC-03", "设置时隙"}, {"TC-04", "发射功率"},
    {"TC-05", "设置频率"}, {"TC-06", "设置射频通道"},
    {"TC-07", "单机复位"}, {"TC-08", "固件升级"},
    {"TC-09", "数据传送"}, {"TC-10", "写入寄存器"},
    {"TC-11", "读取寄存器"}, {"TC-12", "版本回滚"},
    {"TC-13", "UTC时间"}, {"TC-14", "配置直流参数"}
};

static const ReportItemDef REPORT_TM_ITEMS[] = {{"TM-01", "遥测周期读取"}};
static const ReportItemDef REPORT_DT_ITEMS[] = {
    {"DT-01", "字符格式短记录"}, {"DT-02", "hex格式短记录"},
    {"DT-03", "字符格式495字节记录"}, {"DT-04", "hex格式495字节记录"}
};

static const ReportItemDef REPORT_ER_ITEMS[] = {
    {"ER-01", "软件复位恢复"}, {"ER-02", "看门狗复位恢复"},
    {"ER-03", "载荷复位模拟"}, {"ER-04", REPORT_CAN_LINK_ANOMALY_ITEM},
    {"ER-05", REPORT_RS422_LINK_ANOMALY_ITEM}, {"ER-06", "快速重复命令"},
    {"ER-07", "长时间运行"}
};

static const ReportItemDef REPORT_RF_ITEMS[] = {
    {"RF-01", "参数配置"}, {"RF-02", "底噪检测"},
    {"RF-03", "单tone模式"}, {"RF-04", "ACM校准"},
    {"RF-05", "信号采集"}, {"RF-06", "模式A/B/C"},
    {"RF-07", "单用户/速率0双向收发"}, {"RF-08", "单用户/速率1双向收发"},
    {"RF-09", "单用户/速率2双向收发"}, {"RF-10", "16用户/速率0双向收发"},
    {"RF-11", "16用户/速率1双向收发"}, {"RF-12", "16用户/速率2双向收发"},
    {"RF-13", "稳定性测试"}
};

static const ReportItemDef REPORT_FL_ITEMS[] = {
    {"FL-01", "正常业务"}, {"FL-02", "配置覆盖+遥测确认"},
    {"FL-03", "错误帧夹杂+状态保持"}, {"FL-04", "遥控遥测并发+配置更新"},
    {"FL-05", "数传启动+遥测并行"}, {"FL-06", "数传启动+中止+重启"},
    {"FL-07", "UTC连续下发+缓存+数传"}, {"FL-08", "寄存器写入+读取+遥测返回"},
    {"FL-09", "复位恢复+遥测确认"}, {"FL-10", "看门狗复位+启动路径"},
    {"FL-11", "高频遥控压力+遥测"}, {"FL-12", "长时间运行闭环"}
};

static const ReportSectionDef REPORT_SECTIONS[] = {
    {"### 3.1 遥控错误帧类型", REPORT_RC_ERROR_ITEMS, (uint32_t)(sizeof(REPORT_RC_ERROR_ITEMS) / sizeof(REPORT_RC_ERROR_ITEMS[0]))},
    {"### 3.2 单条遥控指令测试", REPORT_TC_ITEMS, (uint32_t)(sizeof(REPORT_TC_ITEMS) / sizeof(REPORT_TC_ITEMS[0]))},
    {"### 3.3 遥测测试", REPORT_TM_ITEMS, (uint32_t)(sizeof(REPORT_TM_ITEMS) / sizeof(REPORT_TM_ITEMS[0]))},
    {"### 3.4 数传测试", REPORT_DT_ITEMS, (uint32_t)(sizeof(REPORT_DT_ITEMS) / sizeof(REPORT_DT_ITEMS[0]))},
    {"### 3.5 复位、异常和稳定性测试", REPORT_ER_ITEMS, (uint32_t)(sizeof(REPORT_ER_ITEMS) / sizeof(REPORT_ER_ITEMS[0]))},
    {"### 3.6 基带/射频软件功能测试", REPORT_RF_ITEMS, (uint32_t)(sizeof(REPORT_RF_ITEMS) / sizeof(REPORT_RF_ITEMS[0]))},
    {"### 3.7 完整流程和组合流程测试", REPORT_FL_ITEMS, (uint32_t)(sizeof(REPORT_FL_ITEMS) / sizeof(REPORT_FL_ITEMS[0]))}
};

static uint32_t ReportTotalItemCount(void)
{
    uint32_t total = 0U;
    uint32_t i;

    for (i = 0U; i < (sizeof(REPORT_SECTIONS) / sizeof(REPORT_SECTIONS[0])); i++) {
        total += REPORT_SECTIONS[i].count;
    }
    return total;
}

static uint32_t ReportProgressPercent(uint32_t done, uint32_t total)
{
    if (total == 0U) {
        return 0U;
    }
    if (done >= total) {
        return 100U;
    }
    return (uint32_t)(((uint64_t)done * 100ULL) / (uint64_t)total);
}

static int ReportStopRequested(void)
{
    return (InterlockedCompareExchange(&g_app.reportStop, 0, 0) != 0) ? 1 : 0;
}

static UINT ReportLogTargetForId(const char* id)
{
    if ((id != NULL) &&
        ((strncmp(id, "DT-", 3U) == 0) || (strcmp(id, "TC-09") == 0) ||
         (strcmp(id, "TC-13") == 0) || (strcmp(id, "ER-05") == 0) ||
         (strcmp(id, "FL-05") == 0) || (strcmp(id, "FL-06") == 0) ||
         (strcmp(id, "FL-07") == 0) || (strcmp(id, "FL-12") == 0))) {
        return WM_APP_LOG_SPI2;
    }
    return WM_APP_LOG_SPI1;
}

static void ReportUpdateProgress(const ReportTable* table)
{
    uint32_t percent;
    char status[96];
    uint32_t total = ReportTotalItemCount();
    uint32_t done = (table == NULL) ? 0U : table->count;

    percent = ReportProgressPercent(done, total);
    if (g_app.reportProgress != NULL) {
        SendMessageA(g_app.reportProgress, PBM_SETPOS, (WPARAM)percent, 0);
    }
    if (InterlockedCompareExchange(&g_app.reportRunActive, 1, 1) != 0) {
        (void)snprintf(status, sizeof(status), "report progress %lu/%lu (%lu%%)",
                       (unsigned long)done, (unsigned long)total, (unsigned long)percent);
        SetWindowTextA(g_app.status, status);
    }
}

static int BuildGuiCommandFromText(uint8_t command, const char* text, uint8_t* tx,
                                   uint32_t* txLength, uint8_t* requestSpi2Capture,
                                   char* error, size_t errorSize);
static int SelectedComboIndex(HWND combo);
static void PostLog(UINT msg, const char* fmt, ...);
static int ValidateTelemetry(const uint8_t* rx);
static int ParseHexBytes(const char* text, uint8_t* out, uint32_t maxLen, uint32_t* outLen);
static int ValidateDtFrame(const uint8_t* frame, uint32_t* seq, uint16_t* length,
                           char* error, size_t errorSize);
static int AppendFramePayload(ByteBuffer* stream, const uint8_t* frame,
                              char* error, size_t errorSize);
static int RecordStreamAppendAndMatch(RecordStream* stream, const uint8_t* data,
                                      uint32_t length, uint32_t minTimestamp,
                                      uint32_t maxTimestamp,
                                      uint8_t expectedFormat, uint8_t expectedType,
                                      const uint8_t* expectedPayload,
                                      uint16_t expectedLength);

static uint8_t Checksum8(const uint8_t* data, uint32_t start, uint32_t end)
{
    uint8_t sum = 0U;
    uint32_t i;

    for (i = start; i <= end; i++) {
        sum = (uint8_t)(sum + data[i]);
    }
    return sum;
}

static uint16_t ReadBe16(const uint8_t* data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
}

static uint32_t ReadBe32(const uint8_t* data)
{
    return ((uint32_t)data[0] << 24U) |
           ((uint32_t)data[1] << 16U) |
           ((uint32_t)data[2] << 8U) |
           data[3];
}

static uint16_t ReadLe16(const uint8_t* data)
{
    return (uint16_t)(((uint16_t)data[1] << 8U) | data[0]);
}

static uint32_t ReadLe32(const uint8_t* data)
{
    return ((uint32_t)data[3] << 24U) | ((uint32_t)data[2] << 16U) |
           ((uint32_t)data[1] << 8U) | data[0];
}

static int16_t ReadS16Le(const uint8_t* data)
{
    return (int16_t)ReadLe16(data);
}

static void WriteBe16(uint8_t* data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

static void WriteLe16(uint8_t* data, uint16_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8U);
}

static void WriteBe32(uint8_t* data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static void WriteLe32(uint8_t* data, uint32_t value)
{
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8U);
    data[2] = (uint8_t)(value >> 16U);
    data[3] = (uint8_t)(value >> 24U);
}

static uint16_t MiaoyueGuiCanBuildId(uint8_t masterSlave, uint8_t frameType,
                                     uint8_t nodeAddress, uint8_t bus,
                                     uint8_t multiFrame)
{
    return (uint16_t)((((uint16_t)masterSlave & 0x01U) << 10U) |
                      (((uint16_t)frameType & 0x03U) << 8U) |
                      (((uint16_t)nodeAddress & 0x1FU) << 3U) |
                      (((uint16_t)bus & 0x01U) << 2U) |
                      ((uint16_t)multiFrame & 0x03U));
}

static void MiaoyueGuiWriteBe24(uint8_t* data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 16U);
    data[1] = (uint8_t)(value >> 8U);
    data[2] = (uint8_t)value;
}

static uint8_t MiaoyueGuiChecksumRange(const uint8_t* data, uint32_t start, uint32_t end)
{
    uint32_t i;
    uint8_t sum = 0U;

    for (i = start; i <= end; i++) {
        sum = (uint8_t)(sum + data[i]);
    }
    return sum;
}

static uint32_t MiaoyueGuiCrc32(const uint8_t* data, uint32_t length);

static int MiaoyueGuiRs422BuildUploadFrame(uint8_t* frame, uint32_t frameCount,
                                           const uint8_t* payload, uint16_t payloadLength)
{
    if ((frame == NULL) || ((payload == NULL) && (payloadLength != 0U)) ||
        (payloadLength > MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN)) {
        return -1;
    }
    (void)memset(frame, 0, MIAOYUE_GUI_RS422_FRAME_LEN);
    WriteBe32(&frame[0], MIAOYUE_GUI_RS422_SYNC);
    frame[4] = 0x43U;
    frame[5] = 0x2AU;
    MiaoyueGuiWriteBe24(&frame[6], frameCount);
    frame[9] = 0x00U;
    frame[10] = 0x16U;
    if (payloadLength != 0U) {
        (void)memcpy(&frame[11], payload, payloadLength);
    }
    frame[895] = MiaoyueGuiChecksumRange(frame, 4U, 894U);
    return 0;
}

static void MiaoyueGuiBuildMetadataPayload(uint8_t* payload, uint32_t imageSize,
                                           uint32_t imageCrc, uint32_t entryAddress,
                                           uint32_t appVersion)
{
    WriteBe32(&payload[0], MIAOYUE_GUI_RS422_METADATA_MAGIC);
    WriteBe32(&payload[4], imageSize);
    WriteBe32(&payload[8], imageCrc);
    WriteBe32(&payload[12], entryAddress);
    WriteBe32(&payload[16], appVersion);
}

static uint32_t MiaoyueGuiEstimateUploadFrameCount(uint32_t imageSize)
{
    return 1U + ((imageSize + MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN - 1U) /
                  MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN);
}

static uint32_t MiaoyueGuiCrc32(const uint8_t* data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;

    for (i = 0U; i < length; i++) {
        uint32_t bit;
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB88320UL : 0U);
        }
    }
    return crc ^ 0xFFFFFFFFUL;
}

static int MiaoyueGuiStreamUpgradeFrames(const uint8_t* image,
                                         uint32_t imageSize,
                                         uint32_t imageCrc,
                                         uint32_t entryAddress,
                                         uint32_t appVersion,
                                         MiaoyueGuiRs422FrameSink sink,
                                         void* sinkUser)
{
    uint8_t metadata[20];
    uint8_t frame[MIAOYUE_GUI_RS422_FRAME_LEN];
    uint32_t frameIndex = 0U;
    uint32_t offset = 0U;

    if (((image == NULL) && (imageSize != 0U)) || (sink == NULL)) {
        return -1;
    }
    MiaoyueGuiBuildMetadataPayload(metadata, imageSize, imageCrc, entryAddress, appVersion);
    if (MiaoyueGuiRs422BuildUploadFrame(frame, frameIndex, metadata, sizeof(metadata)) != 0) {
        return -1;
    }
    if (sink(sinkUser, frame, MIAOYUE_GUI_RS422_FRAME_LEN, frameIndex) != 0) {
        return -1;
    }
    frameIndex++;
    while (offset < imageSize) {
        uint32_t remaining = imageSize - offset;
        uint16_t chunk = (remaining > MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN) ?
                         (uint16_t)MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN : (uint16_t)remaining;
        if (MiaoyueGuiRs422BuildUploadFrame(frame, frameIndex, &image[offset], chunk) != 0) {
            return -1;
        }
        if (sink(sinkUser, frame, MIAOYUE_GUI_RS422_FRAME_LEN, frameIndex) != 0) {
            return -1;
        }
        offset += chunk;
        frameIndex++;
    }
    return 0;
}

typedef struct
{
    uint32_t count;
    uint8_t first[MIAOYUE_GUI_RS422_FRAME_LEN];
    uint8_t last[MIAOYUE_GUI_RS422_FRAME_LEN];
} MiaoyueGuiSelftestFrameCapture;

typedef struct
{
    const uint8_t* image;
    uint32_t imageSize;
    uint32_t imageCrc;
    uint32_t entryAddress;
    uint32_t appVersion;
    uint32_t offset;
    uint32_t expectedIndex;
} MiaoyueGuiUpgradeStreamVerifier;

typedef struct
{
    uint8_t frame[MIAOYUE_GUI_RS422_FRAME_LEN];
    uint32_t offset;
} MiaoyueGuiRs422Collector;

typedef struct
{
    char portName[32];
    uint32_t baud;
} MiaoyueGuiRs422RxConfig;

typedef struct
{
    uint32_t entryAddress;
    uint32_t imageSize;
    uint32_t appVersion;
} MiaoyueGuiUpgradeMeta;

typedef struct
{
    char path[MAX_PATH];
    char portName[32];
    uint32_t baud;
    uint32_t entryAddress;
    uint32_t expectedSize;
    uint32_t appVersion;
} MiaoyueGuiUpgradeConfig;

typedef struct
{
    int success;
    char message[512];
} MiaoyueGuiUpgradeResult;

typedef struct
{
    HANDLE serial;
    uint32_t frameCount;
    uint32_t frameTotal;
} MiaoyueGuiUpgradeSink;

typedef struct
{
    uint16_t id;
    uint8_t dlc;
    uint8_t data[8];
} MiaoyueGuiCanFrame;

typedef struct
{
    MiaoyueGuiCanFrame frames[26];
    uint32_t frameCount;
    uint32_t expectedLength;
} CanTelemetryAssembler;

typedef enum
{
    MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED = -2,
    MIAOYUE_GUI_CAN_ADAPTER_READY = 1
} MiaoyueGuiCanAdapterState;

typedef struct
{
    MiaoyueGuiCanAdapterState state;
    uint8_t mockEnabled;
    void* device;
    uint8_t started;
    uint32_t queueHead;
    uint32_t queueCount;
    MiaoyueGuiCanFrame queue[MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY];
} MiaoyueGuiCanAdapter;

static MiaoyueGuiCanFrame g_canRxQueue[MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY];
static MiaoyueGuiCanAdapter g_sharedCanAdapter;
static CRITICAL_SECTION g_sharedCanAdapterLock;
static LONG g_sharedCanAdapterLockReady;
static LONG g_sharedCanAdapterActive;

static int LoadJtoolCanApi(void);
static int MiaoyueGuiBuildCanCommandFrame(uint8_t command, const char* text,
                                           uint8_t bus,
                                           MiaoyueGuiCanFrame* frames,
                                           uint32_t* frameCount,
                                           char* error, size_t errorSize);
static int MiaoyueGuiCanAdapterOpen(MiaoyueGuiCanAdapter* adapter);
static int MiaoyueGuiCanMockAdapterOpen(MiaoyueGuiCanAdapter* adapter);
static int MiaoyueGuiCanAdapterSend(MiaoyueGuiCanAdapter* adapter,
                                    const MiaoyueGuiCanFrame* frame);
static int MiaoyueGuiCanAdapterReceive(MiaoyueGuiCanAdapter* adapter,
                                       MiaoyueGuiCanFrame* frame);
static void MiaoyueGuiCanAdapterClose(MiaoyueGuiCanAdapter* adapter);
static int SendCanFrameViaSharedAdapter(const MiaoyueGuiCanFrame* frame);
static void CanTelemetryAssemblerReset(CanTelemetryAssembler* assembler);
static int CanTelemetryAssemblerAccept(CanTelemetryAssembler* assembler,
                                       const MiaoyueGuiCanFrame* frame,
                                       uint8_t* out,
                                       uint32_t outSize,
                                       uint32_t* outLength);
static DWORD WINAPI CanRxThread(LPVOID param);

static void MiaoyueGuiRs422CollectorInit(MiaoyueGuiRs422Collector* collector)
{
    if (collector != NULL) {
        (void)memset(collector, 0, sizeof(*collector));
    }
}

static int MiaoyueGuiRs422CollectorAcceptByte(MiaoyueGuiRs422Collector* collector,
                                              uint8_t byte,
                                              uint8_t* outFrame)
{
    static const uint8_t sync[4] = {0x1AU, 0xCFU, 0xFCU, 0x1DU};

    if ((collector == NULL) || (outFrame == NULL)) {
        return 0;
    }
    if (collector->offset < 4U) {
        if (byte == sync[collector->offset]) {
            collector->frame[collector->offset++] = byte;
        } else {
            collector->offset = (byte == sync[0]) ? 1U : 0U;
            if (collector->offset == 1U) {
                collector->frame[0] = byte;
            }
        }
        return 0;
    }
    collector->frame[collector->offset++] = byte;
    if (collector->offset == MIAOYUE_GUI_RS422_FRAME_LEN) {
        (void)memcpy(outFrame, collector->frame, MIAOYUE_GUI_RS422_FRAME_LEN);
        collector->offset = 0U;
        return 1;
    }
    return 0;
}

static int MiaoyueGuiRs422ValidateDownlinkFrame(const uint8_t* frame,
                                                 uint16_t* dataLength,
                                                 uint32_t* frameCount)
{
    uint16_t length;
    uint32_t index;

    if ((frame == NULL) || (ReadBe32(&frame[0]) != MIAOYUE_GUI_RS422_SYNC) ||
        (frame[4] != 0x43U) || (frame[5] != 0x16U) ||
        (frame[9] != 0xAAU) ||
        (frame[895] != MiaoyueGuiChecksumRange(frame, 4U, 894U))) {
        return -1;
    }
    length = ReadBe16(&frame[10]);
    if (length > DT_FRAME_DATA_LEN) {
        return -1;
    }
    for (index = DT_FRAME_PAYLOAD_OFFSET + length;
         index < DT_FRAME_CHECKSUM_OFFSET; index++) {
        if (frame[index] != 0xAAU) {
            return -1;
        }
    }
    if (frameCount != NULL) {
        *frameCount = ((uint32_t)frame[6] << 16U) | ((uint32_t)frame[7] << 8U) | frame[8];
    }
    if (dataLength != NULL) {
        *dataLength = length;
    }
    return 0;
}

static int MiaoyueGuiSelftestFrameSink(void* user,
                                       const uint8_t* frame,
                                       uint32_t length,
                                       uint32_t frameIndex)
{
    MiaoyueGuiSelftestFrameCapture* capture = (MiaoyueGuiSelftestFrameCapture*)user;

    if ((capture == NULL) || (frame == NULL) || (length != MIAOYUE_GUI_RS422_FRAME_LEN) ||
        (frameIndex != capture->count)) {
        return -1;
    }
    if (capture->count == 0U) {
        (void)memcpy(capture->first, frame, MIAOYUE_GUI_RS422_FRAME_LEN);
    }
    (void)memcpy(capture->last, frame, MIAOYUE_GUI_RS422_FRAME_LEN);
    capture->count++;
    return 0;
}

static int MiaoyueGuiVerifyUpgradeFrameSink(void* user,
                                           const uint8_t* frame,
                                           uint32_t length,
                                           uint32_t frameIndex)
{
    MiaoyueGuiUpgradeStreamVerifier* verifier = (MiaoyueGuiUpgradeStreamVerifier*)user;
    uint8_t expectedMetadata[20];
    uint32_t chunk;

    if ((verifier == NULL) || (frame == NULL) ||
        (length != MIAOYUE_GUI_RS422_FRAME_LEN) ||
        (frameIndex != verifier->expectedIndex) ||
        (MiaoyueGuiChecksumRange(frame, 4U, 894U) != frame[895]) ||
        (ReadBe32(&frame[0]) != MIAOYUE_GUI_RS422_SYNC) ||
        (frame[4] != 0x43U) || (frame[5] != 0x2AU) ||
        ((((uint32_t)frame[6] << 16U) | ((uint32_t)frame[7] << 8U) | frame[8]) != frameIndex) ||
        (frame[9] != 0x00U) || (frame[10] != 0x16U)) {
        return -1;
    }
    if (frameIndex == 0U) {
        MiaoyueGuiBuildMetadataPayload(expectedMetadata, verifier->imageSize,
                                       verifier->imageCrc, verifier->entryAddress,
                                       verifier->appVersion);
        if (memcmp(&frame[11], expectedMetadata, sizeof(expectedMetadata)) != 0) {
            return -1;
        }
    } else {
        chunk = verifier->imageSize - verifier->offset;
        if (chunk > MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN) {
            chunk = MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN;
        }
        if ((chunk == 0U) ||
            (memcmp(&frame[11], &verifier->image[verifier->offset], chunk) != 0)) {
            return -1;
        }
        verifier->offset += chunk;
    }
    verifier->expectedIndex++;
    return 0;
}

static int MiaoyueGuiVerifyUpgradeFrameStream(const uint8_t* image,
                                              uint32_t imageSize,
                                              uint32_t imageCrc,
                                              uint32_t entryAddress,
                                              uint32_t appVersion)
{
    MiaoyueGuiUpgradeStreamVerifier verifier;

    if ((image == NULL) && (imageSize != 0U)) {
        return -1;
    }
    (void)memset(&verifier, 0, sizeof(verifier));
    verifier.image = image;
    verifier.imageSize = imageSize;
    verifier.imageCrc = imageCrc;
    verifier.entryAddress = entryAddress;
    verifier.appVersion = appVersion;
    if (MiaoyueGuiStreamUpgradeFrames(image, imageSize, imageCrc, entryAddress, appVersion,
                                      MiaoyueGuiVerifyUpgradeFrameSink,
                                      &verifier) != 0) {
        return -1;
    }
    return ((verifier.offset == imageSize) &&
            (verifier.expectedIndex == MiaoyueGuiEstimateUploadFrameCount(imageSize))) ? 0 : -1;
}

static int MiaoyueGuiLoadFile(const char* path, uint8_t** data, uint32_t* length,
                              char* error, size_t errorSize)
{
    FILE* file;
    long size;
    uint8_t* buffer;

    if ((path == NULL) || (path[0] == '\0') || (data == NULL) || (length == NULL)) {
        (void)snprintf(error, errorSize, "missing APP image path");
        return -1;
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        (void)snprintf(error, errorSize, "open failed: %s", path);
        return -1;
    }
    if ((fseek(file, 0, SEEK_END) != 0) || ((size = ftell(file)) <= 0L) ||
        (fseek(file, 0, SEEK_SET) != 0)) {
        fclose(file);
        (void)snprintf(error, errorSize, "invalid or empty APP image: %s", path);
        return -1;
    }
    buffer = (uint8_t*)malloc((size_t)size);
    if (buffer == NULL) {
        fclose(file);
        (void)snprintf(error, errorSize, "out of memory reading APP image");
        return -1;
    }
    if (fread(buffer, 1U, (size_t)size, file) != (size_t)size) {
        free(buffer);
        fclose(file);
        (void)snprintf(error, errorSize, "read failed: %s", path);
        return -1;
    }
    fclose(file);
    *data = buffer;
    *length = (uint32_t)size;
    return 0;
}

static int MiaoyueGuiBuildMetaPath(const char* imagePath, char* metaPath, size_t metaPathSize)
{
    const char* slash;
    char* dot;

    if ((imagePath == NULL) || (imagePath[0] == '\0') ||
        (metaPath == NULL) || (metaPathSize == 0U)) {
        return -1;
    }
    if (snprintf(metaPath, metaPathSize, "%s", imagePath) >= (int)metaPathSize) {
        return -1;
    }
    slash = strrchr(metaPath, '\\');
    if (slash == NULL) {
        slash = strrchr(metaPath, '/');
    }
    dot = strrchr(metaPath, '.');
    if ((dot == NULL) || ((slash != NULL) && (dot < slash))) {
        return -1;
    }
    if ((size_t)(dot - metaPath) + 6U >= metaPathSize) {
        return -1;
    }
    (void)strcpy(dot, ".meta");
    return 0;
}

static int MiaoyueGuiParseMetaU32(const char* value, uint32_t* out)
{
    char* end = NULL;
    unsigned long parsed;

    if ((value == NULL) || (out == NULL)) {
        return -1;
    }
    while ((*value != '\0') && isspace((unsigned char)*value)) {
        value++;
    }
    parsed = strtoul(value, &end, 0);
    while ((end != NULL) && (*end != '\0') && isspace((unsigned char)*end)) {
        end++;
    }
    if ((end == value) || (end == NULL) || (*end != '\0') || (parsed > 0xFFFFFFFFUL)) {
        return -1;
    }
    *out = (uint32_t)parsed;
    return 0;
}

static int MiaoyueGuiLoadUpgradeMeta(const char* imagePath, MiaoyueGuiUpgradeMeta* meta,
                                     char* error, size_t errorSize)
{
    char metaPath[MAX_PATH];
    char line[160];
    FILE* file;
    int hasEntry = 0;
    int hasSize = 0;
    int hasVersion = 0;

    if ((meta == NULL) || (MiaoyueGuiBuildMetaPath(imagePath, metaPath, sizeof(metaPath)) != 0)) {
        (void)snprintf(error, errorSize, "missing app.meta path for selected app.bin");
        return -1;
    }
    (void)memset(meta, 0, sizeof(*meta));
    file = fopen(metaPath, "r");
    if (file == NULL) {
        (void)snprintf(error, errorSize, "missing APP metadata file: %s", metaPath);
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char* equal = strchr(line, '=');
        char* value;
        if (equal == NULL) {
            continue;
        }
        *equal = '\0';
        value = equal + 1;
        value[strcspn(value, "\r\n")] = '\0';
        if (strcmp(line, "entry") == 0) {
            if (MiaoyueGuiParseMetaU32(value, &meta->entryAddress) != 0) {
                fclose(file);
                (void)snprintf(error, errorSize, "invalid entry in APP metadata: %s", metaPath);
                return -1;
            }
            hasEntry = 1;
        } else if (strcmp(line, "size") == 0) {
            if (MiaoyueGuiParseMetaU32(value, &meta->imageSize) != 0) {
                fclose(file);
                (void)snprintf(error, errorSize, "invalid size in APP metadata: %s", metaPath);
                return -1;
            }
            hasSize = 1;
        } else if (strcmp(line, "version") == 0) {
            if (MiaoyueGuiParseMetaU32(value, &meta->appVersion) != 0) {
                fclose(file);
                (void)snprintf(error, errorSize, "invalid version in APP metadata: %s", metaPath);
                return -1;
            }
            hasVersion = 1;
        }
    }
    fclose(file);
    if ((hasEntry == 0) || (hasSize == 0) || (hasVersion == 0) ||
        (meta->entryAddress == 0U) || (meta->imageSize == 0U)) {
        (void)snprintf(error, errorSize, "APP metadata must contain nonzero entry, size, and version: %s", metaPath);
        return -1;
    }
    return 0;
}

static uint32_t TickMs(void)
{
#ifdef _WIN32
    return GetTickCount();
#else
    return 0U;
#endif
}

static int IsLeapYear(uint32_t year)
{
    return (((year % 4U) == 0U) && (((year % 100U) != 0U) || ((year % 400U) == 0U))) ? 1 : 0;
}

static void FormatDtTimestamp(uint32_t seconds, char* out, size_t outSize)
{
    static const uint8_t monthDays[12] = {31U, 28U, 31U, 30U, 31U, 30U,
                                          31U, 31U, 30U, 31U, 30U, 31U};
    uint32_t days = seconds / 86400UL;
    uint32_t daySeconds = seconds % 86400UL;
    uint32_t year = 2009UL;
    uint32_t month = 0U;
    uint32_t hour = daySeconds / 3600UL;
    uint32_t minute = (daySeconds % 3600UL) / 60UL;
    uint32_t second = daySeconds % 60UL;

    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    while (days >= (uint32_t)(IsLeapYear(year) ? 366U : 365U)) {
        days -= (uint32_t)(IsLeapYear(year) ? 366U : 365U);
        year++;
    }
    while (month < 12U) {
        uint32_t dim = monthDays[month];
        if ((month == 1U) && (IsLeapYear(year) != 0)) {
            dim++;
        }
        if (days < dim) {
            break;
        }
        days -= dim;
        month++;
    }
    (void)snprintf(out, outSize, "%04lu-%02lu-%02lu %02lu:%02lu:%02lu",
                   (unsigned long)year, (unsigned long)(month + 1U),
                   (unsigned long)(days + 1U), (unsigned long)hour,
                   (unsigned long)minute, (unsigned long)second);
}

static int Spi2ReadDelayMs(uint32_t frameOffset)
{
    return (frameOffset == 0U) ? SPI2_IDLE_DELAY_MS : FIXED_SPI2_DELAY_MS;
}

static const char* Spi1ToggleButtonText(int running)
{
    return (running != 0) ? "Stop CAN RX" : "Start CAN RX";
}

static const char* Spi2ToggleButtonText(int running)
{
    return (running != 0) ? "Stop RS422 RX" : "Start RS422 RX";
}

static const char* LongRunButtonText(int running)
{
    return (running != 0) ? "Stop ER-07/FL-12" : "ER-07/FL-12 Loop";
}

static const char* ReportRunButtonText(int running)
{
    return (running != 0) ? "Stop Report Tests" : "Run Report Tests";
}

static void ReadReportRunConfigFromUi(ReportRunConfig* config)
{
    char baudText[32];
    uint32_t baud;

    if (config == NULL) {
        return;
    }
    (void)memset(config, 0, sizeof(*config));
    GetWindowTextA(g_app.uartPort, config->uartPort, sizeof(config->uartPort));
    GetWindowTextA(g_app.spi2Device, config->rs422Port, sizeof(config->rs422Port));
    GetWindowTextA(g_app.uartBaud, baudText, sizeof(baudText));
    baud = (uint32_t)strtoul(baudText, NULL, 10);
    config->uartBaud = (baud == 0U) ? DEFAULT_UART_BAUD : baud;
    config->spi1Index = SelectedComboIndex(g_app.spi1Device);
    config->spi2Index = SelectedComboIndex(g_app.spi2Device);
}

static void UpdateSpiToggleButtons(void)
{
#ifdef _WIN32
    if (g_app.spi1Toggle != NULL) {
        SetWindowTextA(g_app.spi1Toggle,
                       Spi1ToggleButtonText(
                           InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0));
    }
    if (g_app.spi2Toggle != NULL) {
        SetWindowTextA(g_app.spi2Toggle,
                       Spi2ToggleButtonText(
                           InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0));
    }
    if (g_app.longRun != NULL) {
        SetWindowTextA(g_app.longRun,
                       LongRunButtonText(
                           InterlockedCompareExchange(&g_app.longRunActive, 1, 1) != 0));
    }
    if (g_app.reportRun != NULL) {
        SetWindowTextA(g_app.reportRun,
                       ReportRunButtonText(
                           InterlockedCompareExchange(&g_app.reportRunActive, 1, 1) != 0));
    }
#endif
}

static void RequestSpiToggleRefresh(void)
{
#ifdef _WIN32
    if (g_app.hwnd != NULL) {
        (void)PostMessageA(g_app.hwnd, WM_APP_REFRESH_TOGGLES, 0, 0);
    }
#endif
}

static void ClearSpi2MonitorState(void)
{
    InterlockedExchange(&g_app.spi2Run, 0);
    InterlockedExchange(&g_app.spi2CaptureRequest, 0);
    InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
    InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
}

static int Spi2CaptureShouldContinue(uint32_t framesThisCapture, uint32_t idleMs,
                                     int continuousCapture)
{
    if (framesThisCapture >= SPI2_CAPTURE_MAX_FRAMES) {
        return 0;
    }
    if (continuousCapture != 0) {
        return 1;
    }
    if (idleMs >= SPI2_CAPTURE_IDLE_TIMEOUT_MS) {
        return 0;
    }
    return 1;
}

static int Spi1TelemetryShouldSuspendForSpi2(int hasQueuedCommand)
{
    return ((hasQueuedCommand == 0) &&
            (InterlockedCompareExchange(&g_app.spi1SuspendForSpi2, 1, 1) != 0))
               ? 1
               : 0;
}

static int Spi2CaptureAcceptByte(uint8_t* frame, uint32_t* offset, uint8_t rxByte)
{
    if ((*offset == 0U) && (rxByte == 0xCFU)) {
        frame[0] = 0x1AU;
        frame[1] = 0xCFU;
        *offset = 2U;
        return 0;
    }
    if (*offset == 0U) {
        if (rxByte == 0x1AU) {
            frame[(*offset)++] = rxByte;
        }
        return 0;
    }
    frame[(*offset)++] = rxByte;
    if ((*offset == 2U) && (frame[1] != 0xCFU)) {
        *offset = (rxByte == 0x1AU) ? 1U : 0U;
        frame[0] = (*offset == 1U) ? rxByte : 0U;
        return 0;
    }
    if ((*offset == 3U) && (frame[2] != 0xFCU)) {
        *offset = (rxByte == 0x1AU) ? 1U : 0U;
        frame[0] = (*offset == 1U) ? rxByte : 0U;
        return 0;
    }
    if ((*offset == 4U) && (frame[3] != 0x1DU)) {
        *offset = (rxByte == 0x1AU) ? 1U : 0U;
        frame[0] = (*offset == 1U) ? rxByte : 0U;
        return 0;
    }
    return (*offset >= DT_FRAME_LEN) ? 1 : 0;
}

static void BuildCommand(uint8_t* tx, uint8_t command)
{
    (void)memset(tx, 0, TM_LEN);
    tx[0] = 0x76U;
    tx[1] = 0x25U;
    tx[2] = command;
}

static void FinishCommand(uint8_t* tx)
{
    tx[9] = Checksum8(tx, 2U, 8U);
}

static void BuildDataTransferCommand(uint8_t* tx, uint8_t enable)
{
    BuildCommand(tx, 0x09U);
    tx[3] = enable;
    FinishCommand(tx);
}

static int IsDataTransferCommandFrame(const uint8_t* tx, uint32_t txLength)
{
    uint8_t expected[TM_LEN];

    if ((tx == NULL) || (txLength != RC_LEN)) {
        return 0;
    }
    BuildDataTransferCommand(expected, 1U);
    return (memcmp(tx, expected, RC_LEN) == 0) ? 1 : 0;
}

static int GetDataTransferCommandSwitch(const uint8_t* tx, uint32_t txLength,
                                        uint8_t* enable)
{
    uint8_t expected[TM_LEN];

    if ((tx == NULL) || (txLength != RC_LEN) || (enable == NULL)) {
        return 0;
    }
    BuildDataTransferCommand(expected, 1U);
    if (memcmp(tx, expected, RC_LEN) == 0) {
        *enable = 1U;
        return 1;
    }
    BuildDataTransferCommand(expected, 0U);
    if (memcmp(tx, expected, RC_LEN) == 0) {
        *enable = 0U;
        return 1;
    }
    return 0;
}

static void ApplySpi2CaptureStateForCommand(const uint8_t* tx, uint32_t txLength,
                                            uint8_t requestSpi2Capture)
{
    uint8_t dataTransferSwitch = 0U;

    if (GetDataTransferCommandSwitch(tx, txLength, &dataTransferSwitch) != 0) {
        if (dataTransferSwitch != 0U) {
            InterlockedExchange(&g_app.spi2ContinuousCapture, 1);
            if (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0) {
                InterlockedExchange(&g_app.spi1SuspendForSpi2, 1);
                InterlockedExchange(&g_app.spi2CaptureRequest, 1);
            }
        } else {
            InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
            InterlockedExchange(&g_app.spi2CaptureRequest, 0);
            InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
        }
    } else if ((requestSpi2Capture != 0U) &&
               (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0)) {
        InterlockedExchange(&g_app.spi1SuspendForSpi2, 1);
        InterlockedExchange(&g_app.spi2CaptureRequest, 1);
    }
}

static int BufferAppend(ByteBuffer* buffer, const uint8_t* data, uint32_t length)
{
    uint8_t* resized;
    uint32_t capacity;

    if ((buffer == NULL) || ((data == NULL) && (length != 0U))) {
        return -1;
    }
    if (length == 0U) {
        return 0;
    }
    if ((buffer->length + length) > buffer->capacity) {
        capacity = (buffer->capacity == 0U) ? 1024U : buffer->capacity;
        while ((buffer->length + length) > capacity) {
            capacity *= 2U;
        }
        resized = (uint8_t*)realloc(buffer->data, capacity);
        if (resized == NULL) {
            return -1;
        }
        buffer->data = resized;
        buffer->capacity = capacity;
    }
    (void)memcpy(&buffer->data[buffer->length], data, length);
    buffer->length += length;
    return 0;
}

static int FrameIndexAppend(FrameIndexBuffer* buffer, uint32_t frameIndex, uint32_t count)
{
    uint32_t* resized;
    uint32_t capacity;
    uint32_t i;

    if (buffer == NULL) {
        return -1;
    }
    if (count == 0U) {
        return 0;
    }
    if ((buffer->length + count) > buffer->capacity) {
        capacity = (buffer->capacity == 0U) ? 1024U : buffer->capacity;
        while ((buffer->length + count) > capacity) {
            capacity *= 2U;
        }
        resized = (uint32_t*)realloc(buffer->data, (size_t)capacity * sizeof(buffer->data[0]));
        if (resized == NULL) {
            return -1;
        }
        buffer->data = resized;
        buffer->capacity = capacity;
    }
    for (i = 0U; i < count; i++) {
        buffer->data[buffer->length + i] = frameIndex;
    }
    buffer->length += count;
    return 0;
}

static void ResetRecordStream(RecordStream* stream)
{
    if (stream != NULL) {
        stream->pending.length = 0U;
        stream->pendingFrames.length = 0U;
        stream->nextIndex = 0U;
        stream->lastRecordStartFrame = 0U;
        stream->lastRecordEndFrame = 0U;
        stream->lastRecordBytes = 0U;
    }
}

static void FormatHex(char* out, size_t outSize, const uint8_t* data, uint32_t len)
{
    uint32_t i;
    size_t used = 0U;

    if (outSize == 0U) {
        return;
    }
    out[0] = '\0';
    for (i = 0U; i < len; i++) {
        int written = snprintf(&out[used], outSize - used, "%s%02X", (i == 0U) ? "" : " ", data[i]);
        if ((written < 0) || ((size_t)written >= (outSize - used))) {
            out[outSize - 1U] = '\0';
            return;
        }
        used += (size_t)written;
    }
}

static void FormatRawDtFrameLog(char* out, size_t outSize, uint32_t frameIndex,
                                uint32_t seq, const uint8_t* frame)
{
    int used;

    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    out[0] = '\0';
    if (frame == NULL) {
        (void)snprintf(out, outSize, "RAW frame=%lu seq=%lu len=0 hex=",
                       (unsigned long)frameIndex, (unsigned long)seq);
        return;
    }
    used = snprintf(out, outSize, "RAW frame=%lu seq=%lu len=%u hex=",
                    (unsigned long)frameIndex, (unsigned long)seq, DT_FRAME_LEN);
    if ((used < 0) || ((size_t)used >= outSize)) {
        out[outSize - 1U] = '\0';
        return;
    }
    FormatHex(&out[used], outSize - (size_t)used, frame, DT_FRAME_LEN);
}

static void BuildDailyLogPath(char* out, size_t outSize, const char* prefix,
                              int year, int month, int day)
{
    (void)snprintf(out, outSize, "logs\\%s_%04d%02d%02d.log",
                   prefix, year, month, day);
}

static int FormatTimestampedLog(char* out, size_t outSize, const char* timestamp,
                                const char* text)
{
    const char* p = text;
    size_t used = 0U;

    if ((out == NULL) || (outSize == 0U) || (timestamp == NULL) || (text == NULL)) {
        return -1;
    }
    out[0] = '\0';
    while (*p != '\0') {
        const char* lineEnd = strpbrk(p, "\r\n");
        size_t lineLen = (lineEnd == NULL) ? strlen(p) : (size_t)(lineEnd - p);
        int written;

        if (lineLen == 0U) {
            while ((*p == '\r') || (*p == '\n')) {
                p++;
            }
            continue;
        }
        written = snprintf(&out[used], outSize - used, "%s %.*s\r\n",
                           timestamp, (int)lineLen, p);
        if ((written < 0) || ((size_t)written >= (outSize - used))) {
            out[outSize - 1U] = '\0';
            return -1;
        }
        used += (size_t)written;
        p += lineLen;
        while ((*p == '\r') || (*p == '\n')) {
            p++;
        }
    }
    return 0;
}

static void GetCurrentTimestamp(char* timestamp, size_t timestampSize,
                                int* year, int* month, int* day)
{
    time_t now = time(NULL);
    struct tm* local = localtime(&now);

    if (local == NULL) {
        (void)snprintf(timestamp, timestampSize, "0000-00-00 00:00:00");
        *year = 0;
        *month = 0;
        *day = 0;
        return;
    }
    *year = local->tm_year + 1900;
    *month = local->tm_mon + 1;
    *day = local->tm_mday;
    (void)snprintf(timestamp, timestampSize, "%04d-%02d-%02d %02d:%02d:%02d",
                   *year, *month, *day,
                   local->tm_hour, local->tm_min, local->tm_sec);
}

static void WriteDailyLogFile(const char* prefix, const char* text)
{
#ifdef _WIN32
    char timestamp[32];
    char path[160];
    int year;
    int month;
    int day;
    FILE* file;

    GetCurrentTimestamp(timestamp, sizeof(timestamp), &year, &month, &day);
    BuildDailyLogPath(path, sizeof(path), prefix, year, month, day);
    (void)CreateDirectoryA("logs", NULL);
    file = fopen(path, "ab");
    if (file == NULL) {
        return;
    }
    (void)fwrite(text, 1U, strlen(text), file);
    (void)fclose(file);
#else
    (void)prefix;
    (void)text;
#endif
}

static void ReportTableAdd(ReportTable* table, const char* id, const char* item,
                           const char* result, const char* detail)
{
    ReportRow* row;

    if ((table == NULL) || (table->count >= (sizeof(table->rows) / sizeof(table->rows[0])))) {
        return;
    }
    row = &table->rows[table->count++];
    (void)snprintf(row->id, sizeof(row->id), "%s", id);
    (void)snprintf(row->item, sizeof(row->item), "%s", item);
    (void)snprintf(row->result, sizeof(row->result), "%s", result);
    (void)snprintf(row->detail, sizeof(row->detail), "%s", detail);
    if (strcmp(result, "PASS") == 0) {
        table->pass++;
    } else if (strcmp(result, "FAILED") == 0) {
        table->failed++;
    } else if (strncmp(result, "SKIP", 4U) == 0) {
        table->skip++;
    }
    if ((g_app.hwnd != NULL) && (InterlockedCompareExchange(&g_app.reportRunActive, 1, 1) != 0)) {
        PostLog(ReportLogTargetForId(id), "REPORT %s %s: %s - %s", id, item, result, detail);
        ReportUpdateProgress(table);
    }
}

static uint32_t ReportTableCountId(const ReportTable* table, const char* id)
{
    uint32_t count = 0U;
    uint32_t i;

    if ((table == NULL) || (id == NULL)) {
        return 0U;
    }
    for (i = 0U; i < table->count; i++) {
        if (strcmp(table->rows[i].id, id) == 0) {
            count++;
        }
    }
    return count;
}

static const ReportRow* ReportTableFindRow(const ReportTable* table, const char* id)
{
    uint32_t i;

    if ((table == NULL) || (id == NULL)) {
        return NULL;
    }
    for (i = 0U; i < table->count; i++) {
        if (strcmp(table->rows[i].id, id) == 0) {
            return &table->rows[i];
        }
    }
    return NULL;
}

static void ReportTableAddIfMissing(ReportTable* table, const char* id,
                                    const char* item, const char* result,
                                    const char* detail)
{
    if (ReportTableCountId(table, id) == 0U) {
        ReportTableAdd(table, id, item, result, detail);
    }
}

static void ReportEscapeCell(char* out, size_t outSize, const char* text)
{
    size_t used = 0U;
    const char* p = (text == NULL) ? "" : text;

    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    out[0] = '\0';
    while ((*p != '\0') && ((used + 2U) < outSize)) {
        char ch = *p++;
        if (ch == '|') {
            out[used++] = '/';
        } else if ((ch == '\r') || (ch == '\n')) {
            if ((used == 0U) || (out[used - 1U] != ' ')) {
                out[used++] = ' ';
            }
        } else {
            out[used++] = ch;
        }
    }
    out[used] = '\0';
}

static int ReportFormatMarkdownRow(char* out, size_t outSize, const ReportRow* row)
{
    char id[32];
    char item[128];
    char result[32];
    char detail[320];

    if ((out == NULL) || (outSize == 0U) || (row == NULL)) {
        return -1;
    }
    ReportEscapeCell(id, sizeof(id), row->id);
    ReportEscapeCell(item, sizeof(item), row->item);
    ReportEscapeCell(result, sizeof(result), row->result);
    ReportEscapeCell(detail, sizeof(detail), row->detail);
    return (snprintf(out, outSize, "| %s | %s | %s | %s |\r\n",
                     id, item, result, detail) > 0) ? 0 : -1;
}

static int ReportWriteMarkdown(const char* path, const ReportTable* table,
                               const ReportRunConfig* config)
{
    static const char* reportChannelText = "real CAN RS422 communication";
    FILE* file;
    uint32_t sectionIndex;
    uint32_t itemIndex;
    char row[560];
    ReportRow missing;
    const ReportRow* reportRow;

    if ((path == NULL) || (table == NULL) || (config == NULL)) {
        return -1;
    }
    file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }
    (void)fprintf(file, "# 载荷基带软件测试报告\r\n\r\n");
    (void)fprintf(file, "## 一、测试概况\r\n\r\n");
    (void)fprintf(file, "| 项目 | 内容 |\r\n| --- | --- |\r\n");
    (void)fprintf(file, "| 被测对象 | TMS570LS3137 载荷基带软件 |\r\n");
    (void)fprintf(file, "| 测试版本号 | %s |\r\n", REPORT_TEST_VERSION);
    (void)fprintf(file, "| 测试工具版本号 | %s |\r\n", REPORT_TOOL_VERSION);
    (void)fprintf(file, "| 测试开始时间 | %s |\r\n", config->startTime[0] != '\0' ? config->startTime : "未记录");
    (void)fprintf(file, "| 测试结束时间 | %s |\r\n", config->endTime[0] != '\0' ? config->endTime : "未记录");
    (void)fprintf(file, "| 测试环境 | PC运行Miaoyue CAN/RS422 Payload Tool，通过CAN和RS422连接DUT |\r\n");
    (void)fprintf(file, "| 测试环境与真实环境差异 | 当前CAN适配器SDK未配置时仅记录封装帧；RS422通过Windows串口发送/接收896字节协议帧，需整机复测确认 |\r\n");
    (void)fprintf(file, "| 测试依据 | `载荷基带软件测试方案_v0.5.md`、`妙月卫星载荷概要设计方案 - v0.4.md`、`AT指令.md` |\r\n");
    (void)fprintf(file, "| UART | %s @ %lu |\r\n",
                  config->uartPort, (unsigned long)config->uartBaud);
    (void)fprintf(file, "| CAN/RS422选择 | CAN adapter=%d, RS422 COM=%s |\r\n",
                  config->spi1Index, config->rs422Port);
    (void)fprintf(file, "| 汇总 | PASS=%lu FAILED=%lu SKIP=%lu TOTAL=%lu |\r\n\r\n",
                  (unsigned long)table->pass, (unsigned long)table->failed,
                  (unsigned long)table->skip, (unsigned long)table->count);

    (void)fprintf(file, "## 二、通用记录要求\r\n\r\n");
    (void)fprintf(file, "| 项目 | 要求 |\r\n| --- | --- |\r\n");
    (void)fprintf(file, "| 真实结果 | 记录工具日志、串口日志、遥测字段、数传数据和外部仪器结果等客观现象。 |\r\n");
    (void)fprintf(file, "| 判定 | 自动执行项仅在%s和必要遥测回读满足预期时填写PASS；未执行或需外部设备项填写SKIP/人工测试。 |\r\n",
                  reportChannelText);
    (void)fprintf(file, "| 失败记录 | FAILED项需结合raw日志记录失败时间、操作步骤、复现次数和初步原因。 |\r\n\r\n");

    (void)fprintf(file, "## 三、单元测试记录\r\n\r\n");
    for (sectionIndex = 0U; sectionIndex < (sizeof(REPORT_SECTIONS) / sizeof(REPORT_SECTIONS[0])); sectionIndex++) {
        (void)fprintf(file, "%s\r\n\r\n", REPORT_SECTIONS[sectionIndex].title);
        (void)fprintf(file, "| 编号 | 测试项 | 结果 | 详情 |\r\n| --- | --- | --- | --- |\r\n");
        for (itemIndex = 0U; itemIndex < REPORT_SECTIONS[sectionIndex].count; itemIndex++) {
            reportRow = ReportTableFindRow(table, REPORT_SECTIONS[sectionIndex].items[itemIndex].id);
            if (reportRow == NULL) {
                (void)memset(&missing, 0, sizeof(missing));
                (void)snprintf(missing.id, sizeof(missing.id), "%s", REPORT_SECTIONS[sectionIndex].items[itemIndex].id);
                (void)snprintf(missing.item, sizeof(missing.item), "%s", REPORT_SECTIONS[sectionIndex].items[itemIndex].item);
                (void)snprintf(missing.result, sizeof(missing.result), "SKIP");
                (void)snprintf(missing.detail, sizeof(missing.detail), "报告生成时未产生该项自动结果");
                reportRow = &missing;
            }
            if (ReportFormatMarkdownRow(row, sizeof(row), reportRow) == 0) {
                (void)fwrite(row, 1U, strlen(row), file);
            }
        }
        (void)fprintf(file, "\r\n");
    }
    (void)fclose(file);
    return 0;
}

static const char* ReportMissingAutomatedResourceResult(int selectedButOpenFailed)
{
    return (selectedButOpenFailed != 0) ? "FAILED" : "SKIP";
}

static const char* ReportCanAdapterResourceDetail(int adapterOpenFailed)
{
    return (adapterOpenFailed != 0) ? REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL : REPORT_CAN_ADAPTER_MISSING_DETAIL;
}

static int EnsureDirectory(const char* path)
{
#ifdef _WIN32
    if (CreateDirectoryA(path, NULL) == 0) {
        return (GetLastError() == ERROR_ALREADY_EXISTS) ? 0 : -1;
    }
    return 0;
#else
    (void)path;
    return -1;
#endif
}

static int BuildReportPath(char* out, size_t outSize, const char* prefix,
                           const char* ext)
{
    time_t now;
    struct tm* local;
#ifdef _WIN32
    char reportDir[MAX_PATH];
    char* slash;
#endif

    if ((out == NULL) || (outSize == 0U)) {
        return -1;
    }
    now = time(NULL);
    local = localtime(&now);
    if (local == NULL) {
        return -1;
    }
#ifdef _WIN32
    reportDir[0] = '\0';
    (void)GetModuleFileNameA(NULL, reportDir, sizeof(reportDir));
    slash = strrchr(reportDir, '\\');
    if (slash == NULL) {
        (void)snprintf(reportDir, sizeof(reportDir), "reports");
    } else {
        slash[1] = '\0';
        (void)strncat(reportDir, "reports", sizeof(reportDir) - strlen(reportDir) - 1U);
    }
    if (EnsureDirectory(reportDir) != 0) {
        return -1;
    }
    (void)snprintf(out, outSize, "%s\\%s_%04d%02d%02d_%02lu%02lu%02lu.%s",
                   reportDir,
#else
    if (EnsureDirectory("reports") != 0) {
        return -1;
    }
    (void)snprintf(out, outSize, "reports\\%s_%04d%02d%02d_%02lu%02lu%02lu.%s",
#endif
                   prefix, local->tm_year + 1900, local->tm_mon + 1, local->tm_mday,
                   (unsigned long)local->tm_hour,
                   (unsigned long)local->tm_min,
                   (unsigned long)local->tm_sec, ext);
    return 0;
}

static HANDLE SerialOpen(const char* portName, uint32_t baud)
{
#ifdef _WIN32
    char path[64];
    HANDLE handle;
    DCB dcb;
    COMMTIMEOUTS timeouts;

    if ((portName == NULL) || (portName[0] == '\0')) {
        return INVALID_HANDLE_VALUE;
    }
    (void)snprintf(path, sizeof(path), "\\\\.\\%s", portName);
    handle = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                         OPEN_EXISTING, 0, NULL);
    if (handle == INVALID_HANDLE_VALUE) {
        return INVALID_HANDLE_VALUE;
    }
    (void)memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if ((GetCommState(handle, &dcb) == 0) ||
        (SetupComm(handle, 4096, 4096) == 0)) {
        CloseHandle(handle);
        return INVALID_HANDLE_VALUE;
    }
    dcb.BaudRate = baud;
    dcb.ByteSize = 8U;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fErrorChar = FALSE;
    dcb.fNull = FALSE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fAbortOnError = FALSE;
    if (SetCommState(handle, &dcb) == 0) {
        CloseHandle(handle);
        return INVALID_HANDLE_VALUE;
    }
    (void)memset(&timeouts, 0, sizeof(timeouts));
    timeouts.ReadIntervalTimeout = 20U;
    timeouts.ReadTotalTimeoutMultiplier = 1U;
    timeouts.ReadTotalTimeoutConstant = 200U;
    timeouts.WriteTotalTimeoutMultiplier = 1U;
    timeouts.WriteTotalTimeoutConstant = 200U;
    if (SetCommTimeouts(handle, &timeouts) == 0) {
        CloseHandle(handle);
        return INVALID_HANDLE_VALUE;
    }
    (void)PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return handle;
#else
    (void)portName;
    (void)baud;
    return NULL;
#endif
}

static int SerialDrainOutput(HANDLE handle)
{
#ifdef _WIN32
    uint32_t start = TickMs();

    if ((handle == INVALID_HANDLE_VALUE) || (FlushFileBuffers(handle) == 0)) {
        return -1;
    }
    for (;;) {
        DWORD errors = 0U;
        COMSTAT status;

        (void)memset(&status, 0, sizeof(status));
        if ((ClearCommError(handle, &errors, &status) == 0) || (errors != 0U)) {
            return -1;
        }
        if (status.cbOutQue == 0U) {
            return 0;
        }
        if ((TickMs() - start) >= MIAOYUE_GUI_SERIAL_DRAIN_TIMEOUT_MS) {
            return -1;
        }
        Sleep(1U);
    }
#else
    (void)handle;
    return -1;
#endif
}

static int SerialWriteAll(HANDLE handle, const uint8_t* data, uint32_t length)
{
#ifdef _WIN32
    uint32_t offset = 0U;

    if ((handle == INVALID_HANDLE_VALUE) || ((data == NULL) && (length != 0U))) {
        return -1;
    }
    while (offset < length) {
        DWORD written = 0;
        DWORD chunk = (DWORD)(length - offset);
        if ((WriteFile(handle, &data[offset], chunk, &written, NULL) == 0) ||
            (written == 0U)) {
            return -1;
        }
        offset += (uint32_t)written;
    }
    return SerialDrainOutput(handle);
#else
    (void)handle;
    (void)data;
    (void)length;
    return -1;
#endif
}

static uint32_t MiaoyueGuiRs422FrameDelayMs(uint32_t frameIndex)
{
    if (frameIndex == 0U) {
        return 0U;
    }
    return (frameIndex == 1U) ? MIAOYUE_GUI_RS422_METADATA_DELAY_MS :
                                MIAOYUE_GUI_RS422_FRAME_DELAY_MS;
}

static int MiaoyueGuiSerialFrameSink(void* user,
                                     const uint8_t* frame,
                                     uint32_t length,
                                     uint32_t frameIndex)
{
    MiaoyueGuiUpgradeSink* sink = (MiaoyueGuiUpgradeSink*)user;
    uint32_t delayMs = MiaoyueGuiRs422FrameDelayMs(frameIndex);

    if (sink == NULL) {
        return -1;
    }
    if (delayMs != 0U) {
        Sleep((DWORD)delayMs);
    }
    if (SerialWriteAll(sink->serial, frame, length) != 0) {
        return -1;
    }
    sink->frameCount++;
    (void)PostMessageA(g_app.hwnd, WM_APP_UPGRADE_PROGRESS,
                       (WPARAM)sink->frameCount, (LPARAM)sink->frameTotal);
    return 0;
}

static int SerialSendLine(HANDLE handle, const char* line)
{
#ifdef _WIN32
    DWORD written = 0;
    char text[1200];

    if ((handle == INVALID_HANDLE_VALUE) || (line == NULL)) {
        return -1;
    }
    (void)snprintf(text, sizeof(text), "%s\r\n", line);
    return (WriteFile(handle, text, (DWORD)strlen(text), &written, NULL) != 0) ? 0 : -1;
#else
    (void)handle;
    (void)line;
    return -1;
#endif
}

static int SerialReadAvailable(HANDLE handle, char* out, uint32_t outSize,
                               uint32_t timeoutMs)
{
#ifdef _WIN32
    uint32_t start = TickMs();
    uint32_t used = 0U;

    if ((handle == INVALID_HANDLE_VALUE) || (out == NULL) || (outSize == 0U)) {
        return -1;
    }
    out[0] = '\0';
    while ((TickMs() - start) < timeoutMs) {
        DWORD got = 0;
        if (ReadFile(handle, &out[used], (DWORD)(outSize - used - 1U), &got, NULL) == 0) {
            return -1;
        }
        if (got != 0U) {
            used += got;
            out[used] = '\0';
            if (used >= (outSize - 1U)) {
                break;
            }
        } else {
            Sleep(20);
        }
    }
    return (int)used;
#else
    (void)handle;
    (void)out;
    (void)outSize;
    (void)timeoutMs;
    return -1;
#endif
}

static void SerialDrain(HANDLE handle)
{
#ifdef _WIN32
    if (handle != INVALID_HANDLE_VALUE) {
        (void)PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
    }
#else
    (void)handle;
#endif
}

static void FormatAtCommandSummary(const char* atCommand, char* out, size_t outSize)
{
    size_t length;

    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    out[0] = '\0';
    if (atCommand == NULL) {
        return;
    }
    length = strlen(atCommand);
    if (length <= REPORT_DETAIL_AT_SUMMARY_CHARS) {
        (void)snprintf(out, outSize, "%s", atCommand);
    } else {
        (void)snprintf(out, outSize, "%.*s... len=%lu",
                       (int)REPORT_DETAIL_AT_SUMMARY_CHARS,
                       atCommand, (unsigned long)length);
    }
}

static int ReportSendAtAndWaitOk(HANDLE serial, const char* atCommand,
                                 char* detail, size_t detailSize)
{
    uint32_t start = TickMs();
    char uartText[2048];
    char summary[160];
    char seen[256];
    size_t seenUsed = 0U;
    uint32_t timeoutMs = REPORT_UART_WAIT_TIMEOUT_MS;

    FormatAtCommandSummary(atCommand, summary, sizeof(summary));
    SerialDrain(serial);
    if (SerialSendLine(serial, atCommand) != 0) {
        (void)snprintf(detail, detailSize, "AT发送失败：%s", summary);
        return -1;
    }
    seen[0] = '\0';
    while ((TickMs() - start) < timeoutMs) {
        int got = SerialReadAvailable(serial, uartText, sizeof(uartText), 120U);
        if (got < 0) {
            (void)snprintf(detail, detailSize, "AT读取失败：%s", summary);
            return -1;
        }
        if (got > 0) {
            size_t copy = (size_t)got;
            if (copy > (sizeof(seen) - seenUsed - 1U)) {
                copy = sizeof(seen) - seenUsed - 1U;
            }
            if (copy > 0U) {
                (void)memcpy(&seen[seenUsed], uartText, copy);
                seenUsed += copy;
                seen[seenUsed] = '\0';
            }
            if (strstr(uartText, "OK") != NULL) {
                (void)snprintf(detail, detailSize, "AT OK：%s", summary);
                return 0;
            }
            if (strstr(uartText, "ERROR") != NULL) {
                (void)snprintf(detail, detailSize, "AT返回ERROR：%s，实际：%.120s", summary, uartText);
                return -1;
            }
        }
    }
    (void)snprintf(detail, detailSize, "AT等待OK超时：%s，实际：%.120s", summary, seen);
    return -1;
}

static int ReportReadRegisterReference(HANDLE serial, const char* addressText,
                                       uint32_t* value, char* detail,
                                       size_t detailSize)
{
    uint32_t start = TickMs();
    char atCommand[64];
    char uartText[512];
    char seen[512];
    size_t seenUsed = 0U;

    if ((value == NULL) ||
        (snprintf(atCommand, sizeof(atCommand), "AT+RREG=%s", addressText) < 0)) {
        (void)snprintf(detail, detailSize, "AT寄存器参考值参数无效");
        return -1;
    }
    SerialDrain(serial);
    if (SerialSendLine(serial, atCommand) != 0) {
        (void)snprintf(detail, detailSize, "AT发送失败：%s", atCommand);
        return -1;
    }
    seen[0] = '\0';
    while ((TickMs() - start) < REPORT_UART_WAIT_TIMEOUT_MS) {
        int got = SerialReadAvailable(serial, uartText, sizeof(uartText), 120U);
        if (got < 0) {
            (void)snprintf(detail, detailSize, "AT读取失败：%s", atCommand);
            return -1;
        }
        if (got > 0) {
            size_t copy = (size_t)got;
            char* marker;
            char* end;
            unsigned long parsed;

            if (copy > (sizeof(seen) - seenUsed - 1U)) {
                copy = sizeof(seen) - seenUsed - 1U;
            }
            if (copy > 0U) {
                (void)memcpy(&seen[seenUsed], uartText, copy);
                seenUsed += copy;
                seen[seenUsed] = '\0';
            }
            if (strstr(seen, "ERROR") != NULL) {
                (void)snprintf(detail, detailSize, "AT返回ERROR：%s，实际：%.120s",
                               atCommand, seen);
                return -1;
            }
            marker = strstr(seen, "VALUE=");
            if ((marker != NULL) && (strstr(seen, "OK") != NULL)) {
                parsed = strtoul(marker + 6, &end, 0);
                if ((end == (marker + 6)) || (parsed > 0xFFFFFFFFUL)) {
                    (void)snprintf(detail, detailSize, "AT寄存器参考值解析失败：%.120s", seen);
                    return -1;
                }
                *value = (uint32_t)parsed;
                return 0;
            }
        }
    }
    (void)snprintf(detail, detailSize, "AT等待寄存器参考值超时：%s，实际：%.120s",
                   atCommand, seen);
    return -1;
}

static int ReportSendCanCommandWithAdapter(MiaoyueGuiCanAdapter* adapter,
                                           uint8_t command,
                                           const char* paramsText,
                                           char* detail,
                                           size_t detailSize)
{
    MiaoyueGuiCanFrame frames[2];
    uint32_t frameCount = 0U;
    uint32_t index;
    char error[160];

    if ((adapter == NULL) || (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        return -1;
    }
    if (MiaoyueGuiBuildCanCommandFrame(command,
                                       paramsText,
                                       MIAOYUE_GUI_CAN_BUS_A,
                                       frames,
                                       &frameCount,
                                       error,
                                       sizeof(error)) != 0) {
        (void)snprintf(detail, detailSize, "build CMD_%02X failed: %s", command, error);
        return -1;
    }
    for (index = 0U; index < frameCount; index++) {
        if (MiaoyueGuiCanAdapterSend(adapter, &frames[index]) != 0) {
            (void)snprintf(detail, detailSize,
                           "CAN command CMD_%02X send failed frame=%lu id=0x%03X",
                           command, (unsigned long)index, frames[index].id);
            return -1;
        }
        Sleep(20U);
    }
    (void)snprintf(detail, detailSize,
                   "sent CMD_%02X params=%s as DLC=8 single frame",
                   command, paramsText);
    return 0;
}

static int ReportSendRawCanFrameWithAdapter(MiaoyueGuiCanAdapter* adapter,
                                             uint16_t id,
                                             uint8_t dlc,
                                             const uint8_t* data,
                                             char* detail,
                                             size_t detailSize)
{
    MiaoyueGuiCanFrame frame;

    if ((adapter == NULL) || (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY) ||
        (data == NULL) || (dlc > 8U)) {
        (void)snprintf(detail, detailSize, "invalid raw CAN frame or adapter unavailable");
        return -1;
    }
    (void)memset(&frame, 0, sizeof(frame));
    frame.id = id;
    frame.dlc = dlc;
    (void)memcpy(frame.data, data, dlc);
    if (MiaoyueGuiCanAdapterSend(adapter, &frame) != 0) {
        (void)snprintf(detail, detailSize,
                       "raw CAN send failed id=0x%03X dlc=%u", id, dlc);
        return -1;
    }
    (void)snprintf(detail, detailSize,
                   "sent raw CAN id=0x%03X dlc=%u", id, dlc);
    return 0;
}

static int ReportSendSpi1WithHandle(void* dev, uint8_t command, const char* paramsText,
                                     char* detail, size_t detailSize)
{
    return ReportSendCanCommandWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                           command,
                                           paramsText,
                                           detail,
                                           detailSize);
}

static int ReportSendManualSpi1WithHandle(void* dev, const char* hexText,
                                            char* detail, size_t detailSize)
{
    return ReportSendCanCommandWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                           GUI_COMMAND_MANUAL_RAW,
                                           hexText,
                                           detail,
                                           detailSize);
}

static int ReportSendPaddedManualSpi1WithHandle(void* dev, const char* hexText,
                                                 char* detail, size_t detailSize)
{
    uint8_t tx[TM_LEN];
    uint32_t rawLength = 0U;
    char paddedHex[64];
    uint32_t index;
    size_t used = 0U;

    (void)memset(tx, 0xAA, sizeof(tx));
    if ((ParseHexBytes(hexText, tx, 8U, &rawLength) != 0) || (rawLength == 0U)) {
        (void)snprintf(detail, detailSize, "build padded manual frame failed: %.120s", hexText);
        return -1;
    }
    paddedHex[0] = '\0';
    for (index = 0U; index < 8U; index++) {
        int written = snprintf(&paddedHex[used], sizeof(paddedHex) - used,
                               (index == 0U) ? "%02X" : " %02X", tx[index]);
        if ((written < 0) || ((size_t)written >= (sizeof(paddedHex) - used))) {
            (void)snprintf(detail, detailSize, "build padded manual frame failed");
            return -1;
        }
        used += (size_t)written;
    }
    return ReportSendManualSpi1WithHandle(dev, paddedHex, detail, detailSize);
}

static int ReportReadUartUntilContains(HANDLE serial, const char* expected,
                                       char* detail, size_t detailSize)
{
    char uartText[2048];
    char seen[256];
    size_t seenUsed = 0U;
    uint32_t start = TickMs();
    uint32_t timeoutMs = REPORT_UART_WAIT_TIMEOUT_MS;

    seen[0] = '\0';
    while ((TickMs() - start) < timeoutMs) {
        int got = SerialReadAvailable(serial, uartText, sizeof(uartText), 120U);
        if (got < 0) {
            (void)snprintf(detail, detailSize, "UART读取失败，期望包含：%s", expected);
            return -1;
        }
        if (got > 0) {
            size_t copy = (size_t)got;
            if (copy > (sizeof(seen) - seenUsed - 1U)) {
                copy = sizeof(seen) - seenUsed - 1U;
            }
            if (copy > 0U) {
                (void)memcpy(&seen[seenUsed], uartText, copy);
                seenUsed += copy;
                seen[seenUsed] = '\0';
            }
            if ((strstr(uartText, expected) != NULL) || (strstr(seen, expected) != NULL)) {
                (void)snprintf(detail, detailSize, "UART日志匹配：%s", expected);
                return 0;
            }
        }
    }
    if (seenUsed == 0U) {
        (void)snprintf(detail, detailSize, "UART未读到日志，期望包含：%s", expected);
    } else {
        (void)snprintf(detail, detailSize, "UART日志不匹配，期望包含：%s，实际：%.160s",
                       expected, seen);
    }
    return -1;
}

static int ReportReadCanTelemetryWithAdapter(MiaoyueGuiCanAdapter* adapter,
                                              uint8_t* tm,
                                              char* detail,
                                              size_t detailSize)
{
    MiaoyueGuiCanFrame frame;
    CanTelemetryAssembler assembler;
    uint32_t tmLength = 0U;
    uint32_t start;
    uint32_t lastPoll;
    uint32_t polls = 0U;
    MiaoyueGuiCanFrame poll = {0};

    if ((adapter == NULL) || (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY) || (tm == NULL)) {
        (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        return -1;
    }
    CanTelemetryAssemblerReset(&assembler);
    poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                   MIAOYUE_GUI_CAN_BUS_A, 0U);
    poll.dlc = 2U;
    poll.data[0] = 0x22U;
    poll.data[1] = 0x01U;
    start = TickMs();
    lastPoll = start - 750U;
    while ((TickMs() - start) < REPORT_TELEMETRY_VERIFY_TIMEOUT_MS) {
        if ((TickMs() - lastPoll) >= 750U) {
            if (MiaoyueGuiCanAdapterSend(adapter, &poll) != 0) {
                (void)snprintf(detail, detailSize, "CAN telemetry poll send failed after %lu polls",
                               (unsigned long)polls);
                return -1;
            }
            lastPoll = TickMs();
            polls++;
        }
        int receiveStatus = MiaoyueGuiCanAdapterReceive(adapter, &frame);
        if (receiveStatus == 0) {
            int tmStatus = CanTelemetryAssemblerAccept(&assembler,
                                                       &frame,
                                                       tm,
                                                       TM_LEN,
                                                       &tmLength);
            if ((tmStatus == 1) && (tmLength == TM_LEN) && (ValidateTelemetry(tm) == 0)) {
                return 0;
            }
            continue;
        }
        if (receiveStatus == MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED) {
            (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_MISSING_DETAIL);
            return -1;
        }
        Sleep(20U);
    }
    (void)snprintf(detail, detailSize,
                   "未在%lums内读到有效200字节CAN遥测帧，已轮询%lu次",
                   (unsigned long)REPORT_TELEMETRY_VERIFY_TIMEOUT_MS,
                   (unsigned long)polls);
    return -1;
}

static void ReportDrainCanTelemetryQueue(MiaoyueGuiCanAdapter* adapter)
{
    MiaoyueGuiCanFrame frame;
    uint32_t start;

    if ((adapter == NULL) || (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        return;
    }
    start = TickMs();
    while ((TickMs() - start) < 250U) {
        if (MiaoyueGuiCanAdapterReceive(adapter, &frame) == 0) {
            start = TickMs();
        } else {
            Sleep(10U);
        }
    }
}

static int ReportReadTelemetryWithHandle(void* dev, uint8_t* tm, char* detail, size_t detailSize)
{
    return ReportReadCanTelemetryWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                             tm,
                                             detail,
                                             detailSize);
}

static int ReportSendSpi1AndVerifyTelemetry(void* dev, uint8_t command,
                                            const char* paramsText,
                                            uint32_t telemetryOffset,
                                            uint8_t expectedValue,
                                            char* detail, size_t detailSize)
{
    uint8_t tm[TM_LEN];
    uint8_t lastActual = 0U;
    uint32_t start;
    int sawTelemetry = 0;

    ReportDrainCanTelemetryQueue((MiaoyueGuiCanAdapter*)dev);
    if (ReportSendSpi1WithHandle(dev, command, paramsText, detail, detailSize) != 0) {
        return -1;
    }
    start = TickMs();
    while ((TickMs() - start) < REPORT_TELEMETRY_VERIFY_TIMEOUT_MS) {
        Sleep(120);
        if (ReportReadTelemetryWithHandle(dev, tm, detail, detailSize) == 0) {
            sawTelemetry = 1;
            lastActual = tm[telemetryOffset];
            if (lastActual == expectedValue) {
                (void)snprintf(detail, detailSize,
                                "CAN遥控CMD_%02X参数=%s已封装发送，CAN遥测DATA%lu回读=0x%02X",
                               command, paramsText, (unsigned long)telemetryOffset, expectedValue);
                return 0;
            }
        }
    }
    if (sawTelemetry == 0) {
        return -1;
    }
    (void)snprintf(detail, detailSize,
                    "CAN遥控CMD_%02X参数=%s已封装发送，但%lums内遥测DATA%lu最后为0x%02X，期望0x%02X",
                   command, paramsText, (unsigned long)REPORT_TELEMETRY_VERIFY_TIMEOUT_MS,
                   (unsigned long)telemetryOffset, lastActual, expectedValue);
    return -1;
}

static int ReportSendSpi1AndVerifyUart(void* dev, HANDLE serial, uint8_t command,
                                       const char* paramsText,
                                       const char* expectedLog,
                                       char* detail, size_t detailSize);

static void ReportRunU8RangeWithTelemetry(ReportTable* table, void* dev,
                                          const char* id, const char* item,
                                          uint8_t command, uint8_t first,
                                          uint8_t last, uint32_t telemetryOffset)
{
    uint32_t passed = 0U;
    uint8_t value;
    char valueText[16];
    char stepDetail[256];
    char detail[256];

    for (value = first; value <= last; value++) {
        (void)snprintf(valueText, sizeof(valueText), "%u", value);
        if (ReportSendSpi1AndVerifyTelemetry(dev, command, valueText,
                                             telemetryOffset, value,
                                             stepDetail, sizeof(stepDetail)) != 0) {
            (void)snprintf(detail, sizeof(detail),
                           "遍历%u..%u，已通过%lu项，失败值=%u：%s",
                           first, last, (unsigned long)passed, value, stepDetail);
            ReportTableAdd(table, id, item, "FAILED", detail);
            return;
        }
        passed++;
    }
    (void)snprintf(detail, sizeof(detail),
                    "遍历%u..%u全部通过，共%lu项；每项均完成CAN遥控下发和DATA%lu遥测回读匹配",
                   first, last, (unsigned long)passed, (unsigned long)telemetryOffset);
    ReportTableAdd(table, id, item, "PASS", detail);
}

static void ReportRunU8RangeWithUart(ReportTable* table, void* dev, HANDLE serial,
                                     const char* id, const char* item,
                                     uint8_t command, uint8_t first,
                                     uint8_t last, const char* logPrefix)
{
    uint32_t passed = 0U;
    uint8_t value;
    char valueText[16];
    char expectedLog[96];
    char stepDetail[256];
    char detail[256];

    for (value = first; value <= last; value++) {
        (void)snprintf(valueText, sizeof(valueText), "%u", value);
        (void)snprintf(expectedLog, sizeof(expectedLog), "%s%u", logPrefix, value);
        if (ReportSendSpi1AndVerifyUart(dev, serial, command, valueText,
                                        expectedLog, stepDetail, sizeof(stepDetail)) != 0) {
            (void)snprintf(detail, sizeof(detail),
                           "遍历%u..%u，已通过%lu项，失败值=%u：%s",
                           first, last, (unsigned long)passed, value, stepDetail);
            ReportTableAdd(table, id, item, "FAILED", detail);
            return;
        }
        passed++;
    }
    (void)snprintf(detail, sizeof(detail),
                   "遍历%u..%u全部通过，共%lu项；每项均完成CAN遥控下发和UART RC OK确认",
                   first, last, (unsigned long)passed);
    ReportTableAdd(table, id, item, "PASS", detail);
}

static void ReportRunByteValueSetWithTelemetry(ReportTable* table, void* dev,
                                               const char* id, const char* item,
                                               uint8_t command,
                                               const uint8_t* values,
                                               uint32_t valueCount,
                                               uint32_t telemetryOffset)
{
    uint32_t i;
    char valueText[16];
    char stepDetail[256];
    char detail[256];

    for (i = 0U; i < valueCount; i++) {
        (void)snprintf(valueText, sizeof(valueText), "0x%02X", values[i]);
        if (ReportSendSpi1AndVerifyTelemetry(dev, command, valueText,
                                             telemetryOffset, values[i],
                                             stepDetail, sizeof(stepDetail)) != 0) {
            (void)snprintf(detail, sizeof(detail),
                           "遍历代表值集合失败，已通过%lu/%lu项，失败值=0x%02X：%s",
                           (unsigned long)i, (unsigned long)valueCount,
                           values[i], stepDetail);
            ReportTableAdd(table, id, item, "FAILED", detail);
            return;
        }
    }
    (void)snprintf(detail, sizeof(detail),
                    "遍历代表值0x00/0x01/0x02/0x55/0xAA/0xFF全部通过，共%lu项；每项均完成CAN遥控下发和DATA%lu遥测回读匹配",
                   (unsigned long)valueCount, (unsigned long)telemetryOffset);
    ReportTableAdd(table, id, item, "PASS", detail);
}

static int ReportSendSpi1AndVerifyTelemetryU32(void* dev, uint8_t command,
                                               const char* paramsText,
                                               uint32_t telemetryOffset,
                                               uint32_t expectedValue,
                                               char* detail, size_t detailSize)
{
    uint8_t tm[TM_LEN];
    uint32_t actual = 0U;
    uint32_t start;
    int sawTelemetry = 0;

    ReportDrainCanTelemetryQueue((MiaoyueGuiCanAdapter*)dev);
    if (ReportSendSpi1WithHandle(dev, command, paramsText, detail, detailSize) != 0) {
        return -1;
    }
    start = TickMs();
    while ((TickMs() - start) < REPORT_TELEMETRY_VERIFY_TIMEOUT_MS) {
        Sleep(120);
        if (ReportReadTelemetryWithHandle(dev, tm, detail, detailSize) == 0) {
            sawTelemetry = 1;
            actual = ReadLe32(&tm[telemetryOffset]);
            if (actual == expectedValue) {
                (void)snprintf(detail, detailSize,
                                "CAN遥控CMD_%02X参数=%s已封装发送，CAN遥测DATA%lu..DATA%lu回读=0x%08lX",
                               command, paramsText, (unsigned long)telemetryOffset,
                               (unsigned long)(telemetryOffset + 3U), (unsigned long)expectedValue);
                return 0;
            }
        }
    }
    if (sawTelemetry == 0) {
        return -1;
    }
    (void)snprintf(detail, detailSize,
                    "CAN遥控CMD_%02X参数=%s已封装发送，但%lums内遥测DATA%lu..DATA%lu最后为0x%08lX，期望0x%08lX",
                   command, paramsText, (unsigned long)REPORT_TELEMETRY_VERIFY_TIMEOUT_MS,
                   (unsigned long)telemetryOffset, (unsigned long)(telemetryOffset + 3U),
                   (unsigned long)actual, (unsigned long)expectedValue);
    return -1;
}

static int ReportSendSpi1AndVerifyUart(void* dev, HANDLE serial, uint8_t command,
                                       const char* paramsText,
                                       const char* expectedLog,
                                       char* detail, size_t detailSize)
{
    if (serial == INVALID_HANDLE_VALUE) {
        (void)snprintf(detail, detailSize, "UART不可用，无法确认CMD_%02X日志", command);
        return -1;
    }
    SerialDrain(serial);
    if (ReportSendSpi1WithHandle(dev, command, paramsText, detail, detailSize) != 0) {
        return -1;
    }
    if (ReportReadUartUntilContains(serial, expectedLog, detail, detailSize) != 0) {
        return -1;
    }
    return 0;
}

static void ReportRunRcErrorRows(ReportTable* table, void* dev, HANDLE serial,
                                  int spi1OpenFailed, int uartOpenFailed)
{
    static const struct {
        const char* id;
        const char* item;
        uint16_t canId;
        uint8_t dlc;
        uint8_t data[8];
        const char* expectedLog;
    } cases[] = {
        {"RC-ERR-01", "遥控Byte0错误", 0x4A8U, 8U,
         {0x75U, 0x09U, 0x01U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU},
         "RC ERR reason=header"},
        {"RC-ERR-02", "遥控DLC错误-短帧", 0x4A8U, 7U,
         {0x76U, 0x09U, 0x01U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU},
         "RC ERR reason=length"}
    };
    static const uint8_t wrongIdData[8] = {
        0x76U, 0x09U, 0x01U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    static const uint8_t unsupportedData[8] = {
        0x76U, 0xFEU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    static const uint8_t rangeData[8] = {
        0x76U, 0x02U, 0x03U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    uint32_t i;
    char detail[256];

    if ((dev == NULL) || (serial == INVALID_HANDLE_VALUE)) {
        const char* result = ReportMissingAutomatedResourceResult(spi1OpenFailed || uartOpenFailed);
        const char* reason = (spi1OpenFailed != 0) ? ReportCanAdapterResourceDetail(spi1OpenFailed) :
                             ((uartOpenFailed != 0) ? "打开UART失败" :
                              "需要CAN和UART同时可用以发送原始错误帧并读取RC ERR日志");
        for (i = 0U; i < (uint32_t)(sizeof(cases) / sizeof(cases[0])); i++) {
            ReportTableAdd(table, cases[i].id, cases[i].item, result, reason);
        }
        ReportTableAdd(table, "RC-ERR-04", "遥控CAN ID/类型错误", result, reason);
        ReportTableAdd(table, "RC-ERR-05", "遥控命令/参数异常", result, reason);
        return;
    }
    for (i = 0U; i < (uint32_t)(sizeof(cases) / sizeof(cases[0])); i++) {
        SerialDrain(serial);
        if ((ReportSendRawCanFrameWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                               cases[i].canId,
                                               cases[i].dlc,
                                               cases[i].data,
                                               detail,
                                               sizeof(detail)) == 0) &&
            (ReportReadUartUntilContains(serial, cases[i].expectedLog,
                                          detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, cases[i].id, cases[i].item, "PASS", detail);
        } else {
            ReportTableAdd(table, cases[i].id, cases[i].item, "FAILED", detail);
        }
        if (i == 1U) {
            ReportTableAdd(table, "RC-ERR-03", "遥控DLC错误-长帧", "SKIP/人工测试",
                           "CAN raw injector最大DLC为8，无法构造DLC>8；需专用控制器故障注入或固件测试覆盖");
        }
    }
    SerialDrain(serial);
    if (ReportSendRawCanFrameWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                         0x5A8U, 8U, wrongIdData,
                                         detail, sizeof(detail)) == 0) {
        ReportTableAdd(table, "RC-ERR-04", "遥控CAN ID/类型错误", "SKIP/人工测试",
                       "错误CAN ID/类型帧已发送；successful transmission does not prove DUT rejection，需人工确认命令未执行且状态未变化");
    } else {
        ReportTableAdd(table, "RC-ERR-04", "遥控CAN ID/类型错误", "FAILED", detail);
    }
    SerialDrain(serial);
    if ((ReportSendRawCanFrameWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                           0x4A8U, 8U, unsupportedData,
                                           detail, sizeof(detail)) == 0) &&
        (ReportReadUartUntilContains(serial,
                                     "RC ERR reason=unsupported command=0xFE",
                                     detail, sizeof(detail)) == 0)) {
        SerialDrain(serial);
        if ((ReportSendRawCanFrameWithAdapter((MiaoyueGuiCanAdapter*)dev,
                                               0x4A8U, 8U, rangeData,
                                               detail, sizeof(detail)) == 0) &&
            (ReportReadUartUntilContains(serial,
                                         "RC ERR reason=range command=0x02",
                                         detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "RC-ERR-05", "遥控命令/参数异常", "PASS", detail);
        } else {
            ReportTableAdd(table, "RC-ERR-05", "遥控命令/参数异常", "FAILED", detail);
        }
    } else {
        ReportTableAdd(table, "RC-ERR-05", "遥控命令/参数异常", "FAILED", detail);
    }
}

static int ReportCaptureExpectedDtRecord(void* spi1Dev, const ReportRunConfig* config,
                                         uint32_t minTimestamp,
                                          uint32_t maxTimestamp,
                                          uint8_t expectedFormat, uint8_t expectedType,
                                          const uint8_t* expectedPayload,
                                          uint16_t expectedLength,
                                          char* detail, size_t detailSize)
{
    uint8_t txByte = 0U;
    uint8_t rxByte = 0U;
    uint8_t frame[DT_FRAME_LEN];
    ByteBuffer payload = {0};
    RecordStream records = {0};
    uint32_t offset = 0U;
    uint32_t frames = 0U;
    uint32_t start = TickMs();
    char error[160];
    HANDLE rs422Serial;

    if ((config == NULL) || (config->rs422Port[0] == '\0') ||
        (strcmp(config->rs422Port, "COM?") == 0)) {
        (void)snprintf(detail, detailSize, "未选择RS422串口");
        return 1;
    }
    rs422Serial = SerialOpen(config->rs422Port, config->uartBaud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        (void)snprintf(detail, detailSize, "打开RS422接收失败");
        return -1;
    }
    if (ReportSendSpi1WithHandle(spi1Dev, 0x09U, "1", detail, detailSize) != 0) {
        CloseHandle(rs422Serial);
        return -1;
    }
    (void)memset(frame, 0, sizeof(frame));
    while ((TickMs() - start) < SPI2_CAPTURE_TIMEOUT_MS) {
        DWORD got = 0U;
        (void)txByte;
        if (ReadFile(rs422Serial, &rxByte, 1U, &got, NULL) == 0) {
            CloseHandle(rs422Serial);
            free(payload.data);
            free(records.pending.data);
            (void)snprintf(detail, detailSize, "RS422读取失败");
            return -1;
        }
        if (got == 0U) {
            Sleep(5U);
            continue;
        }
        if (Spi2CaptureAcceptByte(frame, &offset, rxByte) == 0) {
            continue;
        }
        offset = 0U;
        if (AppendFramePayload(&payload, frame, error, sizeof(error)) == 0) {
            int matched;
            frames++;
            matched = RecordStreamAppendAndMatch(&records, payload.data, payload.length,
                                                 minTimestamp, maxTimestamp, expectedFormat,
                                                 expectedType, expectedPayload,
                                                 expectedLength);
            payload.length = 0U;
            if (matched == 1) {
                CloseHandle(rs422Serial);
                free(payload.data);
                free(records.pending.data);
                (void)snprintf(detail, detailSize,
                                "RS422收到匹配record frameCount=%lu rawTime=0x%08lX format=0x%02X type=0x%02X length=%u",
                               (unsigned long)frames, (unsigned long)minTimestamp,
                               expectedFormat, expectedType, expectedLength);
                return 0;
            }
            if (matched < 0) {
                CloseHandle(rs422Serial);
                free(payload.data);
                free(records.pending.data);
                 (void)snprintf(detail, detailSize, "RS422 record缓存分配失败");
                return -1;
            }
        }
    }
    CloseHandle(rs422Serial);
    free(payload.data);
    free(records.pending.data);
    (void)snprintf(detail, detailSize, "RS422超时未收到匹配record frames=%lu", (unsigned long)frames);
    return -1;
}

static int ReportRunDtScenario(const ReportRunConfig* config, void* spi1Dev, HANDLE serial,
                               int spi1OpenFailed, int uartOpenFailed,
                               const char* atCommand, uint32_t minTimestamp,
                               uint32_t maxTimestamp,
                               uint8_t expectedFormat, uint8_t expectedType,
                               const uint8_t* expectedPayload, uint16_t expectedLength,
                               char* detail, size_t detailSize)
{
    if ((serial == INVALID_HANDLE_VALUE) || (spi1Dev == NULL) ||
        (config == NULL) || (config->rs422Port[0] == '\0') ||
        (strcmp(config->rs422Port, "COM?") == 0)) {
        if (spi1OpenFailed != 0) {
            (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL);
            return -1;
        }
        if (uartOpenFailed != 0) {
            (void)snprintf(detail, detailSize, "打开UART失败");
            return -1;
        }
        (void)snprintf(detail, detailSize, "需要UART、CAN、RS422同时可用");
        return 1;
    }
    if (ReportSendAtAndWaitOk(serial, "AT+DTCLEAR", detail, detailSize) != 0) {
        return -1;
    }
    if (ReportSendAtAndWaitOk(serial, atCommand, detail, detailSize) != 0) {
        return -1;
    }
    return ReportCaptureExpectedDtRecord(spi1Dev, config,
                                          minTimestamp, maxTimestamp,
                                         expectedFormat, expectedType,
                                         expectedPayload, expectedLength,
                                          detail, detailSize);
}

static int ReportRunDtTelemetryScenario(const ReportRunConfig* config, void* spi1Dev,
                                        HANDLE serial, int spi1OpenFailed,
                                        int uartOpenFailed, const char* atCommand,
                                        uint32_t minTimestamp, uint32_t maxTimestamp,
                                        uint8_t expectedFormat, uint8_t expectedType,
                                        const uint8_t* expectedPayload,
                                        uint16_t expectedLength,
                                        char* detail, size_t detailSize)
{
    MiaoyueGuiCanAdapter* adapter = (MiaoyueGuiCanAdapter*)spi1Dev;
    MiaoyueGuiCanFrame canFrame;
    CanTelemetryAssembler assembler;
    uint8_t tm[TM_LEN];
    uint32_t tmLength = 0U;
    uint8_t rxByte = 0U;
    uint8_t frame[DT_FRAME_LEN];
    ByteBuffer payload = {0};
    RecordStream records = {0};
    uint32_t offset = 0U;
    uint32_t frames = 0U;
    uint32_t canFrames = 0U;
    uint32_t canErrors = 0U;
    uint16_t lastCanId = 0U;
    int lastTmStatus = 0;
    uint32_t start;
    int sawTelemetry = 0;
    int sawRecord = 0;
    char error[160];
    HANDLE rs422Serial;

    if ((serial == INVALID_HANDLE_VALUE) || (adapter == NULL) ||
        (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY) ||
        (config == NULL) || (config->rs422Port[0] == '\0') ||
        (strcmp(config->rs422Port, "COM?") == 0)) {
        if (spi1OpenFailed != 0) {
            (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL);
            return -1;
        }
        if (uartOpenFailed != 0) {
            (void)snprintf(detail, detailSize, "打开UART失败");
            return -1;
        }
        (void)snprintf(detail, detailSize, "需要UART、CAN、RS422同时可用");
        return 1;
    }

    rs422Serial = SerialOpen(config->rs422Port, config->uartBaud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        (void)snprintf(detail, detailSize, "打开RS422接收失败");
        return -1;
    }

    SerialDrain(rs422Serial);
    ReportDrainCanTelemetryQueue(adapter);
    if ((ReportSendAtAndWaitOk(serial, "AT+DTCLEAR", detail, detailSize) != 0) ||
        (ReportSendSpi1WithHandle(spi1Dev, 0x09U, "1", detail, detailSize) != 0) ||
        (ReportSendAtAndWaitOk(serial, "AT+VER", detail, detailSize) != 0) ||
        (ReportSendAtAndWaitOk(serial, atCommand, detail, detailSize) != 0)) {
        CloseHandle(rs422Serial);
        return -1;
    }

    {
        MiaoyueGuiCanFrame poll = {0};
        poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                       MIAOYUE_GUI_CAN_BUS_A, 0U);
        poll.dlc = 2U;
        poll.data[0] = 0x22U;
        poll.data[1] = 0x01U;
        if (MiaoyueGuiCanAdapterSend(adapter, &poll) != 0) {
            (void)snprintf(detail, detailSize, "CAN telemetry poll send failed");
            CloseHandle(rs422Serial);
            return -1;
        }
    }

    CanTelemetryAssemblerReset(&assembler);
    (void)memset(frame, 0, sizeof(frame));
    start = TickMs();
    while ((TickMs() - start) < SPI2_CAPTURE_TIMEOUT_MS) {
        DWORD got = 0U;
        int receiveStatus = MiaoyueGuiCanAdapterReceive(adapter, &canFrame);
        if (receiveStatus == 0) {
            int tmStatus = CanTelemetryAssemblerAccept(&assembler, &canFrame,
                                                       tm, sizeof(tm), &tmLength);
            canFrames++;
            lastCanId = canFrame.id;
            lastTmStatus = tmStatus;
            if (tmStatus < 0) {
                canErrors++;
            }
            if ((tmStatus == 1) && (tmLength == TM_LEN) && (ValidateTelemetry(tm) == 0)) {
                sawTelemetry = 1;
            }
            continue;
        } else if (receiveStatus == MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED) {
            CloseHandle(rs422Serial);
            free(payload.data);
            free(records.pending.data);
            (void)snprintf(detail, detailSize, "%s", REPORT_CAN_ADAPTER_MISSING_DETAIL);
            return -1;
        }

        if (ReadFile(rs422Serial, &rxByte, 1U, &got, NULL) == 0) {
            CloseHandle(rs422Serial);
            free(payload.data);
            free(records.pending.data);
            (void)snprintf(detail, detailSize, "RS422读取失败");
            return -1;
        }
        if (got > 0U) {
            if (Spi2CaptureAcceptByte(frame, &offset, rxByte) != 0) {
                offset = 0U;
                if (AppendFramePayload(&payload, frame, error, sizeof(error)) == 0) {
                    int matched;
                    frames++;
                    matched = RecordStreamAppendAndMatch(&records, payload.data,
                                                         payload.length,
                                                         minTimestamp, maxTimestamp,
                                                         expectedFormat, expectedType,
                                                         expectedPayload,
                                                         expectedLength);
                    payload.length = 0U;
                    if (matched == 1) {
                        sawRecord = 1;
                    } else if (matched < 0) {
                        CloseHandle(rs422Serial);
                        free(payload.data);
                        free(records.pending.data);
                        (void)snprintf(detail, detailSize, "RS422 record缓存分配失败");
                        return -1;
                    }
                }
            }
        }

        if ((sawTelemetry != 0) && (sawRecord != 0)) {
            CloseHandle(rs422Serial);
            free(payload.data);
            free(records.pending.data);
            (void)snprintf(detail, detailSize,
                           "AT+VER available while downlink active; CAN telemetry and matching RS422 record received frameCount=%lu format=0x%02X type=0x%02X length=%u",
                           (unsigned long)frames, expectedFormat, expectedType,
                           expectedLength);
            return 0;
        }
        if ((receiveStatus != 0) && (got == 0U)) {
            Sleep(5U);
        }
    }

    CloseHandle(rs422Serial);
    free(payload.data);
    free(records.pending.data);
    (void)snprintf(detail, detailSize,
                   "并行窗口未同时满足CAN遥测和RS422数传：telemetry=%d rsFrames=%lu canFrames=%lu canErrors=%lu lastCanId=0x%03X lastTmStatus=%d assembled=%lu",
                   sawTelemetry, (unsigned long)frames,
                   (unsigned long)canFrames, (unsigned long)canErrors,
                   lastCanId, lastTmStatus, (unsigned long)tmLength);
    return -1;
}

static void FillPatternPayload(uint8_t* payload, uint16_t length)
{
    uint16_t i;

    for (i = 0U; i < length; i++) {
        payload[i] = (uint8_t)('A' + (i % 26U));
    }
}

static void FormatHexPayloadText(char* out, size_t outSize, const uint8_t* payload, uint16_t length)
{
    uint16_t i;
    size_t used = 0U;

    if (outSize == 0U) {
        return;
    }
    out[0] = '\0';
    for (i = 0U; i < length; i++) {
        int written = snprintf(&out[used], outSize - used, "%02X", payload[i]);
        if ((written < 0) || ((size_t)written >= (outSize - used))) {
            out[outSize - 1U] = '\0';
            return;
        }
        used += (size_t)written;
    }
}

static void ReportRunDtRows(ReportTable* table, const ReportRunConfig* config,
                            void* spi1Dev, HANDLE serial,
                            int spi1OpenFailed, int uartOpenFailed)
{
    static const uint8_t dt01Payload[] = {'h', 'e', 'l', 'l', 'o'};
    static const uint8_t dt02Payload[] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U};
    uint8_t payload495[495];
    char atCommand[1100];
    char hexPayload[1000];
    char detail[256];
    int result;

    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 "AT+DTWRITE=S,3,hello", 0U, 0U,
                                 DT_FORMAT_STRING, 3U, dt01Payload,
                                 (uint16_t)sizeof(dt01Payload), detail, sizeof(detail));
    ReportTableAdd(table, "DT-01", "字符格式短记录",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);

    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 "AT+DTWRITE=H,2,010203040506070809", 0U, 0U,
                                 DT_FORMAT_BINARY, 2U, dt02Payload,
                                 (uint16_t)sizeof(dt02Payload), detail, sizeof(detail));
    ReportTableAdd(table, "DT-02", "hex格式短记录",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);

    FillPatternPayload(payload495, (uint16_t)sizeof(payload495));
    (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=S,3,%.*s",
                   (int)sizeof(payload495), (const char*)payload495);
    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 atCommand, 0U, 0U,
                                  DT_FORMAT_STRING, 3U, payload495,
                                  (uint16_t)sizeof(payload495), detail, sizeof(detail));
    ReportTableAdd(table, "DT-03", "字符格式495字节记录",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);

    FormatHexPayloadText(hexPayload, sizeof(hexPayload), payload495, (uint16_t)sizeof(payload495));
    (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=H,2,%s", hexPayload);
    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 atCommand, 0U, 0U,
                                  DT_FORMAT_BINARY, 2U, payload495,
                                  (uint16_t)sizeof(payload495), detail, sizeof(detail));
    ReportTableAdd(table, "DT-04", "hex格式495字节记录",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);
}

static void ReportRunTc12Tc13Rows(ReportTable* table, const ReportRunConfig* config,
                                    void* spi1Dev, HANDLE serial,
                                    int spi1OpenFailed, int uartOpenFailed)
{
    static const uint8_t tc13Payload[] = {1U, 2U, 3U, 4U, 5U};
    char detail[256];
    int result;

    ReportTableAdd(table, "TC-12", "版本回滚", "SKIP/人工测试",
                   "CMD_0C会写入回滚请求并立即复位；需在独立双版本夹具中核对DataFlash请求、Bootloader回滚动作和启动槽位");

    if ((spi1Dev == NULL) || (serial == INVALID_HANDLE_VALUE) ||
        (config->rs422Port[0] == '\0') || (strcmp(config->rs422Port, "COM?") == 0)) {
        const char* resultText = ReportMissingAutomatedResourceResult(spi1OpenFailed || uartOpenFailed);
        const char* reason = (spi1OpenFailed != 0) ? ReportCanAdapterResourceDetail(spi1OpenFailed) :
                             ((uartOpenFailed != 0) ? "打开UART失败" :
                              "需要CAN、RS422和UART完成UTC+DTWRITE+数传时间戳验证");
        ReportTableAdd(table, "TC-13", "UTC时间", resultText, reason);
        return;
    }
    SerialDrain(serial);
    if (ReportSendSpi1WithHandle(spi1Dev, 0x0DU, "556369297", detail, sizeof(detail)) != 0) {
        ReportTableAdd(table, "TC-13", "UTC时间", "FAILED", detail);
        return;
    }
    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 "AT+DTWRITE=H,2,0102030405",
                                 556369297UL, 556369420UL, DT_FORMAT_BINARY, 2U,
                                 tc13Payload, (uint16_t)sizeof(tc13Payload),
                                 detail, sizeof(detail));
    ReportTableAdd(table, "TC-13", "UTC时间",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);
}

static void ReportRunErAndFlowRows(ReportTable* table, const ReportRunConfig* config,
                                   void* spi1Dev, HANDLE serial,
                                   int spi1OpenFailed, int uartOpenFailed)
{
    static const uint8_t fl01Payload[] = {'h', 'e', 'l', 'l', 'o'};
    static const uint8_t fl07Payload[] = {1U, 2U, 3U, 4U, 5U};
    char detail[256];
    uint8_t tm[TM_LEN];
    uint32_t i;
    uint32_t registerValue;
    int result;

    if ((spi1Dev == NULL) || (serial == INVALID_HANDLE_VALUE) ||
        (config->rs422Port[0] == '\0') || (strcmp(config->rs422Port, "COM?") == 0)) {
        if (spi1OpenFailed != 0) {
            (void)snprintf(detail, sizeof(detail), "未测试OTA和复位；%s，未完成遥控、遥测、数传组合验证", ReportCanAdapterResourceDetail(spi1OpenFailed));
        } else if (uartOpenFailed != 0) {
            (void)snprintf(detail, sizeof(detail), "未测试OTA和复位；打开UART失败，未完成遥控、遥测、数传组合验证");
        } else {
            (void)snprintf(detail, sizeof(detail), "未测试OTA和复位；需要CAN、RS422、UART完成遥控、遥测、数传组合验证");
        }
        ReportTableAdd(table, "FL-01", "正常业务", "FAILED", detail);
    } else if ((ReportSendSpi1WithHandle(spi1Dev, 0x02U, "1", detail, sizeof(detail)) == 0) &&
               (ReportReadTelemetryWithHandle(spi1Dev, tm, detail, sizeof(detail)) == 0)) {
        result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                     "AT+DTWRITE=S,3,hello", 0U, 0U,
                                     DT_FORMAT_STRING, 3U, fl01Payload,
                                     (uint16_t)sizeof(fl01Payload), detail, sizeof(detail));
        if (result == 0) {
            ReportTableAdd(table, "FL-01", "正常业务", "PASS",
                           "CAN速率遥控已发送，CAN遥测可读，RS422数传收到hello记录；未测试OTA和复位");
        } else {
            (void)snprintf(detail, sizeof(detail), "未测试OTA和复位；数传验证失败");
            ReportTableAdd(table, "FL-01", "正常业务", "FAILED", detail);
        }
    } else {
        (void)snprintf(detail, sizeof(detail), "未测试OTA和复位；遥控或遥测验证失败");
        ReportTableAdd(table, "FL-01", "正常业务", "FAILED", detail);
    }

    if (spi1Dev == NULL) {
        const char* resultText = ReportMissingAutomatedResourceResult(spi1OpenFailed);
        const char* reason = ReportCanAdapterResourceDetail(spi1OpenFailed);
        ReportTableAdd(table, "ER-04", REPORT_CAN_LINK_ANOMALY_ITEM, resultText, reason);
        ReportTableAdd(table, "ER-06", "快速重复命令", resultText, reason);
        ReportTableAdd(table, "FL-02", "配置覆盖+遥测确认", resultText, reason);
        ReportTableAdd(table, "FL-03", "错误帧夹杂+状态保持", resultText, reason);
        ReportTableAdd(table, "FL-04", "遥控遥测并发+配置更新", resultText, reason);
        ReportTableAdd(table, "FL-08", "寄存器写入+读取+遥测返回", resultText, reason);
        ReportTableAdd(table, "FL-11", "高频遥控压力+遥测", resultText, reason);
    } else {
        if (ReportReadTelemetryWithHandle(spi1Dev, tm, detail, sizeof(detail)) == 0) {
            Sleep(2000);
            if (ReportReadTelemetryWithHandle(spi1Dev, tm, detail, sizeof(detail)) == 0) {
                ReportTableAdd(table, "ER-04", REPORT_CAN_LINK_ANOMALY_ITEM, "PASS", "CAN遥测读取成功，等待2秒后再次读取遥测成功");
            } else {
                ReportTableAdd(table, "ER-04", REPORT_CAN_LINK_ANOMALY_ITEM, "FAILED", detail);
            }
        } else {
            ReportTableAdd(table, "ER-04", REPORT_CAN_LINK_ANOMALY_ITEM, "FAILED", detail);
        }
        for (i = 0U; i < 100U; i++) {
            if (ReportSendSpi1WithHandle(spi1Dev, 0x02U, "1", detail, sizeof(detail)) != 0) {
                ReportTableAdd(table, "ER-06", "快速重复命令", "FAILED", detail);
                ReportTableAdd(table, "FL-11", "高频遥控压力+遥测", "FAILED", detail);
                break;
            }
        }
        if (i == 100U) {
            if (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "1", 21U, 1U, detail, sizeof(detail)) == 0) {
                ReportTableAdd(table, "ER-06", "快速重复命令", "PASS", "速率=1遥控连续下发100次后，遥测DATA21仍回读为1");
                ReportTableAdd(table, "FL-11", "高频遥控压力+遥测", "PASS", "复用ER-06压力场景：100次速率=1遥控后遥测稳定");
            } else {
                ReportTableAdd(table, "ER-06", "快速重复命令", "FAILED", detail);
                ReportTableAdd(table, "FL-11", "高频遥控压力+遥测", "FAILED", detail);
            }
        }
        if ((ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x01U, "5", 20U, 5U, detail, sizeof(detail)) == 0) &&
            (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "2", 21U, 2U, detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "FL-02", "配置覆盖+遥测确认", "PASS", "工作模式配置为5后遥测确认；速率配置为2后遥测确认，后配置生效");
        } else {
            ReportTableAdd(table, "FL-02", "配置覆盖+遥测确认", "FAILED", detail);
        }
        if ((ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "0", 21U, 0U, detail, sizeof(detail)) == 0) &&
            (ReportSendPaddedManualSpi1WithHandle(spi1Dev, "01 02 03 04", detail, sizeof(detail)) == 0) &&
            (ReportReadTelemetryWithHandle(spi1Dev, tm, detail, sizeof(detail)) == 0) &&
            (tm[21] == 0U) &&
            (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "1", 21U, 1U, detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "FL-03", "错误帧夹杂+状态保持", "PASS", "速率0确认后插入错误帧，遥测速率保持0；后续速率1正确帧可执行");
        } else {
            ReportTableAdd(table, "FL-03", "错误帧夹杂+状态保持", "FAILED", detail);
        }
        if ((ReportReadTelemetryWithHandle(spi1Dev, tm, detail, sizeof(detail)) == 0) &&
            (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "2", 21U, 2U, detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "FL-04", "遥控遥测并发+配置更新", "PASS", "遥测读取窗口内下发速率2配置，后续遥测DATA21同步为2");
        } else {
            ReportTableAdd(table, "FL-04", "遥控遥测并发+配置更新", "FAILED", detail);
        }
        if ((serial != INVALID_HANDLE_VALUE) &&
            (ReportReadRegisterReference(serial, "0xC020", &registerValue,
                                         detail, sizeof(detail)) == 0) &&
            (ReportSendSpi1AndVerifyTelemetryU32(spi1Dev, 0x0BU, "0xC020", 67U,
                                                 registerValue, detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "FL-08", "寄存器读取+遥测返回", "PASS", "AT调试口读取寄存器0xC020作为后端参考值；发送CMD_0B后遥测DATA67..70回读一致");
        } else {
            ReportTableAdd(table, "FL-08", "寄存器读取+遥测返回", "FAILED", detail);
        }
    }

    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 "AT+DTWRITE=H,2,0102030405", 0U, 0U,
                                 DT_FORMAT_BINARY, 2U, fl07Payload,
                                 (uint16_t)sizeof(fl07Payload), detail, sizeof(detail));
    ReportTableAdd(table, "ER-05", REPORT_RS422_LINK_ANOMALY_ITEM,
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);
    result = ReportRunDtTelemetryScenario(config, spi1Dev, serial,
                                          spi1OpenFailed, uartOpenFailed,
                                          "AT+DTWRITE=H,2,0102030405",
                                          0U, 0U, DT_FORMAT_BINARY, 2U,
                                          fl07Payload,
                                          (uint16_t)sizeof(fl07Payload),
                                          detail, sizeof(detail));
    ReportTableAdd(table, "FL-05", "数传启动+遥测并行",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"),
                   detail);
    result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                 "AT+DTWRITE=H,2,0102030405", 0U, 0U,
                                 DT_FORMAT_BINARY, 2U, fl07Payload,
                                 (uint16_t)sizeof(fl07Payload), detail, sizeof(detail));
    if ((result == 0) && (spi1Dev != NULL) &&
        (ReportSendSpi1WithHandle(spi1Dev, 0x09U, "0", detail, sizeof(detail)) == 0)) {
        result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                     "AT+DTWRITE=H,2,0102030405", 0U, 0U,
                                     DT_FORMAT_BINARY, 2U, fl07Payload,
                                     (uint16_t)sizeof(fl07Payload), detail, sizeof(detail));
    }
    ReportTableAdd(table, "FL-06", "数传启动+中止+重启",
                   (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);
    if ((spi1Dev != NULL) && (serial != INVALID_HANDLE_VALUE) &&
        (ReportSendSpi1WithHandle(spi1Dev, 0x0DU, "556369297", detail, sizeof(detail)) == 0)) {
        result = ReportRunDtScenario(config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed,
                                     "AT+DTWRITE=H,2,0102030405",
                                     556369297UL, 556369420UL, DT_FORMAT_BINARY, 2U,
                                     fl07Payload, (uint16_t)sizeof(fl07Payload),
                                     detail, sizeof(detail));
        ReportTableAdd(table, "FL-07", "UTC连续下发+缓存+数传",
                       (result == 0) ? "PASS" : ((result > 0) ? "SKIP" : "FAILED"), detail);
    } else {
        if (spi1OpenFailed != 0) {
            (void)snprintf(detail, sizeof(detail), "%s", REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL);
        } else if (uartOpenFailed != 0) {
            (void)snprintf(detail, sizeof(detail), "打开UART失败");
        } else if (spi1Dev == NULL) {
            (void)snprintf(detail, sizeof(detail), "%s，无法自动执行UTC缓存数传流程", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        } else if (serial == INVALID_HANDLE_VALUE) {
            (void)snprintf(detail, sizeof(detail), "未配置UART，无法自动执行UTC缓存数传流程");
        } else if ((config->rs422Port[0] == '\0') || (strcmp(config->rs422Port, "COM?") == 0)) {
            (void)snprintf(detail, sizeof(detail), "未选择RS422接收通道，无法自动执行UTC缓存数传流程");
        }
        ReportTableAdd(table, "FL-07", "UTC连续下发+缓存+数传", "FAILED", detail);
    }
    if (InterlockedCompareExchange(&g_app.longRunIterations, 0, 0) > 0) {
        LONG iterations = InterlockedCompareExchange(&g_app.longRunIterations, 0, 0);
        LONG failures = InterlockedCompareExchange(&g_app.longRunFailures, 0, 0);
        (void)snprintf(detail, sizeof(detail), "ER-07/FL-12 Loop按钮累计运行%ld轮，失败%ld轮；每轮执行遥控、遥测、UTC、数传",
                       iterations, failures);
        ReportTableAdd(table, "ER-07", "长时间运行", (failures == 0) ? "PASS" : "FAILED", detail);
        ReportTableAdd(table, "FL-12", "长时间运行闭环", (failures == 0) ? "PASS" : "FAILED", detail);
    } else {
        ReportTableAdd(table, "ER-07", "长时间运行", "SKIP", "未运行ER-07/FL-12 Loop按钮；该按钮循环执行遥控、遥测、UTC、数传");
        ReportTableAdd(table, "FL-12", "长时间运行闭环", "SKIP", "未运行ER-07/FL-12 Loop按钮；该按钮循环执行遥控、遥测、UTC、数传");
    }
}

static void ReportAddRcErrorRows(ReportTable* table)
{
    ReportTableAddIfMissing(table, "RC-ERR-01", "遥控Byte0错误", "SKIP/人工测试",
                            "需注入V0.7错误Byte0的DLC=8 single frame并确认DUT不执行命令");
    ReportTableAddIfMissing(table, "RC-ERR-02", "遥控DLC错误-短帧", "SKIP/人工测试",
                            "需注入SINGLE控制帧DLC=7并确认DUT不执行命令");
    ReportTableAddIfMissing(table, "RC-ERR-03", "遥控DLC错误-长帧", "SKIP/人工测试",
                            "标准CAN raw injector最大DLC为8，DLC>8需专用故障注入工具覆盖");
    ReportTableAddIfMissing(table, "RC-ERR-04", "遥控CAN ID/类型错误", "SKIP/人工测试",
                            "需注入错误CAN ID/类型并确认DUT不执行命令、状态不变化");
    ReportTableAddIfMissing(table, "RC-ERR-05", "遥控命令/参数异常", "SKIP/人工测试",
                            "需注入不支持命令和越界参数的DLC=8 single frame并确认拒绝执行");
}

static void ReportAddMissingV01Rows(ReportTable* table)
{
    ReportAddRcErrorRows(table);

    ReportTableAddIfMissing(table, "TC-07", "单机复位", "SKIP/人工测试",
                            "复位会中断自动报告流程，需人工记录DUT复位和恢复后的遥测");
    ReportTableAddIfMissing(table, "TC-08", "固件升级", "SKIP/人工测试",
                            "CMD_08 prepare starts APP RS422 receive/write; APP resets after CRC-verified READY; Bootloader revalidates and starts trial; CMD_08 confirm is still required explicitly");
    ReportTableAddIfMissing(table, "TC-12", "版本回滚", "SKIP/人工测试",
                             "需CAN下发保留CMD_0C并通过UART确认unsupported，且不得发生回滚或复位");
    ReportTableAddIfMissing(table, "TC-13", "UTC时间", "SKIP/人工测试",
                            "需下发UTC后写入数传数据并通过RS422记录时间戳确认");
    ReportTableAddIfMissing(table, "TC-14", "直流参数配置", "SKIP/人工测试",
                            "协议参数范围为天线1..8；当前200字节CAN遥测未定义DC回读字段，需串口/TK8710寄存器确认遍历结果");

    ReportTableAddIfMissing(table, "DT-02", "hex格式短记录", "SKIP/人工测试",
                             "需通过AT+DTWRITE注入hex短包，并用RS422捕获解析record内容");
    ReportTableAddIfMissing(table, "DT-03", "字符格式495字节记录", "SKIP/人工测试",
                             "需注入495字节字符串payload，并用RS422确认896字节帧、填充和record内容");
    ReportTableAddIfMissing(table, "DT-04", "hex格式495字节记录", "SKIP/人工测试",
                             "需注入495字节hex payload，并用RS422确认896字节帧、填充和record内容");

    ReportTableAddIfMissing(table, "ER-01", "软件复位恢复", "SKIP/人工测试",
                            "需触发复位并人工确认启动日志、复位字段和遥测恢复");
    ReportTableAddIfMissing(table, "ER-02", "看门狗复位恢复", "SKIP/人工测试",
                            "需硬件看门狗或故障注入环境确认");
    ReportTableAddIfMissing(table, "ER-03", "载荷复位模拟", "SKIP/人工测试",
                            "需外部RESET控制并记录复位时序和恢复遥测");
    ReportTableAddIfMissing(table, "ER-04", REPORT_CAN_LINK_ANOMALY_ITEM, "SKIP/人工测试",
                            "需制造CAN链路异常并观察后续恢复");
    ReportTableAddIfMissing(table, "ER-05", REPORT_RS422_LINK_ANOMALY_ITEM, "SKIP/人工测试",
                            "需可控暂停RS422接收或注入链路异常，确认pending保留和恢复");
    ReportTableAddIfMissing(table, "ER-06", "快速重复命令", "SKIP/人工测试",
                            "需连续下发100条以上遥控并确认最终配置和遥测稳定");
    ReportTableAddIfMissing(table, "ER-07", "长时间运行", "SKIP",
                            "未运行ER-07/FL-12 Loop按钮；该按钮循环执行遥控、遥测、UTC、数传");

    ReportTableAddIfMissing(table, "RF-01", "参数配置", "SKIP/人工测试",
                            "需结合TK8710状态、射频链路或外部观测确认");
    ReportTableAddIfMissing(table, "RF-02", "底噪检测", "SKIP/人工测试",
                            "需射频环境和数传结果确认");
    ReportTableAddIfMissing(table, "RF-03", "单tone模式", "SKIP/人工测试",
                            "需频谱仪确认tone频率和功率");
    ReportTableAddIfMissing(table, "RF-04", "ACM校准", "SKIP/人工测试",
                            "需射频链路或TK8710日志确认");
    ReportTableAddIfMissing(table, "RF-05", "信号采集", "SKIP/人工测试",
                            "需外部信号源和数传结果确认");
    ReportTableAddIfMissing(table, "RF-06", "模式A/B/C", "SKIP/人工测试",
                            "需射频链路和终端环境确认");
    ReportTableAddIfMissing(table, "RF-07", "单用户/速率0双向收发", "SKIP/人工测试",
                            "需终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-08", "单用户/速率1双向收发", "SKIP/人工测试",
                            "需终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-09", "单用户/速率2双向收发", "SKIP/人工测试",
                            "需终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-10", "16用户/速率0双向收发", "SKIP/人工测试",
                            "需16个终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-11", "16用户/速率1双向收发", "SKIP/人工测试",
                            "需16个终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-12", "16用户/速率2双向收发", "SKIP/人工测试",
                            "需16个终端和NS环境确认");
    ReportTableAddIfMissing(table, "RF-13", "稳定性测试", "SKIP/人工测试",
                            "需24小时整机运行确认");

    ReportTableAddIfMissing(table, "FL-01", "正常业务", "SKIP/人工测试",
                            "需完成上电、遥控、遥测、数传、OTA命令和复位闭环");
    ReportTableAddIfMissing(table, "FL-02", "配置覆盖+遥测确认", "SKIP/人工测试",
                            "需连续配置工作模式和速率，并确认后一次配置覆盖前一次配置");
    ReportTableAddIfMissing(table, "FL-03", "错误帧夹杂+状态保持", "SKIP/人工测试",
                            "需正确帧之间插入错误帧并确认状态保持和后续恢复");
    ReportTableAddIfMissing(table, "FL-04", "遥控遥测并发+配置更新", "SKIP/人工测试",
                            "需遥测期间下发配置并确认后续遥测同步更新");
    ReportTableAddIfMissing(table, "FL-05", "数传启动+遥测并行", "SKIP/人工测试",
                            "需RS422数传过程中确认CAN遥测仍正常");
    ReportTableAddIfMissing(table, "FL-06", "数传启动+中止+重启", "SKIP/人工测试",
                            "需数传启动、停止、再次启动并确认包序号和pending策略");
    ReportTableAddIfMissing(table, "FL-07", "UTC连续下发+缓存+数传", "SKIP/人工测试",
                            "需连续UTC、写缓存、数传导出并确认时间戳");
    ReportTableAddIfMissing(table, "FL-08", "寄存器写入+读取+遥测返回", "SKIP/人工测试",
                            "需写寄存器、读寄存器并确认遥测寄存器字段一致");
    ReportTableAddIfMissing(table, "FL-09", "复位恢复+遥测确认", "SKIP/人工测试",
                            "需遥控复位后确认复位次数、来源、启动状态和遥测恢复");
    ReportTableAddIfMissing(table, "FL-10", "看门狗复位+启动路径", "SKIP/人工测试",
                            "需看门狗复位硬件环境确认");
    ReportTableAddIfMissing(table, "FL-11", "高频遥控压力+遥测", "SKIP/人工测试",
                            "需高频连续下发遥控并确认最终状态和遥测稳定");
    ReportTableAddIfMissing(table, "FL-12", "长时间运行闭环", "SKIP",
                            "未运行ER-07/FL-12 Loop按钮；该按钮循环执行遥控、遥测、UTC、数传");

}

static void ReportRunCanCommandSweep(ReportTable* table, void* spi1Dev, HANDLE serial,
                                     int spi1OpenFailed, int uartOpenFailed)
{
    static const uint8_t rfMasks[] = {0x00U, 0x01U, 0x02U, 0x55U, 0xAAU, 0xFFU};
    static const char* reservedAddresses[] = {"0xC020", "0xC024"};
    static const char* reservedCommands[] = {
        "0xC020 0xA55A5AA5", "0xC024 0x5AA5A55A"};
    char detail[256];
    uint32_t registerValue;
    uint32_t originalValue;
    uint32_t afterValue;
    uint32_t registerIndex;
    int reservedWriteOk = 1;

    if ((spi1Dev == NULL) || (spi1OpenFailed != 0)) {
        ReportTableAdd(table, "TC-01", "工作模式遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL "，未遍历0..7");
        ReportTableAdd(table, "TC-02", "速率遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL "，未遍历0..2");
        ReportTableAdd(table, "TC-03", "时隙配置遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        ReportTableAdd(table, "TC-04", "发射功率遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        ReportTableAdd(table, "TC-05", "频率遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        ReportTableAdd(table, "TC-06", "射频通道遥控下发和遥测回读", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL "，未遍历代表值0x00/0x01/0x02/0x55/0xAA/0xFF");
        ReportTableAdd(table, "TC-10", "保留写寄存器遥控不生效", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        ReportTableAdd(table, "TC-11", "寄存器读取遥控和遥测返回", "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        return;
    }
    ReportRunU8RangeWithUart(table, spi1Dev, serial, "TC-01", "工作模式遥控下发和遥测回读",
                             0x01U, 0U, 7U, "RC OK CMD_01 workMode=");
    ReportRunU8RangeWithTelemetry(table, spi1Dev, "TC-02", "速率遥控下发和遥测回读", 0x02U, 0U, 2U, 21U);
    ReportTableAdd(table, "TC-03", "时隙配置遥控下发和遥测回读",
                   (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x03U, "3", 22U, 3U, detail, sizeof(detail)) == 0) ? "PASS" : "FAILED",
                   detail);
    ReportTableAdd(table, "TC-04", "发射功率遥控下发和遥测回读",
                   (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x04U, "4", 23U, 4U, detail, sizeof(detail)) == 0) ? "PASS" : "FAILED",
                   detail);
    ReportTableAdd(table, "TC-05", "频率遥控下发和遥测回读",
                   (ReportSendSpi1AndVerifyTelemetryU32(spi1Dev, 0x05U, "492800000", 24U, 492800000UL, detail, sizeof(detail)) == 0) ? "PASS" : "FAILED",
                   detail);
    ReportRunByteValueSetWithTelemetry(table, spi1Dev, "TC-06", "射频通道遥控下发和遥测回读", 0x06U,
                                       rfMasks, (uint32_t)(sizeof(rfMasks) / sizeof(rfMasks[0])), 28U);
    if (serial == INVALID_HANDLE_VALUE) {
        const char* resultText = ReportMissingAutomatedResourceResult(uartOpenFailed);
        const char* reason = (uartOpenFailed != 0) ? "打开UART失败" :
                              "需要UART确认CMD_0A被拒且寄存器保持";
        ReportTableAdd(table, "TC-10", "保留写寄存器遥控不生效", resultText, reason);
    } else {
        for (registerIndex = 0U; registerIndex < 2U; registerIndex++) {
            if ((ReportReadRegisterReference(serial, reservedAddresses[registerIndex],
                                             &originalValue, detail, sizeof(detail)) != 0) ||
                (ReportSendSpi1AndVerifyUart(spi1Dev, serial, 0x0AU,
                                             reservedCommands[registerIndex],
                                             "RC ERR reason=unsupported command=0x0A",
                                             detail, sizeof(detail)) != 0) ||
                (ReportReadRegisterReference(serial, reservedAddresses[registerIndex],
                                             &afterValue, detail, sizeof(detail)) != 0) ||
                (afterValue != originalValue)) {
                reservedWriteOk = 0;
                break;
            }
        }
        if (reservedWriteOk != 0) {
            (void)snprintf(detail, sizeof(detail),
                           "CMD_0A对0xC020和0xC024均返回unsupported，寄存器前后值一致");
        }
        ReportTableAdd(table, "TC-10", "保留写寄存器遥控不生效",
                       (reservedWriteOk != 0) ? "PASS" : "FAILED", detail);
    }
    if (serial == INVALID_HANDLE_VALUE) {
        const char* resultText = ReportMissingAutomatedResourceResult(uartOpenFailed);
        const char* reason = (uartOpenFailed != 0) ? "打开UART失败" :
                             "需要UART通过AT+RREG取得后端参考值后验证CMD_0B读回";
        ReportTableAdd(table, "TC-11", "寄存器读取遥控和遥测返回", resultText, reason);
    } else if ((ReportReadRegisterReference(serial, "0xC020", &registerValue,
                                            detail, sizeof(detail)) == 0) &&
               (ReportSendSpi1AndVerifyTelemetryU32(spi1Dev, 0x0BU, "0xC020", 67U,
                                                    registerValue, detail, sizeof(detail)) == 0)) {
        ReportTableAdd(table, "TC-11", "寄存器读取遥控和遥测返回", "PASS", detail);
    } else {
        ReportTableAdd(table, "TC-11", "寄存器读取遥控和遥测返回", "FAILED", detail);
    }
}

static void ReportRunTelemetryRead(ReportTable* table, void* spi1Dev, int spi1OpenFailed)
{
    uint8_t tm[TM_LEN];
    char detail[256];

    if ((spi1Dev == NULL) || (spi1OpenFailed != 0)) {
        ReportTableAdd(table, "TM-01", REPORT_CAN_TELEMETRY_ITEM, "SKIP", REPORT_CAN_ADAPTER_MISSING_DETAIL);
        return;
    }
    if (ReportReadCanTelemetryWithAdapter((MiaoyueGuiCanAdapter*)spi1Dev, tm, detail, sizeof(detail)) == 0) {
        (void)snprintf(detail, sizeof(detail), "CAN adapter validated 200-byte telemetry framing: mode=%u rate=%u 异常=0x%08lX",
                       tm[20], tm[21], (unsigned long)ReadLe32(&tm[49]));
        ReportTableAdd(table, "TM-01", REPORT_CAN_TELEMETRY_ITEM, "PASS", detail);
        return;
    }
    ReportTableAdd(table, "TM-01", REPORT_CAN_TELEMETRY_ITEM, "FAILED", detail);
}

static void ReportRunHardwareChecks(ReportTable* table, const ReportRunConfig* config)
{
    char detail[256];
    HANDLE serial = INVALID_HANDLE_VALUE;
    void* spi1Dev = NULL;
    MiaoyueGuiCanAdapter canAdapter;
    int canAdapterOpened = 0;
    int uartConfigured = ((config->uartPort[0] != '\0') && (strcmp(config->uartPort, "COM?") != 0)) ? 1 : 0;
    int uartOpenFailed = 0;
    int spi1OpenFailed = 0;

    (void)memset(&canAdapter, 0, sizeof(canAdapter));

    if (uartConfigured != 0) {
        serial = SerialOpen(config->uartPort, config->uartBaud);
        uartOpenFailed = (serial == INVALID_HANDLE_VALUE) ? 1 : 0;
    }
    if (config->spi1Index >= 0) {
        if ((MiaoyueGuiCanAdapterOpen(&canAdapter) == 0) &&
            (canAdapter.state == MIAOYUE_GUI_CAN_ADAPTER_READY)) {
            spi1Dev = &canAdapter;
            canAdapterOpened = 1;
        } else {
            spi1OpenFailed = 1;
        }
    } else {
        spi1OpenFailed = 1;
    }

    ReportRunRcErrorRows(table, spi1Dev, serial, spi1OpenFailed, uartOpenFailed);
    if (ReportStopRequested() != 0) {
        goto done;
    }
    ReportRunCanCommandSweep(table, spi1Dev, serial, spi1OpenFailed, uartOpenFailed);
    if (ReportStopRequested() != 0) {
        goto done;
    }
    ReportRunTelemetryRead(table, spi1Dev, spi1OpenFailed);
    if (ReportStopRequested() != 0) {
        goto done;
    }
    ReportRunTc12Tc13Rows(table, config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed);
    if (ReportStopRequested() != 0) {
        goto done;
    }

    if (spi1Dev != NULL) {
        if ((ReportSendSpi1WithHandle(spi1Dev, 0x09U, "1", detail, sizeof(detail)) == 0) &&
            (ReportSendSpi1WithHandle(spi1Dev, 0x09U, "0", detail, sizeof(detail)) == 0)) {
            ReportTableAdd(table, "TC-09", "数传打开/关闭遥控", "PASS",
                           "CAN已封装CMD_09参数1和0，完成数传开关遥控；实际数据内容由DT-01..DT-04判定");
        } else {
            ReportTableAdd(table, "TC-09", "数传打开/关闭遥控", "FAILED", detail);
        }
    } else {
        ReportTableAdd(table, "TC-09", "数传打开/关闭遥控",
                       ReportMissingAutomatedResourceResult(spi1OpenFailed),
                         ReportCanAdapterResourceDetail(spi1OpenFailed));
    }
    if (ReportStopRequested() != 0) {
        goto done;
    }

    ReportRunDtRows(table, config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed);
    if (ReportStopRequested() != 0) {
        goto done;
    }
    ReportRunErAndFlowRows(table, config, spi1Dev, serial, spi1OpenFailed, uartOpenFailed);

done:
    if (canAdapterOpened != 0) {
        MiaoyueGuiCanAdapterClose(&canAdapter);
    }
    if (serial != INVALID_HANDLE_VALUE) {
        CloseHandle(serial);
    }
}

static DWORD WINAPI ReportRunThread(LPVOID param)
{
    ReportRunConfig* config = (ReportRunConfig*)param;
    ReportTable table;
    char reportPath[160];
    char rawPath[160];
    FILE* raw;
    uint32_t i;
    int year;
    int month;
    int day;

    (void)memset(&table, 0, sizeof(table));
    GetCurrentTimestamp(config->startTime, sizeof(config->startTime), &year, &month, &day);
    PostLog(WM_APP_LOG_SPI1, "Report tests started UART=%s RS422=%s baud=%lu CAN=%d",
            config->uartPort, config->rs422Port, (unsigned long)config->uartBaud,
            config->spi1Index);
    ReportUpdateProgress(&table);
    ReportRunHardwareChecks(&table, config);
    if (ReportStopRequested() == 0) {
        ReportAddMissingV01Rows(&table);
        ReportUpdateProgress(&table);
    } else {
        PostLog(WM_APP_LOG_SPI1, "Report tests force-stopped after %lu item(s)",
                (unsigned long)table.count);
    }
    GetCurrentTimestamp(config->endTime, sizeof(config->endTime), &year, &month, &day);

    if ((BuildReportPath(reportPath, sizeof(reportPath), "report", "md") == 0) &&
        (ReportWriteMarkdown(reportPath, &table, config) == 0)) {
        PostLog(WM_APP_LOG_SPI1, "Report tests wrote %s", reportPath);
    } else {
        PostLog(WM_APP_LOG_SPI1, "ERROR report tests failed to write markdown report");
    }
    if (BuildReportPath(rawPath, sizeof(rawPath), "raw", "log") == 0) {
        raw = fopen(rawPath, "wb");
        if (raw != NULL) {
            for (i = 0U; i < table.count; i++) {
                (void)fprintf(raw, "%s\t%s\t%s\t%s\r\n",
                              table.rows[i].id, table.rows[i].item,
                              table.rows[i].result, table.rows[i].detail);
            }
            (void)fclose(raw);
            PostLog(WM_APP_LOG_SPI1, "Report tests wrote %s", rawPath);
        }
    }
    PostLog(WM_APP_LOG_SPI1, "Report tests complete PASS=%lu FAILED=%lu SKIP=%lu TOTAL=%lu",
            (unsigned long)table.pass, (unsigned long)table.failed,
            (unsigned long)table.skip, (unsigned long)table.count);
    InterlockedExchange(&g_app.reportRunActive, 0);
    InterlockedExchange(&g_app.reportStop, 0);
    UpdateSpiToggleButtons();
    free(config);
    return 0;
}

static void StopActiveMonitorsForReport(void)
{
    if (InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0) {
        InterlockedExchange(&g_app.spi1Run, 0);
        UpdateSpiToggleButtons();
        PostLog(WM_APP_LOG_SPI1, "CAN RX stopping before report tests");
        if (g_app.spi1Thread != NULL) {
            if (WaitForSingleObject(g_app.spi1Thread, 2000U) == WAIT_OBJECT_0) {
                CloseHandle(g_app.spi1Thread);
                g_app.spi1Thread = NULL;
            } else {
                PostLog(WM_APP_LOG_SPI1, "ERROR CAN RX stop timeout before report tests");
            }
        }
    }

    if (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0) {
        InterlockedExchange(&g_app.spi2Run, 0);
        InterlockedExchange(&g_app.spi2CaptureRequest, 0);
        InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
        InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
        UpdateSpiToggleButtons();
        PostLog(WM_APP_LOG_SPI2, "RS422 RX stopping before report tests");
        if (g_app.spi2Thread != NULL) {
            if (WaitForSingleObject(g_app.spi2Thread, 2000U) == WAIT_OBJECT_0) {
                CloseHandle(g_app.spi2Thread);
                g_app.spi2Thread = NULL;
            } else {
                PostLog(WM_APP_LOG_SPI2, "ERROR RS422 RX stop timeout before report tests");
            }
        }
    }

    UpdateSpiToggleButtons();
}

static DWORD WINAPI LongRunThread(LPVOID param)
{
    ReportRunConfig* config = (ReportRunConfig*)param;
    HANDLE serial = INVALID_HANDLE_VALUE;
    void* spi1Dev = NULL;
    MiaoyueGuiCanAdapter canAdapter;
    int canAdapterOpened = 0;
    uint8_t payload[] = {'l', 'o', 'o', 'p'};
    char detail[256];
    uint32_t iteration = 0U;

    (void)memset(&canAdapter, 0, sizeof(canAdapter));
    PostLog(WM_APP_LOG_SPI1, "ER-07/FL-12 loop starting UART=%s RS422=%s baud=%lu CAN=%d",
            config->uartPort, config->rs422Port, (unsigned long)config->uartBaud,
            config->spi1Index);
    if ((config->uartPort[0] == '\0') || (strcmp(config->uartPort, "COM?") == 0)) {
        PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop requires UART port");
        goto done;
    }
    if ((config->spi1Index < 0) || (config->rs422Port[0] == '\0') ||
        (strcmp(config->rs422Port, "COM?") == 0)) {
        PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop requires CAN and RS422 selections");
        goto done;
    }
    serial = SerialOpen(config->uartPort, config->uartBaud);
    if (serial == INVALID_HANDLE_VALUE) {
        PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop open UART failed");
        goto done;
    }
    if ((MiaoyueGuiCanAdapterOpen(&canAdapter) != 0) ||
        (canAdapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop open CAN adapter failed");
        goto done;
    }
    spi1Dev = &canAdapter;
    canAdapterOpened = 1;
    if ((ReportSendSpi1WithHandle(spi1Dev, 0x01U, "1",
                                  detail, sizeof(detail)) != 0) ||
        (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "0", 21U,
                                          0U, detail, sizeof(detail)) != 0)) {
        if (config->maxIterations != 0U) {
            printf("PHASE1_STABILITY_SETUP_FAIL %s\n", detail);
        }
        goto done;
    }
    while ((InterlockedCompareExchange(&g_app.longRunStop, 0, 0) == 0) &&
           ((config->maxIterations == 0U) ||
            (iteration < config->maxIterations))) {
        uint32_t utcSeconds = (uint32_t)time(NULL);
        MiaoyueGuiCanFrame utcFrame = {0};
        int stepOk = 1;

        iteration++;
        PostLog(WM_APP_LOG_SPI1, "ER-07/FL-12 loop iteration=%lu start", (unsigned long)iteration);
        if (ReportSendSpi1AndVerifyTelemetry(spi1Dev, 0x02U, "0", 21U, 0U, detail, sizeof(detail)) != 0) {
            PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop RC/TM failed: %s", detail);
            stepOk = 0;
        }
        utcFrame.id = 0x500U;
        utcFrame.dlc = 8U;
        utcFrame.data[0] = 0xAAU;
        utcFrame.data[1] = 0x11U;
        utcFrame.data[2] = (uint8_t)utcSeconds;
        utcFrame.data[3] = (uint8_t)(utcSeconds >> 8U);
        utcFrame.data[4] = (uint8_t)(utcSeconds >> 16U);
        utcFrame.data[5] = (uint8_t)(utcSeconds >> 24U);
        if ((stepOk != 0) && (MiaoyueGuiCanAdapterSend(&canAdapter, &utcFrame) != 0)) {
            PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop UTC broadcast failed");
            stepOk = 0;
        }
        if ((stepOk != 0) &&
            (ReportRunDtScenario(config, spi1Dev, serial, 0, 0, "AT+DTWRITE=S,3,loop",
                                 utcSeconds, utcSeconds + 120U, DT_FORMAT_STRING, 3U,
                                 payload, (uint16_t)sizeof(payload), detail, sizeof(detail)) != 0)) {
            PostLog(WM_APP_LOG_SPI1, "ERROR ER-07/FL-12 loop DT failed: %s", detail);
            stepOk = 0;
        }
        InterlockedIncrement(&g_app.longRunIterations);
        if (stepOk == 0) {
            InterlockedIncrement(&g_app.longRunFailures);
        }
        PostLog(WM_APP_LOG_SPI1, "ER-07/FL-12 loop iteration=%lu %s",
                (unsigned long)iteration, (stepOk != 0) ? "PASS" : "FAILED");
        if (config->maxIterations != 0U) {
            printf("PHASE1_STABILITY round=%lu result=%s %s\n",
                   (unsigned long)iteration,
                   (stepOk != 0) ? "PASS" : "FAIL", detail);
            fflush(stdout);
        }
        Sleep(1000);
    }

done:
    if (serial != INVALID_HANDLE_VALUE) {
        (void)ReportSendAtAndWaitOk(serial, "AT+STOP", detail, sizeof(detail));
    }
    if (canAdapterOpened != 0) {
        (void)ReportSendSpi1WithHandle(spi1Dev, 0x02U, "0",
                                       detail, sizeof(detail));
    }
    if (canAdapterOpened != 0) {
        MiaoyueGuiCanAdapterClose(&canAdapter);
    }
    if (serial != INVALID_HANDLE_VALUE) {
        CloseHandle(serial);
    }
    PostLog(WM_APP_LOG_SPI1, "ER-07/FL-12 loop stopped iterations=%ld failures=%ld",
            InterlockedCompareExchange(&g_app.longRunIterations, 0, 0),
            InterlockedCompareExchange(&g_app.longRunFailures, 0, 0));
    InterlockedExchange(&g_app.longRunActive, 0);
    InterlockedExchange(&g_app.longRunStop, 0);
    UpdateSpiToggleButtons();
    free(config);
    return 0;
}

static void StartReportTests(void)
{
    ReportRunConfig* config;

    if (InterlockedCompareExchange(&g_app.reportRunActive, 1, 0) != 0) {
        InterlockedExchange(&g_app.reportStop, 1);
        SetWindowTextA(g_app.reportRun, "Stopping...");
        PostLog(WM_APP_LOG_SPI1, "Report tests stop requested");
        return;
    }
    StopActiveMonitorsForReport();
    if (InterlockedCompareExchange(&g_app.longRunActive, 1, 1) != 0) {
        InterlockedExchange(&g_app.reportRunActive, 0);
        PostLog(WM_APP_LOG_SPI1, "ERROR stop ER-07/FL-12 loop before running report tests");
        return;
    }
    if ((InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0) ||
        (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0)) {
        InterlockedExchange(&g_app.reportRunActive, 0);
        PostLog(WM_APP_LOG_SPI1, "ERROR CAN/RS422 monitors did not stop before running report tests");
        return;
    }
    config = (ReportRunConfig*)calloc(1U, sizeof(*config));
    if (config == NULL) {
        InterlockedExchange(&g_app.reportRunActive, 0);
        return;
    }
    ReadReportRunConfigFromUi(config);
    InterlockedExchange(&g_app.reportStop, 0);
    if (g_app.reportProgress != NULL) {
        SendMessageA(g_app.reportProgress, PBM_SETPOS, 0, 0);
    }
    UpdateSpiToggleButtons();
    g_app.reportThread = CreateThread(NULL, 0, ReportRunThread, config, 0, NULL);
    if (g_app.reportThread == NULL) {
        UpdateSpiToggleButtons();
        InterlockedExchange(&g_app.reportRunActive, 0);
        free(config);
        PostLog(WM_APP_LOG_SPI1, "ERROR create report test thread failed");
    }
}

static void ToggleLongRun(void)
{
    ReportRunConfig* config;

    if (InterlockedCompareExchange(&g_app.longRunActive, 1, 1) != 0) {
        InterlockedExchange(&g_app.longRunStop, 1);
        SetWindowTextA(g_app.longRun, "Stopping...");
        return;
    }
    StopActiveMonitorsForReport();
    if (InterlockedCompareExchange(&g_app.reportRunActive, 1, 1) != 0) {
        PostLog(WM_APP_LOG_SPI1, "ERROR stop report tests before ER-07/FL-12 loop");
        return;
    }
    if ((InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0) ||
        (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0)) {
        PostLog(WM_APP_LOG_SPI1, "ERROR CAN/RS422 monitors did not stop before ER-07/FL-12 loop");
        return;
    }
    config = (ReportRunConfig*)calloc(1U, sizeof(*config));
    if (config == NULL) {
        PostLog(WM_APP_LOG_SPI1, "ERROR allocate ER-07/FL-12 loop config failed");
        return;
    }
    if (g_app.longRunThread != NULL) {
        CloseHandle(g_app.longRunThread);
        g_app.longRunThread = NULL;
    }
    ReadReportRunConfigFromUi(config);
    InterlockedExchange(&g_app.longRunIterations, 0);
    InterlockedExchange(&g_app.longRunFailures, 0);
    InterlockedExchange(&g_app.longRunStop, 0);
    InterlockedExchange(&g_app.longRunActive, 1);
    UpdateSpiToggleButtons();
    g_app.longRunThread = CreateThread(NULL, 0, LongRunThread, config, 0, NULL);
    if (g_app.longRunThread == NULL) {
        InterlockedExchange(&g_app.longRunActive, 0);
        free(config);
        UpdateSpiToggleButtons();
        PostLog(WM_APP_LOG_SPI1, "ERROR create ER-07/FL-12 loop thread failed");
    }
}

static void PostLog(UINT msg, const char* fmt, ...)
{
#ifdef _WIN32
    char stack[2048];
    char timestamp[32];
    char* raw;
    char* text;
    va_list ap;
    int len;
    int year;
    int month;
    int day;
    size_t rawLen;
    size_t lineCount = 1U;
    size_t i;

    if (g_app.hwnd == NULL) {
        return;
    }

    va_start(ap, fmt);
    len = vsnprintf(stack, sizeof(stack), fmt, ap);
    va_end(ap);
    if (len < 0) {
        return;
    }
    raw = (char*)malloc((size_t)len + 3U);
    if (raw == NULL) {
        return;
    }
    va_start(ap, fmt);
    (void)vsnprintf(raw, (size_t)len + 1U, fmt, ap);
    va_end(ap);
    (void)strcat(raw, "\r\n");
    rawLen = strlen(raw);
    for (i = 0U; i < rawLen; i++) {
        if (raw[i] == '\n') {
            lineCount++;
        }
    }
    text = (char*)malloc(rawLen + (lineCount * 24U) + 1U);
    if (text == NULL) {
        free(raw);
        return;
    }
    GetCurrentTimestamp(timestamp, sizeof(timestamp), &year, &month, &day);
    (void)year;
    (void)month;
    (void)day;
    if (FormatTimestampedLog(text, rawLen + (lineCount * 24U) + 1U, timestamp, raw) != 0) {
        free(raw);
        free(text);
        return;
    }
    free(raw);
    (void)PostMessageA(g_app.hwnd, msg, 0, (LPARAM)text);
#else
    (void)msg;
    (void)fmt;
#endif
}

static int TrimStartForAppend(int currentLength, int appendLength, int maxLength);

static wchar_t* Utf8ToWideAlloc(const char* text)
{
    int needed;
    wchar_t* wide;

    if (text == NULL) {
        text = "";
    }
    needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (needed <= 0) {
        needed = MultiByteToWideChar(CP_ACP, 0, text, -1, NULL, 0);
    }
    if (needed <= 0) {
        return NULL;
    }
    wide = (wchar_t*)calloc((size_t)needed, sizeof(*wide));
    if (wide == NULL) {
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, needed) <= 0) {
        if (MultiByteToWideChar(CP_ACP, 0, text, -1, wide, needed) <= 0) {
            free(wide);
            return NULL;
        }
    }
    return wide;
}

static void AppendLogText(HWND edit, const char* text)
{
#ifdef _WIN32
    wchar_t* wide = Utf8ToWideAlloc(text);
    int appendLength = (wide == NULL) ? (int)strlen(text) : (int)wcslen(wide);
    int length = GetWindowTextLengthW(edit);
    int trim = TrimStartForAppend(length, appendLength, LOG_MAX_CHARS);

    if (trim > 0) {
        SendMessageW(edit, EM_SETSEL, 0, (LPARAM)trim);
        SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"");
        length = GetWindowTextLengthW(edit);
    }
    SendMessageW(edit, EM_SETSEL, (WPARAM)length, (LPARAM)length);
    if (wide != NULL) {
        SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)wide);
        free(wide);
    } else {
        SendMessageA(edit, EM_REPLACESEL, FALSE, (LPARAM)text);
    }
#else
    (void)edit;
    (void)text;
#endif
}

static int TrimStartForAppend(int currentLength, int appendLength, int maxLength)
{
    int overflow = currentLength + appendLength - maxLength;

    if (overflow <= 0) {
        return 0;
    }
    overflow += maxLength / 4;
    if (overflow > currentLength) {
        return currentLength;
    }
    return overflow;
}

static const char* GetCommandHint(uint8_t command)
{
    switch (command) {
        case 0x01U: return "mode: 0..7 decimal; use manual raw for DUT negative tests";
        case 0x02U: return "rate: 0..2 decimal; maps to TK8710 6/7/8; use manual raw for invalid tests";
        case 0x03U: return "slotConfig: 1 byte decimal/0x, e.g. 64 or 0x40";
        case 0x04U: return "txPower: 1 byte decimal, e.g. 26";
        case 0x05U: return "frequency: decimal Hz or 0x-prefixed u32, e.g. 473200000";
        case 0x06U: return "rfMask: 1 byte hex/decimal, e.g. 0xFF";
        case 0x07U: return "reset: no params";
        case 0x08U: return "upgrade: prepare/1 or confirm/2";
        case 0x09U: return "data transfer switch: 0=off, 1=on; other params ignored";
        case 0x0AU: return "reserved negative test: regAddr regValue, e.g. 0xC020 0xAABBCCDD";
        case 0x0BU: return "read reg: regAddr, e.g. 0x1234";
        case 0x0CU: return "rollback: 6 raw hex bytes, e.g. 01 02 03 04 05 06";
        case 0x0DU: return "reserved negative test: UTC seconds, e.g. 1723246576";
        case 0x0EU: return "DC: antenna iDc qDc, e.g. 1 0x0010 0xFFF0";
        case GUI_COMMAND_MANUAL_RAW: return "manual raw CAN command frame: exactly 8 hex bytes";
        default: return "";
    }
}

static int ParseHexBytes(const char* text, uint8_t* out, uint32_t maxLen, uint32_t* outLen)
{
    uint32_t count = 0U;
    const char* p = text;

    while ((p != NULL) && (*p != '\0')) {
        char* end;
        char token[16];
        uint32_t tokenLen = 0U;
        int base = 16;
        unsigned long value;

        while ((*p == ' ') || (*p == '\t') || (*p == ',') || (*p == ';')) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        while ((*p != '\0') && (*p != ' ') && (*p != '\t') && (*p != ',') && (*p != ';')) {
            if (tokenLen >= (sizeof(token) - 1U)) {
                return -1;
            }
            token[tokenLen++] = *p++;
        }
        token[tokenLen] = '\0';
        if ((tokenLen > 2U) && (token[0] == '0') && ((token[1] == 'x') || (token[1] == 'X'))) {
            base = 0;
        }
        value = strtoul(token, &end, base);
        if ((end == token) || (*end != '\0')) {
            return -1;
        }
        if ((value > 0xFFUL) || (count >= maxLen)) {
            return -1;
        }
        out[count++] = (uint8_t)value;
    }
    *outLen = count;
    return 0;
}

static int BuildGuiCommand(uint8_t command, const uint8_t* params, uint32_t paramLen, uint8_t* tx)
{
    if ((command == 0U) || (command > 0x0EU) || (paramLen > 6U)) {
        return -1;
    }
    BuildCommand(tx, command);
    if (paramLen != 0U) {
        (void)memcpy(&tx[3], params, paramLen);
    }
    FinishCommand(tx);
    return 0;
}

static uint8_t CommandRepeatCount(uint8_t command)
{
    (void)command;
    return 1U;
}

static uint8_t CommandFromComboIndex(int commandIndex)
{
    return (commandIndex == 14) ? GUI_COMMAND_MANUAL_RAW : (uint8_t)(commandIndex + 1);
}

static void FormatCommandLogLabel(uint8_t selectedCommand, const uint8_t* tx,
                                  char* out, size_t outSize)
{
    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    if (selectedCommand == GUI_COMMAND_MANUAL_RAW) {
        (void)snprintf(out, outSize, "manual CAN frame");
        return;
    }
    (void)snprintf(out, outSize, "CMD_%02X", (tx != NULL) ? tx[2] : selectedCommand);
}

static int ParseU32Token(const char* text, uint32_t* value)
{
    char* end;
    unsigned long parsed;
    int base = 10;

    if ((text == NULL) || (value == NULL) || (*text == '\0') ||
        (isspace((unsigned char)*text) != 0) || (*text == '+') || (*text == '-')) {
        return -1;
    }
    if ((text[0] == '0') && ((text[1] == 'x') || (text[1] == 'X'))) {
        base = 16;
    }
    errno = 0;
    parsed = strtoul(text, &end, base);
    if ((errno == ERANGE) || (end == text) || (*end != '\0') ||
        (parsed > UINT32_MAX)) {
        return -1;
    }
    *value = (uint32_t)parsed;
    return 0;
}

static int ParseCliHexByte(const char* text, uint8_t* value)
{
    char* end;
    unsigned long parsed;

    if ((text == NULL) || (value == NULL) || (*text == '\0') ||
        (isspace((unsigned char)*text) != 0) || (*text == '+') || (*text == '-')) {
        return -1;
    }
    errno = 0;
    parsed = strtoul(text, &end, 16);
    if ((errno == ERANGE) || (end == text) || (*end != '\0') || (parsed > 0xFFUL)) {
        return -1;
    }
    *value = (uint8_t)parsed;
    return 0;
}

static int NextToken(const char** cursor, char* token, size_t tokenSize)
{
    const char* p = *cursor;
    size_t len = 0U;

    while ((*p == ' ') || (*p == '\t') || (*p == ',') || (*p == ';')) {
        p++;
    }
    if (*p == '\0') {
        *cursor = p;
        return 0;
    }
    while ((*p != '\0') && (*p != ' ') && (*p != '\t') && (*p != ',') && (*p != ';')) {
        if (len >= (tokenSize - 1U)) {
            return -1;
        }
        token[len++] = *p++;
    }
    token[len] = '\0';
    *cursor = p;
    return 1;
}

static int ParseCommandValues(const char* text, uint32_t* values, uint32_t maxValues,
                              uint32_t* valueCount)
{
    const char* cursor = text;
    uint32_t count = 0U;

    while (count < maxValues) {
        char token[32];
        int tokenResult = NextToken(&cursor, token, sizeof(token));

        if (tokenResult < 0) {
            return -1;
        }
        if (tokenResult == 0) {
            *valueCount = count;
            return 0;
        }
        if (ParseU32Token(token, &values[count]) != 0) {
            return -1;
        }
        count++;
    }
    {
        char token[32];
        if (NextToken(&cursor, token, sizeof(token)) != 0) {
            return -1;
        }
    }
    *valueCount = count;
    return 0;
}

static int MiaoyueGuiParseCanCommandParams(uint8_t command, const char* text,
                                           uint8_t* params, uint32_t* paramLen,
                                           char* error, size_t errorSize)
{
    uint32_t values[3];
    uint32_t valueCount = 0U;

    if ((params == NULL) || (paramLen == NULL)) {
        (void)snprintf(error, errorSize, "internal command parse error");
        return -1;
    }
    *paramLen = 0U;
    switch (command) {
        case 0x01U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] > 7U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            *paramLen = 1U;
            break;
        case 0x02U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] > 2U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            *paramLen = 1U;
            break;
        case 0x03U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] == 0U) || (values[0] > 0xFFU)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            *paramLen = 1U;
            break;
        case 0x04U:
        case 0x06U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] > 0xFFU)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            *paramLen = 1U;
            break;
        case 0x05U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            WriteLe32(params, values[0]);
            *paramLen = 4U;
            break;
        case 0x0DU:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            WriteLe32(params, values[0]);
            *paramLen = 4U;
            break;
        case 0x07U:
            if ((text != NULL) && (strspn(text, " \t,;") != strlen(text))) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            break;
        case 0x08U:
        {
            const char* cursor = text;
            char token[32];
            char extra[32];
            uint32_t operation;

            if ((NextToken(&cursor, token, sizeof(token)) != 1) ||
                (NextToken(&cursor, extra, sizeof(extra)) != 0)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            if (strcmp(token, "prepare") == 0) {
                operation = 1U;
            } else if (strcmp(token, "confirm") == 0) {
                operation = 2U;
            } else if ((ParseU32Token(token, &operation) != 0) ||
                       ((operation != 1U) && (operation != 2U))) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)operation;
            *paramLen = 1U;
            break;
        }
        case 0x09U:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] > 1U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            *paramLen = 1U;
            break;
        case 0x0AU:
            if ((ParseCommandValues(text, values, 2U, &valueCount) != 0) ||
                (valueCount != 2U) || (values[0] > 0xFFFFU)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            WriteLe16(&params[0], (uint16_t)values[0]);
            WriteLe32(&params[2], values[1]);
            *paramLen = 6U;
            break;
        case 0x0BU:
            if ((ParseCommandValues(text, values, 1U, &valueCount) != 0) ||
                (valueCount != 1U) || (values[0] > 0xFFFFU)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            WriteLe16(&params[0], 0U);
            WriteLe16(&params[2], (uint16_t)values[0]);
            *paramLen = 4U;
            break;
        case 0x0CU:
            if ((ParseHexBytes(text, params, 6U, paramLen) != 0) ||
                (*paramLen != 6U)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            break;
        case 0x0EU:
            if ((ParseCommandValues(text, values, 3U, &valueCount) != 0) ||
                (valueCount != 3U) || (values[0] < 1U) || (values[0] > 8U) ||
                (values[1] > 0xFFFFU) || (values[2] > 0xFFFFU)) {
                (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
                return -1;
            }
            params[0] = (uint8_t)values[0];
            WriteLe16(&params[1], (uint16_t)values[1]);
            WriteLe16(&params[3], (uint16_t)values[2]);
            *paramLen = 5U;
            break;
        case 0x10U:
            if ((text != NULL) && (strspn(text, " \t,;") != strlen(text))) {
                (void)snprintf(error, errorSize, "exit upgrade takes no parameter");
                return -1;
            }
            break;
        default:
            (void)snprintf(error, errorSize, "unknown command");
            return -1;
    }
    return 0;
}

static int BuildGuiCommandFromText(uint8_t command, const char* text, uint8_t* tx,
                                   uint32_t* txLength, uint8_t* requestSpi2Capture,
                                   char* error, size_t errorSize)
{
    uint8_t params[6];
    uint32_t paramLen = 0U;

    if ((tx == NULL) || (txLength == NULL) || (requestSpi2Capture == NULL)) {
        (void)snprintf(error, errorSize, "internal command build error");
        return -1;
    }
    *txLength = SPI1_PAGE_LEN;
    *requestSpi2Capture = 0U;
    (void)memset(params, 0, sizeof(params));
    if (command == GUI_COMMAND_MANUAL_RAW) {
        (void)memset(tx, 0, TM_LEN);
        if ((ParseHexBytes(text, tx, SPI1_PAGE_LEN, &paramLen) != 0) || (paramLen == 0U)) {
            (void)snprintf(error, errorSize, "%s", GetCommandHint(command));
            return -1;
        }
        *txLength = paramLen;
        *requestSpi2Capture = (uint8_t)IsDataTransferCommandFrame(tx, paramLen);
        return 0;
    }
    if (MiaoyueGuiParseCanCommandParams(command, text, params, &paramLen,
                                         error, errorSize) != 0) {
        return -1;
    }
    if (BuildGuiCommand(command, params, paramLen, tx) != 0) {
        (void)snprintf(error, errorSize, "command build failed");
        return -1;
    }
    *requestSpi2Capture = ((command == 0x09U) && (tx[3] == 1U)) ? 1U : 0U;
    return 0;
}

static int MiaoyueGuiBuildCanCommandFrame(uint8_t command, const char* text,
                                           uint8_t bus,
                                           MiaoyueGuiCanFrame* frames,
                                           uint32_t* frameCount,
                                          char* error,
                                          size_t errorSize)
{
    uint32_t paramLen;

    if ((frames == NULL) || (frameCount == NULL) ||
        (bus > MIAOYUE_GUI_CAN_BUS_B)) {
        (void)snprintf(error, errorSize, "internal CAN command build error");
        return -1;
    }
    (void)memset(frames, 0, sizeof(frames[0]));
    (void)memset(frames[0].data, 0xAA, sizeof(frames[0].data));
    if (command == GUI_COMMAND_MANUAL_RAW) {
        if ((ParseHexBytes(text, frames[0].data, 8U, &paramLen) != 0) ||
            (paramLen != 8U)) {
            (void)snprintf(error, errorSize, "manual CAN command must be exactly 8 bytes");
            return -1;
        }
    } else {
        frames[0].data[0] = 0x76U;
        frames[0].data[1] = command;
        if (MiaoyueGuiParseCanCommandParams(command, text,
                                             &frames[0].data[2], &paramLen,
                                             error, errorSize) != 0) {
            return -1;
        }
    }
    frames[0].id = MiaoyueGuiCanBuildId(1U, 0U, MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U);
    frames[0].dlc = 8U;
    *frameCount = 1U;
    return 0;
}

static void MiaoyueGuiCanEnsureRxLock(void)
{
    if (InterlockedCompareExchange(&g_canRxLockReady, 1, 0) == 0) {
        InitializeCriticalSection(&g_canRxLock);
    }
}

static void MiaoyueGuiCanEnsureSharedAdapterLock(void)
{
    if (InterlockedCompareExchange(&g_sharedCanAdapterLockReady, 1, 0) == 0) {
        InitializeCriticalSection(&g_sharedCanAdapterLock);
    }
}

static void MiaoyueGuiCanRecvCallback(void* DevHandle,
                                      uint8_t CanType,
                                      uint8_t Remote,
                                      uint8_t Brs,
                                      uint8_t IdType,
                                      uint32_t Id,
                                      uint16_t TimestampRaw,
                                      uint8_t DataLength,
                                      const uint8_t* Data)
{
    uint32_t index;
    (void)DevHandle;
    (void)Brs;
    (void)TimestampRaw;

    if ((CanType != 0U) || (Remote != 0U) || (IdType != 0U) ||
        (Id > 0x7FFU) || (DataLength > 8U) || (Data == NULL)) {
        return;
    }
    MiaoyueGuiCanEnsureRxLock();
    EnterCriticalSection(&g_canRxLock);
    if (g_canRxCount >= MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY) {
        g_canRxHead = (g_canRxHead + 1U) % MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY;
        g_canRxCount--;
    }
    index = (g_canRxHead + g_canRxCount) % MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY;
    g_canRxQueue[index].id = (uint16_t)Id;
    g_canRxQueue[index].dlc = DataLength;
    (void)memset(g_canRxQueue[index].data, 0, sizeof(g_canRxQueue[index].data));
    (void)memcpy(g_canRxQueue[index].data, Data, DataLength);
    g_canRxCount++;
    LeaveCriticalSection(&g_canRxLock);
}

static int MiaoyueGuiCanAdapterOpen(MiaoyueGuiCanAdapter* adapter)
{
    const char *requestedSerial = getenv("MIAOYUE_CAN_SERIAL");
    char serialNumber[64];
    char* scanText;
    char* serialStart;
    char* serialEnd;
    void* device;
    int deviceCount = 0;
    int selectedIndex;

    if (adapter == NULL) {
        return -1;
    }
    (void)memset(adapter, 0, sizeof(*adapter));
    if (LoadJtoolCanApi() != 0) {
        adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
        return 0;
    }
    device = NULL;
    if ((requestedSerial != NULL) && (requestedSerial[0] != '\0')) {
        device = g_DevOpen(dev_can, (char *)requestedSerial, 0);
        if (device == NULL) {
            adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
            return -1;
        }
    }
    selectedIndex = (g_app.spi1Device != NULL) ?
        SelectedComboIndex(g_app.spi1Device) : -1;
    if ((device == NULL) && (selectedIndex >= 0) && (selectedIndex < g_app.deviceCount)) {
        DeviceEntry* selected = &g_app.devices[selectedIndex];
        if (selected->type == DEVICE_ENTRY_SN) {
            device = g_DevOpen(dev_can, selected->sn, 0);
        } else {
            device = g_DevOpen(dev_can, NULL, selected->id);
        }
        if (device == NULL) {
            adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
            return -1;
        }
    }
    if (device == NULL) {
        scanText = g_DevicesScan(dev_can, &deviceCount);
        serialStart = (scanText != NULL) ? strstr(scanText, "SN:") : NULL;
        serialEnd = (serialStart != NULL) ? strchr(serialStart + 3, ')') : NULL;
        if ((deviceCount > 0) && (serialStart != NULL) && (serialEnd != NULL) &&
            ((size_t)(serialEnd - (serialStart + 3)) < sizeof(serialNumber))) {
            size_t serialLength = (size_t)(serialEnd - (serialStart + 3));
            (void)memcpy(serialNumber, serialStart + 3, serialLength);
            serialNumber[serialLength] = '\0';
            device = g_DevOpen(dev_can, serialNumber, 0);
        }
        if (device == NULL) {
            device = g_DevOpen(dev_can, NULL, 0);
        }
    }
    if (device == NULL) {
        adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
        return -1;
    }
    if ((g_JCANSetNominalSpeed(device, 12U) != ErrNone) ||
        (g_JCANSetTerminalResistance(device, 1U) != ErrNone) ||
        (g_CANRegisterRecvCallback(device, MiaoyueGuiCanRecvCallback) != ErrNone) ||
        (g_CANStart(device, CAN_MODE_NORMAL) != ErrNone)) {
        (void)g_CANCloseRecvCallback(device);
        (void)g_CANStop(device);
        (void)g_DevClose(device);
        adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
        return -1;
    }
    adapter->device = device;
    adapter->started = 1U;
    adapter->state = MIAOYUE_GUI_CAN_ADAPTER_READY;
    return 0;
}

static int MiaoyueGuiCanMockAdapterOpen(MiaoyueGuiCanAdapter* adapter)
{
    if (adapter == NULL) {
        return -1;
    }
    (void)memset(adapter, 0, sizeof(*adapter));
    adapter->state = MIAOYUE_GUI_CAN_ADAPTER_READY;
    adapter->mockEnabled = 1U;
    return 0;
}

static int MiaoyueGuiCanAdapterSend(MiaoyueGuiCanAdapter* adapter,
                                    const MiaoyueGuiCanFrame* frame)
{
    if ((adapter == NULL) || (frame == NULL) ||
        (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        return MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
    }
    if (adapter->mockEnabled != 0U) {
        uint32_t index;
        if (adapter->queueCount >= MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY) {
            return -1;
        }
        index = (adapter->queueHead + adapter->queueCount) % MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY;
        adapter->queue[index] = *frame;
        adapter->queueCount++;
    } else {
        if ((adapter->device == NULL) || (g_CANSend == NULL)) {
            return MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
        }
        if (g_CANSend(adapter->device,
                      0U,
                      0U,
                      0U,
                      0U,
                      frame->id,
                      frame->dlc,
                      frame->data) != ErrNone) {
            return -1;
        }
    }
    return 0;
}

static int MiaoyueGuiCanAdapterReceive(MiaoyueGuiCanAdapter* adapter,
                                       MiaoyueGuiCanFrame* frame)
{
    if ((adapter == NULL) || (frame == NULL) ||
        (adapter->state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        return MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
    }
    if (adapter->mockEnabled != 0U) {
        if (adapter->queueCount == 0U) {
            return 1;
        }
        *frame = adapter->queue[adapter->queueHead];
        adapter->queueHead = (adapter->queueHead + 1U) % MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY;
        adapter->queueCount--;
    } else {
        MiaoyueGuiCanEnsureRxLock();
        EnterCriticalSection(&g_canRxLock);
        if (g_canRxCount == 0U) {
            LeaveCriticalSection(&g_canRxLock);
            return 1;
        }
        *frame = g_canRxQueue[g_canRxHead];
        g_canRxHead = (g_canRxHead + 1U) % MIAOYUE_GUI_CAN_MOCK_QUEUE_CAPACITY;
        g_canRxCount--;
        LeaveCriticalSection(&g_canRxLock);
    }
    return 0;
}

static void MiaoyueGuiCanAdapterClose(MiaoyueGuiCanAdapter* adapter)
{
    if (adapter != NULL) {
        if ((adapter->mockEnabled == 0U) && (adapter->device != NULL)) {
            if (g_CANCloseRecvCallback != NULL) {
                (void)g_CANCloseRecvCallback(adapter->device);
            }
            if ((adapter->started != 0U) && (g_CANStop != NULL)) {
                (void)g_CANStop(adapter->device);
            }
            if (g_DevClose != NULL) {
                (void)g_DevClose(adapter->device);
            }
            adapter->device = NULL;
            adapter->started = 0U;
        }
        adapter->state = MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
    }
}

static int SendCanFrameViaSharedAdapter(const MiaoyueGuiCanFrame* frame)
{
    int status;
    MiaoyueGuiCanAdapter localAdapter;

    if (frame == NULL) {
        return MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED;
    }
    MiaoyueGuiCanEnsureSharedAdapterLock();
    EnterCriticalSection(&g_sharedCanAdapterLock);
    if (InterlockedCompareExchange(&g_sharedCanAdapterActive, 1, 1) != 0) {
        status = MiaoyueGuiCanAdapterSend(&g_sharedCanAdapter, frame);
        LeaveCriticalSection(&g_sharedCanAdapterLock);
        return status;
    }

    (void)MiaoyueGuiCanAdapterOpen(&localAdapter);
    status = MiaoyueGuiCanAdapterSend(&localAdapter, frame);
    MiaoyueGuiCanAdapterClose(&localAdapter);
    LeaveCriticalSection(&g_sharedCanAdapterLock);
    return status;
}

static int QueueSpi1Command(Spi1CommandQueue* queue, const uint8_t* tx,
                            uint32_t txLength, uint8_t isManual,
                            uint8_t requestSpi2Capture)
{
    if ((queue == NULL) || (tx == NULL) || (txLength == 0U) || (txLength > SPI1_PAGE_LEN)) {
        return -1;
    }
    (void)memset(queue->tx, 0, sizeof(queue->tx));
    (void)memcpy(queue->tx, tx, txLength);
    queue->txLength = txLength;
    queue->isManual = (isManual != 0U) ? 1U : 0U;
    queue->requestSpi2Capture = (requestSpi2Capture != 0U) ? 1U : 0U;
    queue->repeatRemaining = CommandRepeatCount(((isManual == 0U) && (txLength > 2U)) ? tx[2] : 0U);
    queue->pending = 1U;
    return 0;
}

static int TakeSpi1Command(Spi1CommandQueue* queue, uint8_t* tx,
                           uint32_t* txLength, uint8_t* isManual,
                           uint8_t* requestSpi2Capture)
{
    if ((queue == NULL) || (tx == NULL)) {
        return 0;
    }
    if (txLength != NULL) {
        *txLength = SPI1_PAGE_LEN;
    }
    if (isManual != NULL) {
        *isManual = 0U;
    }
    if (requestSpi2Capture != NULL) {
        *requestSpi2Capture = 0U;
    }
    if (queue->pending == 0U) {
        (void)memset(tx, 0, TM_LEN);
        return 0;
    }
    (void)memcpy(tx, queue->tx, TM_LEN);
    if (txLength != NULL) {
        *txLength = queue->txLength;
    }
    if (isManual != NULL) {
        *isManual = queue->isManual;
    }
    if (requestSpi2Capture != NULL) {
        *requestSpi2Capture = queue->requestSpi2Capture;
    }
    if (queue->repeatRemaining > 0U) {
        queue->repeatRemaining--;
    }
    if (queue->repeatRemaining == 0U) {
        queue->pending = 0U;
    }
    return 1;
}

static int ValidateTelemetry(const uint8_t* rx)
{
    return ((rx[0] == 0x90U) && (rx[1] == 0xEBU) &&
            (Checksum8(rx, 2U, 198U) == rx[199])) ? 0 : -1;
}

static void FormatTelemetry(const uint8_t* rx, char* out, size_t outSize)
{
    char hex[640];

    FormatHex(hex, sizeof(hex), rx, TM_LEN);
    (void)snprintf(out, outSize,
                   "checksum=OK noise=[%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f]\r\n"
                   "param mode=%u rate=%u slotConfig=%u txPower=%u freqHz=%lu rfMask=%u\r\n"
                   "ver=%u.%u.%u uptime=%lu rxCount=%lu txCount=%lu resetCount=%u resetType=%u\r\n"
                   "reg device=0x%04X addr=0x%04X value=0x%08lX\r\nTM: %s",
                   ((double)ReadS16Le(&rx[2])) / 128.0,
                   ((double)ReadS16Le(&rx[4])) / 128.0,
                   ((double)ReadS16Le(&rx[6])) / 128.0,
                   ((double)ReadS16Le(&rx[8])) / 128.0,
                   ((double)ReadS16Le(&rx[10])) / 128.0,
                   ((double)ReadS16Le(&rx[12])) / 128.0,
                   ((double)ReadS16Le(&rx[14])) / 128.0,
                   ((double)ReadS16Le(&rx[16])) / 128.0,
                   rx[20], rx[21], rx[22], rx[23],
                   (unsigned long)ReadLe32(&rx[24]), rx[28],
                   rx[29], rx[30], rx[31],
                   (unsigned long)ReadLe32(&rx[32]),
                   (unsigned long)ReadLe32(&rx[36]),
                   (unsigned long)ReadLe32(&rx[40]),
                   rx[44], rx[45], ReadLe16(&rx[63]), ReadLe16(&rx[65]),
                    (unsigned long)ReadLe32(&rx[67]), hex);
}

static uint8_t CanFrameInfo(uint16_t id)
{
    return (uint8_t)(id & 0x03U);
}

static uint8_t Sum8(const uint8_t* data, uint32_t length)
{
    uint32_t i;
    uint8_t sum = 0U;

    for (i = 0U; i < length; i++) {
        sum = (uint8_t)(sum + data[i]);
    }
    return sum;
}

static void CanTelemetryAssemblerReset(CanTelemetryAssembler* assembler)
{
    if (assembler != NULL) {
        (void)memset(assembler, 0, sizeof(*assembler));
    }
}

static int CanTelemetryUnpack(const CanTelemetryAssembler* assembler,
                              uint8_t* telemetry,
                              uint32_t telemetryCapacity,
                              uint32_t* telemetryLength)
{
    uint32_t copied;
    uint32_t i;
    uint32_t payloadLen;
    uint8_t expectedSum;

    if ((assembler == NULL) || (telemetry == NULL) || (telemetryLength == NULL) ||
        (assembler->frameCount == 0U) || (assembler->expectedLength > telemetryCapacity)) {
        return -1;
    }
    *telemetryLength = 0U;
    if ((CanFrameInfo(assembler->frames[0].id) != 1U) || (assembler->frames[0].dlc != 8U)) {
        return -1;
    }
    copied = 0U;
    payloadLen = (assembler->expectedLength < 6U) ? assembler->expectedLength : 6U;
    (void)memcpy(telemetry, &assembler->frames[0].data[2], payloadLen);
    copied += payloadLen;

    for (i = 1U; i < assembler->frameCount; i++) {
        const MiaoyueGuiCanFrame* frame = &assembler->frames[i];
        uint8_t info = CanFrameInfo(frame->id);

        if (info == 2U) {
            if ((frame->dlc != 8U) || ((copied + 8U) > assembler->expectedLength)) {
                return -1;
            }
            (void)memcpy(&telemetry[copied], frame->data, 8U);
            copied += 8U;
        } else if (info == 3U) {
            if ((frame->dlc == 0U) ||
                ((copied + (uint32_t)frame->dlc - 1U) != assembler->expectedLength)) {
                return -1;
            }
            if (frame->dlc > 1U) {
                (void)memcpy(&telemetry[copied], frame->data, (uint32_t)frame->dlc - 1U);
            }
            expectedSum = (uint8_t)(((assembler->expectedLength >> 8U) & 0xFFU) +
                                    (assembler->expectedLength & 0xFFU) +
                                    Sum8(telemetry, assembler->expectedLength));
            if (frame->data[frame->dlc - 1U] != expectedSum) {
                return -1;
            }
            *telemetryLength = assembler->expectedLength;
            return 0;
        } else {
            return -1;
        }
    }
    return -1;
}

static int CanTelemetryAssemblerAccept(CanTelemetryAssembler* assembler,
                                       const MiaoyueGuiCanFrame* frame,
                                       uint8_t* telemetry,
                                       uint32_t telemetryCapacity,
                                       uint32_t* telemetryLength)
{
    uint8_t info;

    if ((assembler == NULL) || (frame == NULL) || (telemetryLength == NULL)) {
        return -1;
    }
    *telemetryLength = 0U;
    if ((frame->id & 0x7F8U) !=
        MiaoyueGuiCanBuildId(0U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS, 0U, 0U)) {
        return 0;
    }
    info = CanFrameInfo(frame->id);
    if (info == 1U) {
        CanTelemetryAssemblerReset(assembler);
        if (frame->dlc != 8U) {
            return -1;
        }
        assembler->expectedLength = ((uint32_t)frame->data[1] << 8U) | frame->data[0];
        if ((assembler->expectedLength == 0U) || (assembler->expectedLength > telemetryCapacity)) {
            CanTelemetryAssemblerReset(assembler);
            return -1;
        }
    } else if (assembler->frameCount == 0U) {
        return -1;
    }

    if (assembler->frameCount >= (uint32_t)(sizeof(assembler->frames) / sizeof(assembler->frames[0]))) {
        CanTelemetryAssemblerReset(assembler);
        return -1;
    }
    assembler->frames[assembler->frameCount] = *frame;
    assembler->frameCount++;

    if (info != 3U) {
        return 0;
    }
    if (CanTelemetryUnpack(assembler, telemetry, telemetryCapacity, telemetryLength) != 0) {
        CanTelemetryAssemblerReset(assembler);
        return -1;
    }
    CanTelemetryAssemblerReset(assembler);
    return 1;
}

static int ValidateDtFrame(const uint8_t* frame, uint32_t* seq, uint16_t* length,
                           char* error, size_t errorSize)
{
    uint32_t sync = ReadBe32(frame);
    uint16_t frameLength = ReadBe16(&frame[10]);
    uint32_t frameSeq = ((uint32_t)frame[6] << 16U) |
                        ((uint32_t)frame[7] << 8U) |
                        frame[8];
    uint8_t expected = MiaoyueGuiChecksumRange(frame, 4U, 894U);
    uint8_t actual = frame[DT_FRAME_CHECKSUM_OFFSET];
    uint32_t index;

    if (sync != DT_FRAME_SYNC) {
        (void)snprintf(error, errorSize, "BAD_SYNC seq=%lu sync=0x%08lX",
                       (unsigned long)frameSeq, (unsigned long)sync);
        return -1;
    }
    if ((frame[4] != 0x43U) || (frame[5] != 0x16U) || (frame[9] != 0xAAU)) {
        (void)snprintf(error, errorSize,
                       "BAD_TYPE seq=%lu protocol=0x%02X type=0x%02X signal=0x%02X",
                       (unsigned long)frameSeq, frame[4], frame[5], frame[9]);
        return -1;
    }
    if (frameLength > DT_FRAME_DATA_LEN) {
        (void)snprintf(error, errorSize, "BAD_LENGTH seq=%lu length=%u",
                       (unsigned long)frameSeq, frameLength);
        return -1;
    }
    if (expected != actual) {
        (void)snprintf(error, errorSize,
                       "BAD_CHECKSUM seq=%lu expected=0x%02X actual=0x%02X",
                       (unsigned long)frameSeq, expected, actual);
        return -1;
    }
    for (index = DT_FRAME_PAYLOAD_OFFSET + frameLength;
         index < DT_FRAME_CHECKSUM_OFFSET; index++) {
        if (frame[index] != 0xAAU) {
            (void)snprintf(error, errorSize, "BAD_PADDING seq=%lu offset=%lu value=0x%02X",
                           (unsigned long)frameSeq, (unsigned long)index, frame[index]);
            return -1;
        }
    }
    if (seq != NULL) {
        *seq = frameSeq;
    }
    if (length != NULL) {
        *length = frameLength;
    }
    return 0;
}

static int AppendFramePayload(ByteBuffer* stream, const uint8_t* frame, char* error, size_t errorSize)
{
    uint16_t length = 0U;

    if (ValidateDtFrame(frame, NULL, &length, error, errorSize) != 0) {
        return -1;
    }
    return BufferAppend(stream, &frame[DT_FRAME_PAYLOAD_OFFSET], length);
}

static void FormatRecordContent(const uint8_t* data, uint16_t length, uint8_t format,
                                char* out, size_t outSize)
{
    uint16_t i;
    size_t used = 0U;

    if (outSize == 0U) {
        return;
    }
    out[0] = '\0';
    if (format != DT_FORMAT_STRING) {
        FormatHex(out, outSize, data, length);
        return;
    }
    used += (size_t)snprintf(out, outSize, "\"");
    for (i = 0U; i < length; i++) {
        int written;
        if ((data[i] == '\\') || (data[i] == '"')) {
            written = snprintf(&out[used], outSize - used, "\\%c", data[i]);
        } else if ((data[i] >= 0x20U) && (data[i] <= 0x7EU)) {
            written = snprintf(&out[used], outSize - used, "%c", data[i]);
        } else {
            written = snprintf(&out[used], outSize - used, "\\x%02X", data[i]);
        }
        if ((written < 0) || ((size_t)written >= (outSize - used))) {
            out[outSize - 1U] = '\0';
            return;
        }
        used += (size_t)written;
    }
    if (used < (outSize - 1U)) {
        (void)snprintf(&out[used], outSize - used, "\"");
    }
}

static int DecodeRecordStream(RecordStream* stream, const uint8_t* data, uint32_t length,
                               UINT logMsg, uint32_t sourceFrame)
{
    uint32_t offset = 0U;

    if (BufferAppend(&stream->pending, data, length) != 0) {
        return -1;
    }
    if (FrameIndexAppend(&stream->pendingFrames, sourceFrame, length) != 0) {
        return -1;
    }
    while (offset < stream->pending.length) {
        uint32_t available = stream->pending.length - offset;
        uint32_t recordBytes;
        uint32_t startFrame;
        uint32_t endFrame;
        uint32_t timestamp;
        uint16_t recordLength;
        uint8_t format;
        uint8_t type;
        const char* formatName;
        char content[1024];
        char timestampText[24];

        if (available < DT_RECORD_HEADER_LEN) {
            break;
        }
        recordLength = ReadBe16(&stream->pending.data[offset + 6U]);
        if ((available - DT_RECORD_HEADER_LEN) < recordLength) {
            break;
        }
        recordBytes = DT_RECORD_HEADER_LEN + (uint32_t)recordLength;
        startFrame = stream->pendingFrames.data[offset];
        endFrame = stream->pendingFrames.data[offset + recordBytes - 1U];
        timestamp = ReadBe32(&stream->pending.data[offset]);
        format = stream->pending.data[offset + 4U];
        type = stream->pending.data[offset + 5U];
        formatName = (format == DT_FORMAT_STRING) ? "string" :
                     ((format == DT_FORMAT_BINARY) ? "hex" : "unknown");
        FormatDtTimestamp(timestamp, timestampText, sizeof(timestampText));
        FormatRecordContent(&stream->pending.data[offset + DT_RECORD_HEADER_LEN],
                            recordLength, format, content, sizeof(content));
        if (logMsg != 0U) {
            PostLog(logMsg, "RECORD index=%lu frameSpan=%lu..%lu recordBytes=%lu time=%s rawTime=0x%08lX format=%s type=0x%02X length=%u content=%s",
                    (unsigned long)stream->nextIndex,
                    (unsigned long)startFrame, (unsigned long)endFrame,
                    (unsigned long)recordBytes, timestampText, (unsigned long)timestamp,
                    formatName, type, recordLength, content);
        }
        stream->lastRecordStartFrame = startFrame;
        stream->lastRecordEndFrame = endFrame;
        stream->lastRecordBytes = recordBytes;
        offset += recordBytes;
        stream->nextIndex++;
    }
    if (offset != 0U) {
        stream->pending.length -= offset;
        stream->pendingFrames.length -= offset;
        if (stream->pending.length != 0U) {
            (void)memmove(stream->pending.data, &stream->pending.data[offset], stream->pending.length);
            (void)memmove(stream->pendingFrames.data, &stream->pendingFrames.data[offset],
                          (size_t)stream->pendingFrames.length * sizeof(stream->pendingFrames.data[0]));
        }
    }
    return 0;
}

static int RecordStreamAppendAndMatch(RecordStream* stream, const uint8_t* data,
                                      uint32_t length, uint32_t minTimestamp,
                                      uint32_t maxTimestamp,
                                      uint8_t expectedFormat, uint8_t expectedType,
                                      const uint8_t* expectedPayload,
                                      uint16_t expectedLength)
{
    uint32_t offset = 0U;

    if (BufferAppend(&stream->pending, data, length) != 0) {
        return -1;
    }
    while (offset < stream->pending.length) {
        uint32_t available = stream->pending.length - offset;
        uint32_t timestamp;
        uint16_t recordLength;
        uint8_t format;
        uint8_t type;

        if (available < DT_RECORD_HEADER_LEN) {
            break;
        }
        recordLength = ReadBe16(&stream->pending.data[offset + 6U]);
        if ((available - DT_RECORD_HEADER_LEN) < recordLength) {
            break;
        }
        timestamp = ReadBe32(&stream->pending.data[offset]);
        format = stream->pending.data[offset + 4U];
        type = stream->pending.data[offset + 5U];
        if (((minTimestamp == 0U) ||
             ((timestamp >= minTimestamp) && (timestamp <= maxTimestamp))) &&
            (format == expectedFormat) && (type == expectedType) &&
            (recordLength == expectedLength) &&
            (memcmp(&stream->pending.data[offset + DT_RECORD_HEADER_LEN],
                    expectedPayload, expectedLength) == 0)) {
            stream->lastRecordBytes = DT_RECORD_HEADER_LEN + (uint32_t)recordLength;
            return 1;
        }
        offset += DT_RECORD_HEADER_LEN + (uint32_t)recordLength;
    }
    if (offset != 0U) {
        stream->pending.length -= offset;
        if (stream->pending.length != 0U) {
            (void)memmove(stream->pending.data, &stream->pending.data[offset], stream->pending.length);
        }
    }
    return 0;
}

static void BuildDtRecord(ByteBuffer* stream, uint32_t timestamp, uint8_t format,
                          uint8_t type, const uint8_t* payload, uint16_t length)
{
    uint8_t header[DT_RECORD_HEADER_LEN];

    WriteBe32(&header[0], timestamp);
    header[4] = format;
    header[5] = type;
    WriteBe16(&header[6], length);
    (void)BufferAppend(stream, header, sizeof(header));
    (void)BufferAppend(stream, payload, length);
}

static void BuildDtFrame(uint8_t* frame, uint32_t seq, const uint8_t* data, uint16_t length)
{
    (void)memset(frame, 0xAA, DT_FRAME_LEN);
    WriteBe32(&frame[0], DT_FRAME_SYNC);
    frame[4] = 0x43U;
    frame[5] = 0x16U;
    MiaoyueGuiWriteBe24(&frame[6], seq);
    frame[9] = 0xAAU;
    WriteBe16(&frame[10], length);
    (void)memcpy(&frame[DT_FRAME_PAYLOAD_OFFSET], data, length);
    frame[DT_FRAME_CHECKSUM_OFFSET] = MiaoyueGuiChecksumRange(frame, 4U, 894U);
}

static DeviceAssignment DefaultAssignment(int deviceCount)
{
    DeviceAssignment assignment;

    assignment.spi1Index = (deviceCount > 0) ? 0 : -1;
    assignment.spi2Index = (deviceCount > 1) ? 1 : assignment.spi1Index;
    return assignment;
}

static int ParseScannedDeviceEntries(const char* scanText, int scannedCount,
                                     DeviceEntry* entries, int maxEntries)
{
    const char* cursor = scanText;
    int count = 0;

    if ((entries == NULL) || (maxEntries <= 0)) {
        return 0;
    }
    if (scanText != NULL) {
        while ((count < maxEntries) && ((cursor = strstr(cursor, "SN:")) != NULL)) {
            const char* start = cursor + 3;
            const char* end = strchr(start, ')');
            size_t snLen;

            if (end == NULL) {
                break;
            }
            snLen = (size_t)(end - start);
            if ((snLen > 0U) && (snLen < sizeof(entries[count].sn))) {
                (void)memset(&entries[count], 0, sizeof(entries[count]));
                entries[count].type = DEVICE_ENTRY_SN;
                entries[count].id = count;
                (void)memcpy(entries[count].sn, start, snLen);
                entries[count].sn[snLen] = '\0';
                (void)snprintf(entries[count].label, sizeof(entries[count].label),
                               "SN%d %s", count + 1, entries[count].sn);
                count++;
            }
            cursor = end + 1;
        }
    }
    while ((count < scannedCount) && (count < maxEntries)) {
        (void)memset(&entries[count], 0, sizeof(entries[count]));
        entries[count].type = DEVICE_ENTRY_MANUAL;
        entries[count].id = count;
        (void)snprintf(entries[count].label, sizeof(entries[count].label),
                       "Scanned CAN adapter #%d", count);
        count++;
    }
    return count;
}

static int EffectiveDeviceListCount(int scannedCount)
{
    if (scannedCount < 0) {
        scannedCount = 0;
    }
    if (scannedCount < 2) {
        return 4;
    }
    return scannedCount;
}

static MainLayout ComputeMainLayout(int width, int height)
{
    MainLayout layout;
    int gap = 15;
    int margin = 10;
    int top = LOG_EDIT_TOP;
    int statusHeight = 24;
    int minWidth = 700;
    int minHeight = 360;

    if (width < minWidth) {
        width = minWidth;
    }
    if (height < minHeight) {
        height = minHeight;
    }

    layout.statusX = margin;
    layout.statusY = height - statusHeight - margin;
    layout.statusW = width - (margin * 2);
    layout.statusH = statusHeight;
    layout.spi1X = margin;
    layout.spi1Y = top;
    layout.spi1W = (width - (margin * 2) - gap) / 2;
    layout.spi1H = layout.statusY - top - margin;
    layout.spi2X = layout.spi1X + layout.spi1W + gap;
    layout.spi2Y = top;
    layout.spi2W = width - layout.spi2X - margin;
    layout.spi2H = layout.spi1H;
    return layout;
}

static void ApplyMainLayout(HWND hwnd, int width, int height)
{
    MainLayout layout = ComputeMainLayout(width, height);

    (void)MoveWindow(g_app.spi1Log, layout.spi1X, layout.spi1Y,
                     layout.spi1W, layout.spi1H, TRUE);
    (void)MoveWindow(g_app.spi2Log, layout.spi2X, layout.spi2Y,
                     layout.spi2W, layout.spi2H, TRUE);
    (void)MoveWindow(g_app.status, layout.statusX, layout.statusY,
                     layout.statusW, layout.statusH, TRUE);
    (void)hwnd;
}

static HMODULE LoadJtoolDll(void)
{
#ifdef _WIN32
    char exePath[MAX_PATH];
    char* slash;
    static HMODULE dll;

    if (dll != NULL) {
        return dll;
    }
    exePath[0] = '\0';
    (void)GetTempPathA(sizeof(exePath), exePath);
    if (strlen(exePath) < sizeof(exePath)) {
        (void)strncat(exePath, "opencode\\JTOOLV1.2.0\\x86\\jtool.dll",
                      sizeof(exePath) - strlen(exePath) - 1U);
        dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (dll == NULL) {
            g_jtoolLoadError = GetLastError();
            (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
        }
    }
    if (dll != NULL) {
        return dll;
    }
    exePath[0] = '\0';
    (void)GetModuleFileNameA(NULL, exePath, sizeof(exePath));
    slash = strrchr(exePath, '\\');
    if (slash != NULL) {
        slash[1] = '\0';
        (void)strncat(exePath, "jtool.dll", sizeof(exePath) - strlen(exePath) - 1U);
        dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (dll == NULL) {
            g_jtoolLoadError = GetLastError();
            (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
        }
    } else {
        dll = LoadLibraryA("jtool.dll");
        if (dll == NULL) {
            g_jtoolLoadError = GetLastError();
            (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "jtool.dll");
        }
    }
    if (dll == NULL) {
        exePath[0] = '\0';
        (void)GetTempPathA(sizeof(exePath), exePath);
        if (strlen(exePath) < sizeof(exePath)) {
            (void)strncat(exePath, "opencode\\JTOOLV1.2.0\\x86\\jtool.dll",
                          sizeof(exePath) - strlen(exePath) - 1U);
            dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (dll == NULL) {
                g_jtoolLoadError = GetLastError();
                (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
            }
        }
    }
    if (dll == NULL) {
        exePath[0] = '\0';
        (void)GetModuleFileNameA(NULL, exePath, sizeof(exePath));
        slash = strrchr(exePath, '\\');
        if (slash != NULL) {
            slash[1] = '\0';
            (void)strncat(exePath, "..\\fpga_jtool_tester\\jtool.dll",
                          sizeof(exePath) - strlen(exePath) - 1U);
            dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (dll == NULL) {
                g_jtoolLoadError = GetLastError();
                (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
            }
        }
    }
    if (dll == NULL) {
        exePath[0] = '\0';
        (void)GetTempPathA(sizeof(exePath), exePath);
        if (strlen(exePath) < sizeof(exePath)) {
            (void)strncat(exePath, "opencode\\JTOOLV1.2.0\\x64\\jtool.dll",
                          sizeof(exePath) - strlen(exePath) - 1U);
            dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (dll == NULL) {
                g_jtoolLoadError = GetLastError();
                (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
            }
        }
    }
    if (dll == NULL) {
        exePath[0] = '\0';
        (void)GetTempPathA(sizeof(exePath), exePath);
        if (strlen(exePath) < sizeof(exePath)) {
            (void)strncat(exePath, "opencode\\JTOOLV1.2.0\\x86\\jtool.dll",
                          sizeof(exePath) - strlen(exePath) - 1U);
            dll = LoadLibraryExA(exePath, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
            if (dll == NULL) {
                g_jtoolLoadError = GetLastError();
                (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "%s", exePath);
            }
        }
    }
    return dll;
#else
    return NULL;
#endif
}

static int LoadJtoolCanApi(void)
{
#ifdef _WIN32
    HMODULE dll;

    if ((g_DevicesScan != NULL) && (g_DevOpen != NULL) &&
        (g_DevClose != NULL) && (g_CANStart != NULL) &&
        (g_CANStop != NULL) && (g_CANSend != NULL) &&
        (g_CANRegisterRecvCallback != NULL) &&
        (g_CANCloseRecvCallback != NULL) &&
        (g_JCANSetNominalSpeed != NULL) &&
        (g_JCANSetTerminalResistance != NULL)) {
        return 0;
    }
    dll = LoadJtoolDll();
    if (dll == NULL) {
        return -1;
    }
    g_DevicesScan = (DevicesScanFn)GetProcAddress(dll, "DevicesScan");
    g_DevOpen = (DevOpenFn)GetProcAddress(dll, "DevOpen");
    g_DevClose = (DevCloseFn)GetProcAddress(dll, "DevClose");
    g_CANStart = (CANStartFn)GetProcAddress(dll, "CANStart");
    g_CANStop = (CANStopFn)GetProcAddress(dll, "CANStop");
    g_CANSend = (CANSendFn)GetProcAddress(dll, "CANSend");
    g_CANRegisterRecvCallback = (CANRegisterRecvCallbackFn)GetProcAddress(dll, "CANRegisterRecvCallback");
    g_CANCloseRecvCallback = (CANCloseRecvCallbackFn)GetProcAddress(dll, "CANCloseRecvCallback");
    g_JCANSetNominalSpeed = (JCANSetNominalSpeedFn)GetProcAddress(dll, "JCANSetNominalSpeed");
    g_JCANSetTerminalResistance = (JCANSetTerminalResistanceFn)GetProcAddress(dll, "JCANSetTerminalResistance");
    if ((g_DevicesScan == NULL) || (g_DevOpen == NULL) ||
        (g_DevClose == NULL) || (g_CANStart == NULL) ||
        (g_CANStop == NULL) || (g_CANSend == NULL) ||
        (g_CANRegisterRecvCallback == NULL) ||
        (g_CANCloseRecvCallback == NULL) ||
        (g_JCANSetNominalSpeed == NULL) ||
        (g_JCANSetTerminalResistance == NULL)) {
        g_jtoolLoadError = 0U;
        (void)snprintf(g_jtoolLoadPath, sizeof(g_jtoolLoadPath), "missing CAN API export");
        return -1;
    }
    return 0;
#else
    return -1;
#endif
}

static void FillCombo(HWND combo, const char* const* items, int count, int selected)
{
    int i;

    SendMessageA(combo, CB_RESETCONTENT, 0, 0);
    for (i = 0; i < count; i++) {
        SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)items[i]);
    }
    SendMessageA(combo, CB_SETCURSEL, (WPARAM)selected, 0);
}

static int SelectedComboIndex(HWND combo);

static void FormatComPortName(int number, char* out, size_t outSize)
{
    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    (void)snprintf(out, outSize, "COM%d", number);
}

static int IsComPortPresent(int number)
{
    char name[16];
    char target[256];

    FormatComPortName(number, name, sizeof(name));
    return (QueryDosDeviceA(name, target, (DWORD)sizeof(target)) != 0) ? 1 : 0;
}

static int CollectComPorts(char ports[][16], int maxPorts)
{
    int count = 0;
    int i;

    if ((ports == NULL) || (maxPorts <= 0)) {
        return 0;
    }
    for (i = 1; i <= 256; i++) {
        if ((IsComPortPresent(i) != 0) && (count < maxPorts)) {
            FormatComPortName(i, ports[count], 16U);
            count++;
        }
    }
    return count;
}

static int PortListContains(char ports[][16], int portCount, const char* portName)
{
    int i;

    if ((portName == NULL) || (portName[0] == '\0') || (strcmp(portName, "COM?") == 0)) {
        return 0;
    }
    for (i = 0; i < portCount; i++) {
        if (strcmp(ports[i], portName) == 0) {
            return 1;
        }
    }
    return 0;
}

static void CopyPortName(char* out, size_t outSize, const char* portName)
{
    if ((out == NULL) || (outSize == 0U)) {
        return;
    }
    if (portName == NULL) {
        portName = "COM?";
    }
    (void)snprintf(out, outSize, "%s", portName);
}

static void ChooseSerialRoles(char ports[][16], int portCount,
                              const char* oldUart, const char* oldRs422,
                              const char* detectedAt,
                              char* uartOut, size_t uartOutSize,
                              char* rs422Out, size_t rs422OutSize)
{
    const char* uart = "COM?";
    const char* rs422 = "COM?";
    int i;

    if (PortListContains(ports, portCount, detectedAt) != 0) {
        uart = detectedAt;
    } else if ((portCount == 2) && (PortListContains(ports, portCount, oldRs422) != 0)) {
        uart = (strcmp(ports[0], oldRs422) == 0) ? ports[1] : ports[0];
    } else if (PortListContains(ports, portCount, oldUart) != 0) {
        uart = oldUart;
    }

    if ((PortListContains(ports, portCount, oldRs422) != 0) && (strcmp(oldRs422, uart) != 0)) {
        rs422 = oldRs422;
    } else {
        for (i = 0; i < portCount; i++) {
            if (strcmp(ports[i], uart) != 0) {
                rs422 = ports[i];
                break;
            }
        }
    }

    CopyPortName(uartOut, uartOutSize, uart);
    CopyPortName(rs422Out, rs422OutSize, rs422);
}

static int ProbeAtConsolePort(const char* portName, uint32_t baud)
{
    HANDLE serial;
    char response[256];
    uint32_t used = 0U;
    uint32_t start;

    if ((portName == NULL) || (portName[0] == '\0') || (strcmp(portName, "COM?") == 0)) {
        return 0;
    }
    serial = SerialOpen(portName, baud);
    if (serial == INVALID_HANDLE_VALUE) {
        return 0;
    }
    SerialDrain(serial);
    if (SerialWriteAll(serial, (const uint8_t*)"AT+VER\r\n", 8U) != 0) {
        CloseHandle(serial);
        return 0;
    }
    (void)memset(response, 0, sizeof(response));
    start = TickMs();
    while ((TickMs() - start) < 600U) {
        DWORD got = 0U;
        char ch = 0;
        if (ReadFile(serial, &ch, 1U, &got, NULL) == 0) {
            CloseHandle(serial);
            return 0;
        }
        if ((got != 0U) && ((used + 1U) < sizeof(response))) {
            response[used++] = ch;
            response[used] = '\0';
            if ((strstr(response, "SAT>") != NULL) ||
                (strstr(response, "APP_VERSION") != NULL) ||
                (strstr(response, "VER=") != NULL)) {
                CloseHandle(serial);
                return 1;
            }
        } else {
            Sleep(5);
        }
    }
    CloseHandle(serial);
    return 0;
}

static void SetComboSelectionText(HWND combo, const char* text)
{
    LRESULT index;

    if ((combo == NULL) || (text == NULL) || (text[0] == '\0')) {
        return;
    }
    index = SendMessageA(combo, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)text);
    if (index >= 0) {
        SendMessageA(combo, CB_SETCURSEL, (WPARAM)index, 0);
    } else {
        SetWindowTextA(combo, text);
    }
}

static void AutoDetectSerialRoles(void)
{
    char ports[64][16];
    int portCount;
    int i;
    char oldUart[32];
    char oldRs422[32];
    char detectedAt[16] = "";
    char uart[16];
    char rs422[16];
    char baudText[32];
    uint32_t baud;

    if ((g_app.uartPort == NULL) || (g_app.spi2Device == NULL)) {
        return;
    }
    GetWindowTextA(g_app.uartPort, oldUart, sizeof(oldUart));
    GetWindowTextA(g_app.spi2Device, oldRs422, sizeof(oldRs422));
    GetWindowTextA(g_app.uartBaud, baudText, sizeof(baudText));
    baud = (uint32_t)strtoul(baudText, NULL, 10);
    if (baud == 0U) {
        baud = DEFAULT_UART_BAUD;
    }

    portCount = CollectComPorts(ports, (int)(sizeof(ports) / sizeof(ports[0])));
    for (i = 0; i < portCount; i++) {
        if (ProbeAtConsolePort(ports[i], baud) != 0) {
            CopyPortName(detectedAt, sizeof(detectedAt), ports[i]);
            break;
        }
    }

    ChooseSerialRoles(ports, portCount, oldUart, oldRs422, detectedAt,
                      uart, sizeof(uart), rs422, sizeof(rs422));
    SetComboSelectionText(g_app.uartPort, uart);
    SetComboSelectionText(g_app.spi2Device, rs422);
    if (g_app.status != NULL) {
        SetWindowTextA(g_app.status, (detectedAt[0] != '\0') ?
                       "Auto-detected AT UART and RS422 COM roles" :
                       "Auto-selected COM roles; AT UART probe unavailable");
    }
}

static void PopulateUartPorts(void)
{
    char oldText[32];
    char signature[sizeof(g_app.uartSignature)];
    char ports[64][16];
    int portCount = 0;
    int selected = 0;
    int i;
    size_t used = 0U;

    if (g_app.uartPort == NULL) {
        return;
    }
    GetWindowTextA(g_app.uartPort, oldText, sizeof(oldText));
    (void)snprintf(signature, sizeof(signature), "COM?|");
    portCount = CollectComPorts(ports, (int)(sizeof(ports) / sizeof(ports[0])));
    used = strlen(signature);
    for (i = 0; i < portCount; i++) {
        int written = snprintf(&signature[used], sizeof(signature) - used, "%s|", ports[i]);
        if ((written < 0) || ((size_t)written >= (sizeof(signature) - used))) {
            signature[sizeof(signature) - 1U] = '\0';
            break;
        }
        used += (size_t)written;
    }
    if (strcmp(signature, g_app.uartSignature) == 0) {
        return;
    }
    SendMessageA(g_app.uartPort, CB_RESETCONTENT, 0, 0);
    SendMessageA(g_app.uartPort, CB_ADDSTRING, 0, (LPARAM)"COM?");
    for (i = 0; i < portCount; i++) {
        SendMessageA(g_app.uartPort, CB_ADDSTRING, 0, (LPARAM)ports[i]);
        if (strcmp(oldText, ports[i]) == 0) {
            selected = i + 1;
        }
    }
    if ((selected == 0) && (portCount > 0) &&
        ((oldText[0] == '\0') || (strcmp(oldText, "COM?") == 0))) {
        selected = 1;
    }
    SendMessageA(g_app.uartPort, CB_SETCURSEL, (WPARAM)selected, 0);
    if ((selected == 0) && (oldText[0] != '\0') && (strcmp(oldText, "COM?") != 0)) {
        SetWindowTextA(g_app.uartPort, oldText);
    }
    (void)strncpy(g_app.uartSignature, signature, sizeof(g_app.uartSignature) - 1U);
    g_app.uartSignature[sizeof(g_app.uartSignature) - 1U] = '\0';
}

static void PopulateRs422Ports(void)
{
    char oldText[32];
    char signature[sizeof(g_app.rs422Signature)];
    char ports[64][16];
    int portCount = 0;
    int selected = 0;
    int i;
    size_t used = 0U;

    if (g_app.spi2Device == NULL) {
        return;
    }
    GetWindowTextA(g_app.spi2Device, oldText, sizeof(oldText));
    (void)snprintf(signature, sizeof(signature), "COM?|");
    portCount = CollectComPorts(ports, (int)(sizeof(ports) / sizeof(ports[0])));
    used = strlen(signature);
    for (i = 0; i < portCount; i++) {
        int written = snprintf(&signature[used], sizeof(signature) - used, "%s|", ports[i]);
        if ((written < 0) || ((size_t)written >= (sizeof(signature) - used))) {
            signature[sizeof(signature) - 1U] = '\0';
            break;
        }
        used += (size_t)written;
    }
    if (strcmp(signature, g_app.rs422Signature) == 0) {
        return;
    }
    SendMessageA(g_app.spi2Device, CB_RESETCONTENT, 0, 0);
    SendMessageA(g_app.spi2Device, CB_ADDSTRING, 0, (LPARAM)"COM?");
    for (i = 0; i < portCount; i++) {
        SendMessageA(g_app.spi2Device, CB_ADDSTRING, 0, (LPARAM)ports[i]);
        if (strcmp(oldText, ports[i]) == 0) {
            selected = i + 1;
        }
    }
    if ((selected == 0) && (portCount > 0) &&
        ((oldText[0] == '\0') || (strcmp(oldText, "COM?") == 0))) {
        selected = 1;
    }
    SendMessageA(g_app.spi2Device, CB_SETCURSEL, (WPARAM)selected, 0);
    if ((selected == 0) && (oldText[0] != '\0') && (strcmp(oldText, "COM?") != 0)) {
        SetWindowTextA(g_app.spi2Device, oldText);
    }
    (void)strncpy(g_app.rs422Signature, signature, sizeof(g_app.rs422Signature) - 1U);
    g_app.rs422Signature[sizeof(g_app.rs422Signature) - 1U] = '\0';
}

#ifdef __GNUC__
static void PopulateDevices(void) __attribute__((unused));
#endif
static void PopulateDevices(void)
{
    int count = 0;
    int parsedCount;
    int listCount;
    int i;
    DeviceAssignment assignment;
    DeviceEntry devices[MAX_SPI_DEVICES];
    char* scanText;
    int oldSpi1 = SelectedComboIndex(g_app.spi1Device);
    char signature[sizeof(g_app.deviceSignature)];
    size_t used = 0U;

    if (LoadJtoolCanApi() != 0) {
        SetWindowTextA(g_app.status, "CAN adapter load failed");
        return;
    }
    scanText = g_DevicesScan(dev_can, &count);
    if (count > MAX_SPI_DEVICES) {
        count = MAX_SPI_DEVICES;
    }
    listCount = EffectiveDeviceListCount(count);
    if (listCount > MAX_SPI_DEVICES) {
        listCount = MAX_SPI_DEVICES;
    }
    (void)memset(devices, 0, sizeof(devices));
    parsedCount = ParseScannedDeviceEntries(scanText, count, devices, listCount);
    for (i = parsedCount; i < listCount; i++) {
        (void)memset(&devices[i], 0, sizeof(devices[i]));
        devices[i].type = DEVICE_ENTRY_MANUAL;
        devices[i].id = i;
        (void)snprintf(devices[i].label, sizeof(devices[i].label),
                       "Manual ID #%d", i);
    }

    signature[0] = '\0';
    for (i = 0; i < listCount; i++) {
        int written = snprintf(&signature[used], sizeof(signature) - used,
                               "%s|", devices[i].label);
        if ((written < 0) || ((size_t)written >= (sizeof(signature) - used))) {
            signature[sizeof(signature) - 1U] = '\0';
            break;
        }
        used += (size_t)written;
    }
    if (strcmp(signature, g_app.deviceSignature) == 0) {
        return;
    }

    SendMessageA(g_app.spi1Device, CB_RESETCONTENT, 0, 0);
    (void)memcpy(g_app.devices, devices, sizeof(g_app.devices));
    g_app.deviceCount = listCount;
    for (i = 0; i < listCount; i++) {
        SendMessageA(g_app.spi1Device, CB_ADDSTRING, 0, (LPARAM)g_app.devices[i].label);
    }
    assignment = DefaultAssignment(listCount);
    if (assignment.spi1Index >= 0) {
        int spi1Select = ((oldSpi1 >= 0) && (oldSpi1 < listCount)) ? oldSpi1 : assignment.spi1Index;
        SendMessageA(g_app.spi1Device, CB_SETCURSEL, (WPARAM)spi1Select, 0);
    }
    SetWindowTextA(g_app.status, (count > 0) ?
                   "CAN adapter scan found serial-number entries; Manual ID choices also work" :
                   "CAN adapter scan returned no serial-number entries; using Manual ID choices");
    (void)strncpy(g_app.deviceSignature, signature, sizeof(g_app.deviceSignature) - 1U);
    g_app.deviceSignature[sizeof(g_app.deviceSignature) - 1U] = '\0';
    PostLog(WM_APP_LOG_SPI1,
            "Scan found %d CAN adapter(s), parsed %d SN entries, showing %d selectable entry(s)",
            count, parsedCount, listCount);
    if ((scanText != NULL) && (scanText[0] != '\0')) {
        PostLog(WM_APP_LOG_SPI1, "Raw DevicesScan: %s", scanText);
    }
}

static int SelectedComboIndex(HWND combo)
{
    LRESULT value = SendMessageA(combo, CB_GETCURSEL, 0, 0);
    return (value == CB_ERR) ? -1 : (int)value;
}

static void SendCanCommand(void)
{
    int commandIndex = SelectedComboIndex(g_app.cmdSelect);
    char paramsText[768];
    char error[160];
    MiaoyueGuiCanFrame frames[2];
    uint32_t frameCount = 0U;
    uint32_t index;

    if (commandIndex < 0) {
        PostLog(WM_APP_LOG_SPI1, "ERROR select CAN command first");
        return;
    }
    GetWindowTextA(g_app.cmdParams, paramsText, sizeof(paramsText));
    if (MiaoyueGuiBuildCanCommandFrame(CommandFromComboIndex(commandIndex),
                                       paramsText,
                                       MIAOYUE_GUI_CAN_BUS_A,
                                       frames,
                                       &frameCount,
                                       error,
                                       sizeof(error)) != 0) {
        PostLog(WM_APP_LOG_SPI1, "ERROR CAN params: %s", error);
        return;
    }
    for (index = 0U; index < frameCount; index++) {
        char hex[(8U * 3U) + 1U];
        int status;
        FormatHex(hex, sizeof(hex), frames[index].data, frames[index].dlc);
        status = SendCanFrameViaSharedAdapter(&frames[index]);
        if (status == MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED) {
            PostLog(WM_APP_LOG_SPI1,
                    "CAN adapter not configured id=0x%03X dlc=%u data=%s",
                    frames[index].id,
                    frames[index].dlc,
                    hex);
        } else if (status != 0) {
            PostLog(WM_APP_LOG_SPI1, "ERROR CAN TX failed id=0x%03X", frames[index].id);
        } else {
            PostLog(WM_APP_LOG_SPI1,
                    "CAN TX id=0x%03X dlc=%u data=%s",
                    frames[index].id,
                    frames[index].dlc,
                    hex);
        }
    }
}

static DWORD WINAPI Rs422SerialRxThread(LPVOID param)
{
    MiaoyueGuiRs422RxConfig* config = (MiaoyueGuiRs422RxConfig*)param;
    MiaoyueGuiRs422Collector collector;
    RecordStream dtRecords = {0};
    uint8_t frame[MIAOYUE_GUI_RS422_FRAME_LEN];
    ByteBuffer dtPayload = {0};
    uint32_t receivedFrames = 0U;
    HANDLE serial;

    if (config == NULL) {
        return 1;
    }
    serial = SerialOpen(config->portName, config->baud);
    if (serial == INVALID_HANDLE_VALUE) {
        PostLog(WM_APP_LOG_SPI2, "ERROR RS422 RX open failed port=%s baud=%lu",
                config->portName, (unsigned long)config->baud);
        free(config);
        ClearSpi2MonitorState();
        RequestSpiToggleRefresh();
        return 1;
    }
    PostLog(WM_APP_LOG_SPI2, "RS422 RX started port=%s baud=%lu",
            config->portName, (unsigned long)config->baud);
    free(config);
    MiaoyueGuiRs422CollectorInit(&collector);
    while (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0) {
        DWORD got = 0;
        uint8_t byte = 0U;
        if (ReadFile(serial, &byte, 1U, &got, NULL) == 0) {
            PostLog(WM_APP_LOG_SPI2, "ERROR RS422 RX read failed");
            break;
        }
        if (got == 0U) {
            Sleep(5);
            continue;
        }
        if (MiaoyueGuiRs422CollectorAcceptByte(&collector, byte, frame) != 0) {
            uint16_t length = 0U;
            uint32_t count = 0U;
            char error[160];
            char rawLine[(DT_FRAME_LEN * 3U) + 128U];
            if (ValidateDtFrame(frame, &count, &length, error, sizeof(error)) == 0) {
                receivedFrames++;
                PostLog(WM_APP_LOG_SPI2,
                         "RS422 downlink frame count=%lu length=%u checksum=0x%02X",
                         (unsigned long)count, length, frame[895]);
                FormatRawDtFrameLog(rawLine, sizeof(rawLine), receivedFrames, count, frame);
                PostLog(WM_APP_LOG_SPI2, "RS422 DT RAW %s", rawLine);
                if (AppendFramePayload(&dtPayload, frame, error, sizeof(error)) == 0) {
                    (void)DecodeRecordStream(&dtRecords, dtPayload.data, dtPayload.length,
                                             WM_APP_LOG_SPI2, receivedFrames);
                    dtPayload.length = 0U;
                } else {
                    PostLog(WM_APP_LOG_SPI2, "ERROR data-transfer frame invalid: %s", error);
                }
            } else {
                PostLog(WM_APP_LOG_SPI2, "ERROR data-transfer frame invalid: %s", error);
            }
        }
    }
    free(dtPayload.data);
    free(dtRecords.pending.data);
    free(dtRecords.pendingFrames.data);
    CloseHandle(serial);
    ClearSpi2MonitorState();
    PostLog(WM_APP_LOG_SPI2, "RS422 RX stopped");
    RequestSpiToggleRefresh();
    return 0;
}

static void StartRs422SerialRx(void)
{
    char baudText[32];
    uint32_t baud;
    MiaoyueGuiRs422RxConfig* config;

    if (InterlockedCompareExchange(&g_app.spi2Run, 1, 0) != 0) {
        return;
    }
    config = (MiaoyueGuiRs422RxConfig*)malloc(sizeof(*config));
    if (config == NULL) {
        InterlockedExchange(&g_app.spi2Run, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR allocate RS422 RX config failed");
        return;
    }
    (void)memset(config, 0, sizeof(*config));
    GetWindowTextA(g_app.spi2Device, config->portName, sizeof(config->portName));
    GetWindowTextA(g_app.uartBaud, baudText, sizeof(baudText));
    baud = (uint32_t)strtoul(baudText, NULL, 10);
    config->baud = (baud == 0U) ? DEFAULT_UART_BAUD : baud;
    g_app.spi2Thread = CreateThread(NULL, 0, Rs422SerialRxThread, config, 0, NULL);
    if (g_app.spi2Thread == NULL) {
        free(config);
        InterlockedExchange(&g_app.spi2Run, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR create RS422 RX thread failed");
    }
    UpdateSpiToggleButtons();
}

static int StopRs422RxForUpgrade(void)
{
    if (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) == 0) {
        return 0;
    }

    InterlockedExchange(&g_app.spi2Run, 0);
    InterlockedExchange(&g_app.spi2CaptureRequest, 0);
    InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
    InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
    UpdateSpiToggleButtons();
    PostLog(WM_APP_LOG_SPI2, "RS422 RX stopping before upgrade");
    if (g_app.spi2Thread != NULL) {
        if (WaitForSingleObject(g_app.spi2Thread, 2000U) != WAIT_OBJECT_0) {
            PostLog(WM_APP_LOG_SPI2, "ERROR RS422 RX stop timeout before upgrade");
            return -1;
        }
        CloseHandle(g_app.spi2Thread);
        g_app.spi2Thread = NULL;
    }
    UpdateSpiToggleButtons();
    return 0;
}

static void StartCanRx(void)
{
    if (InterlockedCompareExchange(&g_app.spi1Run, 1, 0) != 0) {
        return;
    }
    g_app.spi1Thread = CreateThread(NULL, 0, CanRxThread, NULL, 0, NULL);
    if (g_app.spi1Thread == NULL) {
        InterlockedExchange(&g_app.spi1Run, 0);
        PostLog(WM_APP_LOG_SPI1, "ERROR create CAN RX thread failed");
    }
    UpdateSpiToggleButtons();
}

static DWORD WINAPI CanRxThread(LPVOID param)
{
    MiaoyueGuiCanFrame frame;
    CanTelemetryAssembler telemetryAssembler;
    uint8_t telemetry[TM_LEN];
    uint32_t telemetryLength = 0U;
    uint32_t telemetryFrameCount = 0U;
    uint32_t waitFirstFrameLogCount = 0U;

    (void)param;
    CanTelemetryAssemblerReset(&telemetryAssembler);
    MiaoyueGuiCanEnsureSharedAdapterLock();
    EnterCriticalSection(&g_sharedCanAdapterLock);
    if (MiaoyueGuiCanAdapterOpen(&g_sharedCanAdapter) != 0) {
        LeaveCriticalSection(&g_sharedCanAdapterLock);
        InterlockedExchange(&g_app.spi1Run, 0);
        PostLog(WM_APP_LOG_SPI1, "ERROR CAN RX adapter open failed");
        RequestSpiToggleRefresh();
        return 1;
    }
    InterlockedExchange(&g_sharedCanAdapterActive, 1);
    LeaveCriticalSection(&g_sharedCanAdapterLock);

    PostLog(WM_APP_LOG_SPI1, "CAN RX started");
    while (InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0) {
        int receiveResult = MiaoyueGuiCanAdapterReceive(&g_sharedCanAdapter, &frame);
        if (receiveResult == 0) {
            char hex[(8U * 3U) + 1U];
            const char* role = (CanFrameInfo(frame.id) == 1U) ? "TM first" :
                               ((CanFrameInfo(frame.id) == 2U) ? "TM middle" :
                               ((CanFrameInfo(frame.id) == 3U) ? "TM last" : "CAN raw"));
            int telemetryResult;
            FormatHex(hex, sizeof(hex), frame.data, frame.dlc);
            PostLog(WM_APP_LOG_SPI1, "CAN RX %s id=0x%03X dlc=%u data=%s",
                    role, frame.id, frame.dlc, hex);
            if ((CanFrameInfo(frame.id) != 1U) && (telemetryAssembler.frameCount == 0U)) {
                waitFirstFrameLogCount++;
                if ((waitFirstFrameLogCount == 1U) || ((waitFirstFrameLogCount % 20U) == 0U)) {
                    PostLog(WM_APP_LOG_SPI1,
                            "waiting for TM first frame 0x3A9 before full 200-byte telemetry can be decoded");
                }
            }
            telemetryResult = CanTelemetryAssemblerAccept(&telemetryAssembler,
                                                          &frame,
                                                          telemetry,
                                                          sizeof(telemetry),
                                                          &telemetryLength);
            if ((telemetryResult == 1) && (telemetryLength == TM_LEN) &&
                (ValidateTelemetry(telemetry) == 0)) {
                char formatted[1400];
                char raw[480];
                telemetryFrameCount++;
                waitFirstFrameLogCount = 0U;
                FormatHex(raw, sizeof(raw), telemetry, sizeof(telemetry));
                FormatTelemetry(telemetry, formatted, sizeof(formatted));
                PostLog(WM_APP_LOG_SPI1,
                        "TM frame=%lu complete from CAN id=0x%03X\r\nTM RAW 144B: %s\r\nTM DECODE:\r\n%s",
                        (unsigned long)telemetryFrameCount, frame.id, raw, formatted);
            }
            continue;
        }
        if (receiveResult == MIAOYUE_GUI_CAN_ADAPTER_NOT_CONFIGURED) {
            PostLog(WM_APP_LOG_SPI1, "CAN RX adapter not configured");
            break;
        }
        Sleep(20U);
    }
    EnterCriticalSection(&g_sharedCanAdapterLock);
    InterlockedExchange(&g_sharedCanAdapterActive, 0);
    MiaoyueGuiCanAdapterClose(&g_sharedCanAdapter);
    LeaveCriticalSection(&g_sharedCanAdapterLock);
    InterlockedExchange(&g_app.spi1Run, 0);
    PostLog(WM_APP_LOG_SPI1, "CAN RX stopped");
    RequestSpiToggleRefresh();
    return 0;
}

static void ToggleSpi1Monitor(void)
{
    if (InterlockedCompareExchange(&g_app.spi1Run, 1, 1) != 0) {
        InterlockedExchange(&g_app.spi1Run, 0);
        UpdateSpiToggleButtons();
    } else {
        StartCanRx();
    }
}

static void ToggleSpi2Monitor(void)
{
    if (InterlockedCompareExchange(&g_app.spi2Run, 1, 1) != 0) {
        InterlockedExchange(&g_app.spi2Run, 0);
        InterlockedExchange(&g_app.spi2CaptureRequest, 0);
        InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
        InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
        UpdateSpiToggleButtons();
    } else {
        StartRs422SerialRx();
    }
}

static void UpdateCommandHint(void)
{
    int commandIndex = SelectedComboIndex(g_app.cmdSelect);

    if ((commandIndex >= 0) && (g_app.cmdHint != NULL)) {
        SetWindowTextA(g_app.cmdHint, GetCommandHint(CommandFromComboIndex(commandIndex)));
    }
}

static HWND AddControl(HWND parent, const char* cls, const char* text, DWORD style,
                       int x, int y, int w, int h, int id)
{
    return CreateWindowExA(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, parent, (HMENU)(intptr_t)id,
                           GetModuleHandleA(NULL), NULL);
}

static int MiaoyueGuiHasBinExtension(const char* path)
{
    const char* extension = (path == NULL) ? NULL : strrchr(path, '.');

    return ((extension != NULL) &&
            (tolower((unsigned char)extension[1]) == 'b') &&
            (tolower((unsigned char)extension[2]) == 'i') &&
            (tolower((unsigned char)extension[3]) == 'n') &&
            (extension[4] == '\0')) ? 1 : 0;
}

static uint32_t MiaoyueGuiUpgradeProgressPercent(uint32_t sent, uint32_t total)
{
    if (total == 0U) {
        return 0U;
    }
    if (sent >= total) {
        return 100U;
    }
    return (uint32_t)(((uint64_t)sent * 100ULL) / (uint64_t)total);
}

static DWORD WINAPI MiaoyueGuiUpgradeThread(LPVOID param)
{
    MiaoyueGuiUpgradeConfig* config = (MiaoyueGuiUpgradeConfig*)param;
    MiaoyueGuiUpgradeResult* result = (MiaoyueGuiUpgradeResult*)calloc(1U, sizeof(*result));
    MiaoyueGuiUpgradeSink sink;
    uint8_t* image = NULL;
    uint32_t imageSize = 0U;
    uint32_t imageCrc = 0U;
    char error[256];

    (void)memset(&sink, 0, sizeof(sink));
    sink.serial = INVALID_HANDLE_VALUE;
    if (result == NULL) {
        goto done;
    }
    if (MiaoyueGuiLoadFile(config->path, &image, &imageSize, error, sizeof(error)) != 0) {
        (void)snprintf(result->message, sizeof(result->message),
                       "ERROR RS422 upgrade .bin load failed: %s", error);
        goto done;
    }
    if ((config->expectedSize != 0U) && (imageSize != config->expectedSize)) {
        (void)snprintf(result->message, sizeof(result->message),
                       "ERROR RS422 upgrade .bin size mismatch file=%lu meta=%lu",
                       (unsigned long)imageSize, (unsigned long)config->expectedSize);
        goto done;
    }
    imageCrc = MiaoyueGuiCrc32(image, imageSize);
    sink.frameCount = 0U;
    sink.frameTotal = MiaoyueGuiEstimateUploadFrameCount(imageSize);
    sink.serial = SerialOpen(config->portName, config->baud);
    if (sink.serial == INVALID_HANDLE_VALUE) {
        (void)snprintf(result->message, sizeof(result->message),
                       "ERROR RS422 open failed port=%s baud=%lu",
                       config->portName, (unsigned long)config->baud);
        goto done;
    }
    if (MiaoyueGuiStreamUpgradeFrames(image, imageSize, imageCrc,
                                        config->entryAddress,
                                        config->appVersion,
                                        MiaoyueGuiSerialFrameSink, &sink) != 0) {
        (void)snprintf(result->message, sizeof(result->message),
                       "ERROR RS422 upgrade send/drain failed port=%s",
                       config->portName);
        goto done;
    }
    result->success = 1;
    (void)snprintf(result->message, sizeof(result->message),
                   "RS422 upgrade sent raw APP payload=%s size=%lu crc=0x%08lX entry=0x%08lX version=0x%08lX frames=%lu port=%s baud=%lu",
                   config->path, (unsigned long)imageSize, (unsigned long)imageCrc,
                   (unsigned long)config->entryAddress, (unsigned long)config->appVersion,
                   (unsigned long)sink.frameCount,
                   config->portName, (unsigned long)config->baud);

done:
    if (sink.serial != INVALID_HANDLE_VALUE) {
        CloseHandle(sink.serial);
    }
    free(image);
    free(config);
    if (result != NULL) {
        if (PostMessageA(g_app.hwnd, WM_APP_UPGRADE_COMPLETE, 0, (LPARAM)result) == 0) {
            free(result);
            InterlockedExchange(&g_app.upgradeRunActive, 0);
        }
    } else {
        if (PostMessageA(g_app.hwnd, WM_APP_UPGRADE_COMPLETE, 0, 0) == 0) {
            InterlockedExchange(&g_app.upgradeRunActive, 0);
        }
    }
    return 0;
}

static void BuildRs422UpgradeFromUi(void)
{
    char baudText[32];
    char entryText[32];
    OPENFILENAMEA ofn;
    MiaoyueGuiUpgradeConfig* config;
    MiaoyueGuiUpgradeMeta meta;
    char error[256];
    uint32_t baud = 0U;

    if (InterlockedCompareExchange(&g_app.upgradeRunActive, 1, 0) != 0) {
        PostLog(WM_APP_LOG_SPI2, "RS422 upgrade already running");
        return;
    }
    config = (MiaoyueGuiUpgradeConfig*)calloc(1U, sizeof(*config));
    if (config == NULL) {
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR allocate RS422 upgrade config failed");
        return;
    }
    (void)memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_app.hwnd;
    ofn.lpstrFilter = "APP payload binary (*.bin)\0*.bin\0\0";
    ofn.lpstrFile = config->path;
    ofn.nMaxFile = sizeof(config->path);
    ofn.lpstrDefExt = "bin";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn) == 0) {
        free(config);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "RS422 upgrade image selection cancelled");
        return;
    }
    if (MiaoyueGuiHasBinExtension(config->path) == 0) {
        free(config);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR RS422 upgrade requires a raw APP payload .bin file");
        return;
    }
    if (MiaoyueGuiLoadUpgradeMeta(config->path, &meta, error, sizeof(error)) != 0) {
        free(config);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR RS422 upgrade metadata load failed: %s", error);
        return;
    }
    GetWindowTextA(g_app.spi2Device, config->portName, sizeof(config->portName));
    GetWindowTextA(g_app.uartBaud, baudText, sizeof(baudText));
    (void)snprintf(entryText, sizeof(entryText), "0x%08lX", (unsigned long)meta.entryAddress);
    SetWindowTextA(g_app.upgradeEntry, entryText);
    if ((ParseU32Token(baudText, &baud) != 0) || (baud < 1200U) || (baud > 4000000U)) {
        free(config);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR RS422 upgrade baud is invalid");
        return;
    }
    config->baud = baud;
    config->entryAddress = meta.entryAddress;
    config->expectedSize = meta.imageSize;
    config->appVersion = meta.appVersion;
    if (StopRs422RxForUpgrade() != 0) {
        free(config);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        PostLog(WM_APP_LOG_SPI2, "ERROR RS422 upgrade cannot stop active RS422 RX");
        return;
    }
    if (g_app.upgradeThread != NULL) {
        CloseHandle(g_app.upgradeThread);
        g_app.upgradeThread = NULL;
    }
    EnableWindow(g_app.upgradeSend, FALSE);
    SetWindowTextA(g_app.status, "RS422 upgrade starting raw APP payload worker...");
    g_app.upgradeThread = CreateThread(NULL, 0, MiaoyueGuiUpgradeThread, config, 0, NULL);
    if (g_app.upgradeThread == NULL) {
        EnableWindow(g_app.upgradeSend, TRUE);
        InterlockedExchange(&g_app.upgradeRunActive, 0);
        free(config);
        PostLog(WM_APP_LOG_SPI2, "ERROR create RS422 upgrade worker failed");
    }
}

static void CreateMainControls(HWND hwnd)
{
    static const char* const cmds[] = {
        "CMD_01 work mode", "CMD_02 rate", "CMD_03 slot config", "CMD_04 TX power",
        "CMD_05 frequency Hz bytes", "CMD_06 RF mask", "CMD_07 reset",
        "CMD_08 upgrade", "CMD_09 data transfer", "CMD_0A reserved",
        "CMD_0B read register", "CMD_0C rollback", "CMD_0D UTC seconds", "CMD_0E DC params",
        "Manual raw CAN command"};
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HWND child;

    AddControl(hwnd, "STATIC", "CAN adapter: not configured", 0, 10, 10, 180, 20, 0);
    g_app.spi1Device = AddControl(hwnd, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 90, 8, 120, 120, IDC_SPI1_DEVICE);
    AddControl(hwnd, "STATIC", "RS422 COM", 0, 220, 10, 80, 20, 0);
    g_app.spi2Device = AddControl(hwnd, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 300, 8, 120, 120, IDC_SPI2_DEVICE);
    child = AddControl(hwnd, "BUTTON", "Refresh COM", BS_PUSHBUTTON, 430, 7, 90, 24, IDC_SCAN);
    SendMessageA(child, WM_SETFONT, (WPARAM)font, TRUE);
    AddControl(hwnd, "STATIC", "UART", 0, 535, 10, 45, 20, 0);
    g_app.uartPort = AddControl(hwnd, "COMBOBOX", "", CBS_DROPDOWN | WS_VSCROLL,
                                 580, 8, 70, 160, IDC_UART_PORT);
    AddControl(hwnd, "STATIC", "baud", 0, 660, 10, 45, 20, 0);
    g_app.uartBaud = AddControl(hwnd, "EDIT", "921600", WS_BORDER | ES_AUTOHSCROLL,
                                  705, 8, 80, 24, IDC_UART_BAUD);
    g_app.reportRun = AddControl(hwnd, "BUTTON", ReportRunButtonText(0),
                                  BS_PUSHBUTTON, 800, 7, 135, 24, IDC_REPORT_RUN);
    SendMessageA(g_app.reportRun, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.longRun = AddControl(hwnd, "BUTTON", LongRunButtonText(0),
                                 BS_PUSHBUTTON, 945, 7, 125, 24, IDC_LONG_RUN);
    SendMessageA(g_app.longRun, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.reportProgress = CreateWindowExA(0, PROGRESS_CLASSA, "",
                                           WS_CHILD | WS_VISIBLE,
                                           1080, 8, 120, 24, hwnd,
                                           (HMENU)(intptr_t)IDC_REPORT_PROGRESS,
                                           GetModuleHandleA(NULL), NULL);
    SendMessageA(g_app.reportProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    SendMessageA(g_app.reportProgress, PBM_SETPOS, 0, 0);
    g_app.spi1Toggle = AddControl(hwnd, "BUTTON", Spi1ToggleButtonText(0),
                                   BS_PUSHBUTTON, 10, 40, 105, 26, IDC_SPI1_TOGGLE);
    SendMessageA(g_app.spi1Toggle, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.spi2Toggle = AddControl(hwnd, "BUTTON", Spi2ToggleButtonText(0),
                                     BS_PUSHBUTTON, 120, 40, 115, 26, IDC_SPI2_TOGGLE);
    SendMessageA(g_app.spi2Toggle, WM_SETFONT, (WPARAM)font, TRUE);
    AddControl(hwnd, "STATIC", "Entry", 0, 1035, 44, 40, 20, 0);
    g_app.upgradeEntry = AddControl(hwnd, "EDIT", "auto",
                                    WS_BORDER | ES_AUTOHSCROLL | ES_READONLY,
                                    1075, 40, 140, 24, IDC_UPGRADE_ENTRY);
    SendMessageA(g_app.upgradeEntry, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.upgradeSend = AddControl(hwnd, "BUTTON", "Build RS422 Upgrade", BS_PUSHBUTTON,
                                     1070, 63, 145, 26, IDC_UPGRADE_SEND);
    SendMessageA(g_app.upgradeSend, WM_SETFONT, (WPARAM)font, TRUE);

    AddControl(hwnd, "STATIC", "CAN command", 0, 430, 44, 90, 20, 0);
    g_app.cmdSelect = AddControl(hwnd, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 520, 40, 180, 180, IDC_CMD_SELECT);
    AddControl(hwnd, "STATIC", "Params", 0, 710, 44, 50, 20, 0);
    g_app.cmdParams = AddControl(hwnd, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL,
                                 760, 40, CMD_PARAMS_WIDTH, 24, IDC_CMD_PARAMS);
    child = AddControl(hwnd, "BUTTON", "Send", BS_PUSHBUTTON, CMD_SEND_X, 39, 60, 26, IDC_CMD_SEND);
    SendMessageA(child, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.cmdHint = AddControl(hwnd, "STATIC", "", 0, 430, 66, 630, 18, 0);

    AddControl(hwnd, "STATIC", "CAN Remote/Telemetry Log", 0, 10, LOG_HEADER_Y, 240, 20, 0);
    child = AddControl(hwnd, "BUTTON", "Clear CAN", BS_PUSHBUTTON, 255, LOG_BUTTON_Y, 80, 24, IDC_SPI1_CLEAR);
    SendMessageA(child, WM_SETFONT, (WPARAM)font, TRUE);
    AddControl(hwnd, "STATIC", "RS422 Downlink/Upgrade Log", 0, 545, LOG_HEADER_Y, 220, 20, 0);
    child = AddControl(hwnd, "BUTTON", "Clear RS422", BS_PUSHBUTTON, 770, LOG_BUTTON_Y, 90, 24, IDC_SPI2_CLEAR);
    SendMessageA(child, WM_SETFONT, (WPARAM)font, TRUE);
    g_app.spi1Log = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                    ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                                    10, LOG_EDIT_TOP, 520, 500, hwnd, (HMENU)(intptr_t)IDC_SPI1_LOG,
                                    GetModuleHandleA(NULL), NULL);
    g_app.spi2Log = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                    ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
                                    545, LOG_EDIT_TOP, 520, 500, hwnd, (HMENU)(intptr_t)IDC_SPI2_LOG,
                                    GetModuleHandleA(NULL), NULL);
    g_app.status = AddControl(hwnd, "STATIC", "ready", WS_BORDER, 10, 610, 1055, 24, IDC_STATUS);
    SendMessageA(g_app.spi1Log, EM_SETLIMITTEXT, (WPARAM)LOG_EDIT_TEXT_LIMIT, 0);
    SendMessageA(g_app.spi2Log, EM_SETLIMITTEXT, (WPARAM)LOG_EDIT_TEXT_LIMIT, 0);

    FillCombo(g_app.cmdSelect, cmds, 15, 8);
    SendMessageA(g_app.spi1Device, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.spi2Device, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.uartPort, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.uartBaud, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.cmdSelect, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.cmdParams, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.cmdHint, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.spi1Log, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.spi2Log, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageA(g_app.status, WM_SETFONT, (WPARAM)font, TRUE);
    PopulateUartPorts();
    PopulateRs422Ports();
    UpdateCommandHint();
    UpdateSpiToggleButtons();
    ApplyMainLayout(hwnd, 1220, 650);
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
        case WM_CREATE:
            g_app.hwnd = hwnd;
            CreateMainControls(hwnd);
            PopulateDevices();
            PopulateRs422Ports();
            AutoDetectSerialRoles();
            SetTimer(hwnd, IDT_DEVICE_SCAN, 2000U, NULL);
            return 0;
        case WM_SIZE:
            if (g_app.spi1Log != NULL) {
                ApplyMainLayout(hwnd, LOWORD(lParam), HIWORD(lParam));
            }
            return 0;
        case WM_COMMAND:
            if ((LOWORD(wParam) == IDC_CMD_SELECT) && (HIWORD(wParam) == CBN_SELCHANGE)) {
                UpdateCommandHint();
                return 0;
            }
            switch (LOWORD(wParam)) {
                case IDC_SCAN:
                    PopulateUartPorts();
                    PopulateRs422Ports();
                    PopulateDevices();
                    AutoDetectSerialRoles();
                    return 0;
                case IDC_SPI1_TOGGLE:
                    ToggleSpi1Monitor();
                    return 0;
                case IDC_SPI2_TOGGLE:
                    ToggleSpi2Monitor();
                    return 0;
                case IDC_CMD_SEND:
                    SendCanCommand();
                    return 0;
                case IDC_REPORT_RUN:
                    StartReportTests();
                    return 0;
                case IDC_LONG_RUN:
                    ToggleLongRun();
                    return 0;
                case IDC_SPI1_CLEAR:
                    SetWindowTextA(g_app.spi1Log, "");
                    return 0;
                case IDC_SPI2_CLEAR:
                    SetWindowTextA(g_app.spi2Log, "");
                    return 0;
                case IDC_UPGRADE_SEND:
                    BuildRs422UpgradeFromUi();
                    return 0;
                default:
                    break;
            }
            break;
        case WM_TIMER:
            if (wParam == IDT_DEVICE_SCAN) {
                PopulateUartPorts();
                PopulateRs422Ports();
                PopulateDevices();
                return 0;
            }
            break;
        case WM_DEVICECHANGE:
            PopulateUartPorts();
            PopulateRs422Ports();
            PopulateDevices();
            return 0;
        case WM_CLOSE:
            if (InterlockedCompareExchange(&g_app.upgradeRunActive, 1, 1) != 0) {
                MessageBoxA(hwnd, "Wait for the RS422 upgrade worker to finish before closing.",
                            APP_TITLE, MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_APP_LOG_SPI1:
            WriteDailyLogFile("spi1", (const char*)lParam);
            AppendLogText(g_app.spi1Log, (const char*)lParam);
            free((void*)lParam);
            return 0;
        case WM_APP_LOG_SPI2:
            WriteDailyLogFile("spi2", (const char*)lParam);
            AppendLogText(g_app.spi2Log, (const char*)lParam);
            free((void*)lParam);
            return 0;
        case WM_APP_STATUS:
            SetWindowTextA(g_app.status, (const char*)lParam);
            free((void*)lParam);
            return 0;
        case WM_APP_REFRESH_TOGGLES:
            UpdateSpiToggleButtons();
            return 0;
        case WM_APP_UPGRADE_PROGRESS:
        {
            char status[128];
            uint32_t sent = (uint32_t)wParam;
            uint32_t total = (uint32_t)lParam;
            uint32_t percent = MiaoyueGuiUpgradeProgressPercent(sent, total);

            (void)snprintf(status, sizeof(status),
                           "RS422 upgrade progress %lu/%lu (%lu%%)",
                           (unsigned long)sent, (unsigned long)total,
                           (unsigned long)percent);
            SetWindowTextA(g_app.status, status);
            if (g_app.reportProgress != NULL) {
                SendMessageA(g_app.reportProgress, PBM_SETPOS, (WPARAM)percent, 0);
            }
            return 0;
        }
        case WM_APP_UPGRADE_COMPLETE:
        {
            MiaoyueGuiUpgradeResult* result = (MiaoyueGuiUpgradeResult*)lParam;

            if (result != NULL) {
                PostLog(WM_APP_LOG_SPI2, "%s", result->message);
                SetWindowTextA(g_app.status,
                               (result->success != 0) ? "RS422 upgrade complete" :
                                                        "RS422 upgrade failed");
                free(result);
            } else {
                PostLog(WM_APP_LOG_SPI2, "ERROR RS422 upgrade worker result allocation failed");
                SetWindowTextA(g_app.status, "RS422 upgrade failed");
            }
            InterlockedExchange(&g_app.upgradeRunActive, 0);
            EnableWindow(g_app.upgradeSend, TRUE);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, IDT_DEVICE_SCAN);
            InterlockedExchange(&g_app.spi1Run, 0);
            InterlockedExchange(&g_app.spi2Run, 0);
            InterlockedExchange(&g_app.spi2ContinuousCapture, 0);
            InterlockedExchange(&g_app.spi1SuspendForSpi2, 0);
            InterlockedExchange(&g_app.longRunStop, 1);
            if (g_app.spi1Thread != NULL) {
                (void)WaitForSingleObject(g_app.spi1Thread, 1000U);
                CloseHandle(g_app.spi1Thread);
                g_app.spi1Thread = NULL;
            }
            if (g_app.spi2Thread != NULL) {
                (void)WaitForSingleObject(g_app.spi2Thread, 1000U);
                CloseHandle(g_app.spi2Thread);
                g_app.spi2Thread = NULL;
            }
            if (g_app.reportThread != NULL) {
                (void)WaitForSingleObject(g_app.reportThread, 1000U);
                CloseHandle(g_app.reportThread);
                g_app.reportThread = NULL;
            }
            if (g_app.longRunThread != NULL) {
                (void)WaitForSingleObject(g_app.longRunThread, 1000U);
                CloseHandle(g_app.longRunThread);
                g_app.longRunThread = NULL;
            }
            if (g_app.upgradeThread != NULL) {
                (void)WaitForSingleObject(g_app.upgradeThread, INFINITE);
                CloseHandle(g_app.upgradeThread);
                g_app.upgradeThread = NULL;
            }
            if (InterlockedCompareExchange(&g_sharedCanAdapterLockReady, 1, 1) != 0) {
                DeleteCriticalSection(&g_sharedCanAdapterLock);
                InterlockedExchange(&g_sharedCanAdapterLockReady, 0);
            }
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static int RunGui(void)
{
    WNDCLASSA wc;
    HWND hwnd;
    MSG msg;

    InitCommonControls();
    (void)memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "CombinedSpiGuiTesterWindow";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    if (RegisterClassA(&wc) == 0) {
        MessageBoxA(NULL, "RegisterClass failed", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    hwnd = CreateWindowExA(0, wc.lpszClassName, APP_TITLE,
                           WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, 1220, 690,
                           NULL, NULL, wc.hInstance, NULL);
    if (hwnd == NULL) {
        MessageBoxA(NULL, "CreateWindow failed", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}

static int RunSelftest(void)
{
    static const uint8_t expectedCmd09[RC_LEN] = {
        0x76U, 0x25U, 0x09U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x0AU};
    static const uint8_t payload[] = {0x1AU, 0x2BU, 0x3CU};
    static const struct {
        uint8_t command;
        const char* text;
        uint8_t data[8];
    } canCommandCases[] = {
        {0x01U, "7", {0x76U, 0x01U, 0x07U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x02U, "2", {0x76U, 0x02U, 0x02U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x03U, "64", {0x76U, 0x03U, 0x40U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x04U, "26", {0x76U, 0x04U, 0x1AU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x05U, "473200000", {0x76U, 0x05U, 0x80U, 0x75U, 0x34U, 0x1CU, 0xAAU, 0xAAU}},
        {0x06U, "0xFF", {0x76U, 0x06U, 0xFFU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x07U, "", {0x76U, 0x07U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x09U, "1", {0x76U, 0x09U, 0x01U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}},
        {0x0AU, "0x1234 0xAABBCCDD", {0x76U, 0x0AU, 0x34U, 0x12U, 0xDDU, 0xCCU, 0xBBU, 0xAAU}},
        {0x0BU, "0x1234", {0x76U, 0x0BU, 0x00U, 0x00U, 0x34U, 0x12U, 0xAAU, 0xAAU}},
        {0x0CU, "01 02 03 04 05 06", {0x76U, 0x0CU, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U}},
        {0x0DU, "0x01020304", {0x76U, 0x0DU, 0x04U, 0x03U, 0x02U, 0x01U, 0xAAU, 0xAAU}},
        {0x0EU, "1 0x0010 0xFFF0", {0x76U, 0x0EU, 0x01U, 0x10U, 0x00U, 0xF0U, 0xFFU, 0xAAU}},
        {0x10U, "", {0x76U, 0x10U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU}}
    };
    static const uint8_t expectedPrepare[8] = {
        0x76U, 0x08U, 0x01U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    static const uint8_t expectedConfirm[8] = {
        0x76U, 0x08U, 0x02U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    static const struct {
        uint8_t command;
        const char* text;
    } invalidCanCommandCases[] = {
        {0x01U, ""},
        {0x01U, "1 2"},
        {0x01U, "8"},
        {0x01U, "256"},
        {0x02U, "3"},
        {0x03U, "0"},
        {0x07U, "1"},
        {0x09U, "2"},
        {0x0AU, "0x10000 1"},
        {0x0BU, "0x10000"},
        {0x0CU, "01 02 03 04 05"},
        {0x0EU, "1 2"},
        {0x0EU, "0 1 2"},
        {0x0EU, "9 1 2"},
        {0x0EU, "256 1 2"},
        {0x0FU, ""}
    };
    uint8_t tx[TM_LEN];
    uint8_t params[2] = {0x12U, 0x34U};
    uint8_t parsed[6];
    uint32_t parsedLen = 0U;
    char errorText[128];
    char logPath[128];
    char timestamped[256];
    uint8_t frame[DT_FRAME_LEN];
    ByteBuffer records = {0};
    ByteBuffer framed = {0};
    ByteBuffer splitRecords = {0};
    ByteBuffer splitFramed = {0};
    RecordStream splitStream = {0};
    DeviceEntry entries[4];
    Spi1CommandQueue queue = {0};
    uint8_t queuedTx[TM_LEN];
    uint32_t queuedLength = 0U;
    uint8_t queuedIsManual = 0U;
    uint8_t queuedRequestCapture = 0U;
    uint32_t txLength = 0U;
    uint8_t requestCapture = 0U;
    uint32_t spi2Offset;
    uint8_t largePayload[884];
    uint32_t payloadIndex;
    char manual128Text[(SPI1_PAGE_LEN * 3U) + 1U];
    char manual129Text[((SPI1_PAGE_LEN + 1U) * 3U) + 1U];
    size_t manualTextUsed;
    uint32_t manualIndex;
    DeviceAssignment one;
    DeviceAssignment two;
    MainLayout largeLayout;
    char error[128];
    char formatted[256];
    char rawLine[(DT_FRAME_LEN * 3U) + 96U];
    uint8_t tm[TM_LEN];
    ReportTable reportTable;
    ReportRow reportRow;
    ReportRunConfig reportConfig;
    const ReportRow* foundRow;
    char markdownRow[560];
    char longAt[180];
    const char* tc12Expected = "RC ERR reason=unsupported command=0x0C";
    uint32_t reportIndex;
    FILE* selfReport;
    long selfReportSize;
    char* selfReportText;
    wchar_t* wideText;
    uint8_t rs422Frame[MIAOYUE_GUI_RS422_FRAME_LEN];
    uint8_t metadata[20];
    uint16_t canId;
    uint8_t upgradeImage[884];
    MiaoyueGuiSelftestFrameCapture capture;
    MiaoyueGuiRs422Collector rs422Collector;
    uint8_t collectedFrame[MIAOYUE_GUI_RS422_FRAME_LEN];
    uint16_t downlinkLength;
    uint32_t downlinkCount;
    MiaoyueGuiCanFrame canFrames[2];
    MiaoyueGuiCanFrame canReceived;
    MiaoyueGuiCanAdapter canAdapter;
    uint32_t canFrameCount;
    uint32_t canCaseIndex;
    uint32_t parsedU32;
    uint8_t parsedCommand;
    char rolePorts[2][16];
    char detectedUart[16];
    char detectedRs422[16];
    static const char* const expectedReportIds[] = {
        "RC-ERR-01", "RC-ERR-02", "RC-ERR-03", "RC-ERR-04", "RC-ERR-05",
        "TC-01", "TC-02", "TC-03", "TC-04", "TC-05", "TC-06", "TC-07",
        "TC-08", "TC-09", "TC-10", "TC-11", "TC-12", "TC-13", "TC-14",
        "TM-01",
        "DT-01", "DT-02", "DT-03", "DT-04",
        "ER-01", "ER-02", "ER-03", "ER-04", "ER-05", "ER-06", "ER-07",
        "RF-01", "RF-02", "RF-03", "RF-04", "RF-05", "RF-06", "RF-07",
        "RF-08", "RF-09", "RF-10", "RF-11", "RF-12", "RF-13",
        "FL-01", "FL-02", "FL-03", "FL-04", "FL-05", "FL-06", "FL-07",
        "FL-08", "FL-09", "FL-10", "FL-11", "FL-12"
    };
    static const char* const autoReportIds[] = {
        "RC-ERR-01", "RC-ERR-02", "RC-ERR-04", "RC-ERR-05",
        "TC-13", "DT-01", "DT-02", "DT-03", "DT-04",
        "ER-04", "ER-05", "ER-06", "FL-01", "FL-02", "FL-03",
        "ER-07", "FL-04", "FL-05", "FL-06", "FL-07", "FL-08", "FL-11", "FL-12"
    };

    if (DEFAULT_UART_BAUD != 921600U) {
        printf("SELFTEST FAIL default UART baud\n");
        return 1;
    }
    if ((strcmp(ReportMissingAutomatedResourceResult(0), "SKIP") != 0) ||
        (strcmp(ReportMissingAutomatedResourceResult(1), "FAILED") != 0)) {
        printf("SELFTEST FAIL automated resource missing result policy\n");
        return 1;
    }
    if ((strcmp(ReportCanAdapterResourceDetail(0), REPORT_CAN_ADAPTER_MISSING_DETAIL) != 0) ||
        (strcmp(ReportCanAdapterResourceDetail(1), REPORT_CAN_ADAPTER_OPEN_FAILED_DETAIL) != 0)) {
        printf("SELFTEST FAIL report CAN adapter resource detail\n");
        return 1;
    }
    if ((strcmp(LongRunButtonText(0), "ER-07/FL-12 Loop") != 0) ||
        (strcmp(LongRunButtonText(1), "Stop ER-07/FL-12") != 0)) {
        printf("SELFTEST FAIL long-run button text\n");
        return 1;
    }
    if ((ParseCliHexByte("08", &parsedCommand) != 0) || (parsedCommand != 0x08U) ||
        (ParseCliHexByte("0xFE", &parsedCommand) != 0) || (parsedCommand != 0xFEU)) {
        printf("SELFTEST FAIL CAN CLI command parser valid input\n");
        return 1;
    }
    if ((ParseCliHexByte("", &parsedCommand) == 0) ||
        (ParseCliHexByte("+08", &parsedCommand) == 0) ||
        (ParseCliHexByte("-08", &parsedCommand) == 0) ||
        (ParseCliHexByte(" +08", &parsedCommand) == 0) ||
        (ParseCliHexByte("\t+08", &parsedCommand) == 0) ||
        (ParseCliHexByte(" 08", &parsedCommand) == 0) ||
        (ParseCliHexByte("\t08", &parsedCommand) == 0) ||
        (ParseCliHexByte("08 ", &parsedCommand) == 0) ||
        (ParseCliHexByte("08\t", &parsedCommand) == 0) ||
        (ParseCliHexByte("08junk", &parsedCommand) == 0) ||
        (ParseCliHexByte("108", &parsedCommand) == 0)) {
        printf("SELFTEST FAIL CAN CLI command parser invalid input\n");
        return 1;
    }
    if ((ParseU32Token("0", &parsedU32) != 0) || (parsedU32 != 0U) ||
        (ParseU32Token("0xFFFFFFFF", &parsedU32) != 0) ||
        (parsedU32 != UINT32_MAX)) {
        printf("SELFTEST FAIL u32 token parser valid input\n");
        return 1;
    }
    if ((ParseU32Token("+1", &parsedU32) == 0) ||
        (ParseU32Token("-1", &parsedU32) == 0) ||
        (ParseU32Token(" +1", &parsedU32) == 0) ||
        (ParseU32Token("\t+1", &parsedU32) == 0) ||
        (ParseU32Token(" 1", &parsedU32) == 0) ||
        (ParseU32Token("\t1", &parsedU32) == 0) ||
        (ParseU32Token("1 ", &parsedU32) == 0) ||
        (ParseU32Token("1\t", &parsedU32) == 0) ||
        (ParseU32Token("1junk", &parsedU32) == 0) ||
        (ParseU32Token("4294967296", &parsedU32) == 0)) {
        printf("SELFTEST FAIL u32 token parser invalid input\n");
        return 1;
    }
    canId = MiaoyueGuiCanBuildId(1U, 0U, MIAOYUE_GUI_CAN_NODE_ADDRESS, 0U, 0U);
    if (canId != 0x4A8U) {
        printf("SELFTEST FAIL Miaoyue CAN ID\n");
        return 1;
    }
    if ((MiaoyueGuiBuildCanCommandFrame(0x09U,
                                        "1",
                                        MIAOYUE_GUI_CAN_BUS_A,
                                        canFrames,
                                        &canFrameCount,
                                        error,
                                        sizeof(error)) != 0) ||
        (canFrameCount != 1U) ||
        (canFrames[0].id != 0x4A8U) ||
        (canFrames[0].dlc != 8U) ||
        (memcmp(canFrames[0].data, canCommandCases[7].data, 8U) != 0)) {
        printf("SELFTEST FAIL Miaoyue CAN command frame\n");
        return 1;
    }
    for (canCaseIndex = 0U;
         canCaseIndex < (uint32_t)(sizeof(canCommandCases) / sizeof(canCommandCases[0]));
         canCaseIndex++) {
        if ((MiaoyueGuiBuildCanCommandFrame(canCommandCases[canCaseIndex].command,
                                             canCommandCases[canCaseIndex].text,
                                             MIAOYUE_GUI_CAN_BUS_A,
                                             canFrames,
                                             &canFrameCount,
                                             error,
                                             sizeof(error)) != 0) ||
            (canFrameCount != 1U) ||
            (canFrames[0].id != 0x4A8U) ||
            (canFrames[0].dlc != 8U) ||
            (memcmp(canFrames[0].data, canCommandCases[canCaseIndex].data, 8U) != 0)) {
            printf("SELFTEST FAIL Miaoyue CAN command mapping CMD_%02X\n",
                   canCommandCases[canCaseIndex].command);
            return 1;
        }
    }
    if ((MiaoyueGuiBuildCanCommandFrame(0x08U, "prepare", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) != 0) ||
        (canFrameCount != 1U) ||
        (memcmp(canFrames[0].data, expectedPrepare, sizeof(expectedPrepare)) != 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "1", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) != 0) ||
        (memcmp(canFrames[0].data, expectedPrepare, sizeof(expectedPrepare)) != 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "confirm", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) != 0) ||
        (memcmp(canFrames[0].data, expectedConfirm, sizeof(expectedConfirm)) != 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "2", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) != 0) ||
        (memcmp(canFrames[0].data, expectedConfirm, sizeof(expectedConfirm)) != 0)) {
        printf("SELFTEST FAIL Miaoyue CMD08 operation mapping\n");
        return 1;
    }
    if ((MiaoyueGuiBuildCanCommandFrame(0x08U, "0", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) == 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "3", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) == 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "prepare extra", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) == 0) ||
        (MiaoyueGuiBuildCanCommandFrame(0x08U, "01 00", MIAOYUE_GUI_CAN_BUS_A, canFrames,
                                         &canFrameCount, error, sizeof(error)) == 0)) {
        printf("SELFTEST FAIL Miaoyue CMD08 invalid operation accepted\n");
        return 1;
    }
    if ((MiaoyueGuiBuildCanCommandFrame(0x09U, "1", MIAOYUE_GUI_CAN_BUS_B,
                                         canFrames, &canFrameCount,
                                         error, sizeof(error)) != 0) ||
        (canFrames[0].id != 0x4ACU)) {
        printf("SELFTEST FAIL Miaoyue CAN bus B command frame\n");
        return 1;
    }
    if (MiaoyueGuiBuildCanCommandFrame(0x09U, "1", 2U,
                                        canFrames, &canFrameCount,
                                        error, sizeof(error)) == 0) {
        printf("SELFTEST FAIL Miaoyue CAN invalid bus accepted\n");
        return 1;
    }
    for (canCaseIndex = 0U;
         canCaseIndex < (uint32_t)(sizeof(invalidCanCommandCases) /
                                   sizeof(invalidCanCommandCases[0]));
         canCaseIndex++) {
        if (MiaoyueGuiBuildCanCommandFrame(invalidCanCommandCases[canCaseIndex].command,
                                            invalidCanCommandCases[canCaseIndex].text,
                                            MIAOYUE_GUI_CAN_BUS_A,
                                            canFrames,
                                            &canFrameCount,
                                            error,
                                            sizeof(error)) == 0) {
            printf("SELFTEST FAIL Miaoyue CAN invalid params accepted CMD_%02X\n",
                   invalidCanCommandCases[canCaseIndex].command);
            return 1;
        }
    }
    if ((LoadJtoolCanApi() != 0) && (g_CANSend != NULL)) {
        printf("SELFTEST FAIL Miaoyue CAN adapter API load\n");
        return 1;
    }
    if ((MiaoyueGuiCanMockAdapterOpen(&canAdapter) != 0) ||
        (MiaoyueGuiCanAdapterSend(&canAdapter, &canFrames[0]) != 0) ||
        (MiaoyueGuiCanAdapterReceive(&canAdapter, &canReceived) != 0) ||
        (canReceived.id != canFrames[0].id) ||
        (canReceived.dlc != canFrames[0].dlc) ||
        (memcmp(canReceived.data, canFrames[0].data, canFrames[0].dlc) != 0)) {
        printf("SELFTEST FAIL Miaoyue CAN mock loopback\n");
        return 1;
    }
    MiaoyueGuiCanAdapterClose(&canAdapter);
    WriteBe32(&metadata[0], MIAOYUE_GUI_RS422_METADATA_MAGIC);
    WriteBe32(&metadata[4], 0x00000400UL);
    WriteBe32(&metadata[8], 0x12345678UL);
    WriteBe32(&metadata[12], 0x00020020UL);
    WriteBe32(&metadata[16], 0x00020007UL);
    MiaoyueGuiBuildMetadataPayload(metadata, 0x00000400UL, 0x12345678UL, 0x00020020UL, 0x00020007UL);
    if ((MiaoyueGuiRs422BuildUploadFrame(rs422Frame, 0U, metadata, sizeof(metadata)) != 0) ||
        (memcmp(rs422Frame, "\x1A\xCF\xFC\x1D\x43\x2A", 6U) != 0) ||
        (memcmp(&rs422Frame[11], "MYUP", 4U) != 0) ||
        (rs422Frame[895] != MiaoyueGuiChecksumRange(rs422Frame, 4U, 894U))) {
        printf("SELFTEST FAIL Miaoyue RS422 metadata\n");
        return 1;
    }
    if ((MIAOYUE_GUI_RS422_UPLOAD_PAYLOAD_LEN != 884U) ||
        (MiaoyueGuiEstimateUploadFrameCount(0U) != 1U) ||
        (MiaoyueGuiEstimateUploadFrameCount(884U) != 2U)) {
        printf("SELFTEST FAIL Miaoyue image chunk\n");
        return 1;
    }
    if ((MiaoyueGuiRs422FrameDelayMs(0U) != 0U) ||
        (MiaoyueGuiRs422FrameDelayMs(1U) != MIAOYUE_GUI_RS422_METADATA_DELAY_MS) ||
        (MiaoyueGuiRs422FrameDelayMs(2U) != MIAOYUE_GUI_RS422_FRAME_DELAY_MS)) {
        printf("SELFTEST FAIL Miaoyue RS422 upload timing\n");
        return 1;
    }
    if ((MiaoyueGuiHasBinExtension("payload.bin") == 0) ||
        (MiaoyueGuiHasBinExtension("PAYLOAD.BIN") == 0) ||
        (MiaoyueGuiHasBinExtension("payload.hex") != 0) ||
        (MiaoyueGuiHasBinExtension("payload.out") != 0)) {
        printf("SELFTEST FAIL Miaoyue RS422 bin extension\n");
        return 1;
    }
    if ((MiaoyueGuiUpgradeProgressPercent(0U, 2U) != 0U) ||
        (MiaoyueGuiUpgradeProgressPercent(1U, 2U) != 50U) ||
        (MiaoyueGuiUpgradeProgressPercent(2U, 2U) != 100U)) {
        printf("SELFTEST FAIL Miaoyue RS422 worker progress\n");
        return 1;
    }
    if (MiaoyueGuiCrc32((const uint8_t*)"123456789", 9U) != 0xCBF43926UL) {
        printf("SELFTEST FAIL Miaoyue CRC32\n");
        return 1;
    }
    (void)memset(upgradeImage, 0xA5, sizeof(upgradeImage));
    (void)memset(&capture, 0, sizeof(capture));
    if ((MiaoyueGuiStreamUpgradeFrames(upgradeImage,
                                       sizeof(upgradeImage),
                                        MiaoyueGuiCrc32(upgradeImage, sizeof(upgradeImage)),
                                        MIAOYUE_GUI_APP_A_ENTRY_ADDRESS,
                                        0x00020007UL,
                                        MiaoyueGuiSelftestFrameSink,
                                       &capture) != 0) ||
        (capture.count != 2U) ||
        (memcmp(&capture.first[11], "MYUP", 4U) != 0) ||
        (capture.last[11] != 0xA5U) ||
        (capture.last[891] != 0xA5U) ||
        (capture.last[894] != 0xA5U) ||
        (capture.last[895] != MiaoyueGuiChecksumRange(capture.last, 4U, 894U))) {
        printf("SELFTEST FAIL Miaoyue RS422 stream\n");
        return 1;
    }
    if (MiaoyueGuiVerifyUpgradeFrameStream(upgradeImage,
                                            sizeof(upgradeImage),
                                            MiaoyueGuiCrc32(upgradeImage, sizeof(upgradeImage)),
                                            MIAOYUE_GUI_APP_A_ENTRY_ADDRESS,
                                            0x00020007UL) != 0) {
        printf("SELFTEST FAIL Miaoyue RS422 stream verify\n");
        return 1;
    }
    (void)memset(rs422Frame, 0xAA, sizeof(rs422Frame));
    WriteBe32(&rs422Frame[0], MIAOYUE_GUI_RS422_SYNC);
    rs422Frame[4] = 0x43U;
    rs422Frame[5] = 0x16U;
    MiaoyueGuiWriteBe24(&rs422Frame[6], 7U);
    rs422Frame[9] = 0xAAU;
    WriteBe16(&rs422Frame[10], 3U);
    rs422Frame[12] = 0x11U;
    rs422Frame[13] = 0x22U;
    rs422Frame[14] = 0x33U;
    rs422Frame[895] = MiaoyueGuiChecksumRange(rs422Frame, 4U, 894U);
    MiaoyueGuiRs422CollectorInit(&rs422Collector);
    if ((MiaoyueGuiRs422CollectorAcceptByte(&rs422Collector, 0x00U, collectedFrame) != 0) ||
        (MiaoyueGuiRs422CollectorAcceptByte(&rs422Collector, 0x1AU, collectedFrame) != 0)) {
        printf("SELFTEST FAIL Miaoyue RS422 collector\n");
        return 1;
    }
    for (reportIndex = 1U; reportIndex < MIAOYUE_GUI_RS422_FRAME_LEN; reportIndex++) {
        if (MiaoyueGuiRs422CollectorAcceptByte(&rs422Collector,
                                               rs422Frame[reportIndex],
                                               collectedFrame) !=
            ((reportIndex + 1U) == MIAOYUE_GUI_RS422_FRAME_LEN ? 1 : 0)) {
            printf("SELFTEST FAIL Miaoyue RS422 collector\n");
            return 1;
        }
    }
    if ((MiaoyueGuiRs422ValidateDownlinkFrame(collectedFrame, &downlinkLength, &downlinkCount) != 0) ||
        (downlinkLength != 3U) || (downlinkCount != 7U)) {
        printf("SELFTEST FAIL Miaoyue RS422 collector\n");
        return 1;
    }
    collectedFrame[9] = 0x00U;
    collectedFrame[895] = MiaoyueGuiChecksumRange(collectedFrame, 4U, 894U);
    if (MiaoyueGuiRs422ValidateDownlinkFrame(collectedFrame, NULL, NULL) == 0) {
        printf("SELFTEST FAIL Miaoyue RS422 signal validation\n");
        return 1;
    }
    collectedFrame[9] = 0xAAU;
    WriteBe16(&collectedFrame[10], 884U);
    collectedFrame[895] = MiaoyueGuiChecksumRange(collectedFrame, 4U, 894U);
    if (MiaoyueGuiRs422ValidateDownlinkFrame(collectedFrame, NULL, NULL) == 0) {
        printf("SELFTEST FAIL Miaoyue RS422 length validation\n");
        return 1;
    }
    WriteBe16(&collectedFrame[10], 3U);
    collectedFrame[15] = 0x00U;
    collectedFrame[895] = MiaoyueGuiChecksumRange(collectedFrame, 4U, 894U);
    if (MiaoyueGuiRs422ValidateDownlinkFrame(collectedFrame, NULL, NULL) == 0) {
        printf("SELFTEST FAIL Miaoyue RS422 padding validation\n");
        return 1;
    }
    FormatComPortName(9, formatted, sizeof(formatted));
    if (strcmp(formatted, "COM9") != 0) {
        printf("SELFTEST FAIL COM port format\n");
        return 1;
    }
    FormatComPortName(128, formatted, sizeof(formatted));
    if (strcmp(formatted, "COM128") != 0) {
        printf("SELFTEST FAIL high COM port format\n");
        return 1;
    }
    (void)snprintf(rolePorts[0], sizeof(rolePorts[0]), "COM6");
    (void)snprintf(rolePorts[1], sizeof(rolePorts[1]), "COM47");
    ChooseSerialRoles(rolePorts, 2, "COM6", "COM6", "",
                      detectedUart, sizeof(detectedUart),
                      detectedRs422, sizeof(detectedRs422));
    if ((strcmp(detectedUart, "COM47") != 0) ||
        (strcmp(detectedRs422, "COM6") != 0)) {
        printf("SELFTEST FAIL serial role autodetect\n");
        return 1;
    }
    ChooseSerialRoles(rolePorts, 2, "COM6", "COM6", "COM47",
                      detectedUart, sizeof(detectedUart),
                      detectedRs422, sizeof(detectedRs422));
    if ((strcmp(detectedUart, "COM47") != 0) ||
        (strcmp(detectedRs422, "COM6") != 0)) {
        printf("SELFTEST FAIL serial role autodetect probed\n");
        return 1;
    }
    if ((ReportProgressPercent(1U, 50U) != 2U) ||
        (ReportProgressPercent(49U, 50U) != 98U) ||
        (ReportProgressPercent(50U, 50U) != 100U)) {
        printf("SELFTEST FAIL report progress percent\n");
        return 1;
    }
    if ((ReportLogTargetForId("TC-01") != WM_APP_LOG_SPI1) ||
        (ReportLogTargetForId("TM-01") != WM_APP_LOG_SPI1) ||
        (ReportLogTargetForId("DT-01") != WM_APP_LOG_SPI2) ||
        (ReportLogTargetForId("TC-09") != WM_APP_LOG_SPI2)) {
        printf("SELFTEST FAIL report log routing\n");
        return 1;
    }
    if (strcmp(tc12Expected, "RC ERR reason=unsupported command=0x0C") != 0) {
        printf("SELFTEST FAIL TC-12 reserved-command expected log\n");
        return 1;
    }
    (void)memset(longAt, 'A', sizeof(longAt));
    longAt[0] = 'A';
    longAt[1] = 'T';
    longAt[2] = '+';
    longAt[sizeof(longAt) - 1U] = '\0';
    FormatAtCommandSummary(longAt, formatted, sizeof(formatted));
    if ((strlen(formatted) >= strlen(longAt)) || (strstr(formatted, "len=") == NULL)) {
        printf("SELFTEST FAIL long AT summary\n");
        return 1;
    }
    wideText = Utf8ToWideAlloc("\xE9\x81\xA5\xE6\x8E\xA7");
    if ((wideText == NULL) || (wcscmp(wideText, L"遥控") != 0)) {
        free(wideText);
        printf("SELFTEST FAIL UTF-8 GUI text conversion\n");
        return 1;
    }
    free(wideText);

    BuildDataTransferCommand(tx, 1U);
    if (memcmp(tx, expectedCmd09, sizeof(expectedCmd09)) != 0) {
        printf("SELFTEST FAIL CMD09 bytes\n");
        return 1;
    }
    if (BuildGuiCommand(0x02U, params, 1U, tx) != 0 || tx[3] != 0x12U || tx[9] != 0x14U) {
        printf("SELFTEST FAIL generic command\n");
        return 1;
    }
    if ((QueueSpi1Command(&queue, tx, SPI1_PAGE_LEN, 0U, 0U) != 0) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 1) ||
        (queuedLength != SPI1_PAGE_LEN) || (queuedIsManual != 0U) ||
        (queuedRequestCapture != 0U) || (memcmp(tx, queuedTx, TM_LEN) != 0) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 0)) {
        printf("SELFTEST FAIL CAN command queue\n");
        return 1;
    }
    (void)memset(queuedTx, 0xA5, sizeof(queuedTx));
    if ((TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 0) ||
        (queuedLength != SPI1_PAGE_LEN) || (queuedIsManual != 0U) ||
        (queuedRequestCapture != 0U) || (queuedTx[0] != 0U) ||
        (queuedTx[1] != 0U) || (queuedTx[2] != 0U)) {
        printf("SELFTEST FAIL CAN idle tx clear\n");
        return 1;
    }
    BuildDataTransferCommand(tx, 1U);
    (void)memset(&queue, 0, sizeof(queue));
    if ((CommandRepeatCount(0x09U) != 1U) ||
        (QueueSpi1Command(&queue, tx, SPI1_PAGE_LEN, 0U, 1U) != 0) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 1) ||
        (queuedLength != SPI1_PAGE_LEN) || (queuedIsManual != 0U) ||
        (queuedRequestCapture != 1U) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 0)) {
        printf("SELFTEST FAIL CMD09 repeat queue\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x05U, "473200000", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != SPI1_PAGE_LEN) || (requestCapture != 0U) ||
        (tx[3] != 0x80U) || (tx[4] != 0x75U) || (tx[5] != 0x34U) || (tx[6] != 0x1CU)) {
        printf("SELFTEST FAIL CMD05 decimal packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x03U, "08", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != SPI1_PAGE_LEN) || (requestCapture != 0U) ||
        (tx[3] != 0x08U)) {
        printf("SELFTEST FAIL leading-zero decimal packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x09U, "1", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != SPI1_PAGE_LEN) || (requestCapture != 1U) ||
        (memcmp(tx, expectedCmd09, sizeof(expectedCmd09)) != 0)) {
        printf("SELFTEST FAIL CMD09 on packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x09U, "0", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != SPI1_PAGE_LEN) || (requestCapture != 0U) ||
        (tx[3] != 0U) || (tx[9] != 0x09U)) {
        printf("SELFTEST FAIL CMD09 off packing\n");
        return 1;
    }
    if ((GetDataTransferCommandSwitch(tx, RC_LEN, &requestCapture) == 0) ||
        (requestCapture != 0U)) {
        printf("SELFTEST FAIL CMD09 off switch detection\n");
        return 1;
    }
    BuildDataTransferCommand(tx, 1U);
    if ((GetDataTransferCommandSwitch(tx, RC_LEN, &requestCapture) == 0) ||
        (requestCapture != 1U)) {
        printf("SELFTEST FAIL CMD09 on switch detection\n");
        return 1;
    }
    ClearSpi2MonitorState();
    InterlockedExchange(&g_app.spi2Run, 1);
    ApplySpi2CaptureStateForCommand(tx, RC_LEN, 1U);
    if ((InterlockedCompareExchange(&g_app.spi2ContinuousCapture, 0, 0) != 1) ||
        (InterlockedCompareExchange(&g_app.spi2CaptureRequest, 0, 0) != 1) ||
        (InterlockedCompareExchange(&g_app.spi1SuspendForSpi2, 0, 0) != 1) ||
        (Spi1TelemetryShouldSuspendForSpi2(0) == 0) ||
        (Spi1TelemetryShouldSuspendForSpi2(1) != 0)) {
        printf("SELFTEST FAIL CMD09 on continuous capture state\n");
        return 1;
    }
    BuildDataTransferCommand(tx, 0U);
    ApplySpi2CaptureStateForCommand(tx, RC_LEN, 0U);
    if ((InterlockedCompareExchange(&g_app.spi2ContinuousCapture, 0, 0) != 0) ||
        (InterlockedCompareExchange(&g_app.spi2CaptureRequest, 0, 0) != 0) ||
        (InterlockedCompareExchange(&g_app.spi1SuspendForSpi2, 0, 0) != 0)) {
        printf("SELFTEST FAIL CMD09 off continuous capture state\n");
        return 1;
    }
    ClearSpi2MonitorState();
    if (BuildGuiCommandFromText(0x09U, "2", tx, &txLength, &requestCapture,
                                 errorText, sizeof(errorText)) == 0) {
        printf("SELFTEST FAIL CMD09 invalid switch accepted\n");
        return 1;
    }
    if ((strstr(GetCommandHint(0x01U), "0..7") == NULL) ||
        (strstr(GetCommandHint(0x02U), "0..2") == NULL) ||
        (strstr(GetCommandHint(0x02U), "6/7/8") == NULL)) {
        printf("SELFTEST FAIL CMD01/CMD02 range hints\n");
        return 1;
    }
    if ((strlen(GetCommandHint(0x01U)) > CMD_HINT_MAX_VISIBLE_CHARS) ||
        (strlen(GetCommandHint(0x02U)) > CMD_HINT_MAX_VISIBLE_CHARS) ||
        (strlen(GetCommandHint(GUI_COMMAND_MANUAL_RAW)) > CMD_HINT_MAX_VISIBLE_CHARS)) {
        printf("SELFTEST FAIL command hint visible length\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x01U, "7", tx, &txLength, &requestCapture,
                                   errorText, sizeof(errorText)) != 0) ||
        (tx[3] != 7U)) {
        printf("SELFTEST FAIL CMD01 upper range GUI packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(0x01U, "8", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) == 0) ||
        (BuildGuiCommandFromText(0x02U, "3", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) == 0) ||
        (BuildGuiCommandFromText(0x0EU, "0 1 2", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) == 0) ||
        (BuildGuiCommandFromText(0x0EU, "9 1 2", tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) == 0)) {
        printf("SELFTEST FAIL normal command range accepted\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, "76 25 09",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != 3U) || (requestCapture != 0U) ||
        (tx[0] != 0x76U) || (tx[1] != 0x25U) || (tx[2] != 0x09U)) {
        printf("SELFTEST FAIL manual short raw frame packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, "AA",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != 1U) || (requestCapture != 0U) || (tx[0] != 0xAAU)) {
        printf("SELFTEST FAIL manual one-byte raw frame packing\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW,
                                  "76 25 09 01 00 00 00 00 00 0A",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != RC_LEN) || (requestCapture != 1U) ||
        (memcmp(tx, expectedCmd09, sizeof(expectedCmd09)) != 0)) {
        printf("SELFTEST FAIL manual 10-byte command packing\n");
        return 1;
    }
    (void)memset(&queue, 0, sizeof(queue));
    if ((QueueSpi1Command(&queue, tx, txLength, 1U, requestCapture) != 0) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 1) ||
        (queuedLength != RC_LEN) || (queuedIsManual != 1U) ||
        (queuedRequestCapture != 1U) ||
        (memcmp(queuedTx, expectedCmd09, RC_LEN) != 0)) {
        printf("SELFTEST FAIL manual CMD09 queue metadata\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW,
                                  "00 01 09 00 00 00 00 00 00 09",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != RC_LEN) || (requestCapture != 0U)) {
        printf("SELFTEST FAIL manual malformed CMD09 capture guard\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW,
                                  "76 25 09 00 00 00 00 00 00 00",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != RC_LEN) || (requestCapture != 0U)) {
        printf("SELFTEST FAIL manual bad-checksum CMD09 capture guard\n");
        return 1;
    }
    FormatCommandLogLabel(GUI_COMMAND_MANUAL_RAW, tx, formatted, sizeof(formatted));
    if (strcmp(formatted, "manual CAN frame") != 0) {
        printf("SELFTEST FAIL manual command log label\n");
        return 1;
    }
    FormatCommandLogLabel(0x09U, tx, formatted, sizeof(formatted));
    if (strcmp(formatted, "CMD_09") != 0) {
        printf("SELFTEST FAIL normal command log label\n");
        return 1;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW,
                                  "76 25 09 01 00 00 00 00 00 0A AA BB",
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != 12U) || (requestCapture != 0U) ||
        (tx[10] != 0xAAU) || (tx[11] != 0xBBU)) {
        printf("SELFTEST FAIL manual long raw frame packing\n");
        return 1;
    }
    (void)memset(&queue, 0, sizeof(queue));
    if ((QueueSpi1Command(&queue, tx, txLength, 1U, requestCapture) != 0) ||
        (TakeSpi1Command(&queue, queuedTx, &queuedLength,
                         &queuedIsManual, &queuedRequestCapture) != 1) ||
        (queuedLength != 12U) || (queuedIsManual != 1U) ||
        (queuedRequestCapture != 0U) || (memcmp(queuedTx, tx, 12U) != 0)) {
        printf("SELFTEST FAIL manual long raw frame queue metadata\n");
        return 1;
    }
    if (BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, "",
                                tx, &txLength, &requestCapture,
                                errorText, sizeof(errorText)) == 0) {
        printf("SELFTEST FAIL manual empty raw frame validation\n");
        return 1;
    }
    manualTextUsed = 0U;
    for (manualIndex = 0U; manualIndex < SPI1_PAGE_LEN; manualIndex++) {
        int written = snprintf(&manual128Text[manualTextUsed], sizeof(manual128Text) - manualTextUsed,
                               "%s%02lX", (manualIndex == 0U) ? "" : " ",
                               (unsigned long)(manualIndex & 0xFFU));
        if ((written < 0) || ((size_t)written >= (sizeof(manual128Text) - manualTextUsed))) {
            printf("SELFTEST FAIL manual 128-byte text build\n");
            return 1;
        }
        manualTextUsed += (size_t)written;
    }
    if ((BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, manual128Text,
                                  tx, &txLength, &requestCapture,
                                  errorText, sizeof(errorText)) != 0) ||
        (txLength != SPI1_PAGE_LEN) || (requestCapture != 0U) ||
        (tx[0] != 0x00U) || (tx[SPI1_PAGE_LEN - 1U] != 0x7FU)) {
        printf("SELFTEST FAIL manual 128-byte raw frame packing\n");
        return 1;
    }
    manualTextUsed = 0U;
    for (manualIndex = 0U; manualIndex <= SPI1_PAGE_LEN; manualIndex++) {
        int written = snprintf(&manual129Text[manualTextUsed], sizeof(manual129Text) - manualTextUsed,
                               "%s%02lX", (manualIndex == 0U) ? "" : " ",
                               (unsigned long)(manualIndex & 0xFFU));
        if ((written < 0) || ((size_t)written >= (sizeof(manual129Text) - manualTextUsed))) {
            printf("SELFTEST FAIL manual 129-byte text build\n");
            return 1;
        }
        manualTextUsed += (size_t)written;
    }
    if (BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, manual129Text,
                                tx, &txLength, &requestCapture,
                                errorText, sizeof(errorText)) == 0) {
        printf("SELFTEST FAIL manual 129-byte raw frame validation\n");
        return 1;
    }
    InterlockedExchange(&g_app.spi2Run, 1);
    InterlockedExchange(&g_app.spi2CaptureRequest, 1);
    InterlockedExchange(&g_app.spi1SuspendForSpi2, 1);
    ClearSpi2MonitorState();
    if ((InterlockedCompareExchange(&g_app.spi2Run, 0, 0) != 0) ||
        (InterlockedCompareExchange(&g_app.spi2CaptureRequest, 0, 0) != 0) ||
        (InterlockedCompareExchange(&g_app.spi1SuspendForSpi2, 0, 0) != 0)) {
        printf("SELFTEST FAIL RS422 monitor state clear\n");
        return 1;
    }
    if (strstr(GetCommandHint(0x05U), "decimal Hz") == NULL) {
        printf("SELFTEST FAIL command hint\n");
        return 1;
    }
    if ((strcmp(Spi1ToggleButtonText(0), "Start CAN RX") != 0) ||
        (strcmp(Spi1ToggleButtonText(1), "Stop CAN RX") != 0) ||
        (strcmp(Spi2ToggleButtonText(0), "Start RS422 RX") != 0) ||
        (strcmp(Spi2ToggleButtonText(1), "Stop RS422 RX") != 0)) {
        printf("SELFTEST FAIL CAN/RS422 toggle labels\n");
        return 1;
    }
    if ((CMD_PARAMS_WIDTH != 192) || (CMD_SEND_X != 970)) {
        printf("SELFTEST FAIL command params layout\n");
        return 1;
    }
    if ((LOG_HEADER_Y < (CMD_HINT_Y + CMD_HINT_H + 4)) ||
        (LOG_BUTTON_Y < (CMD_HINT_Y + CMD_HINT_H + 4)) ||
        (LOG_EDIT_TOP < (LOG_HEADER_Y + 24))) {
        printf("SELFTEST FAIL command hint/log vertical layout\n");
        return 1;
    }
    if (TrimStartForAppend(59000, 5000, LOG_MAX_CHARS) <= 0) {
        printf("SELFTEST FAIL log trim calculation\n");
        return 1;
    }
#ifndef LOG_EDIT_TEXT_LIMIT
    printf("SELFTEST FAIL log edit text limit missing\n");
    return 1;
#else
    if (LOG_EDIT_TEXT_LIMIT < LOG_MAX_CHARS) {
        printf("SELFTEST FAIL log edit text limit too small\n");
        return 1;
    }
#endif
    FormatDtTimestamp(0U, formatted, sizeof(formatted));
    if (strcmp(formatted, "2009-01-01 00:00:00") != 0) {
        printf("SELFTEST FAIL DT timestamp epoch\n");
        return 1;
    }
    FormatDtTimestamp(3661U, formatted, sizeof(formatted));
    if (strcmp(formatted, "2009-01-01 01:01:01") != 0) {
        printf("SELFTEST FAIL DT timestamp offset\n");
        return 1;
    }
    if ((Spi2ReadDelayMs(0U) != SPI2_IDLE_DELAY_MS) ||
        (Spi2ReadDelayMs(1U) != FIXED_SPI2_DELAY_MS)) {
        printf("SELFTEST FAIL RS422 read delay policy\n");
        return 1;
    }
#ifndef SPI2_CAPTURE_ARM_DELAY_MS
    printf("SELFTEST FAIL RS422 capture arm delay missing\n");
    return 1;
#else
    if (SPI2_CAPTURE_ARM_DELAY_MS < 50U) {
        printf("SELFTEST FAIL RS422 capture arm delay too small\n");
        return 1;
    }
#endif
#ifndef SPI2_KEEP_DEVICE_OPEN
    printf("SELFTEST FAIL RS422 persistent device handle missing\n");
    return 1;
#endif
#ifndef SPI2_CAPTURE_MAX_FRAMES
    printf("SELFTEST FAIL RS422 capture max frame guard missing\n");
    return 1;
#else
    if (SPI2_CAPTURE_MAX_FRAMES < 134000U) {
        printf("SELFTEST FAIL RS422 capture max frame guard too small\n");
        return 1;
    }
#endif
#ifndef SPI2_CAPTURE_IDLE_TIMEOUT_MS
    printf("SELFTEST FAIL RS422 capture idle timeout missing\n");
    return 1;
#else
    if ((Spi2CaptureShouldContinue(1U, 0U, 0) == 0) ||
        (Spi2CaptureShouldContinue(SPI2_CAPTURE_MAX_FRAMES, 0U, 1) != 0) ||
        (Spi2CaptureShouldContinue(1U, SPI2_CAPTURE_IDLE_TIMEOUT_MS, 0) != 0) ||
        (Spi2CaptureShouldContinue(1U, SPI2_CAPTURE_IDLE_TIMEOUT_MS, 1) == 0)) {
        printf("SELFTEST FAIL RS422 capture continuation policy\n");
        return 1;
    }
#endif
    spi2Offset = 0U;
    (void)memset(frame, 0, sizeof(frame));
    if ((Spi2CaptureAcceptByte(frame, &spi2Offset, 0xCFU) != 0) ||
        (spi2Offset != 2U) || (frame[0] != 0x1AU) || (frame[1] != 0xCFU) ||
        (Spi2CaptureAcceptByte(frame, &spi2Offset, 0xFCU) != 0) ||
        (spi2Offset != 3U) || (Spi2CaptureAcceptByte(frame, &spi2Offset, 0x1DU) != 0) ||
        (spi2Offset != 4U)) {
        printf("SELFTEST FAIL RS422 lost sync recovery\n");
        return 1;
    }
    BuildDailyLogPath(logPath, sizeof(logPath), "spi1", 2026, 8, 11);
    if (strcmp(logPath, "logs\\spi1_20260811.log") != 0) {
        printf("SELFTEST FAIL log path\n");
        return 1;
    }
    if ((FormatTimestampedLog(timestamped, sizeof(timestamped), "2026-08-11 12:34:56", "A\r\nB\r\n") != 0) ||
        (strstr(timestamped, "2026-08-11 12:34:56 A") == NULL) ||
        (strstr(timestamped, "\r\n2026-08-11 12:34:56 B") == NULL)) {
        printf("SELFTEST FAIL timestamped log\n");
        return 1;
    }
    (void)memset(&reportTable, 0, sizeof(reportTable));
    ReportTableAdd(&reportTable, "TC-X", "item", "PASS", "detail with | pipe");
    ReportTableAdd(&reportTable, "RF-X", "manual", "SKIP/人工测试", "manual only");
    if ((reportTable.count != 2U) || (reportTable.pass != 1U) ||
        (reportTable.skip != 1U) || (reportTable.failed != 0U)) {
        printf("SELFTEST FAIL report aggregation\n");
        return 1;
    }
    (void)memset(&reportTable, 0, sizeof(reportTable));
    (void)memset(&reportConfig, 0, sizeof(reportConfig));
    (void)snprintf(reportConfig.uartPort, sizeof(reportConfig.uartPort), "COM?");
    reportConfig.uartBaud = DEFAULT_UART_BAUD;
    reportConfig.spi1Index = -1;
    reportConfig.spi2Index = -1;
    ReportRunHardwareChecks(&reportTable, &reportConfig);
    ReportAddMissingV01Rows(&reportTable);
    if (reportTable.pass != 0U) {
        printf("SELFTEST FAIL report must not produce hardware PASS rows without CAN/RS422/UART\n");
        return 1;
    }
    for (reportIndex = 0U; reportIndex < reportTable.count; reportIndex++) {
        if ((strcmp(reportTable.rows[reportIndex].result, "INFO") == 0) ||
            (strstr(reportTable.rows[reportIndex].item, "Local") != NULL) ||
            (strstr(reportTable.rows[reportIndex].item, "GUI command packing") != NULL)) {
            printf("SELFTEST FAIL report contains local-only row: %s %s %s\n",
                   reportTable.rows[reportIndex].id,
                   reportTable.rows[reportIndex].item,
                   reportTable.rows[reportIndex].result);
            return 1;
        }
    }
    for (reportIndex = 0U; reportIndex < (sizeof(expectedReportIds) / sizeof(expectedReportIds[0])); reportIndex++) {
        if (ReportTableCountId(&reportTable, expectedReportIds[reportIndex]) != 1U) {
            printf("SELFTEST FAIL report ID coverage %s count=%lu\n",
                   expectedReportIds[reportIndex],
                   (unsigned long)ReportTableCountId(&reportTable, expectedReportIds[reportIndex]));
            return 1;
        }
    }
    if (reportTable.count != (sizeof(expectedReportIds) / sizeof(expectedReportIds[0]))) {
        printf("SELFTEST FAIL report row count expected=%lu got=%lu\n",
               (unsigned long)(sizeof(expectedReportIds) / sizeof(expectedReportIds[0])),
               (unsigned long)reportTable.count);
        return 1;
    }
    for (reportIndex = 0U; reportIndex < (sizeof(autoReportIds) / sizeof(autoReportIds[0])); reportIndex++) {
        foundRow = ReportTableFindRow(&reportTable, autoReportIds[reportIndex]);
        if ((foundRow == NULL) || (strcmp(foundRow->result, "SKIP/人工测试") == 0)) {
            printf("SELFTEST FAIL report row should be automated when resources exist: %s\n",
                   autoReportIds[reportIndex]);
            return 1;
        }
    }
    foundRow = ReportTableFindRow(&reportTable, "FL-07");
    if ((foundRow == NULL) || (strcmp(foundRow->result, "FAILED") != 0)) {
        printf("SELFTEST FAIL FL-07 missing board must fail\n");
        return 1;
    }
    foundRow = ReportTableFindRow(&reportTable, "FL-01");
    if ((foundRow == NULL) || (strcmp(foundRow->result, "SKIP/人工测试") == 0) ||
        (strstr(foundRow->detail, "未测试OTA和复位") == NULL)) {
        printf("SELFTEST FAIL FL-01 automation note\n");
        return 1;
    }
    (void)snprintf(reportConfig.startTime, sizeof(reportConfig.startTime), "2026-09-03 10:00:00");
    (void)snprintf(reportConfig.endTime, sizeof(reportConfig.endTime), "2026-09-03 10:05:00");
    if ((EnsureDirectory("reports") != 0) ||
        (ReportWriteMarkdown("reports\\selftest_report.md", &reportTable, &reportConfig) != 0)) {
        printf("SELFTEST FAIL report markdown write\n");
        return 1;
    }
    selfReport = fopen("reports\\selftest_report.md", "rb");
    if (selfReport == NULL) {
        printf("SELFTEST FAIL report markdown open\n");
        return 1;
    }
    (void)fseek(selfReport, 0, SEEK_END);
    selfReportSize = ftell(selfReport);
    (void)fseek(selfReport, 0, SEEK_SET);
    selfReportText = (char*)malloc((size_t)selfReportSize + 1U);
    if (selfReportText == NULL) {
        (void)fclose(selfReport);
        printf("SELFTEST FAIL report markdown allocation\n");
        return 1;
    }
    if (fread(selfReportText, 1U, (size_t)selfReportSize, selfReport) != (size_t)selfReportSize) {
        free(selfReportText);
        (void)fclose(selfReport);
        printf("SELFTEST FAIL report markdown read\n");
        return 1;
    }
    selfReportText[selfReportSize] = '\0';
    (void)fclose(selfReport);
    if ((strstr(selfReportText, "## 一、测试概况") == NULL) ||
        (strstr(selfReportText, "| 测试版本号 |") == NULL) ||
        (strstr(selfReportText, "| 测试工具版本号 |") == NULL) ||
        (strstr(selfReportText, "| 测试开始时间 | 2026-09-03 10:00:00 |") == NULL) ||
        (strstr(selfReportText, "| 测试结束时间 | 2026-09-03 10:05:00 |") == NULL) ||
        (strstr(selfReportText, "Miaoyue CAN/RS422 Payload Tool") == NULL) ||
        (strstr(selfReportText, "real CAN RS422 communication") == NULL) ||
        (strstr(selfReportText, "| 测试环境与真实环境差异 |") == NULL) ||
        (strstr(selfReportText, "### 3.1 遥控错误帧类型") == NULL) ||
        (strstr(selfReportText, "### 3.2 单条遥控指令测试") == NULL) ||
        (strstr(selfReportText, "### 3.7 完整流程和组合流程测试") == NULL)) {
        free(selfReportText);
        printf("SELFTEST FAIL report markdown metadata/sections\n");
        return 1;
    }
    if ((strstr(selfReportText, "## 四、整机OTA联调记录") != NULL) ||
        (strstr(selfReportText, "| OT-06 |") != NULL)) {
        free(selfReportText);
        printf("SELFTEST FAIL report markdown OTA section removed\n");
        return 1;
    }
    if (strstr(selfReportText, "| TC-07 |") < strstr(selfReportText, "| TC-06 |")) {
        free(selfReportText);
        printf("SELFTEST FAIL report markdown TC order\n");
        return 1;
    }
    if (strstr(selfReportText, "| TC-10 |") < strstr(selfReportText, "| TC-09 |")) {
        free(selfReportText);
        printf("SELFTEST FAIL report markdown TC gap order\n");
        return 1;
    }
    free(selfReportText);
    (void)memset(&reportRow, 0, sizeof(reportRow));
    (void)snprintf(reportRow.id, sizeof(reportRow.id), "TC-X");
    (void)snprintf(reportRow.item, sizeof(reportRow.item), "item");
    (void)snprintf(reportRow.result, sizeof(reportRow.result), "PASS");
    (void)snprintf(reportRow.detail, sizeof(reportRow.detail), "A|B\r\nC");
    if ((ReportFormatMarkdownRow(markdownRow, sizeof(markdownRow), &reportRow) != 0) ||
        (strstr(markdownRow, "A/B C") == NULL)) {
        printf("SELFTEST FAIL report markdown row\n");
        return 1;
    }
    if ((ParseHexBytes("12 34", parsed, sizeof(parsed), &parsedLen) != 0) ||
        (parsedLen != 2U) || (parsed[0] != 0x12U) || (parsed[1] != 0x34U)) {
        printf("SELFTEST FAIL hex byte parse\n");
        return 1;
    }
    BuildDtRecord(&records, 0x66B6A7F0UL, DT_FORMAT_BINARY, 0x01U, payload, sizeof(payload));
    BuildDtFrame(frame, 3U, records.data, (uint16_t)records.length);
    if (AppendFramePayload(&framed, frame, error, sizeof(error)) != 0) {
        printf("SELFTEST FAIL frame parse: %s\n", error);
        return 1;
    }
    if ((framed.length != records.length) || (memcmp(framed.data, records.data, records.length) != 0)) {
        printf("SELFTEST FAIL frame payload mismatch\n");
        return 1;
    }
    FormatRawDtFrameLog(rawLine, sizeof(rawLine), 3U, 9U, frame);
    if ((strstr(rawLine, "RAW frame=3 seq=9 len=896 hex=1A CF FC 1D") == NULL) ||
        (strstr(rawLine, "AA AA") == NULL) ||
        (strstr(rawLine, "truncated") != NULL)) {
        printf("SELFTEST FAIL raw RS422 frame log format\n");
        return 1;
    }
    for (payloadIndex = 0U; payloadIndex < sizeof(largePayload); payloadIndex++) {
        largePayload[payloadIndex] = (uint8_t)('A' + (payloadIndex % 26U));
    }
    BuildDtRecord(&splitRecords, 0x66B6A7F1UL, DT_FORMAT_BINARY, 0x7EU,
                  largePayload, sizeof(largePayload));
    if (splitRecords.length != (DT_RECORD_HEADER_LEN + sizeof(largePayload))) {
        printf("SELFTEST FAIL split record length\n");
        return 1;
    }
    BuildDtFrame(frame, 0U, splitRecords.data, DT_FRAME_DATA_LEN);
    if ((AppendFramePayload(&splitFramed, frame, error, sizeof(error)) != 0) ||
        (DecodeRecordStream(&splitStream, splitFramed.data, splitFramed.length, 0U, 1U) != 0) ||
        (splitStream.nextIndex != 0U) || (splitStream.pending.length != DT_FRAME_DATA_LEN)) {
        printf("SELFTEST FAIL split record first frame handling\n");
        return 1;
    }
    splitFramed.length = 0U;
    BuildDtFrame(frame, 1U, &splitRecords.data[DT_FRAME_DATA_LEN],
                 (uint16_t)(splitRecords.length - DT_FRAME_DATA_LEN));
    if ((AppendFramePayload(&splitFramed, frame, error, sizeof(error)) != 0) ||
        (DecodeRecordStream(&splitStream, splitFramed.data, splitFramed.length, 0U, 2U) != 0) ||
        (splitStream.nextIndex != 1U) || (splitStream.pending.length != 0U)) {
        printf("SELFTEST FAIL split record second frame handling\n");
        return 1;
    }
    if ((splitStream.lastRecordStartFrame != 1U) ||
        (splitStream.lastRecordEndFrame != 2U) ||
        (splitStream.lastRecordBytes != (DT_RECORD_HEADER_LEN + sizeof(largePayload)))) {
        printf("SELFTEST FAIL split record frame span\n");
        return 1;
    }
    splitStream.pending.length = DT_FRAME_DATA_LEN;
    splitStream.nextIndex = 42U;
    ResetRecordStream(&splitStream);
    if ((splitStream.pending.length != 0U) || (splitStream.nextIndex != 0U)) {
        printf("SELFTEST FAIL RS422 record stream reset\n");
        return 1;
    }
    one = DefaultAssignment(1);
    two = DefaultAssignment(2);
    if ((one.spi1Index != 0) || (one.spi2Index != 0) || (two.spi1Index != 0) || (two.spi2Index != 1)) {
        printf("SELFTEST FAIL default assignment\n");
        return 1;
    }
    if ((ParseScannedDeviceEntries("JTool-SPI (SN:SPI1A001) (ID:0)\nJTool-SPI (SN:SPI2B002) (ID:1)",
                                   2, entries, 4) != 2) ||
        (entries[0].type != DEVICE_ENTRY_SN) || (strcmp(entries[0].sn, "SPI1A001") != 0) ||
        (strstr(entries[0].label, "SN1") == NULL) ||
        (entries[1].type != DEVICE_ENTRY_SN) || (strcmp(entries[1].sn, "SPI2B002") != 0) ||
        (strstr(entries[1].label, "SN2") == NULL)) {
        printf("SELFTEST FAIL scan SN parse\n");
        return 1;
    }
    if (EffectiveDeviceListCount(1) < 2) {
        printf("SELFTEST FAIL fallback device list count\n");
        return 1;
    }
    largeLayout = ComputeMainLayout(1600, 900);
    if ((largeLayout.spi1W <= 520) || (largeLayout.spi2W <= 520) ||
        ((largeLayout.spi1H + largeLayout.spi1Y) < 850) ||
        ((largeLayout.spi2H + largeLayout.spi2Y) < 850)) {
        printf("SELFTEST FAIL resize layout\n");
        return 1;
    }
    (void)memset(tm, 0, sizeof(tm));
    tm[0] = 0x90U;
    tm[1] = 0xEBU;
    tm[20] = 3U;
    tm[21] = 2U;
    tm[199] = Checksum8(tm, 2U, 198U);
    if (ValidateTelemetry(tm) != 0) {
        printf("SELFTEST FAIL telemetry checksum\n");
        return 1;
    }
    FormatTelemetry(tm, formatted, sizeof(formatted));
    if (strstr(formatted, "mode=3") == NULL || strstr(formatted, "rate=2") == NULL) {
        printf("SELFTEST FAIL telemetry format\n");
        return 1;
    }
    free(records.data);
    free(framed.data);
    free(splitRecords.data);
    free(splitFramed.data);
    free(splitStream.pending.data);
    free(splitStream.pendingFrames.data);
    printf("SELFTEST PASS\n");
    return 0;
}

static int RunCanSmoke(void)
{
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame frames[2];
    MiaoyueGuiCanFrame rx;
    CanTelemetryAssembler assembler;
    uint8_t tm[TM_LEN];
    uint32_t tmLength = 0U;
    uint32_t frameCount = 0U;
    uint32_t index;
    uint32_t tries;
    char error[160];
    char formatted[1024];
    int apiStatus;

    apiStatus = LoadJtoolCanApi();
    if (apiStatus != 0) {
        printf("CAN_SMOKE_API_LOAD_FAIL path=%s error=%lu\n",
               g_jtoolLoadPath,
               (unsigned long)g_jtoolLoadError);
        return 1;
    }

    (void)error;
    (void)memset(frames, 0, sizeof(frames));
    frames[0].id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                        MIAOYUE_GUI_CAN_BUS_A, 0U);
    frames[0].dlc = 2U;
    frames[0].data[0] = 0x22U;
    frames[0].data[1] = 0x01U;
    frameCount = 1U;
    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("CAN_SMOKE_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("CAN_SMOKE_NOT_CONFIGURED\n");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    CanTelemetryAssemblerReset(&assembler);
    for (index = 0U; index < frameCount; index++) {
        if (MiaoyueGuiCanAdapterSend(&adapter, &frames[index]) != 0) {
            printf("CAN_SMOKE_SEND_FAIL index=%lu id=0x%03X\n",
                   (unsigned long)index,
                   frames[index].id);
            MiaoyueGuiCanAdapterClose(&adapter);
            return 1;
        }
        Sleep(20U);
    }
    for (tries = 0U; tries < 150U; tries++) {
        if (MiaoyueGuiCanAdapterReceive(&adapter, &rx) == 0) {
            int tmStatus = CanTelemetryAssemblerAccept(&assembler, &rx, tm, sizeof(tm), &tmLength);
            if ((tmStatus == 1) && (tmLength == TM_LEN) && (ValidateTelemetry(tm) == 0)) {
                FormatTelemetry(tm, formatted, sizeof(formatted));
                printf("CAN_SMOKE_TM_PASS last_id=0x%03X mode=%u rate=%u freq=%lu\n",
                       rx.id,
                       tm[20],
                       tm[21],
                       (unsigned long)ReadLe32(&tm[24]));
                printf("%s\n", formatted);
                MiaoyueGuiCanAdapterClose(&adapter);
                return 0;
            }
        }
        Sleep(20U);
    }
    printf("CAN_SMOKE_RX_TIMEOUT\n");
    MiaoyueGuiCanAdapterClose(&adapter);
    return 1;
}

static int RunCanV04Smoke(uint8_t bus)
{
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame frame = {0};
    CanTelemetryAssembler assembler;
    uint8_t telemetry[TM_LEN];
    uint32_t telemetryLength = 0U;
    uint32_t frameCount;
    uint32_t started;
    int result = 1;
    const char* stage = "open";

    if ((MiaoyueGuiCanAdapterOpen(&adapter) != 0) ||
        (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        puts("CAN_V04_FAIL stage=open");
        return 1;
    }
    started = TickMs();
    stage = "unsolicited telemetry";
    while ((TickMs() - started) < 1200U) {
        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) == 0) {
            if ((frame.id & 0x7FCU) ==
                MiaoyueGuiCanBuildId(0U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U)) {
                goto done;
            }
        } else {
            Sleep(5U);
        }
    }

    stage = "remote confirmation";
    (void)memset(&frame, 0, sizeof(frame));
    frame.id = MiaoyueGuiCanBuildId(1U, 0U, MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U);
    frame.dlc = 8U;
    (void)memset(frame.data, 0xAA, sizeof(frame.data));
    frame.data[0] = 0x76U;
    frame.data[1] = 0x10U;
    if (MiaoyueGuiCanAdapterSend(&adapter, &frame) != 0) {
        goto done;
    }
    started = TickMs();
    while ((TickMs() - started) < 2000U) {
        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) == 0) {
            if ((frame.id == MiaoyueGuiCanBuildId(0U, 0U,
                    MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U)) &&
                (frame.dlc == 8U) && (frame.data[0] == 0x76U) &&
                (frame.data[1] == 0x0FU) && (frame.data[2] == 0x10U) &&
                (frame.data[3] == 0xAAU) && (frame.data[7] == 0xAAU)) {
                break;
            }
        } else {
            Sleep(1U);
        }
    }
    if ((TickMs() - started) >= 2000U) {
        goto done;
    }
    printf("CAN_V04_ACK_PASS bus=%c command=0x10\n", bus == 0U ? 'A' : 'B');

    stage = (bus == 0U) ? "telemetry A" : "telemetry B";
    (void)memset(&frame, 0, sizeof(frame));
    frame.id = MiaoyueGuiCanBuildId(1U, 3U,
                                    MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U);
    frame.dlc = 2U;
    frame.data[0] = 0x22U;
    frame.data[1] = 0x01U;
    CanTelemetryAssemblerReset(&assembler);
    frameCount = 0U;
    if (MiaoyueGuiCanAdapterSend(&adapter, &frame) != 0) {
        goto done;
    }
    started = TickMs();
    while ((TickMs() - started) < 3000U) {
        int status;
        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) != 0) {
            Sleep(1U);
            continue;
        }
        if ((frame.id & 0x7FCU) != MiaoyueGuiCanBuildId(
                0U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U)) {
            continue;
        }
        if ((frameCount == 0U) && ((frame.id & 3U) == 1U) &&
            ((frame.dlc != 8U) || (frame.data[0] != 0xC8U) ||
             (frame.data[1] != 0U))) {
            goto done;
        }
        frameCount++;
        status = CanTelemetryAssemblerAccept(&assembler, &frame,
                                             telemetry, sizeof(telemetry),
                                             &telemetryLength);
        if (status < 0) {
            goto done;
        }
        if (status == 1) {
            uint32_t pollCount = (uint32_t)telemetry[143] |
                ((uint32_t)telemetry[144] << 8U) |
                ((uint32_t)telemetry[145] << 16U);
            if ((frameCount != 26U) || (frame.dlc != 3U) ||
                (telemetryLength != TM_LEN) ||
                (ValidateTelemetry(telemetry) != 0)) {
                goto done;
            }
            printf("CAN_V04_TM_PASS bus=%c frames=%lu bytes=%lu polls=%lu\n",
                   (bus == 0U) ? 'A' : 'B', (unsigned long)frameCount,
                   (unsigned long)telemetryLength, (unsigned long)pollCount);
            break;
        }
    }
    if ((TickMs() - started) >= 3000U) {
        goto done;
    }
    stage = "bus recovery";
    (void)memset(&frame, 0, sizeof(frame));
    frame.id = MiaoyueGuiCanBuildId(1U, 2U, MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U);
    frame.dlc = 1U;
    frame.data[0] = 0x55U;
    if (MiaoyueGuiCanAdapterSend(&adapter, &frame) != 0) {
        goto done;
    }
    started = TickMs();
    while ((TickMs() - started) < 2000U) {
        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) == 0) {
            if ((frame.id == MiaoyueGuiCanBuildId(0U, 2U,
                     MIAOYUE_GUI_CAN_NODE_ADDRESS, bus, 0U)) &&
                (frame.dlc == 1U) && (frame.data[0] == 0x66U)) {
                result = 0;
                break;
            }
        } else {
            Sleep(1U);
        }
    }
done:
    MiaoyueGuiCanAdapterClose(&adapter);
    if (result != 0) {
        printf("CAN_V04_FAIL stage=%s\n", stage);
    } else {
        puts("CAN_V04_PASS recovery=0x66");
    }
    return result;
}

static int RunRs422Upload(int argc, char** argv)
{
    MiaoyueGuiUpgradeMeta meta;
    MiaoyueGuiUpgradeSink sink = {0};
    uint8_t* image = NULL;
    uint32_t length = 0U;
    uint32_t baud;
    uint32_t crc;
    char error[256];
    int result = 1;

    if ((argc != 5) || (ParseU32Token(argv[3], &baud) != 0) ||
        (MiaoyueGuiLoadUpgradeMeta(argv[4], &meta, error, sizeof(error)) != 0) ||
        (MiaoyueGuiLoadFile(argv[4], &image, &length, error, sizeof(error)) != 0)) {
        printf("RS422_UPLOAD_FAIL input=%s\n", (argc == 5) ? error : "usage: rs422-upload COM41 921600 app.bin");
        return 1;
    }
    if ((length != meta.imageSize) ||
        !(((meta.entryAddress >= 0x00020020U) &&
           (meta.entryAddress < 0x00100000U)) ||
          ((meta.entryAddress >= 0x00100020U) &&
           (meta.entryAddress < 0x001E0000U)))) {
        printf("RS422_UPLOAD_FAIL size=%lu meta=%lu\n",
               (unsigned long)length, (unsigned long)meta.imageSize);
        goto done;
    }
    crc = MiaoyueGuiCrc32(image, length);
    if (MiaoyueGuiVerifyUpgradeFrameStream(image, length, crc,
                                           meta.entryAddress,
                                           meta.appVersion) != 0) {
        puts("RS422_UPLOAD_FAIL frame verification");
        goto done;
    }
    if (strcmp(argv[1], "rs422-upload-verify") == 0) {
        printf("RS422_UPLOAD_VERIFY_PASS frames=%lu bytes=%lu crc=0x%08lX entry=0x%08lX\n",
               (unsigned long)MiaoyueGuiEstimateUploadFrameCount(length),
               (unsigned long)length, (unsigned long)crc,
               (unsigned long)meta.entryAddress);
        result = 0;
        goto done;
    }
    sink.serial = SerialOpen(argv[2], baud);
    if (sink.serial == INVALID_HANDLE_VALUE) {
        puts("RS422_UPLOAD_FAIL open");
        goto done;
    }
    sink.frameTotal = MiaoyueGuiEstimateUploadFrameCount(length);
    if (MiaoyueGuiStreamUpgradeFrames(image, length,
                                      crc,
                                      meta.entryAddress, meta.appVersion,
                                      MiaoyueGuiSerialFrameSink, &sink) == 0) {
        printf("RS422_UPLOAD_PASS frames=%lu bytes=%lu version=0x%08lX\n",
               (unsigned long)sink.frameCount, (unsigned long)length,
               (unsigned long)meta.appVersion);
        result = 0;
    } else {
        puts("RS422_UPLOAD_FAIL send");
    }
    CloseHandle(sink.serial);
done:
    free(image);
    return result;
}

static int ValidateLive8710Telemetry(const uint8_t* telemetry,
                                     uint32_t expectedFrequencyHz,
                                     char* error,
                                     size_t errorSize)
{
    int16_t basebandTemp = ReadS16Le(&telemetry[135]);
    int16_t rfTemp = ReadS16Le(&telemetry[137]);
    uint16_t rf3v3Mv = ReadLe16(&telemetry[139]);
    uint16_t rf1v2Mv = ReadLe16(&telemetry[141]);

    if ((telemetry[20] != 0xFFU) || (telemetry[21] != 0U) ||
        (telemetry[22] != 1U) || (telemetry[23] != 46U) ||
        (ReadLe32(&telemetry[24]) != expectedFrequencyHz) ||
        (telemetry[28] != 0xFFU) ||
        (telemetry[29] != 1U) || (telemetry[30] != 0U) ||
        (telemetry[31] != 1U)) {
        (void)snprintf(error, errorSize,
                       "live fixed fields mismatch mode=%u rate=%u slot=%u power=%u freq=%lu mask=%u ver=%u.%u.%u",
                       telemetry[20], telemetry[21], telemetry[22], telemetry[23],
                       (unsigned long)ReadLe32(&telemetry[24]), telemetry[28],
                       telemetry[29], telemetry[30], telemetry[31]);
        return -1;
    }
    if (ReadLe32(&telemetry[32]) == 0U) {
        (void)snprintf(error, errorSize, "uptime is zero");
        return -1;
    }
    if ((basebandTemp < -55) || (basebandTemp > 125) ||
        (rfTemp < -55) || (rfTemp > 125) ||
        (rf3v3Mv > 5000U) || (rf1v2Mv > 5000U)) {
        (void)snprintf(error, errorSize,
                       "ADC telemetry out of range baseband=%d rf=%d rf3v3=%u rf1v2=%u",
                       (int)basebandTemp, (int)rfTemp, rf3v3Mv, rf1v2Mv);
        return -1;
    }
    return 0;
}

static int TelemetryStableFieldsMatch(const uint8_t* expected, const uint8_t* actual,
                                      uint32_t* mismatchOffset)
{
    uint32_t index;

    for (index = 0U; index < TM_LEN; index++) {
        if (((index >= 32U) && (index <= 35U)) ||
            ((index >= 135U) && (index <= 199U))) {
            continue;
        }
        if (expected[index] != actual[index]) {
            if (mismatchOffset != NULL) {
                *mismatchOffset = index;
            }
            return 0;
        }
    }
    return 1;
}

static int RunTmSmoke(uint32_t expectedFrequencyHz)
{
    const uint32_t requiredRounds = 10U;
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame frame;
    CanTelemetryAssembler assembler;
    uint8_t telemetry[TM_LEN];
    uint8_t firstTelemetry[TM_LEN];
    uint32_t telemetryLength = 0U;
    uint32_t rounds = 0U;
    uint32_t previousUptime = 0U;
    uint32_t start;
    uint8_t pollPending = 0U;
    int apiStatus;

    apiStatus = LoadJtoolCanApi();
    if (apiStatus != 0) {
        printf("TM_SMOKE_API_LOAD_FAIL path=%s error=%lu\n",
               g_jtoolLoadPath, (unsigned long)g_jtoolLoadError);
        return 1;
    }
    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("TM_SMOKE_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("TM_SMOKE_NOT_CONFIGURED\n");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }

    CanTelemetryAssemblerReset(&assembler);
    start = TickMs();
    while ((rounds < requiredRounds) && ((TickMs() - start) < 30000U)) {
        if (pollPending == 0U) {
            MiaoyueGuiCanFrame poll = {0};
            poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                           MIAOYUE_GUI_CAN_BUS_A, 0U);
            poll.dlc = 2U;
            poll.data[0] = 0x22U;
            poll.data[1] = 0x01U;
            if (MiaoyueGuiCanAdapterSend(&adapter, &poll) != 0) {
                MiaoyueGuiCanAdapterClose(&adapter);
                return 1;
            }
            pollPending = 1U;
        }
        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) == 0) {
            int status = CanTelemetryAssemblerAccept(&assembler, &frame,
                                                      telemetry, sizeof(telemetry),
                                                      &telemetryLength);
            if (status < 0) {
                printf("TM_SMOKE_FRAME_FAIL round=%lu id=0x%03X dlc=%u\n",
                       (unsigned long)(rounds + 1U), frame.id, frame.dlc);
                MiaoyueGuiCanAdapterClose(&adapter);
                return 1;
            }
            if (status == 1) {
                char error[256];
                uint32_t uptime;

                if ((telemetryLength != TM_LEN) || (ValidateTelemetry(telemetry) != 0)) {
                    printf("TM_SMOKE_VALIDATE_FAIL round=%lu length=%lu\n",
                           (unsigned long)(rounds + 1U), (unsigned long)telemetryLength);
                    MiaoyueGuiCanAdapterClose(&adapter);
                    return 1;
                }
                if (ValidateLive8710Telemetry(telemetry, expectedFrequencyHz,
                                              error, sizeof(error)) != 0) {
                    printf("TM_SMOKE_TM04_FAIL round=%lu %s\n",
                           (unsigned long)(rounds + 1U), error);
                    MiaoyueGuiCanAdapterClose(&adapter);
                    return 1;
                }
                uptime = ReadLe32(&telemetry[32]);
                if ((rounds != 0U) && (uptime <= previousUptime)) {
                    printf("TM_SMOKE_UPTIME_FAIL round=%lu previous=%lu actual=%lu\n",
                           (unsigned long)(rounds + 1U),
                           (unsigned long)previousUptime, (unsigned long)uptime);
                    MiaoyueGuiCanAdapterClose(&adapter);
                    return 1;
                }
                if (rounds == 0U) {
                    (void)memcpy(firstTelemetry, telemetry, sizeof(firstTelemetry));
                } else {
                    uint32_t mismatchOffset = 0U;
                    if (TelemetryStableFieldsMatch(firstTelemetry, telemetry,
                                                   &mismatchOffset) == 0) {
                        printf("TM_SMOKE_STABILITY_FAIL round=%lu offset=%lu expected=0x%02X actual=0x%02X\n",
                               (unsigned long)(rounds + 1U),
                               (unsigned long)mismatchOffset,
                               firstTelemetry[mismatchOffset], telemetry[mismatchOffset]);
                        MiaoyueGuiCanAdapterClose(&adapter);
                        return 1;
                    }
                }
                previousUptime = uptime;
                rounds++;
                printf("TM_SMOKE_ROUND_PASS round=%lu uptime=%lu checksum=OK\n",
                       (unsigned long)rounds, (unsigned long)uptime);
                pollPending = 0U;
                Sleep(1100U);
            }
        } else {
            Sleep(20U);
        }
    }
    MiaoyueGuiCanAdapterClose(&adapter);
    if (rounds != requiredRounds) {
        printf("TM_SMOKE_TIMEOUT completed=%lu required=%lu\n",
               (unsigned long)rounds, (unsigned long)requiredRounds);
        return 1;
    }
    printf("TM_SMOKE_PASS TM04=LIVE_FIXED_VERSION_UPTIME_ADC TM05_ROUNDS=%lu FAILED=0\n",
            (unsigned long)requiredRounds);
    return 0;
}

static int RunTmInterleaveSmoke(void)
{
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame commandFrames[2];
    MiaoyueGuiCanFrame frame;
    CanTelemetryAssembler assembler;
    uint8_t telemetry[TM_LEN];
    uint32_t telemetryLength = 0U;
    uint32_t commandFrameCount = 0U;
    uint32_t windowFrameCount = 0U;
    uint32_t interleavedUptime = 0U;
    uint32_t retrySnapshots = 0U;
    uint32_t start;
    int commandSent = 0;
    int commandAcked = 0;
    int interleavedSnapshotComplete = 0;
    char error[160];

    if (LoadJtoolCanApi() != 0) {
        printf("TM_INTERLEAVE_API_LOAD_FAIL path=%s error=%lu\n",
               g_jtoolLoadPath, (unsigned long)g_jtoolLoadError);
        return 1;
    }
    if ((MiaoyueGuiBuildCanCommandFrame(0x0BU,
                                        "0xC020",
                                        MIAOYUE_GUI_CAN_BUS_A,
                                        commandFrames,
                                        &commandFrameCount,
                                        error,
                                        sizeof(error)) != 0) ||
        (commandFrameCount != 1U)) {
        printf("TM_INTERLEAVE_BUILD_FAIL %s\n", error);
        return 1;
    }
    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("TM_INTERLEAVE_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("TM_INTERLEAVE_NOT_CONFIGURED\n");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }

    CanTelemetryAssemblerReset(&assembler);
    {
        MiaoyueGuiCanFrame poll = {0};
        poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                       MIAOYUE_GUI_CAN_BUS_A, 0U);
        poll.dlc = 2U;
        poll.data[0] = 0x22U;
        poll.data[1] = 0x01U;
        if (MiaoyueGuiCanAdapterSend(&adapter, &poll) != 0) {
            MiaoyueGuiCanAdapterClose(&adapter);
            return 1;
        }
    }
    start = TickMs();
    while ((TickMs() - start) < 15000U) {
        uint8_t frameInfo;
        int tmStatus;

        if (MiaoyueGuiCanAdapterReceive(&adapter, &frame) != 0) {
            Sleep(1U);
            continue;
        }
        if ((frame.id == MiaoyueGuiCanBuildId(0U, 0U,
                MIAOYUE_GUI_CAN_NODE_ADDRESS, MIAOYUE_GUI_CAN_BUS_A, 0U)) &&
            (frame.dlc == 8U) && (frame.data[0] == 0x76U) &&
            (frame.data[1] == 0x0FU) && (frame.data[2] == 0x0BU)) {
            commandAcked = 1;
            puts("TM_INTERLEAVE_COMMAND_ACK cmd=0x0B");
            continue;
        }
        frameInfo = CanFrameInfo(frame.id);
        if ((frameInfo < 1U) || (frameInfo > 3U)) {
            continue;
        }
        if ((frameInfo != 1U) && (assembler.frameCount == 0U)) {
            continue;
        }
        if (frameInfo == 1U) {
            windowFrameCount = 0U;
        }
        tmStatus = CanTelemetryAssemblerAccept(&assembler, &frame,
                                                telemetry, sizeof(telemetry),
                                                &telemetryLength);
        windowFrameCount++;
        if ((commandSent == 0) && (assembler.frameCount == 1U)) {
            if (MiaoyueGuiCanAdapterSend(&adapter, &commandFrames[0]) != 0) {
                printf("TM_INTERLEAVE_SEND_FAIL id=0x%03X\n", commandFrames[0].id);
                MiaoyueGuiCanAdapterClose(&adapter);
                return 1;
            }
            commandSent = 1;
            printf("TM_INTERLEAVE_COMMAND_SENT cmd=0x0B after_frame=1 addr=0xC020\n");
        }
        if (tmStatus < 0) {
            printf("TM_INTERLEAVE_FRAME_FAIL id=0x%03X dlc=%u count=%lu\n",
                   frame.id, frame.dlc, (unsigned long)windowFrameCount);
            MiaoyueGuiCanAdapterClose(&adapter);
            return 1;
        }
        if (tmStatus != 1) {
            continue;
        }
        if ((telemetryLength != TM_LEN) || (windowFrameCount != 26U) ||
            (ValidateTelemetry(telemetry) != 0)) {
            printf("TM_INTERLEAVE_SNAPSHOT_FAIL length=%lu frames=%lu\n",
                   (unsigned long)telemetryLength, (unsigned long)windowFrameCount);
            MiaoyueGuiCanAdapterClose(&adapter);
            return 1;
        }
        if (interleavedSnapshotComplete == 0) {
            interleavedSnapshotComplete = 1;
            interleavedUptime = ReadLe32(&telemetry[32]);
            printf("TM_INTERLEAVE_SNAPSHOT_PASS frames=26 uptime=%lu checksum=OK\n",
                   (unsigned long)interleavedUptime);
            {
                MiaoyueGuiCanFrame poll = {0};
                poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                               MIAOYUE_GUI_CAN_BUS_A, 0U);
                poll.dlc = 2U;
                poll.data[0] = 0x22U;
                poll.data[1] = 0x01U;
                if (MiaoyueGuiCanAdapterSend(&adapter, &poll) != 0) {
                    MiaoyueGuiCanAdapterClose(&adapter);
                    return 1;
                }
            }
            continue;
        }
        if ((commandAcked != 0) && (ReadLe16(&telemetry[63]) == 0U) &&
            (ReadLe16(&telemetry[65]) == 0xC020U)) {
            printf("TM_INTERLEAVE_PASS first_frames=26 next_frames=26 retries=%lu first_uptime=%lu next_uptime=%lu reg_addr=0x%04X reg_value=0x%08lX\n",
                   (unsigned long)retrySnapshots,
                   (unsigned long)interleavedUptime,
                   (unsigned long)ReadLe32(&telemetry[32]),
                   ReadLe16(&telemetry[65]),
                   (unsigned long)ReadLe32(&telemetry[67]));
            MiaoyueGuiCanAdapterClose(&adapter);
            return 0;
        }
        retrySnapshots++;
        if ((retrySnapshots % 10U) == 1U) {
            printf("TM_INTERLEAVE_RETRY snapshot=%lu reg_addr=0x%04X ack=%d\n",
                   (unsigned long)retrySnapshots, ReadLe16(&telemetry[65]),
                   commandAcked);
        }
        Sleep(100U);
        {
            MiaoyueGuiCanFrame poll = {0};
            poll.id = MiaoyueGuiCanBuildId(1U, 3U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                           MIAOYUE_GUI_CAN_BUS_A, 0U);
            poll.dlc = 2U;
            poll.data[0] = 0x22U;
            poll.data[1] = 0x01U;
            if (MiaoyueGuiCanAdapterSend(&adapter, &poll) != 0) {
                MiaoyueGuiCanAdapterClose(&adapter);
                return 1;
            }
        }
    }

    printf("TM_INTERLEAVE_TIMEOUT command_sent=%d command_acked=%d snapshot_complete=%d retries=%lu last_addr=0x%04X\n",
           commandSent, commandAcked, interleavedSnapshotComplete,
           (unsigned long)retrySnapshots,
           (telemetryLength == TM_LEN) ? ReadLe16(&telemetry[65]) : 0U);
    MiaoyueGuiCanAdapterClose(&adapter);
    return 1;
}

static HANDLE g_rcSmokeSerial = INVALID_HANDLE_VALUE;

static int RcSmokeWaitCommand(uint8_t command, char* detail, size_t detailSize)
{
    char expected[32];
    char chunk[2048];
    char seen[2048] = {0};
    size_t used = 0U;
    uint32_t start = TickMs();

    (void)snprintf(expected, sizeof(expected), "RC OK CMD_%02X", command);
    while ((TickMs() - start) < 15000U) {
        int got = SerialReadAvailable(g_rcSmokeSerial, chunk, sizeof(chunk), 120U);
        if (got < 0) {
            (void)snprintf(detail, detailSize, "UART read failed waiting for %s", expected);
            return -1;
        }
        if (got > 0) {
            size_t copy = (size_t)got;
            if (copy > sizeof(seen) - used - 1U) {
                used = 0U;
            }
            if (copy > sizeof(seen) - used - 1U) {
                copy = sizeof(seen) - used - 1U;
            }
            (void)memcpy(&seen[used], chunk, copy);
            used += copy;
            seen[used] = '\0';
            if ((strstr(chunk, expected) != NULL) || (strstr(seen, expected) != NULL)) {
                return 0;
            }
            if ((strstr(chunk, "RC ERR") != NULL) ||
                (strstr(seen, "RC ERR") != NULL)) {
                (void)snprintf(detail, detailSize,
                               "CAN command 0x%02X rejected: %.120s", command, chunk);
                return -1;
            }
        }
    }
    (void)snprintf(detail, detailSize, "Timed out waiting for %s", expected);
    return -1;
}

static int RcSmokeApplyAndRead(MiaoyueGuiCanAdapter* adapter,
                               uint8_t command, const char* paramsText,
                               uint8_t* telemetry, char* detail,
                               size_t detailSize)
{
    if (g_rcSmokeSerial == INVALID_HANDLE_VALUE) {
        (void)snprintf(detail, detailSize, "COM console is unavailable");
        return -1;
    }
    ReportDrainCanTelemetryQueue(adapter);
    SerialDrain(g_rcSmokeSerial);
    if (ReportSendSpi1WithHandle(adapter, command, paramsText,
                                 detail, detailSize) != 0 ||
        RcSmokeWaitCommand(command, detail, detailSize) != 0) {
        return -1;
    }
    SerialDrain(g_rcSmokeSerial);
    if (ReportSendSpi1WithHandle(adapter, 0x01U, "1",
                                 detail, detailSize) != 0 ||
        RcSmokeWaitCommand(0x01U, detail, detailSize) != 0) {
        return -1;
    }
    return ReportReadTelemetryWithHandle(adapter, telemetry, detail, detailSize);
}

static int RcSmokeVerifyU8(MiaoyueGuiCanAdapter* adapter,
                           const char* testId,
                           uint8_t command,
                           const char* paramsText,
                           uint32_t telemetryOffset,
                           uint8_t expectedValue)
{
    uint8_t telemetry[TM_LEN] = {0};
    char detail[256];

    if ((RcSmokeApplyAndRead(adapter, command, paramsText, telemetry,
                             detail, sizeof(detail)) != 0) ||
        (telemetry[telemetryOffset] != expectedValue)) {
        printf("RC_SMOKE_STEP_FAIL test=%s cmd=0x%02X param=%s offset=%lu expected=0x%02X actual=0x%02X detail=%s\n",
               testId, command, paramsText, (unsigned long)telemetryOffset,
               expectedValue, telemetry[telemetryOffset], detail);
        return -1;
    }
    printf("RC_SMOKE_STEP_PASS test=%s cmd=0x%02X param=%s offset=%lu actual=0x%02X\n",
           testId, command, paramsText, (unsigned long)telemetryOffset,
           expectedValue);
    return 0;
}

static int RcSmokeVerifyU32(MiaoyueGuiCanAdapter* adapter,
                            const char* testId,
                            uint8_t command,
                            const char* paramsText,
                            uint32_t telemetryOffset,
                            uint32_t expectedValue)
{
    uint8_t telemetry[TM_LEN] = {0};
    char detail[256];

    if ((RcSmokeApplyAndRead(adapter, command, paramsText, telemetry,
                             detail, sizeof(detail)) != 0) ||
        (ReadLe32(&telemetry[telemetryOffset]) != expectedValue)) {
        printf("RC_SMOKE_STEP_FAIL test=%s cmd=0x%02X param=%s offset=%lu expected=%lu actual=%lu detail=%s\n",
               testId, command, paramsText, (unsigned long)telemetryOffset,
               (unsigned long)expectedValue,
               (unsigned long)ReadLe32(&telemetry[telemetryOffset]), detail);
        return -1;
    }
    printf("RC_SMOKE_STEP_PASS test=%s cmd=0x%02X param=%s offset=%lu actual=%lu\n",
           testId, command, paramsText, (unsigned long)telemetryOffset,
           (unsigned long)expectedValue);
    return 0;
}

static int RcSmokeVerifyRejectedU8(MiaoyueGuiCanAdapter* adapter,
                                   const char* testId,
                                   uint8_t command,
                                   uint8_t rejectedValue,
                                   uint32_t telemetryOffset,
                                   uint8_t retainedValue)
{
    uint8_t data[8] = {0x76U, 0U, 0U, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU};
    uint8_t tm[TM_LEN];
    char detail[256];

    data[1] = command;
    data[2] = rejectedValue;
    ReportDrainCanTelemetryQueue(adapter);
    if (ReportSendRawCanFrameWithAdapter(
            adapter,
            MiaoyueGuiCanBuildId(1U, 0U, MIAOYUE_GUI_CAN_NODE_ADDRESS,
                                 MIAOYUE_GUI_CAN_BUS_A, 0U),
            8U, data, detail, sizeof(detail)) != 0) {
        printf("RC_SMOKE_REJECT_FAIL test=%s cmd=0x%02X invalid=0x%02X detail=%s\n",
               testId, command, rejectedValue, detail);
        return -1;
    }
    Sleep(250U);
    if (ReportReadTelemetryWithHandle(adapter, tm, detail, sizeof(detail)) != 0) {
        printf("RC_SMOKE_REJECT_FAIL test=%s cmd=0x%02X invalid=0x%02X detail=%s\n",
               testId, command, rejectedValue, detail);
        return -1;
    }
    if (tm[telemetryOffset] != retainedValue) {
        printf("RC_SMOKE_REJECT_FAIL test=%s cmd=0x%02X invalid=0x%02X offset=%lu actual=0x%02X retained=0x%02X\n",
               testId, command, rejectedValue, (unsigned long)telemetryOffset,
               tm[telemetryOffset], retainedValue);
        return -1;
    }
    printf("RC_SMOKE_REJECT_PASS test=%s cmd=0x%02X invalid=0x%02X offset=%lu retained=0x%02X\n",
           testId, command, rejectedValue, (unsigned long)telemetryOffset,
           retainedValue);
    return 0;
}

static int RunRcSmoke(void)
{
    static const uint8_t rfMasks[] = {
        0x00U, 0x01U, 0x02U, 0x04U, 0x08U, 0x10U,
        0x20U, 0x40U, 0x80U, 0x55U, 0xAAU, 0xFFU
    };
    MiaoyueGuiCanAdapter adapter;
    uint8_t initialTm[TM_LEN];
    uint32_t initialFrequency;
    uint32_t index;
    uint32_t failures = 0U;
    char frequencyText[16];
    char valueText[16];
    char detail[256];

    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("RC_SMOKE_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("RC_SMOKE_NOT_CONFIGURED path=%s error=%lu\n",
               g_jtoolLoadPath, (unsigned long)g_jtoolLoadError);
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    g_rcSmokeSerial = SerialOpen("COM47", 921600U);
    if (g_rcSmokeSerial == INVALID_HANDLE_VALUE) {
        puts("RC_SMOKE_UART_OPEN_FAIL port=COM47 baud=921600");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    ReportDrainCanTelemetryQueue(&adapter);
    if (ReportReadTelemetryWithHandle(&adapter, initialTm,
                                      detail, sizeof(detail)) != 0) {
        printf("RC_SMOKE_INITIAL_TM_FAIL detail=%s\n", detail);
        CloseHandle(g_rcSmokeSerial);
        g_rcSmokeSerial = INVALID_HANDLE_VALUE;
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    initialFrequency = ReadLe32(&initialTm[24]);
    printf("RC_SMOKE_INITIAL rate=%u slot=%u power=%u frequency=%lu rfMask=0x%02X\n",
           initialTm[21], initialTm[22], initialTm[23],
           (unsigned long)initialFrequency, initialTm[28]);

    for (index = 0U; index <= 2U; index++) {
        (void)snprintf(valueText, sizeof(valueText), "%lu", (unsigned long)index);
        if (RcSmokeVerifyU8(&adapter, "TC-02", 0x02U, valueText,
                            21U, (uint8_t)index) != 0) {
            failures++;
        }
    }
    if (RcSmokeVerifyRejectedU8(&adapter, "TC-02", 0x02U, 3U,
                                21U, 2U) != 0) {
        failures++;
    }

    if (RcSmokeVerifyU8(&adapter, "TC-03", 0x03U, "1", 22U, 1U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "TC-03", 0x03U, "128", 22U, 128U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "TC-03", 0x03U, "255", 22U, 255U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyRejectedU8(&adapter, "TC-03", 0x03U, 0U,
                                22U, 255U) != 0) {
        failures++;
    }

    /* Disable RF channels before changing power and frequency fields. */
    if (RcSmokeVerifyU8(&adapter, "PRECONDITION", 0x06U, "0x00",
                        28U, 0U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "TC-04", 0x04U, "0", 23U, 0U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "TC-04", 0x04U, "4", 23U, 4U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "TC-04", 0x04U, "0", 23U, 0U) != 0) {
        failures++;
    }

    if (RcSmokeVerifyU32(&adapter, "TC-05", 0x05U, "473200000",
                         24U, 473200000UL) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU32(&adapter, "TC-05", 0x05U, "492800000",
                         24U, 492800000UL) != 0) {
        failures++;
    }

    for (index = 0U; index < (uint32_t)(sizeof(rfMasks) / sizeof(rfMasks[0])); index++) {
        (void)snprintf(valueText, sizeof(valueText), "0x%02X", rfMasks[index]);
        if (RcSmokeVerifyU8(&adapter, "TC-06", 0x06U, valueText,
                            28U, rfMasks[index]) != 0) {
            failures++;
        }
    }

    if (RcSmokeVerifyU8(&adapter, "SAFE-STATE", 0x06U, "0x00", 28U, 0U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "SAFE-STATE", 0x04U, "0", 23U, 0U) != 0) {
        failures++;
    }
    (void)snprintf(frequencyText, sizeof(frequencyText), "%lu",
                   (unsigned long)initialFrequency);
    if (RcSmokeVerifyU32(&adapter, "SAFE-STATE", 0x05U, frequencyText,
                         24U, initialFrequency) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "SAFE-STATE", 0x03U, "1", 22U, 1U) != 0) {
        failures++;
    }
    if (RcSmokeVerifyU8(&adapter, "SAFE-STATE", 0x02U, "0", 21U, 0U) != 0) {
        failures++;
    }

    CloseHandle(g_rcSmokeSerial);
    g_rcSmokeSerial = INVALID_HANDLE_VALUE;
    MiaoyueGuiCanAdapterClose(&adapter);
    if (failures != 0U) {
        printf("RC_SMOKE_FAIL failures=%lu scope=CAN_command_and_telemetry_only\n",
               (unsigned long)failures);
        return 1;
    }
    printf("RC_SMOKE_PASS functional_checks=25 safety_checks=6 total=31 scope=CAN_command_and_telemetry_only physical_RF_not_verified\n");
    return 0;
}

static int RunCanTelemetryRead(void)
{
    MiaoyueGuiCanAdapter adapter;
    uint8_t telemetry[TM_LEN];
    char detail[256];
    int status;

    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        puts("CAN_TM_OPEN_FAIL");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        puts("CAN_TM_NOT_CONFIGURED");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    ReportDrainCanTelemetryQueue(&adapter);
    status = ReportReadTelemetryWithHandle(&adapter, telemetry,
                                           detail, sizeof(detail));
    MiaoyueGuiCanAdapterClose(&adapter);
    if (status != 0) {
        printf("CAN_TM_READ_FAIL detail=%s\n", detail);
        return 1;
    }
    printf("CAN_TM_PASS mode=%u rate=%u slot=%u power=%u freq=%lu rfMask=0x%02X bytes=200 regDevice=0x%04X regAddr=0x%04X regValue=0x%08lX\n",
           telemetry[20], telemetry[21], telemetry[22], telemetry[23],
           (unsigned long)ReadLe32(&telemetry[24]), telemetry[28],
           ReadLe16(&telemetry[63]), ReadLe16(&telemetry[65]),
           (unsigned long)ReadLe32(&telemetry[67]));
    return 0;
}

static int RunCanBurst(void)
{
    MiaoyueGuiCanAdapter adapter;
    uint8_t telemetry[TM_LEN];
    char uartLog[65536] = {0};
    char chunk[2048];
    char detail[256];
    size_t used = 0U;
    uint32_t index;
    uint32_t tmCount = 0U;
    uint32_t ackCount = 0U;
    uint32_t errCount = 0U;
    uint32_t started;
    const char* cursor;
    int status = 1;

    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        puts("CAN_BURST_OPEN_FAIL");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        puts("CAN_BURST_NOT_CONFIGURED");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    g_rcSmokeSerial = SerialOpen("COM47", 921600U);
    if (g_rcSmokeSerial == INVALID_HANDLE_VALUE) {
        puts("CAN_BURST_UART_OPEN_FAIL");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    SerialDrain(g_rcSmokeSerial);
    if ((ReportSendSpi1WithHandle(&adapter, 0x01U, "1", detail, sizeof(detail)) != 0) ||
        (RcSmokeWaitCommand(0x01U, detail, sizeof(detail)) != 0)) {
        printf("CAN_BURST_MODE_FAIL detail=%s\n", detail);
        goto done;
    }
    SerialDrain(g_rcSmokeSerial);

    for (index = 0U; index < 100U; index++) {
        int got;
        if (ReportSendSpi1WithHandle(&adapter, 0x02U, "0",
                                     detail, sizeof(detail)) != 0) {
            printf("CAN_BURST_SEND_FAIL index=%lu detail=%s\n",
                   (unsigned long)index, detail);
            goto done;
        }
        got = SerialReadAvailable(g_rcSmokeSerial, chunk, sizeof(chunk), 30U);
        if ((got < 0) || ((size_t)got > sizeof(uartLog) - used - 1U)) {
            puts("CAN_BURST_UART_OVERFLOW");
            goto done;
        }
        (void)memcpy(&uartLog[used], chunk, (size_t)got);
        used += (size_t)got;
        uartLog[used] = '\0';
        if (((index + 1U) % 10U) == 0U) {
            if ((ReportReadTelemetryWithHandle(&adapter, telemetry,
                                               detail, sizeof(detail)) != 0) ||
                (telemetry[20] != 1U) || (telemetry[21] != 0U)) {
                printf("CAN_BURST_TM_FAIL after=%lu detail=%s mode=%u rate=%u\n",
                       (unsigned long)(index + 1U), detail,
                       telemetry[20], telemetry[21]);
                goto done;
            }
            tmCount++;
        }
    }

    started = TickMs();
    while ((TickMs() - started) < 10000U) {
        int got = SerialReadAvailable(g_rcSmokeSerial, chunk, sizeof(chunk), 100U);
        if ((got < 0) || ((size_t)got > sizeof(uartLog) - used - 1U)) {
            puts("CAN_BURST_UART_OVERFLOW");
            goto done;
        }
        (void)memcpy(&uartLog[used], chunk, (size_t)got);
        used += (size_t)got;
        uartLog[used] = '\0';
        ackCount = 0U;
        cursor = uartLog;
        while ((cursor = strstr(cursor, "RC OK CMD_02")) != NULL) {
            ackCount++;
            cursor += strlen("RC OK CMD_02");
        }
        if (ackCount >= 100U) { break; }
    }
    cursor = uartLog;
    while ((cursor = strstr(cursor, "RC ERR")) != NULL) {
        errCount++;
        cursor += strlen("RC ERR");
    }
    printf("CAN_BURST_RESULT sent=100 ack=%lu error=%lu tm=%lu send_wait_ms=20 uart_window_ms=30 poll_every=10\n",
           (unsigned long)ackCount, (unsigned long)errCount,
           (unsigned long)tmCount);
    status = ((ackCount == 100U) && (errCount == 0U) && (tmCount == 10U)) ? 0 : 1;

done:
    CloseHandle(g_rcSmokeSerial);
    g_rcSmokeSerial = INVALID_HANDLE_VALUE;
    MiaoyueGuiCanAdapterClose(&adapter);
    return status;
}

static int RunFailedSmoke(int argc, char** argv)
{
    ReportRunConfig config;
    ReportTable table;
    uint32_t baud;
    uint32_t index;

    if (argc != 5) {
        printf("FAILED_SMOKE_USAGE failed-smoke <app-uart-com> <rs422-com> <baud>\n");
        return 1;
    }
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    if (baud == 0U) {
        printf("FAILED_SMOKE_BAD_ARGS\n");
        return 1;
    }

    (void)memset(&config, 0, sizeof(config));
    (void)memset(&table, 0, sizeof(table));
    (void)snprintf(config.uartPort, sizeof(config.uartPort), "%s", argv[2]);
    (void)snprintf(config.rs422Port, sizeof(config.rs422Port), "%s", argv[3]);
    config.uartBaud = baud;
    config.spi1Index = 0;
    config.spi2Index = 0;

    printf("FAILED_SMOKE_START app=%s rs422=%s baud=%lu\n",
           config.uartPort, config.rs422Port, (unsigned long)config.uartBaud);
    ReportRunHardwareChecks(&table, &config);
    for (index = 0U; index < table.count; index++) {
        printf("FAILED_SMOKE_ROW id=%s result=%s detail=%s\n",
               table.rows[index].id,
               table.rows[index].result,
               table.rows[index].detail);
    }
    printf("FAILED_SMOKE_COMPLETE pass=%lu failed=%lu skip=%lu total=%lu\n",
           (unsigned long)table.pass, (unsigned long)table.failed,
           (unsigned long)table.skip, (unsigned long)table.count);
    return (table.failed == 0U) ? 0 : 2;
}

static int RunCanCommand(int argc, char** argv)
{
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame frames[2];
    uint32_t frameCount = 0U;
    uint32_t index;
    uint8_t command;
    char text[256] = {0};
    char error[160];

    if (argc < 3) {
        printf("CAN_COMMAND_USAGE can-command <cmd-hex> [params]\n");
        return 1;
    }
    if (ParseCliHexByte(argv[2], &command) != 0) {
        printf("CAN_COMMAND_BAD_ARGS invalid command byte: %s\n", argv[2]);
        return 1;
    }
    for (index = 3U; index < (uint32_t)argc; index++) {
        if (text[0] != '\0') {
            (void)strncat(text, " ", sizeof(text) - strlen(text) - 1U);
        }
        (void)strncat(text, argv[index], sizeof(text) - strlen(text) - 1U);
    }
    if (MiaoyueGuiBuildCanCommandFrame(command,
                                       text,
                                       MIAOYUE_GUI_CAN_BUS_A,
                                       frames,
                                       &frameCount,
                                       error,
                                       sizeof(error)) != 0) {
        printf("CAN_COMMAND_BUILD_FAIL %s\n", error);
        return 1;
    }
    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("CAN_COMMAND_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("CAN_COMMAND_NOT_CONFIGURED\n");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    for (index = 0U; index < frameCount; index++) {
        if (MiaoyueGuiCanAdapterSend(&adapter, &frames[index]) != 0) {
            printf("CAN_COMMAND_SEND_FAIL index=%lu id=0x%03X\n",
                   (unsigned long)index,
                   frames[index].id);
            MiaoyueGuiCanAdapterClose(&adapter);
            return 1;
        }
        Sleep(20U);
    }
    printf("CAN_COMMAND_SENT cmd=0x%02X frames=%lu\n",
           command,
           (unsigned long)frameCount);
    MiaoyueGuiCanAdapterClose(&adapter);
    return 0;
}

static int RunCanRaw(int argc, char** argv)
{
    MiaoyueGuiCanAdapter adapter;
    MiaoyueGuiCanFrame frame;
    uint32_t id;
    uint32_t dlc;
    uint32_t index;
    uint8_t data[8];

    if (argc < 4) {
        printf("CAN_RAW_USAGE can-raw <id> <dlc> [byte0 ... byte7]\n");
        return 1;
    }
    if ((ParseU32Token(argv[2], &id) != 0) || (id > 0x7FFU) ||
        (ParseU32Token(argv[3], &dlc) != 0) || (dlc > 8U) ||
        (((uint32_t)argc - 4U) != dlc)) {
        printf("CAN_RAW_BAD_ARGS\n");
        return 1;
    }
    (void)memset(data, 0, sizeof(data));
    for (index = 0U; index < dlc; index++) {
        uint32_t value;
        if ((ParseU32Token(argv[4U + index], &value) != 0) || (value > 0xFFU)) {
            printf("CAN_RAW_BAD_ARGS\n");
            return 1;
        }
        data[index] = (uint8_t)value;
    }
    if (MiaoyueGuiCanAdapterOpen(&adapter) != 0) {
        printf("CAN_RAW_OPEN_FAIL\n");
        return 1;
    }
    if (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY) {
        printf("CAN_RAW_NOT_CONFIGURED\n");
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    frame.id = (uint16_t)id;
    frame.dlc = (uint8_t)dlc;
    (void)memset(frame.data, 0, sizeof(frame.data));
    (void)memcpy(frame.data, data, dlc);
    if (MiaoyueGuiCanAdapterSend(&adapter, &frame) != 0) {
        printf("CAN_RAW_SEND_FAIL id=0x%03lX dlc=%lu\n",
               (unsigned long)id, (unsigned long)dlc);
        MiaoyueGuiCanAdapterClose(&adapter);
        return 1;
    }
    printf("CAN_RAW_SENT id=0x%03lX dlc=%lu\n",
           (unsigned long)id, (unsigned long)dlc);
    MiaoyueGuiCanAdapterClose(&adapter);
    return 0;
}

static int ParseCompactHexPayload(const char* text, uint8_t* out, uint32_t maxLen,
                                  uint32_t* outLen)
{
    uint32_t count = 0U;
    int high = -1;
    const char* cursor = text;

    if ((text == NULL) || (out == NULL) || (outLen == NULL)) {
        return -1;
    }
    while (*cursor != '\0') {
        int value;
        char ch = *cursor++;
        if ((ch == ' ') || (ch == '\t') || (ch == ',') || (ch == ';')) {
            continue;
        }
        if ((ch >= '0') && (ch <= '9')) {
            value = ch - '0';
        } else if ((ch >= 'a') && (ch <= 'f')) {
            value = ch - 'a' + 10;
        } else if ((ch >= 'A') && (ch <= 'F')) {
            value = ch - 'A' + 10;
        } else {
            return -1;
        }
        if (high < 0) {
            high = value;
        } else {
            if (count >= maxLen) {
                return -1;
            }
            out[count++] = (uint8_t)((high << 4) | value);
            high = -1;
        }
    }
    if (high >= 0) {
        return -1;
    }
    *outLen = count;
    return 0;
}

static void BuildPatternStringPayload(char* text, uint32_t length)
{
    uint32_t index;
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    for (index = 0U; index < length; index++) {
        text[index] = alphabet[index % (uint32_t)(sizeof(alphabet) - 1U)];
    }
    text[length] = '\0';
}

static void BuildPatternHexPayload(char* text, uint8_t* expected, uint32_t length)
{
    uint32_t index;
    for (index = 0U; index < length; index++) {
        expected[index] = (uint8_t)index;
        (void)snprintf(&text[index * 2U], 3U, "%02X", expected[index]);
    }
}

static int DtSmokeCaptureRecord(HANDLE rs422Serial, uint8_t expectedFormat,
                                 uint8_t expectedType, const uint8_t* expectedPayload,
                                 uint16_t expectedLength, uint32_t minTimestamp,
                                 uint32_t maxTimestamp, const uint16_t* expectedFrameLengths,
                                 uint32_t expectedFrameCount, uint32_t timeoutMs,
                                 char* detail, size_t detailSize)
{
    uint8_t frame[DT_FRAME_LEN];
    ByteBuffer payload = {0};
    RecordStream records = {0};
    uint32_t offset = 0U;
    uint32_t frames = 0U;
    uint32_t start = TickMs();
    char error[160];

    (void)memset(frame, 0, sizeof(frame));
    while ((TickMs() - start) < timeoutMs) {
        DWORD got = 0U;
        uint8_t byte = 0U;
        if (ReadFile(rs422Serial, &byte, 1U, &got, NULL) == 0) {
            free(payload.data);
            free(records.pending.data);
            (void)snprintf(detail, detailSize, "RS422 read failed");
            return -1;
        }
        if (got == 0U) {
            Sleep(5U);
            continue;
        }
        if (offset == 0U) {
            if (byte != 0x1AU) {
                continue;
            }
        } else if (offset == 1U) {
            if (byte != 0xCFU) {
                offset = (byte == 0x1AU) ? 1U : 0U;
                continue;
            }
        } else if (offset == 2U) {
            if (byte != 0xFCU) {
                offset = 0U;
                continue;
            }
        } else if (offset == 3U) {
            if (byte != 0x1DU) {
                offset = 0U;
                continue;
            }
        }
        frame[offset++] = byte;
        if (offset != DT_FRAME_LEN) {
            continue;
        }
        offset = 0U;
        {
            uint32_t seq = 0U;
            uint16_t frameLength = 0U;
            char rawLine[(DT_FRAME_LEN * 3U) + 128U];
            int validateStatus = ValidateDtFrame(frame, &seq, &frameLength,
                                                 error, sizeof(error));
            FormatRawDtFrameLog(rawLine, sizeof(rawLine), frames + 1U, seq, frame);
            printf("DT_SMOKE_RAW %s\n", rawLine);
            if (validateStatus != 0) {
                free(payload.data);
                free(records.pending.data);
                (void)snprintf(detail, detailSize, "%s", error);
                return -1;
            }
            if (expectedFrameCount != 0U) {
                if (frames >= expectedFrameCount) {
                    free(payload.data);
                    free(records.pending.data);
                    (void)snprintf(detail, detailSize,
                                   "unexpected frame index=%lu seq=%lu length=%u",
                                   (unsigned long)frames, (unsigned long)seq, frameLength);
                    return -1;
                }
                if ((seq != frames) ||
                    (frameLength != expectedFrameLengths[frames])) {
                    free(payload.data);
                    free(records.pending.data);
                    (void)snprintf(detail, detailSize,
                                   "frame profile mismatch index=%lu seq=%lu expectedSeq=%lu length=%u expectedLength=%u",
                                   (unsigned long)frames, (unsigned long)seq,
                                   (unsigned long)frames, frameLength,
                                   expectedFrameLengths[frames]);
                    return -1;
                }
            }
        }
        if (AppendFramePayload(&payload, frame, error, sizeof(error)) == 0) {
            int matched;
            frames++;
            matched = RecordStreamAppendAndMatch(&records, payload.data, payload.length,
                                                 minTimestamp, maxTimestamp,
                                                 expectedFormat, expectedType,
                                                 expectedPayload, expectedLength);
            payload.length = 0U;
            if (matched == 1) {
                char recordContent[768];
                if ((expectedFrameCount != 0U) && (frames != expectedFrameCount)) {
                    free(payload.data);
                    free(records.pending.data);
                    (void)snprintf(detail, detailSize,
                                   "frame count mismatch actual=%lu expected=%lu",
                                   (unsigned long)frames,
                                   (unsigned long)expectedFrameCount);
                    return -1;
                }
                FormatRecordContent(expectedPayload, expectedLength, expectedFormat,
                                    recordContent, sizeof(recordContent));
                printf("DT_SMOKE_RECORD format=0x%02X type=0x%02X length=%u content=%s\n",
                       expectedFormat, expectedType, expectedLength, recordContent);
                free(payload.data);
                free(records.pending.data);
                (void)snprintf(detail, detailSize,
                               "frames=%lu recordBytes=%lu format=0x%02X type=0x%02X length=%u",
                               (unsigned long)frames,
                               (unsigned long)records.lastRecordBytes,
                               expectedFormat, expectedType, expectedLength);
                return 0;
            }
            if (matched < 0) {
                free(payload.data);
                free(records.pending.data);
                (void)snprintf(detail, detailSize, "record buffer allocation failed");
                return -1;
            }
        }
    }
    free(payload.data);
    free(records.pending.data);
    (void)snprintf(detail, detailSize, "timeout frames=%lu", (unsigned long)frames);
    return -1;
}

static int DtSmokeCountBytes(HANDLE serial, uint32_t durationMs, uint32_t* byteCount)
{
    uint32_t start = TickMs();
    uint32_t count = 0U;

    while ((TickMs() - start) < durationMs) {
        DWORD got = 0U;
        uint8_t byte = 0U;
        if (ReadFile(serial, &byte, 1U, &got, NULL) == 0) {
            return -1;
        }
        if (got != 0U) {
            count++;
        } else {
            Sleep(1U);
        }
    }
    if (byteCount != NULL) {
        *byteCount = count;
    }
    return 0;
}

static int DtSmokeExpectAtText(HANDLE appSerial, const char* expected,
                               char* detail, size_t detailSize)
{
    SerialDrain(appSerial);
    if (SerialSendLine(appSerial, "AT+MIAOYUETM") != 0) {
        (void)snprintf(detail, detailSize, "AT+MIAOYUETM send failed");
        return -1;
    }
    return ReportReadUartUntilContains(appSerial, expected, detail, detailSize);
}

static int RunDtControlSmoke(int argc, char** argv)
{
    static const uint32_t repeatedRecords = 16U;
    static const uint32_t recordBytes = 503U;
    static const uint32_t totalStreamBytes = repeatedRecords * recordBytes;
    static const uint32_t totalWireBytes = 10U * DT_FRAME_LEN;
    static const uint8_t oneBytePayload[] = {'Z'};
    HANDLE appSerial = INVALID_HANDLE_VALUE;
    HANDLE rs422Serial = INVALID_HANDLE_VALUE;
    MiaoyueGuiCanAdapter adapter;
    uint16_t expectedFrameLengths[1];
    uint8_t patternPayload[495];
    char patternText[496];
    char atCommand[540];
    char expectedState[96];
    char detail[320];
    uint32_t baud;
    uint32_t bytesAfterStop = 0U;
    uint32_t bytesAfterRestart = 0U;
    uint32_t index;
    int adapterOpened = 0;
    int transmitStarted = 0;
    int status = 1;

    if (argc != 5) {
        printf("DT_CONTROL_USAGE dt-control-smoke <app-uart-com> <rs422-com> <baud>\n");
        return 1;
    }
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    if (baud == 0U) {
        printf("DT_CONTROL_BAD_ARGS\n");
        return 1;
    }
    appSerial = SerialOpen(argv[2], baud);
    if (appSerial == INVALID_HANDLE_VALUE) {
        printf("DT_CONTROL_APP_UART_OPEN_FAIL port=%s baud=%lu\n",
               argv[2], (unsigned long)baud);
        goto cleanup;
    }
    rs422Serial = SerialOpen(argv[3], baud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        printf("DT_CONTROL_RS422_OPEN_FAIL port=%s baud=%lu\n",
               argv[3], (unsigned long)baud);
        goto cleanup;
    }
    if ((MiaoyueGuiCanAdapterOpen(&adapter) != 0) ||
        (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        printf("DT_CONTROL_CAN_OPEN_FAIL\n");
        goto cleanup;
    }
    adapterOpened = 1;

    SerialDrain(appSerial);
    SerialDrain(rs422Serial);
    if ((ReportSendAtAndWaitOk(appSerial, "AT+DTCLEAR", detail, sizeof(detail)) != 0) ||
        (ReportSendAtAndWaitOk(appSerial, "AT+DTWRITE=S,6,Z", detail, sizeof(detail)) != 0)) {
        printf("DT_CONTROL_DT06_PREPARE_FAIL %s\n", detail);
        goto cleanup;
    }
    SerialDrain(rs422Serial);
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "1", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT06_START_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 1;
    expectedFrameLengths[0] = 9U;
    if (DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 6U,
                             oneBytePayload, 1U, 0U, 0U,
                             expectedFrameLengths, 1U, 5000U,
                             detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT06_CAPTURE_FAIL %s\n", detail);
        goto cleanup;
    }
    if ((DtSmokeCountBytes(rs422Serial, 1500U, &bytesAfterRestart) != 0) ||
        (bytesAfterRestart != 0U)) {
        printf("DT_CONTROL_DT06_SILENCE_FAIL bytes=%lu\n",
               (unsigned long)bytesAfterRestart);
        goto cleanup;
    }
    if (DtSmokeExpectAtText(appSerial, "MIAOYUE_DT pending=0 dtActive=1",
                            detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT06_STATE_FAIL %s\n", detail);
        goto cleanup;
    }
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "0", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT06_STOP_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 0;
    printf("DT_CONTROL_DT06_PASS payload=1 frameLength=9 pending=0 active=1 silenceMs=1500\n");

    if (ReportSendAtAndWaitOk(appSerial, "AT+DTCLEAR", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_CLEAR_FAIL %s\n", detail);
        goto cleanup;
    }
    BuildPatternStringPayload(patternText, 495U);
    (void)memcpy(patternPayload, patternText, sizeof(patternPayload));
    (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=S,7,%s", patternText);
    for (index = 0U; index < repeatedRecords; index++) {
        if (ReportSendAtAndWaitOk(appSerial, atCommand, detail, sizeof(detail)) != 0) {
            printf("DT_CONTROL_DT07_WRITE_FAIL record=%lu %s\n",
                   (unsigned long)(index + 1U), detail);
            goto cleanup;
        }
    }
    SerialDrain(rs422Serial);
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "1", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_START_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 1;
    expectedFrameLengths[0] = DT_FRAME_DATA_LEN;
    if (DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 7U,
                             patternPayload, sizeof(patternPayload), 0U, 0U,
                             expectedFrameLengths, 1U, 5000U,
                             detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_FIRST_CAPTURE_FAIL %s\n", detail);
        goto cleanup;
    }
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "0", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_MID_STOP_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 0;
    if (DtSmokeCountBytes(rs422Serial, 750U, &bytesAfterStop) != 0) {
        printf("DT_CONTROL_DT07_STOP_DRAIN_FAIL\n");
        goto cleanup;
    }
    if (bytesAfterStop >= (totalWireBytes - DT_FRAME_LEN)) {
        printf("DT_CONTROL_DT07_NOT_INTERRUPTED bytesAfterStop=%lu remainingWireBytes=%lu\n",
               (unsigned long)bytesAfterStop,
               (unsigned long)(totalWireBytes - DT_FRAME_LEN));
        goto cleanup;
    }
    (void)snprintf(expectedState, sizeof(expectedState),
                   "MIAOYUE_DT pending=%lu dtActive=0",
                   (unsigned long)totalStreamBytes);
    if (DtSmokeExpectAtText(appSerial, expectedState, detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_STOP_STATE_FAIL expected=%s %s\n", expectedState, detail);
        goto cleanup;
    }

    SerialDrain(rs422Serial);
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "1", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_RESTART_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 1;
    if (DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 7U,
                             patternPayload, sizeof(patternPayload), 0U, 0U,
                             expectedFrameLengths, 1U, 5000U,
                             detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_RESTART_CAPTURE_FAIL %s\n", detail);
        goto cleanup;
    }
    if ((DtSmokeCountBytes(rs422Serial, 1500U, &bytesAfterRestart) != 0) ||
        (bytesAfterRestart == 0U)) {
        printf("DT_CONTROL_DT07_RESTART_DRAIN_FAIL bytes=%lu\n",
               (unsigned long)bytesAfterRestart);
        goto cleanup;
    }
    if (DtSmokeExpectAtText(appSerial, "MIAOYUE_DT pending=0 dtActive=1",
                            detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_COMPLETE_STATE_FAIL %s\n", detail);
        goto cleanup;
    }
    if ((DtSmokeCountBytes(rs422Serial, 1000U, &index) != 0) || (index != 0U)) {
        printf("DT_CONTROL_DT07_FINAL_SILENCE_FAIL bytes=%lu\n", (unsigned long)index);
        goto cleanup;
    }
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "0", detail, sizeof(detail)) != 0) {
        printf("DT_CONTROL_DT07_FINAL_STOP_FAIL %s\n", detail);
        goto cleanup;
    }
    transmitStarted = 0;
    printf("DT_CONTROL_DT07_PASS records=%lu pendingAtStop=%lu bytesAfterStop=%lu restartSeq=0 pendingAfterRestart=0\n",
           (unsigned long)repeatedRecords, (unsigned long)totalStreamBytes,
           (unsigned long)bytesAfterStop);
    printf("DT_CONTROL_PASS DT06=NATURAL_END DT07=STOP_RESTART\n");
    status = 0;

cleanup:
    if ((transmitStarted != 0) && (adapterOpened != 0)) {
        (void)ReportSendCanCommandWithAdapter(&adapter, 0x09U, "0", detail, sizeof(detail));
    }
    if (adapterOpened != 0) {
        MiaoyueGuiCanAdapterClose(&adapter);
    }
    if (rs422Serial != INVALID_HANDLE_VALUE) {
        CloseHandle(rs422Serial);
    }
    if (appSerial != INVALID_HANDLE_VALUE) {
        CloseHandle(appSerial);
    }
    return status;
}

static int RunDtTelemetrySmoke(int argc, char** argv)
{
    static const uint8_t expectedPayload[] = {1U, 2U, 3U, 4U, 5U};
    ReportRunConfig config;
    MiaoyueGuiCanAdapter adapter;
    HANDLE appSerial = INVALID_HANDLE_VALUE;
    char detail[320];
    char resultDetail[320];
    char stopDetail[160];
    uint32_t baud;
    int adapterOpened = 0;
    int result = 1;

    if (argc != 5) {
        printf("DT_TELEMETRY_USAGE dt-telemetry-smoke <app-uart-com> <rs422-com> <baud>\n");
        return 1;
    }
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    if (baud == 0U) {
        printf("DT_TELEMETRY_BAD_ARGS\n");
        return 1;
    }

    (void)memset(&config, 0, sizeof(config));
    (void)snprintf(config.uartPort, sizeof(config.uartPort), "%s", argv[2]);
    (void)snprintf(config.rs422Port, sizeof(config.rs422Port), "%s", argv[3]);
    config.uartBaud = baud;

    appSerial = SerialOpen(argv[2], baud);
    if (appSerial == INVALID_HANDLE_VALUE) {
        printf("DT_TELEMETRY_APP_UART_OPEN_FAIL port=%s baud=%lu\n",
               argv[2], (unsigned long)baud);
        goto cleanup;
    }
    if ((MiaoyueGuiCanAdapterOpen(&adapter) != 0) ||
        (adapter.state != MIAOYUE_GUI_CAN_ADAPTER_READY)) {
        printf("DT_TELEMETRY_CAN_OPEN_FAIL\n");
        goto cleanup;
    }
    adapterOpened = 1;

    result = ReportRunDtTelemetryScenario(&config, &adapter, appSerial,
                                           0, 0,
                                           "AT+DTWRITE=H,2,0102030405",
                                           0U, 0U,
                                           DT_FORMAT_BINARY, 2U,
                                           expectedPayload,
                                           (uint16_t)sizeof(expectedPayload),
                                           detail, sizeof(detail));
    (void)snprintf(resultDetail, sizeof(resultDetail), "%s", detail);
    if (ReportSendCanCommandWithAdapter(&adapter, 0x09U, "0",
                                         stopDetail, sizeof(stopDetail)) != 0) {
        printf("DT_TELEMETRY_STOP_FAIL %s\n", stopDetail);
        result = 1;
    }
    if (result == 0) {
        printf("DT_TELEMETRY_PASS %s\n", resultDetail);
    } else {
        printf("DT_TELEMETRY_FAIL %s\n", resultDetail);
    }

cleanup:
    if (adapterOpened != 0) {
        MiaoyueGuiCanAdapterClose(&adapter);
    }
    if (appSerial != INVALID_HANDLE_VALUE) {
        CloseHandle(appSerial);
    }
    return (result == 0) ? 0 : 1;
}

static int RunDtBoundarySmoke(int argc, char** argv)
{
    HANDLE appSerial;
    HANDLE rs422Serial;
    uint32_t baud;
    uint32_t streamLength;
    uint32_t secondPayloadLength;
    uint8_t secondPayload[373];
    uint16_t expectedFrameLengths[2];
    uint32_t expectedFrameCount;
    char firstText[496];
    char secondText[374];
    char atCommand[520];
    char detail[320];
    int status;

    if (argc != 6) {
        printf("DT_BOUNDARY_USAGE dt-boundary-smoke <app-uart-com> <rs422-com> <baud> <0|882|883|884>\n");
        return 1;
    }
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    streamLength = (uint32_t)strtoul(argv[5], NULL, 10);
    if ((baud == 0U) ||
        ((streamLength != 0U) &&
         ((streamLength < 882U) || (streamLength > 884U)))) {
        printf("DT_BOUNDARY_BAD_ARGS\n");
        return 1;
    }

    appSerial = SerialOpen(argv[2], baud);
    if (appSerial == INVALID_HANDLE_VALUE) {
        printf("DT_BOUNDARY_APP_UART_OPEN_FAIL port=%s baud=%lu\n",
               argv[2], (unsigned long)baud);
        return 1;
    }
    rs422Serial = SerialOpen(argv[3], baud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        CloseHandle(appSerial);
        printf("DT_BOUNDARY_RS422_OPEN_FAIL port=%s baud=%lu\n",
               argv[3], (unsigned long)baud);
        return 1;
    }

    SerialDrain(appSerial);
    SerialDrain(rs422Serial);
    if (ReportSendAtAndWaitOk(appSerial, "AT+DTCLEAR", detail, sizeof(detail)) != 0) {
        printf("DT_BOUNDARY_DTCLEAR_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    if (streamLength == 0U) {
        uint32_t start;
        status = RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "1" });
        if (status != 0) {
            printf("DT_BOUNDARY_CAN_CMD_FAIL status=%d\n", status);
            CloseHandle(rs422Serial);
            CloseHandle(appSerial);
            return 1;
        }
        start = TickMs();
        while ((TickMs() - start) < 1500U) {
            DWORD got = 0U;
            uint8_t byte = 0U;
            if (ReadFile(rs422Serial, &byte, 1U, &got, NULL) == 0) {
                printf("DT_BOUNDARY_FAIL stream=0 RS422 read failed\n");
                (void)RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" });
                CloseHandle(rs422Serial);
                CloseHandle(appSerial);
                return 1;
            }
            if (got != 0U) {
                printf("DT_BOUNDARY_FAIL stream=0 unexpectedByte=0x%02X\n", byte);
                (void)RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" });
                CloseHandle(rs422Serial);
                CloseHandle(appSerial);
                return 1;
            }
            Sleep(5U);
        }
        status = RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" });
        if (status != 0) {
            printf("DT_BOUNDARY_STOP_FAIL status=%d\n", status);
            CloseHandle(rs422Serial);
            CloseHandle(appSerial);
            return 1;
        }
        printf("DT_BOUNDARY_PASS stream=0 frameCount=0 no RS422 bytes in 1500 ms\n");
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 0;
    }

    secondPayloadLength = streamLength - 511U;
    BuildPatternStringPayload(firstText, 495U);
    BuildPatternStringPayload(secondText, secondPayloadLength);
    (void)memcpy(secondPayload, secondText, secondPayloadLength);
    (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=S,3,%s", firstText);
    if (ReportSendAtAndWaitOk(appSerial, atCommand, detail, sizeof(detail)) != 0) {
        printf("DT_BOUNDARY_FIRST_WRITE_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=S,4,%s", secondText);
    if (ReportSendAtAndWaitOk(appSerial, atCommand, detail, sizeof(detail)) != 0) {
        printf("DT_BOUNDARY_SECOND_WRITE_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }

    status = RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "1" });
    if (status != 0) {
        printf("DT_BOUNDARY_CAN_CMD_FAIL status=%d\n", status);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    if (streamLength <= DT_FRAME_DATA_LEN) {
        expectedFrameLengths[0] = (uint16_t)streamLength;
        expectedFrameCount = 1U;
    } else {
        expectedFrameLengths[0] = DT_FRAME_DATA_LEN;
        expectedFrameLengths[1] = (uint16_t)(streamLength - DT_FRAME_DATA_LEN);
        expectedFrameCount = 2U;
    }
    status = DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 4U,
                                  secondPayload, (uint16_t)secondPayloadLength,
                                  0U, 0U, expectedFrameLengths,
                                  expectedFrameCount, 5000U,
                                  detail, sizeof(detail));
    if (RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" }) != 0) {
        printf("DT_BOUNDARY_STOP_FAIL\n");
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    if (status != 0) {
        printf("DT_BOUNDARY_FAIL stream=%lu %s\n",
               (unsigned long)streamLength, detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    printf("DT_BOUNDARY_PASS stream=%lu frameCount=%lu firstLength=%u lastLength=%u %s\n",
           (unsigned long)streamLength, (unsigned long)expectedFrameCount,
           expectedFrameLengths[0], expectedFrameLengths[expectedFrameCount - 1U], detail);
    CloseHandle(rs422Serial);
    CloseHandle(appSerial);
    return 0;
}

static int RunDtSmoke(int argc, char** argv)
{
    HANDLE appSerial;
    HANDLE rs422Serial;
    const char* appPort;
    const char* rs422Port;
    const char* payloadText;
    uint32_t baud;
    uint32_t utcSeconds = 0U;
    uint8_t expectedFormat = DT_FORMAT_STRING;
    uint8_t expectedType = 3U;
    uint8_t expectedPayload[512];
    uint32_t expectedLength = 0U;
    char generatedText[520];
    char generatedHex[1024];
    char atCommand[1200];
    char utcText[32];
    char detail[256];
    int status;

    if (argc < 6) {
        printf("DT_SMOKE_USAGE dt-smoke <app-uart-com> <rs422-com> <baud> <text>|--hex <type> <hex>|--pattern495 <string|hex> [utc]\n");
        return 1;
    }
    appPort = argv[2];
    rs422Port = argv[3];
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    payloadText = argv[5];
    (void)memset(expectedPayload, 0, sizeof(expectedPayload));
    if (baud == 0U) {
        printf("DT_SMOKE_BAD_ARGS\n");
        return 1;
    }
    if (strcmp(payloadText, DT_SMOKE_FORMAT_HEX) == 0) {
        uint32_t typeValue;
        if ((argc < 8) || (ParseU32Token(argv[6], &typeValue) != 0) || (typeValue > 0xFFU) ||
            (ParseCompactHexPayload(argv[7], expectedPayload, sizeof(expectedPayload), &expectedLength) != 0) ||
            (expectedLength == 0U) || (expectedLength > 495U)) {
            printf("DT_SMOKE_BAD_ARGS\n");
            return 1;
        }
        expectedFormat = DT_FORMAT_BINARY;
        expectedType = (uint8_t)typeValue;
        payloadText = argv[7];
        if (argc >= 9) {
            utcSeconds = (uint32_t)strtoul(argv[8], NULL, 10);
        }
    } else if (strcmp(payloadText, DT_SMOKE_PATTERN_495) == 0) {
        if (argc < 7) {
            printf("DT_SMOKE_BAD_ARGS\n");
            return 1;
        }
        if (strcmp(argv[6], "string") == 0) {
            BuildPatternStringPayload(generatedText, 495U);
            (void)memcpy(expectedPayload, generatedText, 495U);
            expectedLength = 495U;
            expectedFormat = DT_FORMAT_STRING;
            expectedType = 3U;
            payloadText = generatedText;
        } else if (strcmp(argv[6], "hex") == 0) {
            BuildPatternHexPayload(generatedHex, expectedPayload, 495U);
            generatedHex[990U] = '\0';
            expectedLength = 495U;
            expectedFormat = DT_FORMAT_BINARY;
            expectedType = 2U;
            payloadText = generatedHex;
        } else {
            printf("DT_SMOKE_BAD_ARGS\n");
            return 1;
        }
        if (argc >= 8) {
            utcSeconds = (uint32_t)strtoul(argv[7], NULL, 10);
        }
    } else {
        expectedLength = (uint32_t)strlen(payloadText);
        if (expectedLength > 495U) {
            printf("DT_SMOKE_BAD_ARGS\n");
            return 1;
        }
        (void)memcpy(expectedPayload, payloadText, expectedLength);
        if (argc >= 7) {
            utcSeconds = (uint32_t)strtoul(argv[6], NULL, 10);
        }
    }

    appSerial = SerialOpen(appPort, baud);
    if (appSerial == INVALID_HANDLE_VALUE) {
        printf("DT_SMOKE_APP_UART_OPEN_FAIL port=%s baud=%lu\n",
               appPort, (unsigned long)baud);
        return 1;
    }
    rs422Serial = SerialOpen(rs422Port, baud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        CloseHandle(appSerial);
        printf("DT_SMOKE_RS422_OPEN_FAIL port=%s baud=%lu\n",
               rs422Port, (unsigned long)baud);
        return 1;
    }

    SerialDrain(appSerial);
    SerialDrain(rs422Serial);
    if (utcSeconds != 0U) {
        (void)snprintf(utcText, sizeof(utcText), "%lu", (unsigned long)utcSeconds);
        {
            char* utcArgv[] = { argv[0], "can-command", "0D", utcText };
            status = RunCanCommand(4, utcArgv);
        }
        if (status != 0) {
            printf("DT_SMOKE_UTC_CMD_FAIL status=%d\n", status);
            CloseHandle(rs422Serial);
            CloseHandle(appSerial);
            return 1;
        }
    }
    if (ReportSendAtAndWaitOk(appSerial, "AT+DTCLEAR", detail, sizeof(detail)) != 0) {
        printf("DT_SMOKE_DTCLEAR_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    if (expectedFormat == DT_FORMAT_BINARY) {
        (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=H,%u,%s",
                       expectedType, payloadText);
    } else {
        (void)snprintf(atCommand, sizeof(atCommand), "AT+DTWRITE=S,%u,%s",
                       expectedType, payloadText);
    }
    if (ReportSendAtAndWaitOk(appSerial, atCommand, detail, sizeof(detail)) != 0) {
        printf("DT_SMOKE_DTWRITE_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    status = RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "1" });
    if (status != 0) {
        printf("DT_SMOKE_CAN_CMD_FAIL status=%d\n", status);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    status = DtSmokeCaptureRecord(rs422Serial, expectedFormat, expectedType,
                                  expectedPayload, (uint16_t)expectedLength,
                                  utcSeconds,
                                  (utcSeconds == 0U) ? 0U : (utcSeconds + 120U),
                                  NULL, 0U, 5000U, detail, sizeof(detail));
    if (RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" }) != 0) {
        printf("DT_SMOKE_STOP_FAIL\n");
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    if (status != 0) {
        printf("DT_SMOKE_FAIL %s\n", detail);
        CloseHandle(rs422Serial);
        CloseHandle(appSerial);
        return 1;
    }
    printf("DT_SMOKE_PASS app=%s rs422=%s baud=%lu format=0x%02X type=0x%02X payloadLen=%lu %s\n",
           appPort, rs422Port, (unsigned long)baud,
           expectedFormat, expectedType, (unsigned long)expectedLength, detail);
    CloseHandle(rs422Serial);
    CloseHandle(appSerial);
    return 0;
}

static int RunDtResetResumeSmoke(int argc, char** argv)
{
    static const uint8_t beforeReset[] = "dt08_before_reset";
    static const uint8_t afterReset[] = "dt08_after_reset";
    HANDLE appSerial;
    HANDLE rs422Serial;
    uint32_t baud;
    char detail[256];
    int started = 0;
    int status = 1;

    if (argc != 5) {
        printf("DT_RESET_RESUME_USAGE dt-reset-resume-smoke <app-uart-com> <rs422-com> <baud>\n");
        return 1;
    }
    baud = (uint32_t)strtoul(argv[4], NULL, 10);
    if (baud == 0U) {
        printf("DT_RESET_RESUME_BAD_ARGS\n");
        return 1;
    }
    appSerial = SerialOpen(argv[2], baud);
    if (appSerial == INVALID_HANDLE_VALUE) {
        printf("DT_RESET_RESUME_APP_UART_OPEN_FAIL port=%s baud=%lu\n",
               argv[2], (unsigned long)baud);
        return 1;
    }
    rs422Serial = SerialOpen(argv[3], baud);
    if (rs422Serial == INVALID_HANDLE_VALUE) {
        printf("DT_RESET_RESUME_RS422_OPEN_FAIL port=%s baud=%lu\n",
               argv[3], (unsigned long)baud);
        CloseHandle(appSerial);
        return 1;
    }

    SerialDrain(appSerial);
    SerialDrain(rs422Serial);
    if (ReportSendAtAndWaitOk(appSerial, "AT+DTCLEAR", detail, sizeof(detail)) != 0) {
        printf("DT_RESET_RESUME_DTCLEAR_FAIL %s\n", detail);
        goto cleanup;
    }
    if (ReportSendAtAndWaitOk(appSerial,
                              "AT+DTWRITE=S,112,dt08_before_reset",
                              detail, sizeof(detail)) != 0) {
        printf("DT_RESET_RESUME_FIRST_WRITE_FAIL %s\n", detail);
        goto cleanup;
    }
    if (RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "1" }) != 0) {
        printf("DT_RESET_RESUME_START_FAIL\n");
        goto cleanup;
    }
    started = 1;
    if (DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 112U,
                             beforeReset, (uint16_t)(sizeof(beforeReset) - 1U),
                             0U, 0U, NULL, 0U, 5000U,
                             detail, sizeof(detail)) != 0) {
        printf("DT_RESET_RESUME_FIRST_CAPTURE_FAIL %s\n", detail);
        goto cleanup;
    }
    printf("DT_RESET_RESUME_BEFORE_PASS %s\n", detail);

    if (RunCanCommand(3, (char*[]) { argv[0], "can-command", "07" }) != 0) {
        printf("DT_RESET_RESUME_RESET_FAIL\n");
        goto cleanup;
    }
    Sleep(3000U);
    SerialDrain(appSerial);
    SerialDrain(rs422Serial);
    if (ReportSendAtAndWaitOk(appSerial,
                              "AT+DTWRITE=S,113,dt08_after_reset",
                              detail, sizeof(detail)) != 0) {
        printf("DT_RESET_RESUME_SECOND_WRITE_FAIL %s\n", detail);
        goto cleanup;
    }
    if (DtSmokeCaptureRecord(rs422Serial, DT_FORMAT_STRING, 113U,
                             afterReset, (uint16_t)(sizeof(afterReset) - 1U),
                             0U, 0U, NULL, 0U, 5000U,
                             detail, sizeof(detail)) != 0) {
        printf("DT_RESET_RESUME_SECOND_CAPTURE_FAIL %s\n", detail);
        goto cleanup;
    }
    printf("DT_RESET_RESUME_PASS noRestartCommand=1 %s\n", detail);
    status = 0;

cleanup:
    if (started != 0) {
        if (RunCanCommand(4, (char*[]) { argv[0], "can-command", "09", "0" }) != 0) {
            printf("DT_RESET_RESUME_STOP_FAIL\n");
            status = 1;
        }
    }
    CloseHandle(rs422Serial);
    CloseHandle(appSerial);
    return status;
}

int main(int argc, char** argv)
{
    if ((argc >= 2) && (strcmp(argv[1], "phase1-stability") == 0)) {
        ReportRunConfig* config = (ReportRunConfig*)calloc(1U, sizeof(*config));
        uint32_t rounds = 100U;
        if ((config == NULL) ||
            ((argc >= 3) && ((ParseU32Token(argv[2], &rounds) != 0) ||
                             (rounds == 0U)))) {
            free(config);
            puts("PHASE1_STABILITY_USAGE phase1-stability [rounds] [AT port] [RS422 port]");
            return 1;
        }
        (void)snprintf(config->uartPort, sizeof(config->uartPort), "%s",
                       (argc >= 4) ? argv[3] : "COM47");
        (void)snprintf(config->rs422Port, sizeof(config->rs422Port), "%s",
                       (argc >= 5) ? argv[4] : "COM38");
        config->uartBaud = 921600U;
        config->spi1Index = 0;
        config->maxIterations = rounds;
        InterlockedExchange(&g_app.longRunFailures, 0);
        InterlockedExchange(&g_app.longRunIterations, 0);
        (void)LongRunThread(config);
        printf("PHASE1_STABILITY_SUMMARY rounds=%ld failures=%ld\n",
               InterlockedCompareExchange(&g_app.longRunIterations, 0, 0),
               InterlockedCompareExchange(&g_app.longRunFailures, 0, 0));
        return ((uint32_t)InterlockedCompareExchange(&g_app.longRunIterations, 0, 0) == rounds &&
                InterlockedCompareExchange(&g_app.longRunFailures, 0, 0) == 0) ? 0 : 1;
    }
    if ((argc >= 2) && (strcmp(argv[1], "selftest") == 0)) {
        return RunSelftest();
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-smoke") == 0)) {
        return RunCanSmoke();
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-v04-smoke") == 0)) {
        if ((argc > 3) || ((argc == 3) &&
            (strcmp(argv[2], "A") != 0) && (strcmp(argv[2], "B") != 0))) {
            puts("CAN_V04_USAGE can-v04-smoke [A|B]");
            return 1;
        }
        return RunCanV04Smoke((argc == 3) && (strcmp(argv[2], "B") == 0) ?
                             MIAOYUE_GUI_CAN_BUS_B : MIAOYUE_GUI_CAN_BUS_A);
    }
    if ((argc >= 2) && (strcmp(argv[1], "rs422-upload") == 0)) {
        return RunRs422Upload(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "rs422-upload-verify") == 0)) {
        return RunRs422Upload(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "tm-smoke") == 0)) {
        uint32_t expectedFrequencyHz = 506500000UL;
        if ((argc >= 3) &&
            (ParseU32Token(argv[2], &expectedFrequencyHz) != 0)) {
            printf("TM_SMOKE_BAD_FREQUENCY\n");
            return 1;
        }
        return RunTmSmoke(expectedFrequencyHz);
    }
    if ((argc >= 2) && (strcmp(argv[1], "tm-interleave-smoke") == 0)) {
        return RunTmInterleaveSmoke();
    }
    if ((argc >= 2) && (strcmp(argv[1], "rc-smoke") == 0)) {
        return RunRcSmoke();
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-tm-read") == 0)) {
        return RunCanTelemetryRead();
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-burst") == 0)) {
        return RunCanBurst();
    }
    if ((argc >= 2) && (strcmp(argv[1], "failed-smoke") == 0)) {
        return RunFailedSmoke(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-command") == 0)) {
        return RunCanCommand(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "can-raw") == 0)) {
        return RunCanRaw(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "dt-smoke") == 0)) {
        return RunDtSmoke(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "dt-reset-resume-smoke") == 0)) {
        return RunDtResetResumeSmoke(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "dt-boundary-smoke") == 0)) {
        return RunDtBoundarySmoke(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "dt-control-smoke") == 0)) {
        return RunDtControlSmoke(argc, argv);
    }
    if ((argc >= 2) && (strcmp(argv[1], "dt-telemetry-smoke") == 0)) {
        return RunDtTelemetrySmoke(argc, argv);
    }
#ifdef _WIN32
    {
        int result;
        (void)timeBeginPeriod(1U);
        result = RunGui();
        (void)timeEndPeriod(1U);
        return result;
    }
#else
    printf("Windows is required for the GUI.\n");
    return 1;
#endif
}
