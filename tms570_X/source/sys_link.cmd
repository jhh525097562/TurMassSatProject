/*----------------------------------------------------------------------------*/
/* sys_link.cmd                                                               */
/*                                                                            */
/* 
* Copyright (C) 2009-2018 Texas Instruments Incorporated - www.ti.com 
* 
* 
*  Redistribution and use in source and binary forms, with or without 
*  modification, are permitted provided that the following conditions 
*  are met:
*
*    Redistributions of source code must retain the above copyright 
*    notice, this list of conditions and the following disclaimer.
*
*    Redistributions in binary form must reproduce the above copyright
*    notice, this list of conditions and the following disclaimer in the 
*    documentation and/or other materials provided with the   
*    distribution.
*
*    Neither the name of Texas Instruments Incorporated nor the names of
*    its contributors may be used to endorse or promote products derived
*    from this software without specific prior written permission.
*
*  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS 
*  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT 
*  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
*  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT 
*  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, 
*  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT 
*  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
*  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
*  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT 
*  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE 
*  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*
*/

/*                                                                            */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN (0) */
/* USER CODE END */


/*----------------------------------------------------------------------------*/
/* Linker Settings                                                            */

--retain="*(.intvecs)"
--retain="*(.app_entry)"

/* USER CODE BEGIN (1) */
/* USER CODE END */

/*----------------------------------------------------------------------------*/
/* Memory Map                                                                 */

MEMORY
{
    APPENTRY (RX) : origin=0x00180000 length=0x00000020
    VECTORS   (X) : origin=0x00180020 length=0x00000020
    FLASHAPP (RX) : origin=0x00180040 length=0x0017FFC0
    STACKS  (RW) : origin=0x08000000 length=0x00001500
    RAM     (RW) : origin=0x08001500 length=0x0003EB00
    /* 1 MiB physical SRAM, contiguous 16-bit accesses with a 2-byte stride. */
    SRAM_TK8710 (RW) : origin=0x60000000 length=0x00100000

    ECC_APPENTRY (R) : origin=0xF0430000 length=0x00000004 ECC = { input_range=APPENTRY, algorithm=algoR4F021 }
    ECC_VECTORS  (R) : origin=0xF0430004 length=0x00000004 ECC = { input_range=VECTORS, algorithm=algoR4F021 }
    ECC_FLASHAPP (R) : origin=0xF0430008 length=0x0002FFF8 ECC = { input_range=FLASHAPP, algorithm=algoR4F021 }

/* USER CODE BEGIN (2) */
/* USER CODE END */
}

ECC
{
    algoR4F021 : address_mask = 0x003FFFF8
                  hamming_mask = R4
                  parity_mask  = 0x0C
                  mirroring    = F021
}

/* USER CODE BEGIN (3) */
/* USER CODE END */


/*----------------------------------------------------------------------------*/
/* Section Configuration                                                      */

SECTIONS
{
    .app_entry : {} > APPENTRY
    .intvecs : {} > VECTORS
    .text    : {} > FLASHAPP
    .const   : {} > FLASHAPP
    .cinit   : {} > FLASHAPP
    .pinit   : {} > FLASHAPP
    .stack   : {} > STACKS
    .bss     : {} > RAM, RUN_SIZE(ResourceUsage_BssBytes)
    .data    : {} > RAM, RUN_SIZE(ResourceUsage_DataBytes)
	.sysmem  : {} > RAM, RUN_SIZE(ResourceUsage_SysmemBytes)
    .tk8710_sram : {} > SRAM_TK8710, type = NOINIT
	

/* USER CODE BEGIN (4) */
/* USER CODE END */
}

/* USER CODE BEGIN (5) */
ResourceUsage_StackBytes = 0x1500;
ResourceUsage_RamBytes = 0x40000;
/* USER CODE END */


/*----------------------------------------------------------------------------*/
/* Misc                                                                       */

/* USER CODE BEGIN (6) */
/* USER CODE END */
/*----------------------------------------------------------------------------*/
