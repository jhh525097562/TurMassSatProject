#include "miaoyue_adp.h"

#include <string.h>

static uint16_t ReadLe16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[1] << 8U) | data[0]);
}

static uint32_t ReadLe32(const uint8_t *data)
{
    return ((uint32_t)data[3] << 24U) |
           ((uint32_t)data[2] << 16U) |
           ((uint32_t)data[1] << 8U) |
           data[0];
}

static int SetU8Action(MiaoyueAdpAction *action, MiaoyueAdpActionType type,
                       uint8_t value)
{
    action->type = type;
    switch (type) {
        case MIAOYUE_ADP_ACTION_SET_WORK_MODE:
            action->value.work_mode = value;
            break;
        case MIAOYUE_ADP_ACTION_SET_RATE:
            action->value.rate = value;
            break;
        case MIAOYUE_ADP_ACTION_SET_SLOT:
            action->value.slot = value;
            break;
        case MIAOYUE_ADP_ACTION_SET_TX_POWER:
            action->value.tx_power = value;
            break;
        case MIAOYUE_ADP_ACTION_SET_RF_MASK:
            action->value.rf_mask = value;
            break;
        case MIAOYUE_ADP_ACTION_DATA_TRANSFER:
            action->value.data_transfer_enabled = value;
            break;
        default:
            return MIAOYUE_ADP_ERR_ARG;
    }
    return MIAOYUE_ADP_OK;
}

static int CallSetWorkParams(MiaoyueAdpContext *context,
                             const MiaoyueAdpOps *ops)
{
    int result;

    if (ops->set_work_params == 0) {
        memset(&context->pending_params, 0, sizeof(context->pending_params));
        return MIAOYUE_ADP_ERR_UNSUPPORTED;
    }
    result = ops->set_work_params(ops->user, &context->pending_params);
    memset(&context->pending_params, 0, sizeof(context->pending_params));
    return (result == 0) ? MIAOYUE_ADP_OK : MIAOYUE_ADP_ERR_BACKEND;
}

static int CallVoidResult(int (*callback)(void *user), void *user)
{
    if (callback == 0) {
        return MIAOYUE_ADP_ERR_UNSUPPORTED;
    }
    return (callback(user) == 0) ? MIAOYUE_ADP_OK : MIAOYUE_ADP_ERR_BACKEND;
}

static int HasValidReservedBytes(const uint8_t *params)
{
    uint32_t i;

    for (i = 1U; i < 6U; i++) {
        if (params[i] != 0xAAU) {
            return 0;
        }
    }
    return 1;
}

