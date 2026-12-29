#ifndef MIAOYUE_BOOT_DECISION_H
#define MIAOYUE_BOOT_DECISION_H

#include "miaoyue_boot_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    MiaoyueSlotId slot;
    MiaoyueBootToApp boot_to_app;
} MiaoyueBootDecision;

int MiaoyueBootDecision_Select(const MiaoyueAppToBoot *request,
                               uint32_t request_valid,
                               MiaoyueBootDecision *decision);
int MiaoyueBootDecision_SelectWithAvailability(const MiaoyueAppToBoot *request,
                                               uint32_t request_valid,
                                               uint32_t app_a_bootable,
                                               uint32_t app_b_bootable,
                                               uint32_t default_bootable,
                                               MiaoyueBootDecision *decision);
uint32_t MiaoyueBootDecision_IsSlotStatusBootable(MiaoyueSlotId slot,
                                                  const uint32_t *status_words,
                                                  uint32_t status_word_count);
uint32_t MiaoyueBootDecision_GetSlotStatusAddress(MiaoyueSlotId slot);
uint32_t MiaoyueBootDecision_GetSlotEntryFallback(MiaoyueSlotId slot);
uint32_t MiaoyueBootDecision_GetSlotEntryAddress(MiaoyueSlotId slot,
                                                 const uint32_t *status_words,
                                                 uint32_t status_word_count);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_BOOT_DECISION_H */
