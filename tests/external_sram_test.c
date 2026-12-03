#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "external_sram.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static unsigned fault, feeds;
/* Model a contiguous 512K x 16 device. Unconnected high address bits wrap
 * accesses beyond 1 MiB, so a wrong CPU stride reproduces base corruption. */
static unsigned model_enabled;
static uint16_t model_memory[512U * 1024U];
static uintptr_t model_max_offset;
static uint32_t model_index(ExternalSramWord* memory, uint32_t index)
{
    uintptr_t offset = (uintptr_t)&memory[index].value - (uintptr_t)&memory[0].value;
    if (offset > model_max_offset) model_max_offset = offset;
    return (uint32_t)((offset / 2U) % (512U * 1024U));
}
static uint16_t test_read(ExternalSramWord* memory, uint32_t index)
{
    if (model_enabled) return model_memory[model_index(memory, index)];
    uint16_t value = memory[(fault == 2U) ? (index & ~32U) : index].value;
    if (fault == 1U) value &= (uint16_t)~8U;
    if ((fault == 3U) && (index == 12345U)) value ^= 1U;
    return value;
}
static void test_write(ExternalSramWord* memory, uint32_t index, uint16_t value)
{
    if (model_enabled) {
        model_memory[model_index(memory, index)] = value;
        return;
    }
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
    int result;
    model_enabled = 1U;
    result = ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed);
    if (result != 0) fprintf(stderr, "Contiguous x16 model: phase=%u address=%08X expected=%04X actual=%04X maxOffset=%lX\n",
                             (unsigned)diag.phase, (unsigned)diag.address,
                             (unsigned)diag.expected, (unsigned)diag.actual,
                             (unsigned long)model_max_offset);
    CHECK(result == 0);
    CHECK(model_max_offset == 0xFFFFEU);
    model_enabled = 0U;
    memory[EXTERNAL_SRAM_WORDS].value = 0x2468U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == 0);
    CHECK(diag.phase == 0U && feeds >= 1536U);
    CHECK(memory[EXTERNAL_SRAM_WORDS].value == 0x2468U);

    fault = 1U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 1U && diag.address == EXTERNAL_SRAM_BASE);
    fault = 2U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 2U && diag.address == EXTERNAL_SRAM_BASE);
    CHECK(diag.expected == 0xAAAAU && diag.actual == 0x5555U);
    CHECK(diag.probeAddress == EXTERNAL_SRAM_BASE + 64U);
    fault = 3U;
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(diag.phase == 3U && diag.index == 12345U);
    CHECK(diag.address == EXTERNAL_SRAM_BASE + 12345U * 2U);
    fault = 0U;
    CHECK(ExternalSram_Test(NULL, EXTERNAL_SRAM_WORDS, &diag, feed) == -1);
    CHECK(ExternalSram_Test(memory, 3U, &diag, feed) == -1);
    CHECK(ExternalSram_Test(memory, EXTERNAL_SRAM_WORDS + 1U, &diag, feed) == -1);
    CHECK(ExternalSram_Test((ExternalSramWord*)((uint8_t*)memory + 1U), 2U, &diag, feed) == -1);
    /* A halfword-aligned base need not be 32-bit aligned. Guard both sides. */
    memory[0].value = 0x1357U;
    memory[3].value = 0x2468U;
    CHECK(ExternalSram_Test(&memory[1], 2U, &diag, feed) == 0);
    CHECK(memory[0].value == 0x1357U && memory[3].value == 0x2468U);

    /* Odd offsets and the last physical word preserve adjacent logical bytes. */
    memory[0].value = 0xAABB;
    memory[1].value = 0xCCDD;
    ExternalSram_WriteByte(memory, 1U, 0x12U);
    ExternalSram_WriteByte(memory, 2U, 0x34U);
    CHECK(memory[0].value == 0x12BB && memory[1].value == 0xCC34);
    ExternalSram_WriteByte(memory, EXTERNAL_SRAM_BYTES - 1U, 0xEFU);
    CHECK(ExternalSram_ReadByte(memory, EXTERNAL_SRAM_BYTES - 1U) == 0xEFU);
    /* Copy an odd byte count into adjacent halfwords, preserving the tail. */
    {
        const uint8_t input_bytes[] = {0x12U, 0x34U, 0x56U};
        uint8_t output_bytes[sizeof(input_bytes)];
        memory[0].value = 0x1357U;
        memory[1].value = 0U;
        memory[2].value = 0xAB00U;
        memory[3].value = 0x2468U;
        ExternalSram_CopyTo(&memory[1], input_bytes, sizeof(input_bytes));
        CHECK(memory[0].value == 0x1357U && memory[3].value == 0x2468U);
        CHECK(memory[1].value == 0x3412U && memory[2].value == 0xAB56U);
        ExternalSram_CopyFrom(output_bytes, &memory[1], sizeof(output_bytes));
        CHECK(memcmp(input_bytes, output_bytes, sizeof(input_bytes)) == 0);
    }
    for (i = 0U; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        input.bits = patterns[i];
        ExternalSram_WriteFloat(&number, input.value);
        output.value = ExternalSram_ReadFloat(&number);
        CHECK(output.bits == input.bits);
    }
    puts("EXTERNAL_SRAM PASS: contiguous 1 MiB x16 model, halfword alignment, boundaries, watchdog, data/address/pattern faults, float bits");
    return 0;
}
