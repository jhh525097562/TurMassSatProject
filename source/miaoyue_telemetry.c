#include "miaoyue_telemetry.h"

#include <string.h>

#if defined(PLATFORM_TMS570)
#include "app_faults.h"
#include "tk8710_sat_payload_app.h"
#endif

#define MIAOYUE_TM_SYNC0 0xEBU
#define MIAOYUE_TM_SYNC1 0x90U
#define MIAOYUE_TM_VERSION_MAJOR 1U
#define MIAOYUE_TM_VERSION_MINOR 0U
#define MIAOYUE_TM_VERSION_PATCH 1U
#define MIAOYUE_TK_RATE_BASE 6U
#define MIAOYUE_PROTOCOL_RATE_MAX 2U

static void WriteBe16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

static void WriteBe32(uint8_t *data, uint32_t value)
{
    data[0] = (uint8_t)(value >> 24U);
    data[1] = (uint8_t)(value >> 16U);
    data[2] = (uint8_t)(value >> 8U);
    data[3] = (uint8_t)value;
}

static uint8_t Checksum(const uint8_t *data, uint32_t start, uint32_t end)
{
    uint8_t sum = 0U;
    uint32_t i;

    for (i = start; i <= end; i++) {
        sum = (uint8_t)(sum + data[i]);
    }
    return sum;
}

void MiaoyueTelemetry_InitInput(MiaoyueTelemetryInput *input)
{
    if (input != 0) {
        (void)memset(input, 0, sizeof(*input));
        input->center_freq_hz = 506500000UL;
        input->rf_mask = 0xFFU;
        input->tx_power = 46U;
    }
}

void MiaoyueTelemetry_ApplyAdpContext(MiaoyueTelemetryInput *input,
                                      const MiaoyueAdpContext *context)
{
    if ((input == 0) || (context == 0) ||
        (context->last_read_register_valid == 0U)) {
        return;
    }
    input->last_reg_device = context->last_read_register_device;
    input->last_reg_address = context->last_read_register_address;
    input->last_reg_value = context->last_read_register_value;
}

int MiaoyueTelemetry_BuildFrame(const MiaoyueTelemetryInput *input,
                                uint8_t *frame,
                                uint32_t frame_length)
{
    uint32_t antenna;

    if ((input == 0) || (frame == 0) ||
        (frame_length != MIAOYUE_TTS_TELEMETRY_SIZE)) {
        return -1;
    }

    (void)memset(frame, 0, frame_length);
    frame[0] = MIAOYUE_TM_SYNC0;
    frame[1] = MIAOYUE_TM_SYNC1;
    for (antenna = 0U; antenna < 8U; antenna++) {
        WriteBe16(&frame[2U + (antenna * 2U)], (uint16_t)input->noise[antenna]);
    }
    WriteBe16(&frame[18], input->sweep_generation);
    frame[20] = input->active_mode;
    frame[21] = input->rate_mode;
    frame[22] = input->slot_config;
    frame[23] = input->tx_power;
    WriteBe32(&frame[24], input->center_freq_hz);
    frame[28] = input->rf_mask;
    frame[29] = MIAOYUE_TM_VERSION_MAJOR;
    frame[30] = MIAOYUE_TM_VERSION_MINOR;
    frame[31] = MIAOYUE_TM_VERSION_PATCH;
    WriteBe32(&frame[32], input->uptime_seconds);
    WriteBe32(&frame[36], input->rx_count);
    WriteBe32(&frame[40], input->tx_count);
    frame[44] = input->reset_count;
    frame[45] = input->reset_type;
    frame[46] = input->heap_percent;
    WriteBe32(&frame[49], input->fault_bitmap);
    frame[53] = (uint8_t)input->rssi;
    frame[54] = input->snr;
    WriteBe16(&frame[55], (uint16_t)input->freq_offset);
    frame[57] = input->last_rx_generation;
    WriteBe16(&frame[61], input->gpio_irq_count);
    WriteBe16(&frame[63], input->last_reg_device);
    WriteBe16(&frame[65], input->last_reg_address);
    WriteBe32(&frame[67], input->last_reg_value);
    for (antenna = 0U; antenna < 8U; antenna++) {
        WriteBe32(&frame[71U + (antenna * 8U)], input->acm_i[antenna]);
        WriteBe32(&frame[75U + (antenna * 8U)], input->acm_q[antenna]);
    }
    WriteBe16(&frame[135], (uint16_t)input->adc_baseband_temp_c);
    WriteBe16(&frame[137], (uint16_t)input->adc_rf_temp_c);
    WriteBe16(&frame[139], input->adc_rf_3v3_mv);
    WriteBe16(&frame[141], input->adc_rf_1v2_mv);
    frame[143] = Checksum(frame, 2U, 142U);
    return 0;
}

