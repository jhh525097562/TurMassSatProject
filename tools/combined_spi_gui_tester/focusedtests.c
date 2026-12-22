/* Included by the GUI translation unit; device I/O is mocked, log tests use temporary files. */
#define CHECK_TEST(condition) do { if (!(condition)) { \
    printf("FOCUSED SELFTEST FAIL line=%d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

/* Windows CRT tmpfile() may require access to the drive root. Use the
 * user's temporary directory and delete the file automatically on close. */
static FILE* OpenSelftestTempFile(void)
{
    char directory[MAX_PATH], path[MAX_PATH];
    DWORD length = GetTempPathA(sizeof(directory), directory);
    int fd;
    FILE* file;
    if (length == 0U || length >= sizeof(directory) ||
        GetTempFileNameA(directory, "cgt", 0U, path) == 0U) return NULL;
    fd = _open(path, _O_RDWR | _O_BINARY | _O_TEMPORARY);
    if (fd < 0) { (void)DeleteFileA(path); return NULL; }
    file = _fdopen(fd, "w+b");
    if (file == NULL) (void)_close(fd);
    return file;
}

static struct {
    uint32_t opens, transfers, writes, scans, closes;
    uint32_t length, mode, fragment, replyOffset, statusReads, printReads;
    uint32_t active, changedTotal, shortWrite, telemetryStep;
    uint32_t purges, probes, wireOffset, roleChangeAfter, spi2Fail, cancelAfterFrame;
    uint32_t elapsedMs, frameElapsedMs;
    uint32_t spi1Fail, spi1Commands, spi1Polls;
    uint8_t tx[DT_FRAME_LEN];
    uint8_t telemetry[TM_LEN];
    ByteBuffer queue;
    ByteBuffer wire;
    const char* fixedReply;
    const char* roleReply;
    char reply[UART_RESPONSE_CAPACITY];
    char commands[4096];
} mock;

static DWORD WINAPI MockTickCount(void)
{
    return mock.elapsedMs;
}

static void* MockDevOpen(int type, char* sn, int id)
{
    (void)type; (void)sn; (void)id;
    mock.opens++;
    return (void*)(intptr_t)(id + 1);
}

static BOOL MockDevClose(void* dev)
{
    (void)dev;
    mock.closes++;
    return TRUE;
}

static ErrorType MockSpiSetting(void* dev, uint8_t value)
{
    (void)dev; (void)value;
    return ErrNone;
}

static char* MockScan(int type, int* count)
{
    (void)type;
    mock.scans++;
    *count = 0;
    return NULL;
}

static ErrorType MockTransfer(void* dev, SPICK_TYPE mode, SPIFIRSTBIT_TYPE bit,
                              uint32_t length, uint8_t* tx, uint8_t* rx)
{
    (void)dev; (void)bit;
    mock.transfers++;
    mock.length = length;
    mock.mode = (uint32_t)mode;
    if (length > sizeof(mock.tx)) {
        return ErrParam;
    }
    memcpy(mock.tx, tx, length);
    memset(rx, 0, length);
    if (length == DT_FRAME_LEN) {
        uint32_t i;
        if (mock.spi2Fail || mode != FIXED_SPI2_MODE || bit != ENDIAN_MSB ||
            mock.wireOffset + length > mock.wire.length) {
            return ErrTimeOut;
        }
        for (i = 0; i < length; i++) {
            if (tx[i] != 0U) {
                return ErrParam;
            }
        }
        memcpy(rx, mock.wire.data + mock.wireOffset, length);
        mock.wireOffset += length;
        mock.elapsedMs += mock.frameElapsedMs;
        if (mock.cancelAfterFrame) {
            InterlockedExchange(&g_app.spi2Stop, 1);
        }
        return ErrNone;
    }
    if (memcmp(tx, (uint8_t[10]){0x76U, 0x25U}, 10U) == 0) mock.spi1Polls++;
    else if (tx[0] == 0x76U && tx[1] == 0x25U) mock.spi1Commands++;
    if (mock.spi1Fail) return ErrTimeOut;
    /* New wire contract: a complete reply fits in one SDK transfer. */
    if (length != 122U || bit != ENDIAN_MSB) return ErrParam;
    if (mock.telemetryStep != 0U) {
        if (mock.telemetryStep == 2U) memcpy(rx, mock.telemetry, TM_LEN);
        mock.telemetryStep++;
    }
    return ErrNone;
}

static BOOL WINAPI MockPurge(HANDLE handle, DWORD flags)
{
    (void)handle; (void)flags;
    mock.purges++;
    mock.reply[0] = '\0';
    mock.replyOffset = 0U;
    return TRUE;
}

static BOOL WINAPI MockWrite(HANDLE handle, LPCVOID data, DWORD length,
                              LPDWORD written, LPOVERLAPPED overlapped)
{
    char command[1200];
    unsigned long offset, requested;
    (void)handle; (void)overlapped;
    mock.writes++;
    *written = mock.shortWrite ? length - 1U : length;
    if (length >= sizeof(command)) {
        return FALSE;
    }
    memcpy(command, data, length);
    command[length] = '\0';
    strncat(mock.commands, command, sizeof(mock.commands) - strlen(mock.commands) - 1U);
    mock.replyOffset = 0U;
    if (strcmp(command, "AT+FPGATM\r\n") == 0) {
        mock.probes++;
    }
    if (mock.fixedReply != NULL) {
        snprintf(mock.reply, sizeof(mock.reply), "%s", mock.fixedReply);
    } else if (strcmp(command, "AT+FPGATM\r\n") == 0) {
        uint32_t total = mock.wire.length ? mock.wire.length - mock.wireOffset : mock.queue.length;
        const char* role = mock.roleReply == NULL ? "" : mock.roleReply;
        uint32_t active = mock.active; /* Continuous DT stays active after pending reaches zero. */
        if (mock.roleChangeAfter && mock.probes >= mock.roleChangeAfter) {
            role = "ROOT_IO spi1=SLAVE spi2=MASTER uart=LIN_UART baud=115200\r\n";
        }
        if (mock.changedTotal && mock.statusReads != 0U) {
            total++;
        }
        mock.statusReads++;
        snprintf(mock.reply, sizeof(mock.reply),
                 "%sFPGA active=1\r\nDT head=0x00000000 tail=0x00000000 ram=0 pending=%lu active=%lu starts=0 built=0 sent=0\r\nOK\r\n",
                  role, (unsigned long)total, (unsigned long)active);
    } else if (sscanf(command, "AT+DTPRINT=%lu,%lu", &offset, &requested) == 2) {
        uint32_t count = (offset < mock.queue.length) ? mock.queue.length - offset : 0U;
        size_t used;
        uint32_t i;
        mock.printReads++;
        if (requested > DT_QUEUE_CHUNK) {
            return FALSE;
        }
        if (count > requested) {
            count = (uint32_t)requested;
        }
        used = (size_t)snprintf(mock.reply, sizeof(mock.reply), "DT len=%lu offset=%lu count=%lu\r\n",
                                (unsigned long)mock.queue.length, offset, (unsigned long)count);
        for (i = 0U; i < count; i++) {
            used += (size_t)snprintf(mock.reply + used, sizeof(mock.reply) - used,
                                     "%s%02X", (i == 0U) ? "" : " ", mock.queue.data[offset + i]);
        }
        snprintf(mock.reply + used, sizeof(mock.reply) - used, "%sOK\r\n", count ? "\r\n" : "");
    } else {
        snprintf(mock.reply, sizeof(mock.reply), "ERROR unexpected test command\r\n");
    }
    return TRUE;
}

static BOOL WINAPI MockRead(HANDLE handle, LPVOID data, DWORD capacity,
                             LPDWORD count, LPOVERLAPPED overlapped)
{
    uint32_t remaining = (uint32_t)strlen(mock.reply) - mock.replyOffset;
    (void)handle; (void)overlapped;
    *count = 0U;
    if (remaining == 0U) {
        return FALSE;
    }
    if (remaining > mock.fragment) {
        remaining = mock.fragment;
    }
    if (remaining > capacity) {
        remaining = capacity;
    }
    memcpy(data, mock.reply + mock.replyOffset, remaining);
    mock.replyOffset += remaining;
    *count = remaining;
    return TRUE;
}

static int RunRawLogCreateChild(const char* base, const char* eventName)
{
    char path[MAX_PATH], text[64], detail[128];
    HANDLE event = OpenEventA(SYNCHRONIZE, FALSE, eventName);
    DWORD wait;
    int result;

    CHECK_TEST(GetModuleHandleA("jtool.dll") == NULL && event != NULL);
    wait = WaitForSingleObject(event, 10000U);
    CloseHandle(event);
    CHECK_TEST(wait == WAIT_OBJECT_0);
    g_uartRaw = CreateUniqueRawLog(base, path, sizeof(path));
    CHECK_TEST(g_uartRaw != NULL);
    snprintf(text, sizeof(text), "process=%lu\r\n", (unsigned long)GetCurrentProcessId());
    result = WriteRawLog(text, strlen(text));
    CHECK_TEST(FinishRawLog(result, detail, sizeof(detail)) == 0);
    CHECK_TEST(GetModuleHandleA("jtool.dll") == NULL && g_selftestSerialOpenAttempts == 0U);
    return 0;
}

static int rawFault;
static uint32_t rawCloseCalls, rawCreateCalls;

static size_t MockRawWrite(const void* data, size_t size, size_t count, FILE* file)
{
    return fwrite(data, size, (rawFault == 1 && count != 0U) ? count - 1U : count, file);
}

static int MockRawFlush(FILE* file)
{
    int result = fflush(file);
    return (rawFault == 2) ? EOF : result;
}

static int MockRawClose(FILE* file)
{
    int result = fclose(file);
    rawCloseCalls++;
    return (rawFault == 3) ? EOF : result;
}

static HANDLE WINAPI MockRawCreateDenied(LPCSTR path, DWORD access, DWORD sharing,
                                         LPSECURITY_ATTRIBUTES security, DWORD creation,
                                         DWORD attributes, HANDLE templateFile)
{
    (void)path; (void)access; (void)sharing; (void)security;
    (void)creation; (void)attributes; (void)templateFile;
    rawCreateCalls++;
    SetLastError(ERROR_ACCESS_DENIED);
    return INVALID_HANDLE_VALUE;
}

static int RunRawLogTests(void)
{
    char temp[MAX_PATH], directory[MAX_PATH], base[MAX_PATH], paths[5][MAX_PATH];
    char exe[MAX_PATH], command[3U * MAX_PATH], eventName[96];
    char detail[256], text[512], expected[64], reportPath[MAX_PATH];
    STARTUPINFOA startup = {0};
    PROCESS_INFORMATION processes[2] = {{0}};
    HANDLE event, handles[2];
    DWORD exitCode, size;
    FILE* file;
    ReportTable table = {0};
    ReportRunConfig config = {{0}, DEFAULT_UART_BAUD, 0, 1, {0}, {0}, 0, 0};
    RecordStream records = {0};
    int i, j, result, seen = 0;
    size_t length;

    size = GetTempPathA(sizeof(temp), temp);
    CHECK_TEST(size > 0U && size < sizeof(temp));
    CHECK_TEST(GetTempFileNameA(temp, "cgr", 0, directory) != 0);
    CHECK_TEST(DeleteFileA(directory) && CreateDirectoryA(directory, NULL));
    CHECK_TEST(snprintf(base, sizeof(base), "%s\\attempt_20261015_120000.log", directory) < (int)sizeof(base));
    for (i = 0; i < 3; i++) {
        g_uartRaw = CreateUniqueRawLog(base, paths[i], sizeof(paths[i]));
        CHECK_TEST(g_uartRaw != NULL);
        snprintf(text, sizeof(text), "attempt=%d\r\n", i);
        CHECK_TEST(WriteRawLog(text, strlen(text)) == 0);
        CHECK_TEST(FinishRawLog(0, detail, sizeof(detail)) == 0);
        for (j = 0; j < i; j++) {
            CHECK_TEST(strcmp(paths[i], paths[j]) != 0);
        }
    }
    CHECK_TEST(strcmp(paths[0], base) == 0);
    size = GetModuleFileNameA(NULL, exe, sizeof(exe));
    CHECK_TEST(size > 0U && size < sizeof(exe));
    snprintf(eventName, sizeof(eventName), "Local\\CombinedRawLog_%lu_%lu",
             (unsigned long)GetCurrentProcessId(), (unsigned long)GetTickCount());
    event = CreateEventA(NULL, TRUE, FALSE, eventName);
    CHECK_TEST(event != NULL && GetLastError() != ERROR_ALREADY_EXISTS);
    startup.cb = sizeof(startup);
    for (i = 0; i < 2; i++) {
        snprintf(command, sizeof(command), "\"%s\" selftest-raw-log-create \"%s\" \"%s\"", exe, base, eventName);
        CHECK_TEST(CreateProcessA(exe, command, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                                  NULL, NULL, &startup, &processes[i]));
        handles[i] = processes[i].hProcess;
        CloseHandle(processes[i].hThread);
    }
    CHECK_TEST(SetEvent(event));
    CHECK_TEST(WaitForMultipleObjects(2, handles, TRUE, 15000U) == WAIT_OBJECT_0);
    CloseHandle(event);
    for (i = 0; i < 2; i++) {
        CHECK_TEST(GetExitCodeProcess(handles[i], &exitCode) && exitCode == 0U);
        CloseHandle(handles[i]);
        snprintf(paths[i + 3], sizeof(paths[i + 3]), "%.*s_%d.log", (int)strlen(base) - 4, base, i + 3);
    }
    for (i = 0; i < 5; i++) {
        file = fopen(paths[i], "rb");
        CHECK_TEST(file != NULL);
        length = fread(text, 1U, sizeof(text) - 1U, file);
        text[length] = '\0';
        CHECK_TEST(feof(file) && !ferror(file) && fclose(file) == 0);
        if (i < 3) {
            snprintf(expected, sizeof(expected), "attempt=%d\r\n", i);
            CHECK_TEST(strcmp(text, expected) == 0);
        } else {
            for (j = 0; j < 2; j++) {
                snprintf(expected, sizeof(expected), "process=%lu\r\n", (unsigned long)processes[j].dwProcessId);
                if (strcmp(text, expected) == 0) {
                    CHECK_TEST((seen & (1 << j)) == 0);
                    seen |= 1 << j;
                    break;
                }
            }
            CHECK_TEST(j < 2);
        }
        CHECK_TEST(DeleteFileA(paths[i]));
    }
    CHECK_TEST(seen == 3);
    printf("FOCUSED PASS raw log collisions: existing files preserved, repeated and concurrent process attempts use distinct files\n");

    g_rawWrite = MockRawWrite;
    g_rawFlush = MockRawFlush;
    g_rawClose = MockRawClose;
    mock.active = mock.changedTotal = mock.queue.length = 0U;
    mock.fixedReply = NULL;
    mock.fragment = 7U;
    for (i = 1; i <= 4; i++) {
        g_rawLogFailed = rawFault = 0;
        rawCloseCalls = mock.writes = mock.transfers = mock.statusReads = 0U;
        g_uartRaw = OpenSelftestTempFile();
        CHECK_TEST(g_uartRaw != NULL);
        if (i <= 2) {
            rawFault = i;
            CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT", detail, sizeof(detail)) < 0);
            CHECK_TEST(strstr(detail, "raw log") != NULL && mock.writes == 0U);
            rawFault = 0;
            CHECK_TEST(SerialSendLine((HANDLE)1, "AT") < 0 && mock.writes == 0U);
            InterlockedExchange(&g_app.reportRunActive, 1);
            CHECK_TEST(ReportStopRequested());
            CHECK_TEST(ReportSendSpi1WithHandle((void*)1, 0x09U, "1", detail, sizeof(detail)) < 0);
            CHECK_TEST(mock.transfers == 0U);
            InterlockedExchange(&g_app.reportRunActive, 0);
        } else {
            CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) == 0);
            CHECK_TEST(strstr(detail, "UART QUEUE complete") != NULL);
            rawFault = (i == 3) ? 3 : 2;
        }
        CHECK_TEST(FinishRawLog(0, detail, sizeof(detail)) < 0);
        CHECK_TEST(g_rawLogFailed && g_uartRaw == NULL && rawCloseCalls == 1U);
        CHECK_TEST(strstr(detail, "incomplete") != NULL && strstr(detail, "UART QUEUE complete") == NULL);
    }
    for (i = 1; i <= 2; i++) {
        g_rawLogFailed = rawFault = 0;
        rawCloseCalls = 0U;
        g_uartRaw = OpenSelftestTempFile();
        CHECK_TEST(g_uartRaw != NULL);
        mock.fixedReply = "OK\r\n";
        CHECK_TEST(SerialSendLine((HANDLE)1, "AT") == 0);
        rawFault = i;
        CHECK_TEST(ReadUartResponse((HANDLE)1, "OK", text, sizeof(text), detail, sizeof(detail)) < 0);
        CHECK_TEST(strstr(detail, "raw log") != NULL && mock.replyOffset > 0U);
        CHECK_TEST(FinishRawLog(0, detail, sizeof(detail)) < 0 && rawCloseCalls == 1U);
    }
    snprintf(reportPath, sizeof(reportPath), "%s\\incomplete.md", directory);
    CHECK_TEST(ReportWriteMarkdown(reportPath, &table, &config) == 0);
    file = fopen(reportPath, "rb");
    CHECK_TEST(file != NULL);
    seen = 0;
    while (fgets(text, sizeof(text), file) != NULL) {
        if (strstr(text, "FAILED: raw log write/flush/close failed; run incomplete") != NULL) {
            seen = 1;
        }
    }
    CHECK_TEST(seen && !ferror(file) && fclose(file) == 0);
    CHECK_TEST(DeleteFileA(reportPath) && RemoveDirectoryA(directory));
    g_rawLogFailed = rawFault = 0;
    for (result = -1; result <= 1; result++) {
        g_uartRaw = OpenSelftestTempFile();
        CHECK_TEST(g_uartRaw != NULL);
        snprintf(detail, sizeof(detail), "original outcome");
        CHECK_TEST(WriteRawLog("retained\r\n", 10U) == 0);
        CHECK_TEST(FinishRawLog(result, detail, sizeof(detail)) == result);
        CHECK_TEST(!g_rawLogFailed && g_uartRaw == NULL && strcmp(detail, "original outcome") == 0);
    }
    printf("FOCUSED PASS raw log failures: partial writes, flush/close errors, sticky failure, RX rejection, incomplete queue/report results\n");

    g_rawCreateFile = MockRawCreateDenied;
    mock.opens = mock.transfers = mock.writes = mock.scans = rawCreateCalls = 0U;
    snprintf(config.uartPort, sizeof(config.uartPort), "%s", DEFAULT_UART_PORT);
    for (i = 0; i < 3; i++) {
        ReportRunConfig* run = (ReportRunConfig*)malloc(sizeof(*run));
        CHECK_TEST(run != NULL);
        *run = config;
        InterlockedExchange(&g_app.uartBusy, 1);
        if (i == 0) {
            InterlockedExchange(&g_app.reportRunActive, 1);
            CHECK_TEST(ReportRunThread(run) != 0U);
            CHECK_TEST(g_app.reportRunActive == 0 && g_app.reportStop == 0);
        } else if (i == 1) {
            InterlockedExchange(&g_app.queueReadActive, 1);
            CHECK_TEST(QueueReadThread(run) != 0U);
            CHECK_TEST(g_app.queueReadActive == 0 && g_app.queueStop == 0);
        } else {
            run->rootProfile = ROOT_PROFILE_TEST;
            InterlockedExchange(&g_app.rootProfileSelected, ROOT_PROFILE_TEST);
            InterlockedExchange(&g_app.spi2Run, 1);
            CHECK_TEST(Spi2MonitorThread(run) != 0U);
            CHECK_TEST(g_app.spi2Run == 0 && g_app.spi2Stop == 0);
            InterlockedExchange(&g_app.rootProfileSelected, ROOT_PROFILE_PRODUCTION);
        }
        CHECK_TEST(g_app.uartBusy == 0 && g_uartRaw == NULL && g_rawLogFailed);
        CHECK_TEST(mock.opens == 0U && mock.transfers == 0U && mock.writes == 0U && mock.scans == 0U);
        CHECK_TEST(g_selftestSerialOpenAttempts == 0U && GetModuleHandleA("jtool.dll") == NULL);
    }
    CHECK_TEST(rawCreateCalls == 3U);
    g_rawCreateFile = CreateFileA;
    g_rawWrite = fwrite; g_rawFlush = fflush; g_rawClose = fclose;
    g_rawLogFailed = 0;
    mock.fixedReply = NULL;
    free(records.pending.data);
    free(records.pendingFrames.data);
    printf("FOCUSED PASS raw log creation failure: report/queue/monitor abort before SDK or UART I/O and release ownership\n");
    return 0;
}

