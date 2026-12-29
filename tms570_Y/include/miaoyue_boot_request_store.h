#ifndef MIAOYUE_BOOT_REQUEST_STORE_H
#define MIAOYUE_BOOT_REQUEST_STORE_H

#include <stdint.h>

#include "miaoyue_boot_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MIAOYUE_BOOT_REQUEST_STORE_OK = 0,
    MIAOYUE_BOOT_REQUEST_STORE_ERR = -1,
    MIAOYUE_BOOT_REQUEST_STORE_FULL = -2
} MiaoyueBootRequestStoreStatus;

typedef enum {
    MIAOYUE_BOOT_REQUEST_STORE_VALID = 0,
    MIAOYUE_BOOT_REQUEST_STORE_BLANK = 1,
    MIAOYUE_BOOT_REQUEST_STORE_CORRUPT = -1
} MiaoyueBootRequestStoreInspectStatus;

int MiaoyueBootRequestStore_Append(uint8_t *sector,
                                   uint32_t sector_length,
                                   const MiaoyueAppToBoot *request,
                                   uint32_t *sequence);
int MiaoyueBootRequestStore_LoadLatest(const uint8_t *sector,
                                       uint32_t sector_length,
                                       MiaoyueAppToBoot *request,
                                       uint32_t *sequence);
int MiaoyueBootRequestStore_InspectLatest(const uint8_t *sector,
                                          uint32_t sector_length,
                                          MiaoyueAppToBoot *request,
                                          uint32_t *sequence);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_REQUEST_STORE_H */
