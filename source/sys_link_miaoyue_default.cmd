/*----------------------------------------------------------------------------*/
/* sys_link_miaoyue_default.cmd                                                */
/*----------------------------------------------------------------------------*/

--retain="*(.intvecs)"
--retain="*(.app_status)"

MEMORY
{
    APPSTATUS (R) : origin=0x001E0000 length=0x00000020
    VECTORS   (X) : origin=0x001E0020 length=0x00000020
    FLASH0   (RX) : origin=0x001E0040 length=0x000DFFC0
    STACKS  (RW) : origin=0x08000000 length=0x00001500
    RAM     (RW) : origin=0x08001500 length=0x0003EB00
    SDRAM_TK8710 (RW) : origin=0x80000000 length=0x007F0000
    SDRAM_TEST   (RW) : origin=0x807F0000 length=0x00010000
}

SECTIONS
{
    .app_status : {} > APPSTATUS
    .intvecs : {} > VECTORS
    .flashAPI : LOAD = FLASH0,
                RUN = RAM,
                LOAD_START(apiLoadStart),
                RUN_START(apiRunStart),
                LOAD_SIZE(apiLoadSize)
    {
        -l F021_API_CortexR4_BE_V3D16.lib(.text)
        miaoyue_image_writer.obj(.flashAPI)
    }
    .text    : {} > FLASH0
    .const   : {} > FLASH0
    .cinit   : {} > FLASH0
    .pinit   : {} > FLASH0
    .stack   : {} > STACKS
    .bss     : {} > RAM
    .data    : {} > RAM
	.sysmem  : {} > RAM
    .tk8710_sdram : {} > SDRAM_TK8710, type = NOINIT
}
