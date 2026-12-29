#ifndef ADC_TELEMETRY_H
#define ADC_TELEMETRY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Board ADC1..ADC5 are inputs of the MCU's ADC1 peripheral. */
typedef enum
{
    ADC_TELEMETRY_ARM_TEMP_INPUT = 0U, /* ADC1: AD1IN0 / W14 / A_TEP_ARM */
    ADC_TELEMETRY_PA_TEMP_INPUT = 1U,  /* ADC2: AD1IN1 / V17 / A_PA_TEP_ARM */
    ADC_TELEMETRY_RF3V3_INPUT = 2U,    /* ADC3: AD1IN2 / V18 / A_RF_3V3_CJ */
    ADC_TELEMETRY_RF1V2_INPUT = 3U,    /* ADC4: AD1IN3 / T17 / A_RF_1V2_CJ */
    ADC_TELEMETRY_PA_VOLTAGE_INPUT = 4U /* ADC5: AD1IN4 / U18 / A_RF_PA_CJ */
} AdcTelemetryInput;

typedef struct
{
    int16_t armTempC;
    int16_t paTempC;
    uint16_t rf3v3Mv;
    uint16_t rf1v2Mv;
    uint16_t paMv; /* PA supply after compensating the 1/2 divider, mV */
} AdcTelemetryValues;

void AdcTelemetry_Init(void);
int AdcTelemetry_Read(AdcTelemetryValues *values);

#ifdef ADC_TELEMETRY_HOST_TEST
uint16_t AdcTelemetry_RawToPinMv(uint16_t raw);
uint16_t AdcTelemetry_RawToDividedSupplyMv(uint16_t raw);
int16_t AdcTelemetry_RawToThermistorC(uint16_t raw);
#endif

#ifdef __cplusplus
}
#endif

#endif /* ADC_TELEMETRY_H */
