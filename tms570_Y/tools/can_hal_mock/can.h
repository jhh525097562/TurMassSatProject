#ifndef CAN_HAL_MOCK_H
#define CAN_HAL_MOCK_H

#include <stdint.h>

typedef uint8_t uint8;
typedef uint32_t uint32;

typedef struct {
    uint32 IF1STAT;
    uint32 IF1CMD;
    uint32 IF1ARB;
    uint32 IF1MCTL;
    uint8 IF1DATx[8];
    uint8 IF1NO;
    uint32 TXRQx[2];
    uint32 IF2MCTL;
    uint32 IF2ARB;
} canBASE_t;

extern canBASE_t mock_can1;
extern canBASE_t mock_can2;

#define canREG1 (&mock_can1)
#define canREG2 (&mock_can2)

uint32 canGetData(canBASE_t *node, uint32 messageBox, uint8 *data);

#endif
