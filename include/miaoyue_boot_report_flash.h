#ifndef MIAOYUE_BOOT_REPORT_FLASH_H
#define MIAOYUE_BOOT_REPORT_FLASH_H

#include <stdint.h>

#include "miaoyue_boot_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *user;
    int (*read)(void *user, uint32_t offset, uint8_t *data, uint32_t length);
    int (*erase_sector)(void *user);
    int (*program)(void *user, uint32_t offset, const uint8_t *data, uint32_t length);
} MiaoyueBootReportFlashOps;

int MiaoyueBootReportFlash_Save(const MiaoyueBootReportFlashOps *ops,
                                uint32_t sector_length,
                                const MiaoyueBootToApp *report,
                                uint32_t *sequence);
int MiaoyueBootReportFlash_LoadLatest(const MiaoyueBootReportFlashOps *ops,
                                      uint32_t sector_length,
                                      MiaoyueBootToApp *report,
                                      uint32_t *sequence);
void MiaoyueBootReportFlash_InitDataFlashOps(MiaoyueBootReportFlashOps *ops);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_REPORT_FLASH_H */