static int RunRootProfileTests(void)
{
    static const char* const badRoles[] = {
        "",
        "test_spi raw SPI2 slave mode=1\r\n",
        "ROOT_IO spi1=SLAVE spi2=MASTER uart=LIN_UART baud=115200\r\n",
        "ROOT_IO spi1=SLAVE spi2=SLAVE uart=SCI_UART baud=115200\r\n",
        "ROOT_IO spi1=MASTER spi2=SLAVE uart=LIN_UART baud=115200\r\n",
        "ROOT_IO spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=1000000\r\n",
        "prefix " ROOT_TEST_ROLE_LINE "\r\n",
        ROOT_TEST_ROLE_LINE " extra\r\n",
        ROOT_TEST_ROLE_LINE "\r\n" ROOT_TEST_ROLE_LINE "\r\n",
        ROOT_TEST_ROLE_LINE "\r\nROOT_IO spi1=SLAVE spi2=MASTER uart=LIN_UART baud=115200\r\n",
        ROOT_TEST_ROLE_LINE "\r\nERROR role unavailable\r\n"
    };
    ReportRunConfig config = {{0}, DEFAULT_UART_BAUD, 0, 1, {0}, {0}, ROOT_PROFILE_TEST, 1};
    Spi2Session session = {&config, (HANDLE)1, NULL, 0U, 0U};
    ReportTable table = {0};
    ByteBuffer records = {0};
    uint8_t payload[512], frame[DT_FRAME_LEN], saved[DT_FRAME_LEN * 2U];
    char detail[256], response[1024];
    uint32_t i, j, offset, total, writes;
    int result;

    CHECK_TEST(FIXED_SPI2_MODE == LOW_1EDG && (int)FIXED_SPI2_MODE == 0);
    mock.opens = mock.closes = mock.transfers = mock.writes = mock.probes = mock.purges = 0U;
    mock.queue.length = 0U;
    mock.roleReply = ROOT_TEST_ROLE_LINE "\r\n";
    mock.fixedReply = NULL;
    mock.fragment = 3U;
    mock.active = 1U;
    g_uartRaw = OpenSelftestTempFile();
    CHECK_TEST(g_uartRaw != NULL);
    InterlockedExchange(&g_app.spi2Run, 1);
    InterlockedExchange(&g_app.uartBusy, 1);
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    InterlockedExchange(&g_app.rootProfileSelected, ROOT_PROFILE_TEST);
    config.rootProfile = ROOT_PROFILE_PRODUCTION;
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    config.rootProfile = ROOT_PROFILE_TEST;
    config.uartBaud = 1000000U;
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    config.uartBaud = DEFAULT_UART_BAUD;
    config.spi1Index = 1;
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    config.spi1Index = 0;
    InterlockedExchange(&g_app.uartBusy, 0);
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    InterlockedExchange(&g_app.uartBusy, 1);
    InterlockedExchange(&g_app.spi2Stop, 1);
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    InterlockedExchange(&g_app.spi2Stop, 0);
    CHECK_TEST(mock.opens == 0U && mock.transfers == 0U && mock.writes == 0U);
    for (i = 0U; i < sizeof(badRoles) / sizeof(badRoles[0]); i++) {
        snprintf(response, sizeof(response), "%sDT head=0 pending=0 active=1 starts=0\r\nOK\r\n", badRoles[i]);
        mock.fixedReply = response;
        CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
        CHECK_TEST(mock.opens == 0U && mock.transfers == 0U);
    }
    mock.fixedReply = ROOT_TEST_ROLE_LINE "\r\nOK\r\n"; /* No DT status. */
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    snprintf(mock.reply, sizeof(mock.reply), "%s\r\nOK\r\n", ROOT_TEST_ROLE_LINE);
    mock.fixedReply = "OK\r\n"; /* A queued old banner cannot authorize the fresh response. */
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == NULL);
    CHECK_TEST(mock.opens == 0U && mock.transfers == 0U && mock.purges == mock.probes);
    mock.fixedReply = NULL;
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, &session) == (void*)2);
    CHECK_TEST(SpiWriteReadLocked(session.device, FIXED_SPI2_MODE, ENDIAN_MSB, DT_FRAME_LEN, payload, frame) != ErrNone);
    CHECK_TEST(SpiWriteReadLocked(session.device, FIXED_SPI1_MODE, ENDIAN_MSB, SPI1_TRANSFER_LEN, payload, frame) != ErrNone);
    mock.roleReply = badRoles[2];
    CHECK_TEST(ReadRootSpi2Frame(&session, frame, detail, sizeof(detail)) < 0 && mock.transfers == 0U);
    CHECK_TEST(g_DevClose(session.device));
    session.device = g_spi2DeviceHandle = NULL;
    CHECK_TEST(FinishRawLog(0, detail, sizeof(detail)) == 0);
    printf("FOCUSED PASS ROOT role gates: production/raw/wrong/duplicate/stale roles blocked; fresh LIN proof required before SPI2 open and every transfer\n");

    mock.roleReply = ROOT_TEST_ROLE_LINE "\r\n";
    mock.fragment = 19U;
    for (i = 0U; i < 128U; i++) {
        for (j = 0U; j < sizeof(payload); j++) {
            payload[j] = (uint8_t)('A' + ((i * 512U + j) % 26U));
        }
        BuildDtRecord(&records, i, DT_FORMAT_BINARY, 0x7EU, payload, sizeof(payload));
    }
    for (offset = 0U, i = 0U; offset < records.length; offset += DT_FRAME_DATA_LEN, i++) {
        uint32_t length = records.length - offset;
        if (length > DT_FRAME_DATA_LEN) { length = DT_FRAME_DATA_LEN; }
        BuildDtFrame(frame, (uint16_t)i, records.data + offset, (uint16_t)length);
        CHECK_TEST(BufferAppend(&mock.wire, frame, sizeof(frame)) == 0);
    }
    free(records.data);
    records.data = NULL;
    records.length = records.capacity = 0U;
    total = mock.wire.length;
    memcpy(saved, mock.wire.data, sizeof(saved));
    for (i = 0U; i < 11U; i++) {
        memcpy(mock.wire.data, saved, sizeof(saved));
        mock.wire.length = total;
        mock.wireOffset = mock.opens = mock.closes = mock.transfers = mock.probes = mock.purges = 0U;
        mock.roleChangeAfter = mock.spi2Fail = mock.cancelAfterFrame = 0U;
        mock.commands[0] = '\0';
        mock.elapsedMs = 0U;
        mock.frameElapsedMs = (i == 0U) ? 720U : (i == 10U) ? 60000U : 0U;
        g_tickCount = (mock.frameElapsedMs != 0U) ? MockTickCount : GetTickCount;
        InterlockedExchange(&g_app.spi2Stop, 0);
        if (i == 1U) { mock.wire.data[511] ^= 1U; }
        if (i == 2U) {
            mock.wire.data[DT_FRAME_LEN + 7U] ^= 1U;
            WriteBe16(mock.wire.data + 2U * DT_FRAME_LEN - 2U, DtFrameChecksum(mock.wire.data + DT_FRAME_LEN));
        }
        if (i == 3U || i == 9U) {
            mock.wire.data[i == 3U ? 16U : 12U] ^= 1U;
            WriteBe16(mock.wire.data + DT_FRAME_LEN - 2U, DtFrameChecksum(mock.wire.data));
        }
        if (i == 4U) { mock.wire.length = DT_FRAME_LEN; }
        if (i == 5U) { mock.roleChangeAfter = 3U; }
        if (i == 6U) { mock.spi2Fail = 1U; }
        if (i == 7U) { mock.cancelAfterFrame = 1U; }
        g_rawLogFailed = 0;
        g_uartRaw = OpenSelftestTempFile();
        CHECK_TEST(g_uartRaw != NULL);
        result = CaptureRootSpi2(&session, detail, sizeof(detail));
        g_tickCount = GetTickCount;
        mock.frameElapsedMs = 0U;
        CHECK_TEST(mock.opens == 1U && mock.closes == 1U && session.device == NULL && g_spi2DeviceHandle == NULL);
        CHECK_TEST(mock.length == DT_FRAME_LEN && mock.mode == 0U);
        CHECK_TEST(mock.purges == mock.probes && !strstr(mock.commands, "DTCLEAR") &&
                   !strstr(mock.commands, "DTFILL") && !strstr(mock.commands, "DTWRITE"));
        if (i == 0U || i == 8U) {
            CHECK_TEST(result == 0 && strstr(detail, "SPI2 WIRE DTFILL64K PASS") != NULL);
            CHECK_TEST(mock.transfers == total / DT_FRAME_LEN && mock.probes == mock.transfers + 2U);
            CHECK_TEST(session.pending == 0U && session.active == 1U);
        } else {
            CHECK_TEST(result < 0 && strstr(detail, "PASS") == NULL);
        }
        if (i == 5U || i == 7U) { CHECK_TEST(mock.transfers == 1U); }
        if (i == 0U) {
            CHECK_TEST(mock.transfers == 133U && mock.elapsedMs == 95760U);
            CHECK_TEST(mock.elapsedMs > DT_QUEUE_TIMEOUT_MS && mock.elapsedMs < SPI2_WIRE_TIMEOUT_MS);
        }
        if (i == 10U) {
            CHECK_TEST(mock.elapsedMs == SPI2_WIRE_TIMEOUT_MS && mock.transfers == 3U);
            CHECK_TEST(session.pending > 0U && strstr(detail, "180-second capture limit") != NULL);
        }
        if (i == 8U) { rawFault = 3; g_rawClose = MockRawClose; }
        result = FinishRawLog(result, detail, sizeof(detail));
        if (i == 8U) {
            CHECK_TEST(result < 0 && strstr(detail, "incomplete") && !strstr(detail, "PASS"));
            rawFault = 0; g_rawClose = fclose;
        }
    }
    InterlockedExchange(&g_app.spi2Stop, 0);
    mock.cancelAfterFrame = mock.roleChangeAfter = mock.spi2Fail = 0U;
    config.verifyPattern = 0;
    BuildDtRecord(&records, 0U, DT_FORMAT_STRING, 3U, (const uint8_t*)"hello", 5U);
    BuildDtFrame(mock.wire.data, 7U, records.data, (uint16_t)records.length);
    mock.wire.length = DT_FRAME_LEN;
    mock.wireOffset = 0U;
    g_rawLogFailed = 0;
    g_uartRaw = OpenSelftestTempFile();
    CHECK_TEST(g_uartRaw != NULL);
    CHECK_TEST(CaptureRootSpi2(&session, detail, sizeof(detail)) == 0);
    CHECK_TEST(strstr(detail, "capture complete") && !strstr(detail, "PASS"));
    CHECK_TEST(FinishRawLog(0, detail, sizeof(detail)) == 0);
    free(records.data);
    free(mock.wire.data);
    memset(&mock.wire, 0, sizeof(mock.wire));
    printf("FOCUSED PASS ROOT test SPI2: mode 0 full 512-byte frames, 64KiB wire payload, checksum/sequence/content/truncation failures, role revocation, cancellation, close failure\n");
    printf("FOCUSED PASS SPI2 timing: 133 frames complete at simulated 95.76 seconds with pending=0 active=1; 180-second cutoff fails incomplete capture\n");

    writes = mock.writes;
    ToggleQueueRead();
    StartReportTests();
    CHECK_TEST(g_app.queueReadActive == 0 && g_app.reportRunActive == 0);
    InterlockedExchange(&g_app.spi2Run, 0);
    StartSpi2Monitor();
    CHECK_TEST(g_app.spi2Thread == NULL && g_app.spi2Run == 0);
    CHECK_TEST(ReportRunDtScenario(&config, (void*)1, (HANDLE)1, 0, 0, "AT+DTWRITE=H,1,AA",
                                  0, 0, 2, 1, payload, 1, detail, sizeof(detail)) == 1);
    ReportTableAdd(&table, "DT-01", "wire", "PASS", "UART QUEUE/local counters");
    CHECK_TEST(table.pass == 0U && table.skip == 1U && mock.writes == writes);
    g_app.spi2Thread = CreateEventA(NULL, TRUE, FALSE, NULL);
    CHECK_TEST(g_app.spi2Thread != NULL && !WorkersFinished());
    CHECK_TEST(SetEvent(g_app.spi2Thread) && WorkersFinished());
    CloseHandle(g_app.spi2Thread);
    g_app.spi2Thread = NULL;
    InterlockedExchange(&g_app.uartBusy, 0);
    InterlockedExchange(&g_app.rootProfileSelected, ROOT_PROFILE_PRODUCTION);
    CHECK_TEST(GetModuleHandleA("jtool.dll") == NULL && g_selftestSerialOpenAttempts == 0U);
    mock.roleReply = NULL;
    printf("FOCUSED PASS ROOT resource safety: monitor/queue/report UART exclusion, worker close wait, report gaps SKIP in both profiles, zero real device access\n");
    return 0;
}

