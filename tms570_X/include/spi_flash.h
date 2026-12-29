#ifndef SPI_FLASH_H
#define SPI_FLASH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    int SpiFlash_Init(void);
    int SpiFlash_ReadJedecId(uint8_t id[3]);
    int SpiFlash_ReadStatusRegisters(uint8_t *sr1, uint8_t *sr2);
    int SpiFlash_Read(uint32_t address, uint8_t *data, uint32_t length);
    /* Erases one aligned DATA_TRANSFER_FLASH_ERASE_SIZE logical range.
     * Production driver splits it into physical sectors using JEDEC ID;
     * unsupported geometry or any failed sub-operation returns -1. */
    int SpiFlash_EraseSector(uint32_t address);
    int SpiFlash_PageProgram(uint32_t address, const uint8_t *data, uint32_t length);

#if defined(FPGA_PROTOCOL_HOST_TEST)
    void SpiFlash_TestEraseAll(void);
    void SpiFlash_TestSetInitResult(int result);
    /* Fail one read after this many successful reads; negative disables. */
    void SpiFlash_TestFailReadAfter(int successfulReads);
    void SpiFlash_TestSetProgramPersists(uint8_t persists);
    uint32_t SpiFlash_TestGetEraseCount(void);
    uint32_t SpiFlash_TestGetProgramCount(void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPI_FLASH_H */
