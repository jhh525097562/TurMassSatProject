#include "flash_txn.h"
#include "fpga_param_store.h"
#include <string.h>

#define BANK7_BASE 0xF0200000UL
#define REQUEST_BASE FPGA_BOOT_FLAG_STORE_BANK7_SECTOR1_BASE
#define PARAM_BASE FPGA_PARAM_STORE_BANK7_SECTOR2_BASE
#define SECTOR_SIZE 0x4000UL
static volatile FlashOwner g_owner;
static uint32_t g_generation;
static uint8_t g_initialized;
static volatile uint8_t g_quarantined;

static int InRange(uint32_t a, uint32_t n, uint32_t base, uint32_t size)
{ return n && a >= base && a - base < size && n <= size - (a - base); }

static int Allowed(FlashOwner owner, uint32_t a, uint32_t n)
{
    if (owner == FLASH_OWNER_PARAMS)
        return InRange(a, n, PARAM_BASE, 0x8000) || InRange(a, n, REQUEST_BASE + 0x100, 0x3F00);
    if (owner == FLASH_OWNER_REQUEST) return InRange(a, n, REQUEST_BASE, SECTOR_SIZE);
    return 0;
}

static int TicketValid(const FlashTicket *t)
{ return t && !g_quarantined && g_owner != FLASH_OWNER_NONE && t->owner == g_owner && t->generation == g_generation; }

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_data[0x10000], g_programmed[0x10000 / 8];
static int g_failAfter = -1, g_tornBytes;
static uint32_t g_readFailure = 0xFFFFFFFFUL, g_operations, g_enabled;
uint8_t *FlashTxn_TestBytes(uint32_t a)
{ return InRange(a, 1, BANK7_BASE, sizeof(g_data)) ? g_data + a - BANK7_BASE : 0; }
void FlashTxn_TestReset(void)
{
    memset(g_data, 255, sizeof(g_data)); memset(g_programmed, 0, sizeof(g_programmed));
    g_owner = FLASH_OWNER_NONE; g_initialized = 1; g_quarantined = 0;
    g_failAfter = -1; g_tornBytes = 0; g_readFailure = 0xFFFFFFFFUL; g_operations = 0; g_enabled = 0;
}
void FlashTxn_TestReboot(void)
{ g_owner = FLASH_OWNER_NONE; g_quarantined = 0; g_enabled = 0; g_failAfter = -1; g_tornBytes = 0; g_readFailure = 0xFFFFFFFFUL; }
void FlashTxn_TestFailAfter(int n) { g_failAfter = n; }
void FlashTxn_TestTornOperation(int n) { g_tornBytes = n; }
void FlashTxn_TestReadFailure(uint32_t a) { g_readFailure = a; }
uint32_t FlashTxn_TestOperations(void) { return g_operations; }
uint32_t FlashTxn_TestEnabledMask(void) { return g_enabled; }
static int Protect(void) { g_enabled = 0; return 0; }
static int Init(void) { if (!g_initialized) FlashTxn_TestReset(); return g_quarantined ? -1 : 0; }
static int Mutate(uint32_t a, const uint8_t *d, uint32_t n, int erase)
{
    uint32_t i, changed = n;
    uint8_t *p = FlashTxn_TestBytes(a);
    int torn = (g_failAfter == 0);
    if (torn) {
        if (g_tornBytes <= 0) return -1;
        changed = ((uint32_t)g_tornBytes < n) ? (uint32_t)g_tornBytes : n;
        g_tornBytes = 0;
    }
    if (g_failAfter > 0) --g_failAfter;
    ++g_operations; g_enabled = 1UL << ((a - BANK7_BASE) / SECTOR_SIZE);
    if (erase) {
        memset(p, 255, changed);
        memset(g_programmed + (a - BANK7_BASE) / 8, 0, changed / 8);
    } else {
        for (i = 0; i < n; ++i) if (p[i] != 255) return -1;
        for (i = 0; i < n / 8; ++i) if (g_programmed[(a - BANK7_BASE) / 8 + i]) return -1;
        /* Even a torn all-FF write consumes its ECC granules. */
        memset(g_programmed + (a - BANK7_BASE) / 8, 1, n / 8);
        memcpy(p, d, changed);
    }
    return torn ? -1 : 0;
}
#else
#include "F021.h"
#include "reg_flash.h"
#include "reg_gio.h"
#include "sys_core.h"
#include "system.h"
#include "external_watchdog.h"

Fapi_StatusType Fapi_serviceWatchdogTimer(void) { return Fapi_Status_Success; }
static int WaitReady(void)
{
    uint32_t count = 10000000UL;
    while (FAPI_CHECK_FSM_READY_BUSY == Fapi_Status_FsmBusy) {
        if (--count == 0) { g_quarantined = 1; return -1; }
        if ((count & 0xFFFFUL) == 0) gioPORTA->DOUT ^= 1UL << EXTERNAL_WATCHDOG_WDIA_BIT;
    }
    return 0;
}
static int Protect(void)
{
    /* Reads do not require selecting a F021 bank.  In particular, do not call
     * Fapi_setActiveFlashBank from the boot scan: the API is only valid while
     * its RAM execution environment is prepared for a mutation. */
    if (g_quarantined || WaitReady()) return -1;
    flashWREG->FSMWRENA = 0;
    return 0;
}
static int Init(void)
{
    if (g_quarantined) return -1;
    if (g_initialized) return 0;
    if (WaitReady()) return -1;
    /* SPNU499C 5-47: ECC/correction enabled; allow blank EEPROM reads. */
    flashWREG->FSMWRENA = 5;
    flashWREG->EECTRL1 = (flashWREG->EECTRL1 & ~0x000F001FUL) | 0x000A002AUL;
    flashWREG->FSMWRENA = 10;
    if (Protect()) return -1;
    g_initialized = 1;
    return 0;
}
/* Only Bank7 is writable here. Instructions and F021 execute from the
 * independent application Bank1; no main-bank programming is permitted. */