static int RunSpi1PollingTests(void)
{
    Spi1PollState state = {0};
    const uint8_t poll[122] = {0x76U, 0x25U};
    uint8_t tx[TM_LEN], request;
    uint32_t length, transfers, commands;
    char detail[128];
    memset(&g_app.spi1Queue, 0, sizeof(g_app.spi1Queue));
    InitializeCriticalSection(&g_app.spi1QueueLock);
    g_app.spi1QueueLockReady = 1;
    g_tickCount = MockTickCount;
    mock.transfers = mock.spi1Commands = mock.spi1Fail = mock.spi1Polls = 0U;
    memset(mock.telemetry, 0, sizeof(mock.telemetry));
    mock.telemetry[0] = 0xEBU; mock.telemetry[1] = 0x90U;
    mock.telemetry[23] = 17U;
    mock.telemetry[121] = Checksum8(mock.telemetry, 2U, 120U);
    InterlockedExchange(&g_app.spi1TelemetryEnabled, 1);
    state.lastRequestMs = 100U;
    mock.elapsedMs = 1099U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == 0U);
    mock.elapsedMs = 1100U; mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1 && mock.transfers == 1U);
    CHECK_TEST(mock.length == 122U && memcmp(mock.tx, poll, 122) == 0);
    CHECK_TEST(!memcmp(state.telemetry, mock.telemetry, TM_LEN) && state.frameCount == 1U);
    CHECK_TEST(mock.spi1Polls == 1U && mock.spi1Commands == 0U);
    mock.elapsedMs = 1120U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == 1U);

    CHECK_TEST(BuildGuiCommandFromText(0x09U, "1", tx, &length, &request, detail, sizeof(detail)) == 0);
    CHECK_TEST(QueueSpi1Command(&g_app.spi1Queue, tx, length, 0U, request) == 0);
    mock.elapsedMs = 1500U; mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1 && mock.spi1Commands == 1U);
    CHECK_TEST(state.lastRequestMs == 1500U && memcmp(mock.tx, tx, 122) == 0);
    CHECK_TEST(mock.transfers == 2U && state.frameCount == 2U);
    mock.elapsedMs = 2499U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == 2U);
    mock.elapsedMs = 2500U; mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1 && mock.transfers == 3U);
    CHECK_TEST(memcmp(mock.tx, poll, 122) == 0 && mock.spi1Polls == 2U);

    InterlockedExchange(&g_app.spi1TelemetryEnabled, 0);
    mock.elapsedMs = 5000U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == 3U);
    CHECK_TEST(QueueSpi1Command(&g_app.spi1Queue, tx, length, 0U, request) == 0);
    mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1 && mock.transfers == 4U);

    /* Corrupt or absent snapshot ends the transaction: never send dummy reads
     * and never replay a command that the board may already have executed. */
    CHECK_TEST(QueueSpi1Command(&g_app.spi1Queue, tx, length, 0U, request) == 0);
    mock.telemetryStep = 2U; mock.telemetry[121] ^= 1U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == -1);
    mock.telemetry[121] ^= 1U;
    commands = mock.spi1Commands; transfers = mock.transfers;
    mock.elapsedMs += 20U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0);
    CHECK_TEST(mock.transfers == transfers && mock.spi1Commands == commands);
    InterlockedExchange(&g_app.spi1TelemetryEnabled, 1);
    mock.elapsedMs += 1000U; mock.telemetryStep = 0U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == -1);
    transfers = mock.transfers;
    mock.elapsedMs += 20U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == transfers);

    CHECK_TEST(QueueSpi1Command(&g_app.spi1Queue, tx, length, 0U, request) == 0);
    mock.spi1Fail = 1U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == -1);
    mock.spi1Fail = 0U;
    CHECK_TEST(QueueSpi1Command(&g_app.spi1Queue, tx, length, 0U, request) == 0);
    mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1);

    /* Timer wrap still respects the 1-second idle period. */
    state.lastRequestMs = UINT32_MAX - 500U;
    transfers = mock.transfers;
    mock.elapsedMs = state.lastRequestMs + 999U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 0 && mock.transfers == transfers);
    mock.elapsedMs++; mock.telemetryStep = 2U;
    CHECK_TEST(Spi1MonitorStep(&state, (void*)1) == 1 && mock.transfers == transfers + 1U);
    CHECK_TEST(memcmp(mock.tx, poll, 122) == 0);
    g_tickCount = GetTickCount;
    mock.telemetryStep = 0U;
    DeleteCriticalSection(&g_app.spi1QueueLock);
    g_app.spi1QueueLockReady = 0;
    printf("FOCUSED PASS SPI1 single 122-byte exchange: preloaded TM, 1s poll, timer reset, TM toggle, checksum/SDK failure, no dummy clocks/replay, timer wrap\n");
    return 0;
}

