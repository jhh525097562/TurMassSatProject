/* Run the production ADC scan with only the peripheral and log output mocked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "adc.h"
#include "trm/trm_log.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static adcBASE_t testAdc;
#undef adcREG1
#define adcREG1 (&testAdc)
#include "../source/adc_telemetry.c"

static uint32 sampleCount = 5U;
static uint32 conversionComplete = 1U;
static unsigned stopCalls;
static unsigned getCalls;
/* 3.3 V ADC reference; half dividers measure 3.3 V, 1.2 V and 6 V rails. */
static const uint16 rawInputs[5] = {0U,4095U,2048U,745U,3724U};
TRMLogConfig g_trmLogConfig = {TRM_LOG_NONE,0,0,0,0,NULL};
void TRM_LogOutput(TRMLogLevel level, const char *tag, const char *file,
                   int line, const char *func, const char *fmt, ...)
{
    (void)level; (void)tag; (void)file; (void)line; (void)func; (void)fmt;
}
void adcInit(void) { memset((void *)&testAdc,0,sizeof(testAdc)); }
void adcStopConversion(adcBASE_t *adc, uint32 group)
{
    CHECK(adc == adcREG1 && group == adcGROUP1);
    ++stopCalls;
}
void adcResetFiFo(adcBASE_t *adc, uint32 group)
{
    CHECK(adc == adcREG1 && group == adcGROUP1);
}
uint32 adcIsConversionComplete(adcBASE_t *adc, uint32 group)
{
    CHECK(adc == adcREG1 && group == adcGROUP1);
    CHECK(adc->GxSEL[group] == 0x1FU); /* Physical AD1IN0..AD1IN4. */
    return conversionComplete;
}
uint32 adcGetData(adcBASE_t *adc, uint32 group, adcData_t *samples)
{
    unsigned i;
    CHECK(adc == adcREG1 && group == adcGROUP1);
    CHECK(adc->GxINTCR[group] == 16U);
    ++getCalls;
    /* The enabled channels convert in ascending input-number order. */
    for (i=0; i<sampleCount; ++i) {
        samples[i].id = i;
        samples[i].value = rawInputs[i];
    }
    return sampleCount;
}
int main(void)
{
    AdcTelemetryValues actual, before;
    AdcTelemetry_Init();
    CHECK(!AdcTelemetry_Read(&actual));
    CHECK(actual.armTempC == 125 && actual.paTempC == -55);
    CHECK(actual.rf3v3Mv == 3300 && actual.rf1v2Mv == 1200);
    CHECK(actual.paMv == 6000); /* Half-divider PA voltage must not clamp to 5 V. */
    CHECK(stopCalls == 2U && getCalls == 1U);
    before = actual;
    sampleCount = 4U;
    CHECK(AdcTelemetry_Read(&actual) == -1);
    CHECK(!memcmp(&actual,&before,sizeof(actual))); /* Missing ADC5: no partial update. */
    sampleCount = 5U;
    conversionComplete = 0U;
    CHECK(AdcTelemetry_Read(&actual) == -1);
    CHECK(!memcmp(&actual,&before,sizeof(actual)) && stopCalls == 6U && getCalls == 2U);
    CHECK(AdcTelemetry_Read(NULL) == -1 && stopCalls == 6U);
    CHECK(AdcTelemetry_RawToPinMv(0U) == 0U);
    CHECK(AdcTelemetry_RawToPinMv(2048U) == 1650U);
    CHECK((uint32_t)AdcTelemetry_RawToPinMv(4095U) * 2U == 6598U);
    /* A 5 kohm NTC at 25 C with a 10 kohm pull-up to 3.3 V gives 1.1 V. */
    CHECK(AdcTelemetry_RawToThermistorC(1365U) == 25);
    puts("ADC_TELEMETRY PASS physical channels 0..4, ARM/PA/RF3V3/RF1V2/PA voltage, half divider, short/timeout/null");
    return 0;
}
