#ifndef MIAOYUE_RS422_APP_RX_H
#define MIAOYUE_RS422_APP_RX_H

#include <stdint.h>

#include "miaoyue_rs422_rx_ring.h"

#ifdef __cplusplus
extern "C" {
#endif

void MiaoyueRs422AppRx_Init(void);
void MiaoyueRs422AppRx_Stop(void);
int MiaoyueRs422AppRx_ReadByte(void *user, uint8_t *byte_value);
uint32_t MiaoyueRs422AppRx_GetErrorEpoch(void *user);
const MiaoyueRs422RxRing *MiaoyueRs422AppRx_GetDiagnostics(void);
void MiaoyueRs422AppRxDmaInterrupt(void);
void MiaoyueRs422AppRxSciInterrupt(void);

#ifdef __cplusplus
}
#endif

#endif /* MIAOYUE_RS422_APP_RX_H */
