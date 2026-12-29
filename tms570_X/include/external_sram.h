#ifndef EXTERNAL_SRAM_H
#define EXTERNAL_SRAM_H

#include <stdint.h>
#include <stddef.h>

/* CY62157G30, 512K x 16, EMIF CS2. Production SRAM uses contiguous
 * halfwords at +0, +2, +4 ... . Keep external accesses explicitly 16-bit;
 * copy/float helpers preserve the stored byte order on the big-endian CPU. */
#define EXTERNAL_SRAM_BASE       0x60000000UL
#define EXTERNAL_SRAM_BYTES      (1024UL * 1024UL)
#define EXTERNAL_SRAM_WORDS      (EXTERNAL_SRAM_BYTES / 2UL)
#define EXTERNAL_SRAM_CPU_STRIDE 2UL
#define EXTERNAL_SRAM_CPU_SPAN   (EXTERNAL_SRAM_WORDS * EXTERNAL_SRAM_CPU_STRIDE)

typedef struct {
    volatile uint16_t value;
} ExternalSramWord;

typedef struct {
    ExternalSramWord bits[2];
} ExternalSramFloat;

typedef char ExternalSramWordSizeCheck[(sizeof(ExternalSramWord) == EXTERNAL_SRAM_CPU_STRIDE) ? 1 : -1];
typedef char ExternalSramFloatSizeCheck[(sizeof(float) == 4U) ? 1 : -1];
typedef char ExternalSramStoredFloatSizeCheck[(sizeof(ExternalSramFloat) == 4U) ? 1 : -1];

/* Logical byte streams are little endian within each stored halfword. */
static inline uint8_t ExternalSram_ReadByte(const ExternalSramWord* words, uint32_t offset)
{
    return (uint8_t)(words[offset / 2U].value >> ((offset & 1U) * 8U));
}

static inline void ExternalSram_WriteByte(ExternalSramWord* words, uint32_t offset, uint8_t value)
{
    uint32_t shift = (offset & 1U) * 8U;
    uint16_t old = words[offset / 2U].value;
    words[offset / 2U].value = (uint16_t)((old & ~(0xFFU << shift)) |
                                         ((uint32_t)value << shift));
}

static inline void ExternalSram_CopyTo(ExternalSramWord* words, const void* data, uint32_t bytes)
{
    const uint8_t* input = (const uint8_t*)data;
    uint32_t i;
    /* Whole halfwords are written without reading uninitialized SRAM. */
    for (i = 0U; i + 1U < bytes; i += 2U) {
        words[i / 2U].value = (uint16_t)((uint16_t)input[i] | ((uint16_t)input[i + 1U] << 8U));
    }
    if (i < bytes) ExternalSram_WriteByte(words, i, input[i]);
}

static inline void ExternalSram_CopyFrom(void* data, const ExternalSramWord* words, uint32_t bytes)
{
    uint8_t* output = (uint8_t*)data;
    uint32_t i;
    for (i = 0U; i < bytes; ++i) output[i] = ExternalSram_ReadByte(words, i);
}

static inline float ExternalSram_ReadFloat(const ExternalSramFloat* stored)
{
    union { uint32_t bits; float value; } result;
    result.bits = (uint32_t)stored->bits[0].value |
                  ((uint32_t)stored->bits[1].value << 16U);
    return result.value;
}

static inline void ExternalSram_WriteFloat(ExternalSramFloat* stored, float value)
{
    union { uint32_t bits; float value; } input;
    input.value = value;
    stored->bits[0].value = (uint16_t)input.bits;
    stored->bits[1].value = (uint16_t)(input.bits >> 16U);
}

typedef struct {
    uint32_t phase; /* 1=data bus, 2=address bus, 3=pattern, 4=complement, 10=arguments */
    uint32_t address;
    uint32_t expected;
    uint32_t actual;
    uint32_t index;
    uint32_t probeAddress; /* Address last written during the address-bus check. */
} ExternalSramDiag;

/* Destructive test. Call before capture starts, or after stopping and invalidating it. */
int ExternalSram_Test(ExternalSramWord* memory, uint32_t words,
                      ExternalSramDiag* diag, void (*service)(void));

#endif