#if defined(PLATFORM_TMS570)
static uint8_t TkRateToProtocolRate(uint8_t rate)
{
    if ((rate >= MIAOYUE_TK_RATE_BASE) &&
        (rate <= (uint8_t)(MIAOYUE_TK_RATE_BASE + MIAOYUE_PROTOCOL_RATE_MAX))) {
        return (uint8_t)(rate - MIAOYUE_TK_RATE_BASE);
    }
    return rate;
}

static int16_t NoiseToTelemetry(float noise_dbm_hz)
{
    float clamped = noise_dbm_hz;

    if (clamped < -255.0F) {
        clamped = -255.0F;
    } else if (clamped > 0.0F) {
        clamped = 0.0F;
    }
    return (int16_t)(clamped * 128.0F);
}
#endif

int MiaoyueTelemetry_BuildCurrent(const MiaoyueAdpContext *context,
                                  uint8_t *frame,
                                  uint32_t frame_length)
{
#if defined(PLATFORM_TMS570)
    SatPayloadTelemetry telemetry;
    MiaoyueTelemetryInput input;
    uint32_t antenna;

    (void)memset(&telemetry, 0, sizeof(telemetry));
    SatPayloadApp_GetTelemetry(&telemetry);
    MiaoyueTelemetry_InitInput(&input);
    for (antenna = 0U; antenna < 8U; antenna++) {
        input.noise[antenna] = NoiseToTelemetry(telemetry.capture.noiseDbmHz[antenna]);
        input.acm_i[antenna] = telemetry.acmResult.iFactor[antenna];
        input.acm_q[antenna] = telemetry.acmResult.qFactor[antenna];
    }
    input.sweep_generation = (uint16_t)telemetry.sweep.generation;
    input.active_mode = telemetry.activeMode;
    input.rate_mode = TkRateToProtocolRate(telemetry.activeParams.rates[0].rateMode);
    input.slot_config = telemetry.activeParams.slotConfig;
    input.tx_power = telemetry.activeParams.txGain;
    input.center_freq_hz = telemetry.activeParams.centerFreqHz;
    input.rf_mask = telemetry.activeParams.rfMask;
    input.uptime_seconds = telemetry.uptimeMs / 1000U;
    input.rx_count = telemetry.rxCount;
    input.tx_count = telemetry.txCount;
    input.fault_bitmap = AppFaults_GetBitmap();
    input.rssi = (int8_t)telemetry.lastRx.rssi;
    input.snr = telemetry.lastRx.snr;
    input.freq_offset = (int16_t)telemetry.lastRx.freqOffset;
    input.last_rx_generation = (uint8_t)telemetry.lastRx.generation;
    input.gpio_irq_count = (uint16_t)telemetry.gpioIrqCount;
    input.adc_baseband_temp_c = telemetry.adcBasebandTempC;
    input.adc_rf_temp_c = telemetry.adcRfTempC;
    input.adc_rf_3v3_mv = telemetry.adcRf3v3Mv;
    input.adc_rf_1v2_mv = telemetry.adcRf1v2Mv;
    MiaoyueTelemetry_ApplyAdpContext(&input, context);
    return MiaoyueTelemetry_BuildFrame(&input, frame, frame_length);
#else
    (void)context;
    (void)frame;
    (void)frame_length;
    return -1;
#endif
}
