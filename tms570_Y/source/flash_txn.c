#include "flash_txn.h"
#include "miaoyue_platform.h"
#include <string.h>

static volatile FlashOwner g_owner;
static uint32_t g_generation;
static uint8_t g_initialized;
static volatile uint8_t g_quarantined;

static int InRange(uint32_t a,uint32_t n,uint32_t base,uint32_t size)
{ return n && a>=base && a-base<size && n<=size-(a-base); }
static int Allowed(FlashOwner owner,uint32_t a,uint32_t n)
{
    if(owner==FLASH_OWNER_PARAMS) return InRange(a,n,MIAOYUE_PARAM_STORE_BASE,0x8000);
    if(owner==FLASH_OWNER_REQUEST) return InRange(a,n,MIAOYUE_APP_TO_BOOT_BASE,0x4000);
    if(owner==FLASH_OWNER_REPORT) return InRange(a,n,MIAOYUE_BOOT_TO_APP_BASE,0x4000);
    if(owner==FLASH_OWNER_IMAGE) {
        return InRange(a,n,MIAOYUE_APP_A_BASE,MIAOYUE_APP_A_SIZE) ||
               InRange(a,n,MIAOYUE_APP_B_BASE,MIAOYUE_APP_B_SIZE) ||
               InRange(a,n,MIAOYUE_DEFAULT_APP_BASE,MIAOYUE_DEFAULT_APP_SIZE);
    }
    return 0;
}
static int TicketValid(const FlashTicket *t)
{ return t && !g_quarantined && g_owner!=FLASH_OWNER_NONE && t->owner==g_owner && t->generation==g_generation; }

