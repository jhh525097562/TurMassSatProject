#ifndef FLASH_TXN_H
#define FLASH_TXN_H
#include <stdint.h>

typedef enum { FLASH_OWNER_NONE, FLASH_OWNER_PARAMS, FLASH_OWNER_REQUEST } FlashOwner;
typedef struct { uint32_t generation; FlashOwner owner; } FlashTicket;
int FlashTxn_Begin(FlashOwner owner, FlashTicket *ticket);
int FlashTxn_End(FlashTicket *ticket);
int FlashTxn_Read(uint32_t address, uint8_t *data, uint32_t length);
int FlashTxn_Program(FlashTicket *ticket, uint32_t address, const uint8_t *data, uint32_t length);
int FlashTxn_Erase(FlashTicket *ticket, uint32_t address);
int FlashTxn_IsBlank(uint32_t address, uint32_t length);
int FlashTxn_IsQuarantined(void);
/* Sector1 is shared only during migration. The caller must prove the old
 * sources or both mirrors survive before requesting its erase. */
int FlashTxn_EraseScratch(FlashTicket *ticket);
#if defined(FPGA_PROTOCOL_HOST_TEST)
void FlashTxn_TestReset(void);
void FlashTxn_TestReboot(void);
void FlashTxn_TestFailAfter(int operations);
void FlashTxn_TestReadFailure(uint32_t address);
uint8_t *FlashTxn_TestBytes(uint32_t address);
uint32_t FlashTxn_TestOperations(void);
uint32_t FlashTxn_TestEnabledMask(void);
void FlashTxn_TestTornOperation(int bytes);
#endif
#endif
