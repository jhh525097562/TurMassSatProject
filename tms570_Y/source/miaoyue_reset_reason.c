#include "miaoyue_reset_reason.h"

#define MIAOYUE_RESET_STATUS_POWERON 0x8000U
#define MIAOYUE_RESET_STATUS_WATCHDOG 0x2000U
#define MIAOYUE_RESET_STATUS_CPU 0x0020U
#define MIAOYUE_RESET_STATUS_SOFTWARE 0x0010U

uint8_t MiaoyueResetReason_FromStatus(uint32_t reset_status)
{
    if ((reset_status & MIAOYUE_RESET_STATUS_WATCHDOG) != 0U) {
        return (uint8_t)MIAOYUE_BOOT_REASON_WATCHDOG;
    }
    if ((reset_status & (MIAOYUE_RESET_STATUS_CPU | MIAOYUE_RESET_STATUS_SOFTWARE)) != 0U) {
        return (uint8_t)MIAOYUE_BOOT_REASON_SOFTWARE_RESET;
    }
    if ((reset_status & MIAOYUE_RESET_STATUS_POWERON) != 0U) {
        return (uint8_t)MIAOYUE_BOOT_REASON_POWER_ON;
    }
    return (uint8_t)MIAOYUE_BOOT_REASON_FAULT_RESET;
}