#if defined(FPGA_PROTOCOL_HOST_TEST)
static uint8_t g_data[0x10000],g_code[0x300000];
static uint8_t g_programmed[0x10000/8];
static int g_failAfter=-1;
static uint32_t g_readFailure=0xFFFFFFFFUL,g_operations,g_enabled;
uint8_t *FlashTxn_TestBytes(uint32_t a)
{ return (a>=MIAOYUE_DATA_FLASH_BASE && a-MIAOYUE_DATA_FLASH_BASE<sizeof(g_data)) ? g_data+a-MIAOYUE_DATA_FLASH_BASE : (a<sizeof(g_code) ? g_code+a : 0); }
void FlashTxn_TestReset(void)
{
    memset(g_data,255,sizeof(g_data)); memset(g_code,255,sizeof(g_code)); memset(g_programmed,0,sizeof(g_programmed));
    g_owner=FLASH_OWNER_NONE; g_initialized=1; g_quarantined=0; g_failAfter=-1;
    g_readFailure=0xFFFFFFFFUL; g_operations=0; g_enabled=0;
}
void FlashTxn_TestReboot(void) { g_owner=FLASH_OWNER_NONE; g_quarantined=0; g_enabled=0; g_failAfter=-1; g_readFailure=0xFFFFFFFFUL; }
void FlashTxn_TestFailAfter(int n) { g_failAfter=n; }
void FlashTxn_TestReadFailure(uint32_t a) { g_readFailure=a; }
uint32_t FlashTxn_TestOperations(void) { return g_operations; }
uint32_t FlashTxn_TestEnabledMask(void) { return g_enabled; }
static int Protect(void) { g_enabled=0; return 0; }
int FlashTxn_Init(void) { if(!g_initialized) FlashTxn_TestReset(); return g_quarantined ? -1 : 0; }
static int Mutate(uint32_t a,const uint8_t *d,uint32_t n,int erase)
{
    uint32_t i; uint8_t *p=FlashTxn_TestBytes(a);
    if(g_failAfter==0) return -1;
    if(g_failAfter>0) --g_failAfter;
    ++g_operations;
    g_enabled=(a>=MIAOYUE_DATA_FLASH_BASE)?(1UL<<((a-MIAOYUE_DATA_FLASH_BASE)/0x4000)):0;
    if(erase) {
        memset(p,255,n);
        if(a>=MIAOYUE_DATA_FLASH_BASE) memset(g_programmed+(a-MIAOYUE_DATA_FLASH_BASE)/8,0,n/8);
    } else {
        for(i=0;i<n;i++) if(p[i]!=255) return -1;
        if(a>=MIAOYUE_DATA_FLASH_BASE) {
            for(i=0;i<n/8;i++) if(g_programmed[(a-MIAOYUE_DATA_FLASH_BASE)/8+i]) return -1;
            memset(g_programmed+(a-MIAOYUE_DATA_FLASH_BASE)/8,1,n/8);
        }
        memcpy(p,d,n);
    }
    return 0;
}
#else
#include "F021.h"
#include "reg_flash.h"
#include "sys_core.h"
#include "system.h"
#include "reg_gio.h"
#include "external_watchdog.h"
#if !defined(MIAOYUE_F021_WATCHDOG_EXTERNAL)
Fapi_StatusType Fapi_serviceWatchdogTimer(void) { return Fapi_Status_Success; }
#endif
/* All code executed while a main bank is busy must reside in RAM. */
#pragma CODE_SECTION(WaitReady, ".flashAPI")
#pragma CODE_SECTION(Mutate, ".flashAPI")
static int WaitReady(void)
{
    uint32_t count=80000000UL;
    while(FAPI_CHECK_FSM_READY_BUSY==Fapi_Status_FsmBusy) {
        if(--count==0) { g_quarantined=1; return -1; }
        /* Bounded direct GPIO service: no Flash-resident callback while busy. */
        if((count & 0xFFFFUL)==0) gioPORTA->DOUT ^= 1UL << EXTERNAL_WATCHDOG_WDIA_BIT;
    }
    return 0;
}
static int Protect(void)
{
    if(g_quarantined || WaitReady()) return -1;
    if(Fapi_setActiveFlashBank(Fapi_FlashBank0)!=Fapi_Status_Success ||
       Fapi_enableMainBankSectors(0)!=Fapi_Status_Success ||
       Fapi_setActiveFlashBank(Fapi_FlashBank1)!=Fapi_Status_Success ||
       Fapi_enableMainBankSectors(0)!=Fapi_Status_Success ||
       Fapi_setActiveFlashBank(Fapi_FlashBank7)!=Fapi_Status_Success ||
       Fapi_enableEepromBankSectors(0,0)!=Fapi_Status_Success) { g_quarantined=1; return -1; }
    return 0;
}
int FlashTxn_Init(void)
{
    if(g_quarantined) return -1;
    if(g_initialized) return 0;
    if(WaitReady() || Fapi_initializeFlashBanks((uint32_t)(HCLK_FREQ+0.999999F))!=Fapi_Status_Success) return -1;
    /* SPNU499C table 5-47: ECC on, correction on, erased data valid. */
    flashWREG->FSMWRENA=5;
    flashWREG->EECTRL1=(flashWREG->EECTRL1 & ~0x000F001FUL)|0x000A002AUL;
    flashWREG->FSMWRENA=10;
    if(Protect()) return -1;
    g_initialized=1;
    return 0;
}
static int Mutate(uint32_t a,const uint8_t *d,uint32_t n,int erase)
{
    uint32_t bank,sector,irqState=0,mode; int result=-1;
    if(WaitReady()) return -1;
    if(a>=MIAOYUE_DATA_FLASH_BASE) { bank=7; sector=(a-MIAOYUE_DATA_FLASH_BASE)/0x4000; }
    else if(a>=0x180000) { bank=1; sector=(a-0x180000)/0x20000; }
    else { bank=0; sector=a/0x20000+3; }
    if(Fapi_setActiveFlashBank((Fapi_FlashBankType)bank)!=Fapi_Status_Success) return -1;
    if(bank==7) {
        if(Fapi_enableEepromBankSectors(1UL<<sector,0)!=Fapi_Status_Success) return -1;
    } else {
        if(Fapi_enableMainBankSectors((uint16_t)(1UL<<sector))!=Fapi_Status_Success) return -1;
        /* Bank0/1 share running App/interrupt code. Mask only the busy window. */
        irqState=_getCPSRValue_(); _disable_interrupt_();
    }
    if(erase) mode=(uint32_t)Fapi_issueAsyncCommandWithAddress(Fapi_EraseSector,(uint32_t *)a);
    else mode=(uint32_t)Fapi_issueProgrammingCommand((uint32_t *)a,(uint8_t *)d,(uint8_t)n,0,0,Fapi_AutoEccGeneration);
    if(!WaitReady() && mode==Fapi_Status_Success && FAPI_GET_FSM_STATUS==Fapi_Status_Success) result=0;
    if(g_quarantined && bank!=7) {
        /* Never return into a busy instruction bank. Stop feeding; reset. */
        systemREG1->SYSECR=(uint32_t)(0x10U<<14U);
        for(;;) { }
    }
    if(bank!=7) {
        if((irqState&0x80U)==0) __asm(" cpsie i");
        if((irqState&0x40U)==0) __asm(" cpsie f");
    }
    if(!g_quarantined) Fapi_flushPipeline();
    return result;
}
#endif

