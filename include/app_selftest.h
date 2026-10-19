#ifndef APP_SELFTEST_H
#define APP_SELFTEST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define APP_STARTUP_SKIP_RAM_ECC 0x00000001UL

extern volatile uint32_t g_appStartupSkippedTests;

uint32_t AppSelfTest_Run(void);

#if defined(FPGA_PROTOCOL_HOST_TEST)
void AppSelfTest_TestInjectPeripheralFault(uint8_t enabled);
void AppSelfTest_TestInjectEccFault(uint8_t enabled);
void AppSelfTest_TestInjectAdcFault(uint32_t adcIndex, uint8_t enabled);
#endif

#ifdef __cplusplus
}
#endif

#endif /* APP_SELFTEST_H */
