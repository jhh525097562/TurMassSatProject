#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "external_sram.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static unsigned fault, feeds;
static uint16_t test_read(ExternalSramWord* memory, uint32_t index)
{
    uint16_t value = memory[(fault == 2U) ? (index & ~32U) : index].value;
    if (fault == 1U) value &= (uint16_t)~8U;
    if ((fault == 3U) && (index == 12345U)) value ^= 1U;
    return value;
}
static void test_write(ExternalSramWord* memory, uint32_t index, uint16_t value)
{
    memory[(fault == 2U) ? (index & ~32U) : index].value = value;
}
#define EXTERNAL_SRAM_READ(m, i) test_read(m, i)
#define EXTERNAL_SRAM_WRITE(m, i, v) test_write(m, i, v)
#include "../source/external_sram.c"

static void feed(void) { ++feeds; }

int main(void)
{
    static ExternalSramWord memory[EXTERNAL_SRAM_WORDS + 1U];
    ExternalSramDiag diag;
    uint32_t i;
    union { uint32_t bits; float value; } input, output;
    ExternalSramFloat number;
    const uint32_t patterns[] = {0U, 0x80000000U, 0x3F800000U, 0xBF000000U,
                                0x7F800000U, 0x00800001U, 0x7FC12345U};
    for (i = 0U; i <= EXTERNAL_SRAM_WORDS; ++i) memory[i].alias = 0x6978U;
    memory[EXTERNAL_SRAM_WORDS].value = 0x2468U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == 0);
    CHECK(diag.phase == 0U && feeds >= 1536U);
    for (i = 0U; i <= EXTERNAL_SRAM_WORDS; ++i) CHECK(memory[i].alias == 0x6978U);
    CHECK(memory[EXTERNAL_SRAM_WORDS].value == 0x2468U);

    fault = 1U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 1U && diag.address == EXTERNAL_SRAM_BASE);
    fault = 2U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 2U);
    fault = 3U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 3U && diag.index == 12345U);
    CHECK(diag.address == EXTERNAL_SRAM_BASE + 12345U * 4U);
    fault = 0U;
    CHECK(ExternalSram_Test(NULL, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(ExternalSram_Test(memory, 3U, &diag, feed) == -1);
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS + 1U, &diag, feed) == -1);

    /* Odd offsets and the last physical word preserve adjacent logical bytes. */
    memory[0].value = 0xAABB;
    memory[1].value = 0xCCDD;
    ExternalSram_WriteByte(memory, 1U, 0x12U);
    ExternalSram_WriteByte(memory, 2U, 0x34U);
    CHECK(memory[0].value == 0x12BB && memory[1].value == 0xCC34);
    ExternalSram_WriteByte(memory, EXTERNAL_SRAM_BYTES - 1U, 0xEFU);
    CHECK(ExternalSram_ReadByte(memory, EXTERNAL_SRAM_BYTES - 1U) == 0xEFU);
    number.bits[0].alias = number.bits[1].alias = 0x1357U;
    for (i = 0U; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        input.bits = patterns[i];
        ExternalSram_WriteFloat(&number, input.value);
        output.value = ExternalSram_ReadFloat(&number);
        CHECK(output.bits == input.bits);
        CHECK(number.bits[0].alias == 0x1357U && number.bits[1].alias == 0x1357U);
    }
    puts("EXTERNAL_SRAM PASS: 1 MiB, sparse access, boundaries, watchdog, data/address/pattern faults, float bits");
    return 0;
}
