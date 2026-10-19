#include "sys_common.h"

#ifndef MIAOYUE_APP_IMAGE_SIZE
#define MIAOYUE_APP_IMAGE_SIZE 0x00000000U
#endif

#ifndef MIAOYUE_APP_IMAGE_CRC
#define MIAOYUE_APP_IMAGE_CRC 0x00000000U
#endif

#ifndef MIAOYUE_APP_VERSION
#define MIAOYUE_APP_VERSION 0x00000000U
#endif

void _c_int00(void);

#pragma DATA_SECTION(g_appStatus, ".app_status")
#pragma RETAIN(g_appStatus)
const uint32_t g_appStatus[8] =
{
    0x5A5A5A5AU,
    (uint32_t)&_c_int00,
    MIAOYUE_APP_IMAGE_SIZE,
    MIAOYUE_APP_VERSION,
    MIAOYUE_APP_IMAGE_CRC,
    MIAOYUE_APP_IMAGE_CRC,
    0x00000000U,
    0x00000000U
};
