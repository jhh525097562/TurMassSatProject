#include "miaoyue_rs422_app_upgrade.h"

#include "miaoyue_boot_request_flash.h"
#include "miaoyue_image_writer.h"
#include "miaoyue_rs422_app_rx.h"
#include "miaoyue_rs422_updater.h"
#include "system.h"

#include <string.h>

#define MIAOYUE_RS422_APP_MAX_BYTES_PER_POLL (MIAOYUE_RS422_FRAME_SIZE * 2U)
#define MIAOYUE_RS422_APP_RECEIVE_TIMEOUT_MS 10000U

typedef struct {
    MiaoyueRs422ByteSource source;
    MiaoyueImageWriterOps image_ops;
    MiaoyueBootRequestFlashOps request_ops;
    MiaoyueSlotId current_slot;
    uint32_t *request_sequence;
    uint8_t active;
} MiaoyueRs422AppUpgradeState;

static MiaoyueRs422AppUpgradeState g_appUpgrade;
volatile uint32_t g_miaoyueRs422AppUpgradeErrors;

static int IsCurrentSlotValid(MiaoyueSlotId slot)
{
    return (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) ||
           (slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) ||
           (slot == (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT);
}

int MiaoyueRs422AppUpgrade_Start(MiaoyueSlotId current_slot,
                                 uint32_t *request_sequence)
{
    if ((g_appUpgrade.active != 0U) ||
        (request_sequence == 0) ||
        !IsCurrentSlotValid(current_slot)) {
        return -1;
    }

    (void)memset(&g_appUpgrade, 0, sizeof(g_appUpgrade));
    MiaoyueImageWriter_InitF021Ops(&g_appUpgrade.image_ops);
    MiaoyueBootRequestFlash_InitDataFlashOps(&g_appUpgrade.request_ops);
    g_appUpgrade.source.read_byte = MiaoyueRs422AppRx_ReadByte;
    g_appUpgrade.source.get_error_epoch = MiaoyueRs422AppRx_GetErrorEpoch;
    g_appUpgrade.current_slot = current_slot;
    g_appUpgrade.request_sequence = request_sequence;
    MiaoyueRs422Updater_Reset();
    MiaoyueRs422AppRx_Init();
    g_appUpgrade.active = 1U;
    return 0;
}

int MiaoyueRs422AppUpgrade_Process(uint32_t now_ms)
{
    int status;

    if (g_appUpgrade.active == 0U) {
        return MIAOYUE_RS422_UPDATER_WAIT;
    }

    status = MiaoyueRs422Updater_Run(&g_appUpgrade.source,
                                     &g_appUpgrade.image_ops,
                                     &g_appUpgrade.request_ops,
                                     g_appUpgrade.current_slot,
                                     g_appUpgrade.request_sequence,
                                     MIAOYUE_RS422_APP_MAX_BYTES_PER_POLL);
    if ((status == MIAOYUE_RS422_UPDATER_WAIT) &&
        (MiaoyueRs422Updater_CheckReceiveTimeout(
             now_ms, MIAOYUE_RS422_APP_RECEIVE_TIMEOUT_MS) != 0)) {
        status = MIAOYUE_RS422_UPDATER_ERR;
    }
    if (status == MIAOYUE_RS422_UPDATER_ERR) {
        g_miaoyueRs422AppUpgradeErrors++;
        MiaoyueRs422AppRx_Stop();
        MiaoyueRs422Updater_Reset();
        g_appUpgrade.active = 0U;
        return status;
    }
    if (status == MIAOYUE_RS422_UPDATER_OK) {
        g_appUpgrade.active = 0U;
        systemREG1->SYSECR = (uint32_t)(0x10U << 14U);
        for (;;) {
        }
    }
    return status;
}

uint8_t MiaoyueRs422AppUpgrade_IsActive(void)
{
    return g_appUpgrade.active;
}

int MiaoyueRs422AppUpgrade_Cancel(void)
{
    MiaoyueRs422AppRx_Stop();
    MiaoyueRs422Updater_Reset();
    g_appUpgrade.active = 0U;
    return 0;
}
