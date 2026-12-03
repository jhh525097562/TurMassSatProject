#include "external_sram.h"

#ifndef EXTERNAL_SRAM_READ
#define EXTERNAL_SRAM_READ(memory, index) ((memory)[index].value)
#define EXTERNAL_SRAM_WRITE(memory, index, data) ((memory)[index].value = (data))
#endif

static uint16_t ExternalSramPattern(uint32_t index)
{
    return (uint16_t)((index * 40503U) ^ (index >> 7U) ^ 0xA55AU);
}

static int ExternalSramFailure(ExternalSramDiag* diag, uint32_t phase,
                              uint32_t index, uint16_t expected, uint16_t actual)
{
    diag->phase = phase;
    diag->address = EXTERNAL_SRAM_BASE + index * EXTERNAL_SRAM_CPU_STRIDE;
    diag->index = index;
    diag->expected = expected;
    diag->actual = actual;
    return -1;
}

static void ExternalSramService(uint32_t index, void (*service)(void))
{
    if (((index & 1023U) == 0U) && (service != NULL)) service();
}

int ExternalSram_Test(ExternalSramWord* memory, uint32_t words,
                      ExternalSramDiag* diag, void (*service)(void))
{
    uint32_t index, offset, target;
    uint16_t expected, actual;

    if (diag == NULL) return -1;
    diag->phase = 0U;
    diag->address = EXTERNAL_SRAM_BASE;
    diag->index = diag->expected = diag->actual = 0U;
    diag->probeAddress = 0U;
    if ((memory == NULL) || (((uintptr_t)memory & 1U) != 0U) ||
        (words < 2U) || (words > EXTERNAL_SRAM_WORDS) || ((words & (words - 1U)) != 0U)) {
        diag->phase = 10U;
        return -1;
    }

    for (index = 0U; index < 32U; ++index) {
        expected = (uint16_t)(1U << (index / 2U));
        if ((index & 1U) != 0U) expected = (uint16_t)~expected;
        EXTERNAL_SRAM_WRITE(memory, 0U, expected);
        actual = EXTERNAL_SRAM_READ(memory, 0U);
        if (actual != expected) return ExternalSramFailure(diag, 1U, 0U, expected, actual);
    }

    /* One independent marker per physical address line catches aliasing. */
    EXTERNAL_SRAM_WRITE(memory, 0U, 0xAAAAU);
    for (offset = 1U; offset < words; offset <<= 1U) {
        diag->probeAddress = EXTERNAL_SRAM_BASE + offset * EXTERNAL_SRAM_CPU_STRIDE;
        EXTERNAL_SRAM_WRITE(memory, offset, 0x5555U);
        /* Stop at the first alias, before later probes hide its address. */
        actual = EXTERNAL_SRAM_READ(memory, 0U);
        if (actual != 0xAAAAU) return ExternalSramFailure(diag, 2U, 0U, 0xAAAAU, actual);
        actual = EXTERNAL_SRAM_READ(memory, offset);
        if (actual != 0x5555U) return ExternalSramFailure(diag, 2U, offset, 0x5555U, actual);
    }
    for (target = 1U; target < words; target <<= 1U) {
        diag->probeAddress = EXTERNAL_SRAM_BASE + target * EXTERNAL_SRAM_CPU_STRIDE;
        EXTERNAL_SRAM_WRITE(memory, target, 0xAAAAU);
        actual = EXTERNAL_SRAM_READ(memory, 0U);
        if (actual != 0xAAAAU) return ExternalSramFailure(diag, 2U, 0U, 0xAAAAU, actual);
        for (offset = 1U; offset < words; offset <<= 1U) {
            expected = (offset == target) ? 0xAAAAU : 0x5555U;
            actual = EXTERNAL_SRAM_READ(memory, offset);
            if (actual != expected) return ExternalSramFailure(diag, 2U, offset, expected, actual);
        }
        EXTERNAL_SRAM_WRITE(memory, target, 0x5555U);
    }
    diag->probeAddress = 0U;

    for (index = 0U; index < words; ++index) {
        EXTERNAL_SRAM_WRITE(memory, index, ExternalSramPattern(index));
        ExternalSramService(index, service);
    }
    for (index = 0U; index < words; ++index) {
        expected = ExternalSramPattern(index);
        actual = EXTERNAL_SRAM_READ(memory, index);
        if (actual != expected) return ExternalSramFailure(diag, 3U, index, expected, actual);
        EXTERNAL_SRAM_WRITE(memory, index, (uint16_t)~expected);
        ExternalSramService(index, service);
    }
    for (index = words; index != 0U;) {
        --index;
        expected = (uint16_t)~ExternalSramPattern(index);
        actual = EXTERNAL_SRAM_READ(memory, index);
        if (actual != expected) return ExternalSramFailure(diag, 4U, index, expected, actual);
        ExternalSramService(index, service);
    }
    return 0;
}