int FlashTxn_IsQuarantined(void) { return g_quarantined!=0; }
int FlashTxn_Begin(FlashOwner owner,FlashTicket *t)
{
#if !defined(FPGA_PROTOCOL_HOST_TEST)
    uint32_t mode=_getCPSRValue_()&31U;
    /* IRQ/FIQ/abort handlers may only enqueue work; single main-loop writer. */
    if(mode!=0x13U && mode!=0x1FU) return -1;
#endif
    if(!t || owner==FLASH_OWNER_NONE || g_owner!=FLASH_OWNER_NONE || FlashTxn_Init()) return -1;
    g_owner=owner; ++g_generation; t->owner=owner; t->generation=g_generation;
    return 0;
}
int FlashTxn_End(FlashTicket *t)
{
    if(!TicketValid(t) || Protect()) return -1;
    g_owner=FLASH_OWNER_NONE; t->owner=FLASH_OWNER_NONE; return 0;
}
int FlashTxn_Read(uint32_t a,uint8_t *d,uint32_t n)
{
    if(!d || (!InRange(a,n,MIAOYUE_DATA_FLASH_BASE,0x10000) && !InRange(a,n,0,0x300000)) || FlashTxn_Init()) return -1;
#if defined(FPGA_PROTOCOL_HOST_TEST)
    if(g_readFailure>=a && g_readFailure-a<n) return -1;
    memcpy(d,FlashTxn_TestBytes(a),n);
#else
    if(WaitReady()) return -1;
    if(a>=MIAOYUE_DATA_FLASH_BASE) {
        uint32_t i,status; volatile uint8_t *p=(volatile uint8_t *)a;
        (void)flashWREG->EESTATUS; /* Read-to-clear, SPNU499C table 5-52. */
        for(i=0;i<n;i++) d[i]=p[i];
        status=flashWREG->EESTATUS;
        if((status&0x110U)!=0U) return -1; /* uncorrectable or compare fault */
    } else memcpy(d,(const void *)a,n);
#endif
    return 0;
}
/* Data and ECC must both be erased before reusing an EEPROM ECC unit. */
int FlashTxn_IsBlank(uint32_t a,uint32_t n)
{
    uint8_t bytes[16]; uint32_t i,off,chunk;
    if((a&7U) || (n&7U) || !InRange(a,n,MIAOYUE_DATA_FLASH_BASE,0x10000)) return -1;
    for(off=0;off<n;off+=chunk) {
        chunk=(n-off>16)?16:n-off;
        if(FlashTxn_Read(a+off,bytes,chunk)) return -1;
        for(i=0;i<chunk;i++) if(bytes[i]!=255) return 0;
    }
    for(i=0;i<n/8;i++) {
#if defined(FPGA_PROTOCOL_HOST_TEST)
        if(g_programmed[(a-MIAOYUE_DATA_FLASH_BASE)/8+i]) return 0;
#else
        const volatile uint8_t *ecc=(const volatile uint8_t *)(0xF0100000UL+(a-MIAOYUE_DATA_FLASH_BASE)/8);
        if(ecc[i]!=255) return 0;
#endif
    }
    return 1;
}
int FlashTxn_Program(FlashTicket *t,uint32_t a,const uint8_t *d,uint32_t n)
{
    int result;
    if(!TicketValid(t) || !d || !Allowed(t->owner,a,n) || (a&7U) || (n&7U) || n>16 || !n || (a&15U)+n>16) return -1;
    if(a>=MIAOYUE_DATA_FLASH_BASE && FlashTxn_IsBlank(a,n)!=1) return -1;
    if(Protect()) return -1;
    result=Mutate(a,d,n,0);
    if(Protect()) return -1;
    return result;
}
int FlashTxn_Erase(FlashTicket *t,uint32_t a)
{
    uint32_t size=(a>=MIAOYUE_DATA_FLASH_BASE)?0x4000:0x20000;
    int result;
    if(!TicketValid(t) || (a&(size-1)) || !Allowed(t->owner,a,size)) return -1;
    if(Protect()) return -1;
    result=Mutate(a,0,size,1);
    if(Protect()) return -1;
    return result;
}