static int RunFocusedTests(void)
{
    char text[512], detail[256], rawText[4096];
    uint8_t tx[TM_LEN], bytes[DT_QUEUE_CHUNK], payload[512];
    uint8_t request;
    uint32_t length, count, active, total, seconds, n, i;
    RecordStream records = {0};
    ReportRunConfig config = {{0}, DEFAULT_UART_BAUD, 0, 1, {0}, {0}, 0, 0};
    ReportRunConfig* loop;
    ReportTable table = {0};
    HWND parent, combo;
    static const char* const wireIds[] = {
        "TC-09", "TC-13", "DT-01", "DT-02", "DT-03", "DT-04", "ER-05", "ER-07",
        "FL-01", "FL-05", "FL-06", "FL-07", "FL-12"
    };

    memset(&mock, 0, sizeof(mock));
    CHECK_TEST(GetModuleHandleA("jtool.dll") == NULL);
    snprintf(config.uartPort, sizeof(config.uartPort), "%s", DEFAULT_UART_PORT);
    mock.fragment = 1U;
    g_DevOpen = MockDevOpen;
    g_DevClose = MockDevClose;
    g_SPIWriteRead = MockTransfer;
    g_JSPISetVio = MockSpiSetting;
    g_JSPISetSpeed = MockSpiSetting;
    g_DevicesScan = MockScan;
    g_serialRead = MockRead;
    g_serialWrite = MockWrite;
    g_serialPurge = MockPurge;

    /* Guarded paths receive valid-looking resources: absence of hardware is not the guard. */
    CHECK_TEST(ReportCaptureExpectedDtRecord((void*)1, 1, 0, 0, 2, 1, bytes, 1, detail, sizeof(detail)) == 1);
    CHECK_TEST(ReportRunDtScenario(&config, (void*)1, (HANDLE)1, 0, 0,
                                   "AT+DTWRITE=H,1,AA", 0, 0, 2, 1, bytes, 1, detail, sizeof(detail)) == 1);
    StartSpi2Monitor();
    CHECK_TEST(g_app.spi2Thread == NULL && g_app.spi2Run == 0);
    loop = (ReportRunConfig*)malloc(sizeof(*loop));
    CHECK_TEST(loop != NULL);
    *loop = config;
    CHECK_TEST(Spi2MonitorThread(loop) != 0U);
    CHECK_TEST(OpenSpiDevice(1, WM_APP_LOG_SPI2, NULL) == NULL);
    loop = (ReportRunConfig*)malloc(sizeof(*loop));
    CHECK_TEST(loop != NULL);
    *loop = config;
    CHECK_TEST(LongRunThread(loop) == 0);
    ToggleLongRun();
    ReportRunDtRows(&table, &config, (void*)1, (HANDLE)1, 0, 0);
    ReportRunTc12Tc13Rows(&table, &config, NULL, (HANDLE)1, 0, 0);
    InterlockedExchange(&g_app.longRunIterations, 999);
    ReportRunErAndFlowRows(&table, &config, NULL, (HANDLE)1, 0, 0);
    CHECK_TEST(mock.opens == 0U && mock.transfers == 0U && mock.writes == 0U && mock.scans == 0U);
    CHECK_TEST(g_selftestSerialOpenAttempts == 0U);
    for (i = 0U; i < sizeof(wireIds) / sizeof(wireIds[0]); i++) {
        const ReportRow* row;
        ReportTableAddIfMissing(&table, wireIds[i], "wire", "PASS", "UART QUEUE decoded / local counter success");
        row = ReportTableFindRow(&table, wireIds[i]);
        CHECK_TEST(row != NULL && strcmp(row->result, "SKIP") == 0);
        CHECK_TEST(strstr(row->detail, "not implemented for DMA capture") != NULL);
    }
    CHECK_TEST(table.pass == 0U);
    printf("FOCUSED PASS unsupported SPI2 paths: zero SDK opens/transfers, UART opens/writes; wire rows SKIP\n");

    /* Exercise every allowed manual length through the common builder and both report send paths. */
    for (n = 1U; n <= SPI1_TRANSFER_LEN; n++) {
        size_t used = 0U;
        for (i = 0U; i < n; i++) {
            used += (size_t)snprintf(text + used, sizeof(text) - used, "%s%02X", i ? " " : "", (unsigned)(i ^ 0xA5U));
        }
        memset(tx, 0xCC, sizeof(tx));
        CHECK_TEST(BuildGuiCommandFromText(GUI_COMMAND_MANUAL_RAW, text, tx, &length, &request, detail, sizeof(detail)) == 0);
        CHECK_TEST(length == SPI1_TRANSFER_LEN && request == 0U);
        for (i = 0U; i < SPI1_TRANSFER_LEN; i++) {
            CHECK_TEST(tx[i] == ((i < n) ? (uint8_t)(i ^ 0xA5U) : 0U));
        }
        CHECK_TEST(ReportSendManualSpi1WithHandle((void*)1, text, detail, sizeof(detail)) == 0);
        CHECK_TEST(mock.length == SPI1_TRANSFER_LEN && mock.mode == 0U && memcmp(mock.tx, tx, SPI1_TRANSFER_LEN) == 0);
        CHECK_TEST(ReportSendPaddedManualSpi1WithHandle((void*)1, text, detail, sizeof(detail)) == 0);
        CHECK_TEST(mock.length == SPI1_TRANSFER_LEN && memcmp(mock.tx, tx, SPI1_TRANSFER_LEN) == 0);
    }
    CHECK_TEST(UnixToDtSeconds(DT_EPOCH_UNIX_OFFSET - 1, &seconds) < 0);
    CHECK_TEST(UnixToDtSeconds(-1, &seconds) < 0);
    CHECK_TEST(UnixToDtSeconds(DT_EPOCH_UNIX_OFFSET, &seconds) == 0 && seconds == 0U);
    CHECK_TEST(UnixToDtSeconds(DT_EPOCH_UNIX_OFFSET + 556369297LL, &seconds) == 0 && seconds == 556369297U);
    CHECK_TEST(UnixToDtSeconds(DT_EPOCH_UNIX_OFFSET + UINT32_MAX, &seconds) == 0 && seconds == UINT32_MAX);
    CHECK_TEST(UnixToDtSeconds(DT_EPOCH_UNIX_OFFSET + (int64_t)UINT32_MAX + 1, &seconds) < 0);
    CHECK_TEST(ParseU32Token("4294967296", &seconds) < 0 && ParseU32Token("-1", &seconds) < 0);

    /* Actual Send handler, with hidden standard controls only; no RunGui or USB scan. */
    parent = CreateWindowExA(0, "STATIC", "selftest", 0, 0, 0, 1, 1, NULL, NULL, GetModuleHandleA(NULL), NULL);
    CHECK_TEST(parent != NULL);
    combo = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 100, 100, parent, NULL, GetModuleHandleA(NULL), NULL);
    g_app.spi1Device = combo;
    SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)"mock");
    SendMessageA(combo, CB_SETCURSEL, 0, 0);
    g_app.cmdSelect = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | CBS_DROPDOWNLIST, 0, 0, 100, 100, parent, NULL, GetModuleHandleA(NULL), NULL);
    for (i = 0; i < 15; i++) {
        SendMessageA(g_app.cmdSelect, CB_ADDSTRING, 0, (LPARAM)"command");
    }
    SendMessageA(g_app.cmdSelect, CB_SETCURSEL, 8, 0);
    g_app.cmdParams = CreateWindowExA(0, "EDIT", "1", WS_CHILD, 0, 0, 100, 20, parent, NULL, GetModuleHandleA(NULL), NULL);
    InterlockedExchange(&g_app.spi1TelemetryEnabled, 1);
    mock.opens = mock.transfers = 0U;
    memset(mock.telemetry, 0, sizeof(mock.telemetry));
    mock.telemetry[0] = 0xEBU; mock.telemetry[1] = 0x90U;
    mock.telemetry[121] = Checksum8(mock.telemetry, 2U, 120U);
    mock.telemetryStep = 2U;
    SendSpi1Command();
    CHECK_TEST(mock.opens == 1U && mock.transfers == 1U && mock.length == SPI1_TRANSFER_LEN && mock.tx[2] == 0x09U);
    CHECK_TEST(g_app.spi1TelemetryEnabled == 1 && g_app.spi2CaptureRequest == 0 && g_app.spi1SuspendForSpi2 == 0);
    InitializeCriticalSection(&g_app.spi1QueueLock);
    g_app.spi1QueueLockReady = 1;
    InterlockedExchange(&g_app.spi1Run, 1);
    SendSpi1Command();
    CHECK_TEST(mock.opens == 1U && mock.transfers == 1U && g_app.spi1Queue.pending == 1);
    CHECK_TEST(g_app.spi1Queue.txLength == SPI1_TRANSFER_LEN && g_app.spi1Queue.requestSpi2Capture == 0U && g_app.spi1TelemetryEnabled == 1);
    InterlockedExchange(&g_app.spi1Run, 0);
    DeleteCriticalSection(&g_app.spi1QueueLock);
    g_app.spi1QueueLockReady = 0;
    DestroyWindow(parent);
    g_app.spi1Device = g_app.cmdSelect = g_app.cmdParams = NULL;
    memset(mock.telemetry, 0, sizeof(mock.telemetry));
    mock.telemetry[0] = 0xEBU; mock.telemetry[1] = 0x90U; mock.telemetry[20] = 7U;
    mock.telemetry[121] = Checksum8(mock.telemetry, 2U, 120U);
    mock.telemetryStep = 2U;
    mock.transfers = 0U;
    count = mock.spi1Polls;
    CHECK_TEST(ReportReadTelemetryWithHandle((void*)1, tx, detail, sizeof(detail)) == 0);
    CHECK_TEST(mock.transfers == 1U && memcmp(tx, mock.telemetry, TM_LEN) == 0);
    CHECK_TEST(mock.spi1Polls == count + 1U && memcmp(mock.tx, (uint8_t[122]){0x76U, 0x25U}, 122) == 0);
    mock.telemetryStep = 0U;
    count = mock.transfers;
    CHECK_TEST(ReportReadTelemetryWithHandle((void*)1, tx, detail, sizeof(detail)) < 0);
    CHECK_TEST(mock.transfers == count + 1U);
    printf("FOCUSED PASS manual 1..122 transfer padding/checksum, CMD_09 independence, idle/single-transfer telemetry, 2009 UTC bounds\n");

    mock.fixedReply = "echo OK text\r\nO";
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT", detail, sizeof(detail)) < 0);
    mock.fixedReply = "AT\r\nO" "K\r\n";
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT", detail, sizeof(detail)) == 0);
    mock.fixedReply = "unrelated OK\r\nERROR DTPRINT read\r\nOK\r\n";
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT+DTPRINT=0,512", detail, sizeof(detail)) < 0);
    mock.fixedReply = "DTCLEAR OK\r\n";
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT+DTCLEAR", detail, sizeof(detail)) == 0);
    mock.fixedReply = "OK\r\n";
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT+DTCLEAR", detail, sizeof(detail)) < 0);
    mock.shortWrite = 1U;
    CHECK_TEST(ReportSendAtAndWaitOk((HANDLE)1, "AT", detail, sizeof(detail)) < 0);
    mock.shortWrite = 0U;
    memset(text, 'A', sizeof(text));
    text[sizeof(text) - 1U] = '\0';
    mock.fixedReply = text;
    CHECK_TEST(SerialSendLine((HANDLE)1, "AT") == 0);
    CHECK_TEST(ReadUartResponse((HANDLE)1, "OK", rawText, 64U, detail, sizeof(detail)) < 0);
    CHECK_TEST(strstr(detail, "exceeds") != NULL);
    mock.fixedReply = "log log log\r\nRC OK CMD_CC utcSeconds=54298897 milliseconds=500\r\n";
    CHECK_TEST(SerialSendLine((HANDLE)1, "AT") == 0);
    CHECK_TEST(ReportReadUartUntilContains((HANDLE)1, "RC OK CMD_CC utcSeconds=54298897 milliseconds=500", detail, sizeof(detail)) == 0);
    mock.fixedReply = NULL;
    CHECK_TEST(ParseQueueStatus("FPGA active=1\r\nDT head=0 tail=0 ram=0 pending=3 active=0 starts=0\r\nOK\r\n", &total, &active) == 0 && total == 3 && active == 0);
    CHECK_TEST(ParseQueueStatus("DT head=0 pending=1 inactive=0\r\nOK\r\n", &total, &active) < 0);
    CHECK_TEST(ParseQueueStatus("DT head=0 pending=1 active=0 active=1\r\nOK\r\n", &total, &active) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=0 count=3\r\n1A 2B 3C\r\nOK\r\n", 0, 512, 3, bytes, &count) == 0 && count == 3 && bytes[0] == 0x1A && bytes[2] == 0x3C);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=0 count=2\r\n1A 2B\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=0 count=3\r\n1A 2B\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=0 count=3\r\n1A 2B 3C 4D\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=1 count=2\r\n1A 2B\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=4 offset=0 count=4\r\n1A 2B 3C 4D\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=3 offset=0 count=3\r\n1A 2B G0\r\nOK\r\n", 0, 512, 3, bytes, &count) < 0);
    CHECK_TEST(ParseDtPrintResponse("DT len=4294967296 offset=0 count=0\r\nOK\r\n", 0, 512, 0, bytes, &count) < 0);
    printf("FOCUSED PASS split UART responses, exact success/error lines, short writes, overflow, DTPRINT header/byte mismatches\n");

    mock.opens = mock.transfers = mock.writes = 0U;
    mock.commands[0] = '\0';
    mock.active = 1U;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) == 1);
    CHECK_TEST(mock.writes == 1U && mock.printReads == 0U && strstr(detail, "CMD_09") != NULL);
    mock.active = 0U;
    mock.queue.length = DT_QUEUE_MAX_BYTES + 1U;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) < 0 && strstr(detail, "limit"));
    CHECK_TEST(mock.printReads == 0U);
    mock.queue.length = 0U;
    mock.statusReads = mock.printReads = 0U;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) == 0);
    CHECK_TEST(mock.printReads == 1U && mock.statusReads == 2U && records.nextIndex == 0U);
    for (i = 0U; i < sizeof(payload); i++) { payload[i] = (uint8_t)i; }
    BuildDtRecord(&mock.queue, 0U, DT_FORMAT_BINARY, 1U, payload, sizeof(payload));
    BuildDtRecord(&mock.queue, 1U, DT_FORMAT_STRING, 2U, (const uint8_t*)"abc", 3U);
    mock.commands[0] = '\0';
    mock.statusReads = mock.printReads = 0U;
    g_uartRaw = OpenSelftestTempFile();
    CHECK_TEST(g_uartRaw != NULL);
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) == 0);
    CHECK_TEST(records.nextIndex == 2U && records.pending.length == 0U && mock.printReads == 2U && mock.statusReads == 3U);
    CHECK_TEST(strstr(mock.commands, "AT+DTPRINT=0,512") && strstr(mock.commands, "AT+DTPRINT=512,512"));
    CHECK_TEST(!strstr(mock.commands, "DTCLEAR") && !strstr(mock.commands, "DTWRITE"));
    CHECK_TEST(strstr(detail, "UART QUEUE complete") && strstr(detail, "remains SKIP"));
    rewind(g_uartRaw);
    n = (uint32_t)fread(rawText, 1U, sizeof(rawText) - 1U, g_uartRaw);
    rawText[n] = '\0';
    CHECK_TEST(strstr(rawText, "DT len=531 offset=0 count=512\r\n") != NULL);
    CHECK_TEST(strstr(rawText, "00 00 00 00 02 01 02 00 00 01 02") != NULL);
    fclose(g_uartRaw); g_uartRaw = NULL;
    ResetRecordStream(&records);
    mock.statusReads = 0U;
    mock.changedTotal = 1U;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) < 0 && strstr(detail, "changed"));
    mock.changedTotal = 0U;
    ResetRecordStream(&records);
    mock.queue.length--;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) < 0 && strstr(detail, "truncated"));
    InterlockedExchange(&g_app.queueStop, 1);
    n = mock.writes;
    CHECK_TEST(ReadDtQueue((HANDLE)1, &records, detail, sizeof(detail)) < 0 && mock.writes == n);
    InterlockedExchange(&g_app.queueStop, 0);
    InterlockedExchange(&g_app.uartBusy, 1);
    ToggleQueueRead();
    CHECK_TEST(g_app.queueThread == NULL && g_app.queueReadActive == 0);
    InterlockedExchange(&g_app.queueReadActive, 1);
    StartReportTests();
    CHECK_TEST(g_app.reportRunActive == 0 && g_app.reportThread == NULL);
    InterlockedExchange(&g_app.queueReadActive, 0);
    InterlockedExchange(&g_app.uartBusy, 0);
    CHECK_TEST(mock.opens == 0U && mock.transfers == 0U && mock.scans == 0U && g_selftestSerialOpenAttempts == 0U);
    CHECK_TEST(GetModuleHandleA("jtool.dll") == NULL);
    printf("FOCUSED PASS UART QUEUE: active gate, empty/multi-chunk decode, raw bytes, changing/truncated queue, cancellation, UART exclusion, zero SPI I/O\n");
    CHECK_TEST(RunRawLogTests() == 0);
    CHECK_TEST(RunRootProfileTests() == 0);
    CHECK_TEST(RunSpi1PollingTests() == 0);
    free(mock.queue.data);
    free(records.pending.data);
    free(records.pendingFrames.data);
    g_serialRead = ReadFile; g_serialWrite = WriteFile; g_serialPurge = PurgeComm;
    g_DevOpen = NULL; g_DevClose = NULL; g_SPIWriteRead = NULL; g_DevicesScan = NULL;
    g_JSPISetVio = NULL; g_JSPISetSpeed = NULL;
    return 0;
}
