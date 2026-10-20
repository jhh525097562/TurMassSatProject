#ifndef MIAOYUE_TELEMETRY_H
#define MIAOYUE_TELEMETRY_H

#include <stdint.h>

#include "miaoyue_adp.h"
#include "miaoyue_tts.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t noise[8];
    uint16_t sweep_generation;
    uint8_t active_mode;
    uint8_t rate_mode;
    uint8_t slot_config;
    uint8_t tx_power;
    uint32_t center_freq_hz;
    uint8_t rf_mask;
    uint32_t uptime_seconds;
    uint32_t rx_count;
    uint32_t tx_count;
    uint8_t reset_count;
    uint8_t reset_type;
    uint8_t heap_percent;
    uint32_t fault_bitmap;
    int8_t rssi;
    uint8_t snr;
    int16_t freq_offset;
    uint8_t last_rx_generation;
    uint16_t gpio_irq_count;
    uint16_t last_reg_device;
    uint16_t last_reg_address;
    uint32_t last_reg_value;
    uint32_t acm_i[8];
    uint32_t acm_q[8];
    int16_t adc_baseband_temp_c;
    int16_t adc_rf_temp_c;
    uint16_t adc_rf_3v3_mv;
    uint16_t adc_rf_1v2_mv;
    uint32_t poll_count;
    uint32_t command_count;
    uint32_t error_count;
} MiaoyueTelemetryInput;

void MiaoyueTelemetry_InitInput(MiaoyueTelemetryInput *input);
void MiaoyueTelemetry_ApplyAdpContext(MiaoyueTelemetryInput *input,
                                      const MiaoyueAdpContext *context);
int MiaoyueTelemetry_BuildFrame(const MiaoyueTelemetryInput *input,
                                uint8_t *frame,
                                uint32_t frame_length);
int MiaoyueTelemetry_BuildCurrent(const MiaoyueAdpContext *context,
                                  uint32_t poll_count,
                                  uint32_t command_count,
                                  uint32_t error_count,
                                  uint8_t *frame,
                                  uint32_t frame_length);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_TELEMETRY_H */