int MiaoyueAdp_TranslateCommand(const MiaoyueTtsCommand *command,
                                MiaoyueAdpAction *action)
{
    const uint8_t *p;

    if ((command == 0) || (action == 0)) {
        return MIAOYUE_ADP_ERR_ARG;
    }
    memset(action, 0, sizeof(*action));
    p = command->params;

    switch (command->command) {
        case 0x01U:
            if (p[0] > 7U) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            return SetU8Action(action, MIAOYUE_ADP_ACTION_SET_WORK_MODE, p[0]);

        case 0x02U:
            if (p[0] > 2U) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            return SetU8Action(action, MIAOYUE_ADP_ACTION_SET_RATE, p[0]);

        case 0x03U:
            if (p[0] == 0U) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            return SetU8Action(action, MIAOYUE_ADP_ACTION_SET_SLOT, p[0]);

        case 0x04U:
            return SetU8Action(action, MIAOYUE_ADP_ACTION_SET_TX_POWER, p[0]);

        case 0x05U:
            action->type = MIAOYUE_ADP_ACTION_SET_FREQUENCY;
            action->value.frequency_hz = ReadLe32(p);
            return MIAOYUE_ADP_OK;

        case 0x06U:
            return SetU8Action(action, MIAOYUE_ADP_ACTION_SET_RF_MASK, p[0]);

        case 0x07U:
            action->type = MIAOYUE_ADP_ACTION_RESET;
            return MIAOYUE_ADP_OK;

        case 0x08U:
            if (HasValidReservedBytes(p) == 0) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            if (p[0] == 0x01U) {
                action->type = MIAOYUE_ADP_ACTION_FIRMWARE_UPGRADE;
            } else if (p[0] == 0x02U) {
                action->type = MIAOYUE_ADP_ACTION_CONFIRM_TRIAL;
            } else {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            return MIAOYUE_ADP_OK;

        case 0x09U:
            if (p[0] > 1U) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            return SetU8Action(action, MIAOYUE_ADP_ACTION_DATA_TRANSFER, p[0]);

        case 0x0AU:
            return MIAOYUE_ADP_ERR_UNSUPPORTED;

        case 0x0BU:
            action->type = MIAOYUE_ADP_ACTION_READ_REG;
            action->value.read_reg.device = ReadLe16(p);
            action->value.read_reg.address = ReadLe16(&p[2]);
            return MIAOYUE_ADP_OK;

        case 0x0CU:
            return MIAOYUE_ADP_ERR_UNSUPPORTED;

        case 0x0DU:
            return MIAOYUE_ADP_ERR_UNSUPPORTED;

        case 0x0EU:
            if ((p[0] == 0U) || (p[0] > 8U)) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            action->type = MIAOYUE_ADP_ACTION_SET_RF_TX_DC;
            action->value.rf_tx_dc.antenna = (uint8_t)(p[0] - 1U);
            action->value.rf_tx_dc.i_dc = (int16_t)ReadLe16(&p[1]);
            action->value.rf_tx_dc.q_dc = (int16_t)ReadLe16(&p[3]);
            return MIAOYUE_ADP_OK;

        case 0x10U:
            action->type = MIAOYUE_ADP_ACTION_EXIT_UPGRADE;
            return MIAOYUE_ADP_OK;

        default:
            return MIAOYUE_ADP_ERR_UNSUPPORTED;
    }
}

void MiaoyueAdp_InitContext(MiaoyueAdpContext *context)
{
    if (context != 0) {
        memset(context, 0, sizeof(*context));
    }
}

int MiaoyueAdp_ExecuteAction(MiaoyueAdpContext *context,
                             const MiaoyueAdpOps *ops,
                             const MiaoyueAdpAction *action)
{
    if ((context == 0) || (ops == 0) || (action == 0)) {
        return MIAOYUE_ADP_ERR_ARG;
    }

    switch (action->type) {
        case MIAOYUE_ADP_ACTION_NONE:
            return MIAOYUE_ADP_OK;

        case MIAOYUE_ADP_ACTION_SET_WORK_MODE:
            if (ops->set_work_mode == 0) {
                return MIAOYUE_ADP_ERR_UNSUPPORTED;
            }
            return (ops->set_work_mode(ops->user, action->value.work_mode) == 0) ?
                   MIAOYUE_ADP_OK : MIAOYUE_ADP_ERR_BACKEND;

        case MIAOYUE_ADP_ACTION_SET_RATE:
            context->pending_params.rate = action->value.rate;
            context->pending_params.rate_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_SET_SLOT:
            context->pending_params.slot = action->value.slot;
            context->pending_params.slot_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_SET_TX_POWER:
            context->pending_params.tx_power = action->value.tx_power;
            context->pending_params.tx_power_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_SET_FREQUENCY:
            context->pending_params.frequency_hz = action->value.frequency_hz;
            context->pending_params.frequency_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_SET_SYNC_MODE:
            if (action->value.local_sync > 1U) {
                return MIAOYUE_ADP_ERR_RANGE;
            }
            context->pending_params.local_sync = action->value.local_sync;
            context->pending_params.local_sync_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_SET_RF_MASK:
            context->pending_params.rf_mask = action->value.rf_mask;
            context->pending_params.rf_mask_valid = 1U;
            return CallSetWorkParams(context, ops);

        case MIAOYUE_ADP_ACTION_DATA_TRANSFER:
            if (action->value.data_transfer_enabled != 0U) {
                return CallVoidResult(ops->start_data_transfer, ops->user);
            }
            return CallVoidResult(ops->stop_data_transfer, ops->user);

        case MIAOYUE_ADP_ACTION_SET_UTC:
            if (ops->set_utc_seconds == 0) {
                return MIAOYUE_ADP_ERR_UNSUPPORTED;
            }
            ops->set_utc_seconds(ops->user, action->value.utc_seconds);
            return MIAOYUE_ADP_OK;

        case MIAOYUE_ADP_ACTION_SET_RF_TX_DC:
            if (ops->set_rf_tx_dc == 0) {
                return MIAOYUE_ADP_ERR_UNSUPPORTED;
            }
            return (ops->set_rf_tx_dc(ops->user,
                                      action->value.rf_tx_dc.antenna,
                                      action->value.rf_tx_dc.i_dc,
                                      action->value.rf_tx_dc.q_dc) == 0) ?
                   MIAOYUE_ADP_OK : MIAOYUE_ADP_ERR_BACKEND;

        case MIAOYUE_ADP_ACTION_RESET:
            return CallVoidResult(ops->request_reset, ops->user);

        case MIAOYUE_ADP_ACTION_FIRMWARE_UPGRADE:
            return CallVoidResult(ops->request_firmware_upgrade, ops->user);

        case MIAOYUE_ADP_ACTION_CONFIRM_TRIAL:
            return CallVoidResult(ops->confirm_trial, ops->user);

        case MIAOYUE_ADP_ACTION_EXIT_UPGRADE:
            return CallVoidResult(ops->exit_upgrade, ops->user);

        case MIAOYUE_ADP_ACTION_ROLLBACK:
            return CallVoidResult(ops->request_rollback, ops->user);

        case MIAOYUE_ADP_ACTION_WRITE_REG:
            if (ops->write_register == 0) {
                return MIAOYUE_ADP_ERR_UNSUPPORTED;
            }
            return (ops->write_register(ops->user,
                                        action->value.write_reg.address,
                                        action->value.write_reg.value) == 0) ?
                   MIAOYUE_ADP_OK : MIAOYUE_ADP_ERR_BACKEND;

        case MIAOYUE_ADP_ACTION_READ_REG:
        {
            uint32_t value;

            if (ops->read_register == 0) {
                return MIAOYUE_ADP_ERR_UNSUPPORTED;
            }
            if (ops->read_register(ops->user,
                                   action->value.read_reg.device,
                                   action->value.read_reg.address,
                                   &value) != 0) {
                return MIAOYUE_ADP_ERR_BACKEND;
            }
            context->last_read_register_device = action->value.read_reg.device;
            context->last_read_register_address = action->value.read_reg.address;
            context->last_read_register_value = value;
            context->last_read_register_valid = 1U;
            return MIAOYUE_ADP_OK;
        }

        default:
            return MIAOYUE_ADP_ERR_UNSUPPORTED;
    }
}