static int Mutate(uint32_t a, const uint8_t *d, uint32_t n, int erase)
{
    Fapi_StatusType result;
    if (WaitReady() || Fapi_initializeFlashBanks((uint32_t)(HCLK_FREQ + 0.999999F)) != Fapi_Status_Success ||
        Fapi_setActiveFlashBank(Fapi_FlashBank7) != Fapi_Status_Success ||
        Fapi_enableEepromBankSectors(1UL << ((a - BANK7_BASE) / SECTOR_SIZE), 0) != Fapi_Status_Success) return -1;
    if (erase) result = Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector, (uint32_t *)a);
    else result = Fapi_issueProgrammingCommand((uint32_t *)a, (uint8_t *)d, (uint8_t)n, 0, 0, Fapi_AutoEccGeneration);
    if (WaitReady()) return -1;
    Fapi_flushPipeline();
    return (result == Fapi_Status_Success && FAPI_GET_FSM_STATUS == Fapi_Status_Success) ? 0 : -1;
}
#endif

int FlashTxn_IsQuarantined(void) { return g_quarantined != 0; }
int FlashTxn_Begin(FlashOwner owner, FlashTicket *t)
{
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    uint32_t mode = _getCPSRValue_() & 31U;
    if (mode != 0x13U && mode != 0x1FU) return -1;
#endif
    if (!t || (owner != FLASH_OWNER_PARAMS && owner != FLASH_OWNER_REQUEST) || g_owner != FLASH_OWNER_NONE || Init()) return -1;
    g_owner = owner; ++g_generation; t->owner = owner; t->generation = g_generation;
    return 0;
}
int FlashTxn_End(FlashTicket *t)
{
    if (!TicketValid(t) || Protect()) return -1;
    g_owner = FLASH_OWNER_NONE; t->owner = FLASH_OWNER_NONE;
    return 0;
}
int FlashTxn_Read(uint32_t a, uint8_t *d, uint32_t n)
{
    if (!d || !InRange(a, n, BANK7_BASE, 0x10000) || Init()) return -1;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    if (g_readFailure >= a && g_readFailure - a < n) return -1;
    memcpy(d, FlashTxn_TestBytes(a), n);
#else
    {
        uint32_t i, status;
        volatile const uint8_t *p = (volatile const uint8_t *)a;
        if (WaitReady()) return -1;
        (void)flashWREG->EESTATUS;
        for (i = 0; i < n; ++i) d[i] = p[i];
        status = flashWREG->EESTATUS;
        if ((status & 0x110U) != 0) return -1;
    }
#endif
    return 0;
}
int FlashTxn_IsBlank(uint32_t a, uint32_t n)
{
    uint8_t bytes[16];
    uint32_t i, off, chunk;
    if ((a & 7U) || (n & 7U) || !InRange(a, n, BANK7_BASE, 0x10000)) return -1;
    for (off = 0; off < n; off += chunk) {
        chunk = (n - off > 16) ? 16 : n - off;
        if (FlashTxn_Read(a + off, bytes, chunk)) return -1;
        for (i = 0; i < chunk; ++i) if (bytes[i] != 255) return 0;
    }
    for (i = 0; i < n / 8; ++i) {
#if defined(FPGA_PROTOCOL_HOST_TEST)
        if (g_programmed[(a - BANK7_BASE) / 8 + i]) return 0;
#else
        const volatile uint8_t *ecc = (const volatile uint8_t *)(0xF0100000UL + (a - BANK7_BASE) / 8);
        if (ecc[i] != 255) return 0;
#endif
    }
    return 1;
}
int FlashTxn_Program(FlashTicket *t, uint32_t a, const uint8_t *d, uint32_t n)
{
    int result;
    if (!TicketValid(t) || !d || !Allowed(t->owner, a, n) || (a & 7U) || (n & 7U) || n > 16 || !n || (a & 15U) + n > 16) return -1;
    if (FlashTxn_IsBlank(a, n) != 1 || Protect()) return -1;
    result = Mutate(a, d, n, 0);
    if (Protect()) return -1;
    return result;
}
int FlashTxn_Erase(FlashTicket *t, uint32_t a)
{
    int result;
    if (!TicketValid(t) || (a & (SECTOR_SIZE - 1)) || !Allowed(t->owner, a, SECTOR_SIZE) || Protect()) return -1;
    result = Mutate(a, 0, SECTOR_SIZE, 1);
    if (Protect()) return -1;
    return result;
}
int FlashTxn_EraseScratch(FlashTicket *t)
{
    uint8_t flag;
    int result;
    if (!TicketValid(t) || t->owner != FLASH_OWNER_PARAMS || FlashTxn_Read(REQUEST_BASE, &flag, 1) || flag != 255 || Protect()) return -1;
    result = Mutate(REQUEST_BASE, 0, SECTOR_SIZE, 1);
    if (Protect()) return -1;
    return result;
}
