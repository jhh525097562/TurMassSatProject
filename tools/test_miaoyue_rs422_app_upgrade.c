#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "miaoyue_boot_request_flash.h"
#include "miaoyue_image_writer.h"
#include "miaoyue_rs422_app_rx.h"
#include "miaoyue_rs422_app_upgrade.h"
#include "miaoyue_rs422_updater.h"

extern volatile uint32_t g_miaoyueRs422AppUpgradeErrors;

static int run_status = MIAOYUE_RS422_UPDATER_WAIT;
static int timeout_result;
static unsigned int reset_count;
static unsigned int rx_init_count;
static unsigned int rx_stop_count;

void MiaoyueImageWriter_InitF021Ops(MiaoyueImageWriterOps *ops)
{
    memset(ops, 0, sizeof(*ops));
}

void MiaoyueBootRequestFlash_InitDataFlashOps(MiaoyueBootRequestFlashOps *ops)
{
    memset(ops, 0, sizeof(*ops));
}

void MiaoyueRs422AppRx_Init(void)
{
    rx_init_count++;
}

void MiaoyueRs422AppRx_Stop(void)
{
    rx_stop_count++;
}

int MiaoyueRs422AppRx_ReadByte(void *user, uint8_t *byte_value)
{
    (void)user;
    (void)byte_value;
    return 0;
}

uint32_t MiaoyueRs422AppRx_GetErrorEpoch(void *user)
{
    (void)user;
    return 0U;
}

void MiaoyueRs422Updater_Reset(void)
{
    reset_count++;
}

int MiaoyueRs422Updater_CheckReceiveTimeout(uint32_t now_ms,
                                            uint32_t timeout_ms)
{
    (void)now_ms;
    assert(timeout_ms == 10000U);
    return timeout_result;
}

int MiaoyueRs422Updater_Run(const MiaoyueRs422ByteSource *source,
                            const MiaoyueImageWriterOps *image_ops,
                            const MiaoyueBootRequestFlashOps *request_ops,
                            MiaoyueSlotId current_slot,
                            uint32_t *request_sequence,
                            uint32_t max_bytes)
{
    assert(source != NULL && image_ops != NULL && request_ops != NULL);
    assert(current_slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A);
    assert(request_sequence != NULL && max_bytes != 0U);
    return run_status;
}

int main(void)
{
    uint32_t request_sequence = 0U;

    assert(MiaoyueRs422AppUpgrade_Process(0U) == MIAOYUE_RS422_UPDATER_WAIT);
    assert(MiaoyueRs422AppUpgrade_Start((MiaoyueSlotId)MIAOYUE_SLOT_APP_A,
                                        &request_sequence) == 0);
    assert(MiaoyueRs422AppUpgrade_IsActive() == 1U);
    assert(MiaoyueRs422AppUpgrade_Start((MiaoyueSlotId)MIAOYUE_SLOT_APP_A,
                                        &request_sequence) == -1);
    assert(MiaoyueRs422AppUpgrade_Process(1U) == MIAOYUE_RS422_UPDATER_WAIT);
    assert(MiaoyueRs422AppUpgrade_IsActive() == 1U);

    timeout_result = 1;
    assert(MiaoyueRs422AppUpgrade_Process(10001U) == MIAOYUE_RS422_UPDATER_ERR);
    assert(MiaoyueRs422AppUpgrade_IsActive() == 0U);
    assert(g_miaoyueRs422AppUpgradeErrors == 1U);
    assert(reset_count == 2U);
    assert(rx_stop_count == 1U);
    assert(MiaoyueRs422AppUpgrade_Start((MiaoyueSlotId)MIAOYUE_SLOT_APP_A,
                                        &request_sequence) == 0);
    assert(rx_init_count == 2U);

    timeout_result = 0;
    run_status = MIAOYUE_RS422_UPDATER_ERR;
    assert(MiaoyueRs422AppUpgrade_Process(10002U) == MIAOYUE_RS422_UPDATER_ERR);
    assert(MiaoyueRs422AppUpgrade_IsActive() == 0U);
    assert(g_miaoyueRs422AppUpgradeErrors == 2U);
    assert(rx_stop_count == 2U);
    assert(MiaoyueRs422AppUpgrade_Start((MiaoyueSlotId)MIAOYUE_SLOT_APP_A,
                                        &request_sequence) == 0);
    assert(rx_init_count == 3U);

    assert(MiaoyueRs422AppUpgrade_Cancel() == 0);
    assert(MiaoyueRs422AppUpgrade_IsActive() == 0U);
    assert(rx_init_count == 3U);
    assert(rx_stop_count == 3U);

    puts("RS422 app upgrade retry after timeout and error: PASS");
    return 0;
}
