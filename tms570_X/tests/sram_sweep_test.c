#include <stdio.h>
#include <stdlib.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "../rk3506_8710/src/trm/trm_core.c"
#pragma GCC diagnostic pop

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

TRMLogConfig g_trmLogConfig;
static TK8710CaptureInfo capture;
static uint8_t available = 1U;
uint8_t TK8710Tms570SramIsAvailable(void) { return available; }
int TK8710CaptureProcess(void) { return 0; }
int TK8710CaptureCancel(void) { return 0; }
int TK8710CaptureGetInfo(TK8710CaptureInfo* info) { *info = capture; return 0; }
void TRM_LogOutput(TRMLogLevel level, const char* tag, const char* file, int line,
                   const char* func, const char* fmt, ...)
{
    (void)level; (void)tag; (void)file; (void)line; (void)func; (void)fmt;
}

int main(void)
{
    TRM_SweepResultPoint result[2];
    uint32_t index, antenna, count;
    capture.state = TK8710_CAPTURE_STATE_READY;
    capture.validAntennaMask = 0xFFU;
    g_sweepState.sweep_active = 1U;
    for (index = 0U; index < TRM_SWEEP_MAX_RESULT_POINTS; ++index) {
        g_sweepCapturePending = 1U;
        g_sweepCaptureGeneration = index;
        capture.generation = index + 1U;
        g_sweepCaptureFreq = 504000000U + index * 125000U;
        for (antenna = 0U; antenna < 8U; ++antenna)
            capture.noiseDbmHz[antenna] = -120.5F + (float)antenna + (float)index / 8.0F;
        TRM_ProcessBackground();
        CHECK(g_sweepResultInfo.completedPoints == index + 1U);
        CHECK(TRM_ReadSweepResults(index, result, 2U, &count) == TRM_OK && count == 1U);
        CHECK(result[0].frequencyHz == g_sweepCaptureFreq);
        for (antenna = 0U; antenna < 8U; ++antenna)
            CHECK(result[0].noiseDbmHz[antenna] == capture.noiseDbmHz[antenna]);
    }
    /* Read every result again after all writes to detect adjacent overwrite. */
    for (index = 0U; index < TRM_SWEEP_MAX_RESULT_POINTS; ++index) {
        CHECK(TRM_ReadSweepResults(index, result, 1U, &count) == TRM_OK && count == 1U);
        CHECK(result[0].frequencyHz == 504000000U + index * 125000U);
        for (antenna = 0U; antenna < 8U; ++antenna)
            CHECK(result[0].noiseDbmHz[antenna] == -120.5F + (float)antenna + (float)index / 8.0F);
    }
    CHECK(TRM_ReadSweepResults(1022U, result, 2U, &count) == TRM_OK && count == 2U);
    CHECK(result[1].frequencyHz == 504000000U + 1023U * 125000U);
    available = 0U;
    CHECK(TRM_ReadSweepResults(0U, result, 1U, &count) == TRM_ERR_STATE && count == 0U);
    available = 1U;
    TRM_InvalidateSweepResults();
    CHECK(TRM_ReadSweepResults(0U, result, 1U, &count) == TRM_OK && count == 0U);
    puts("SRAM_SWEEP PASS: all 1024 result points, contiguous writes/reads, paging, unavailable and invalidation");
    return 0;
}
