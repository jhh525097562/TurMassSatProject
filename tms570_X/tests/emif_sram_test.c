#include <assert.h>
#include <stdio.h>
#include "reg_emif.h"

static emifBASE_t emif;
#undef emifREG
#define emifREG (&emif)
#include "../source/emif.c"

int main(void)
{
    emif.CE3CFG = 0x12345678U;
    emif_ASYNC1Init();
    assert((emif.CE2CFG & 3U) == 1U); /* Physical bus is x16. */
    assert(((emif.CE2CFG >> 26U) & 15U) == 5U);
    assert(((emif.CE2CFG >> 20U) & 63U) == 15U);
    assert(((emif.CE2CFG >> 17U) & 7U) == 5U);
    assert(((emif.CE2CFG >> 13U) & 15U) == 5U);
    assert(((emif.CE2CFG >> 7U) & 63U) == 15U);
    assert(((emif.CE2CFG >> 4U) & 7U) == 5U);
    assert(emif.CE2CFG == EMIF_CE2CFG_CONFIGVALUE);
    assert(emif.CE3CFG == 0x12345678U);
    puts("EMIF_SRAM PASS: CS2 x16, 6/16/6 cycles, other chip select unchanged");
    return 0;
}
