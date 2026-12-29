#ifndef MIAOYUE_BOOT_REQUEST_FLASH_H
#define MIAOYUE_BOOT_REQUEST_FLASH_H

#include <stdint.h>

#include "miaoyue_boot_request_store.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void *user;
    int (*read)(void *user, uint32_t offset, uint8_t *data, uint32_t length);
    int (*erase_sector)(void *user);
    int (*program)(void *user, uint32_t offset, const uint8_t *data, uint32_t length);
} MiaoyueBootRequestFlashOps;

typedef enum {
    MIAOYUE_BOOT_REQUEST_FLASH_VALID = 0,
    MIAOYUE_BOOT_REQUEST_FLASH_BLANK = 1,
    MIAOYUE_BOOT_REQUEST_FLASH_READ_ERR = -1,
    MIAOYUE_BOOT_REQUEST_FLASH_CORRUPT = -2
} MiaoyueBootRequestFlashInspectStatus;

int MiaoyueBootRequestFlash_Save(const MiaoyueBootRequestFlashOps *ops,
                                 uint32_t sector_length,
                                 const MiaoyueAppToBoot *request,
                                 uint32_t *sequence);
int MiaoyueBootRequestFlash_AppendWithoutErase(
    const MiaoyueBootRequestFlashOps *ops,
    uint32_t sector_length,
    const MiaoyueAppToBoot *request,
    uint32_t *sequence);
int MiaoyueBootRequestFlash_LoadLatest(const MiaoyueBootRequestFlashOps *ops,
                                       uint32_t sector_length,
                                       MiaoyueAppToBoot *request,
                                       uint32_t *sequence);
int MiaoyueBootRequestFlash_InspectLatest(
    const MiaoyueBootRequestFlashOps *ops,
    uint32_t sector_length,
    MiaoyueAppToBoot *request,
    uint32_t *sequence);
void MiaoyueBootRequestFlash_InitDataFlashOps(MiaoyueBootRequestFlashOps *ops);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_REQUEST_FLASH_H */
