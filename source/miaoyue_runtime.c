#include "miaoyue_runtime.h"

#include <string.h>

#define MIAOYUE_RUNTIME_LEGACY_COMMAND_SIZE 10U
#define MIAOYUE_RUNTIME_LEGACY_ERR_CHECKSUM (-4)

static uint8_t LegacyChecksum(const uint8_t *frame)
{
    uint32_t sum = 0U;
    uint32_t i;

    for (i = 2U; i <= 8U; i++) {
        sum += frame[i];
    }
    return (uint8_t)sum;
}

static int ParseLegacyRollbackDiagnostic(const uint8_t *data, uint32_t length,
                                         uint8_t bus, MiaoyueTtsCommand *command)
{
    if ((data == 0) || (command == 0)) {
        return MIAOYUE_TTS_ERR_ARG;
    }
    if (length != MIAOYUE_RUNTIME_LEGACY_COMMAND_SIZE) {
        return MIAOYUE_TTS_ERR_LENGTH;
    }
    if ((data[0] != 0x76U) || (data[1] != 0x25U)) {
        return MIAOYUE_TTS_ERR_HEADER;
    }
    if (data[2] != 0x0CU) {
        return MIAOYUE_TTS_ERR_HEADER;
    }
    if (data[9] != LegacyChecksum(data)) {
        return MIAOYUE_RUNTIME_LEGACY_ERR_CHECKSUM;
    }

    memset(command, 0, sizeof(*command));
    command->command = data[2];
    memcpy(command->params, &data[3], sizeof(command->params));
    command->bus = bus;
    return MIAOYUE_TTS_OK;
}

static const char *TtsErrorReason(int status)
{
    switch (status) {
        case MIAOYUE_TTS_ERR_ARG:
            return "arg";
        case MIAOYUE_TTS_ERR_HEADER:
            return "header";
        case MIAOYUE_TTS_ERR_LENGTH:
            return "length";
        case MIAOYUE_RUNTIME_LEGACY_ERR_CHECKSUM:
            return "checksum";
        case MIAOYUE_TTS_ERR_FRAME:
            return "frame";
        default:
            return "unknown";
    }
}

static const char *AdpErrorReason(int status)
{
    switch (status) {
        case MIAOYUE_ADP_ERR_ARG:
            return "arg";
        case MIAOYUE_ADP_ERR_RANGE:
            return "range";
        case MIAOYUE_ADP_ERR_UNSUPPORTED:
            return "unsupported";
        case MIAOYUE_ADP_ERR_BACKEND:
            return "backend";
        default:
            return "unknown";
    }
}

static char HexDigit(uint8_t value)
{
    if (value < 10U) {
        return (char)('0' + value);
    }
    return (char)('A' + (value - 10U));
}

static void AppendHexByte(char *text, uint32_t *pos, uint8_t value)
{
    text[*pos] = '0';
    (*pos)++;
    text[*pos] = 'x';
    (*pos)++;
    text[*pos] = HexDigit((uint8_t)(value >> 4U));
    (*pos)++;
    text[*pos] = HexDigit((uint8_t)(value & 0x0FU));
    (*pos)++;
}

static void AppendHexByteBare(char *text, uint32_t *pos, uint8_t value)
{
    text[*pos] = HexDigit((uint8_t)(value >> 4U));
    (*pos)++;
    text[*pos] = HexDigit((uint8_t)(value & 0x0FU));
    (*pos)++;
}

static void AppendText(char *text, uint32_t *pos, const char *value)
{
    uint32_t i;

    for (i = 0U; (value[i] != '\0') && (*pos < 95U); i++) {
        text[*pos] = value[i];
        (*pos)++;
    }
}

static void AppendU32(char *text, uint32_t *pos, uint32_t value)
{
    char digits[10];
    uint32_t count = 0U;

    do {
        digits[count] = (char)('0' + (value % 10U));
        value /= 10U;
        count++;
    } while ((value != 0U) && (count < (uint32_t)sizeof(digits)));

    while ((count > 0U) && (*pos < 95U)) {
        count--;
        text[*pos] = digits[count];
        (*pos)++;
    }
}

static void RuntimeLog(MiaoyueRuntimeContext *context,
                       const char *reason,
                       const MiaoyueTtsCommand *command)
{
    char text[96];
    uint32_t pos = 0U;
    uint32_t i;

    if ((context == 0) || (context->log == 0) || (reason == 0)) {
        return;
    }
    (void)memset(text, 0, sizeof(text));
    (void)memcpy(&text[pos], "RC ERR reason=", 14U);
    pos += 14U;
    for (i = 0U; (reason[i] != '\0') && (pos < (sizeof(text) - 1U)); i++) {
        text[pos] = reason[i];
        pos++;
    }
    if (command != 0) {
        (void)memcpy(&text[pos], " command=", 9U);
        pos += 9U;
        AppendHexByte(text, &pos, command->command);
        (void)memcpy(&text[pos], " bus=", 5U);
        pos += 5U;
        AppendHexByte(text, &pos, command->bus);
    }
    text[pos] = '\n';
    context->log(context->log_user, text);
}

static void RuntimeLogOk(MiaoyueRuntimeContext *context,
                         const MiaoyueTtsCommand *command)
{
    char text[96];
    uint32_t pos = 0U;

    if ((context == 0) || (context->log == 0) || (command == 0)) {
        return;
    }

    (void)memset(text, 0, sizeof(text));
    AppendText(text, &pos, "RC OK CMD_");
    AppendHexByteBare(text, &pos, command->command);
    switch (command->command) {
        case 0x01U:
            AppendText(text, &pos, " workMode=");
            AppendU32(text, &pos, command->params[0]);
            break;
        case 0x02U:
            AppendText(text, &pos, " rate=");
            AppendU32(text, &pos, command->params[0]);
            break;
        case 0x03U:
            AppendText(text, &pos, " slotConfig=");
            AppendU32(text, &pos, command->params[0]);
            break;
        case 0x04U:
            AppendText(text, &pos, " txPower=");
            AppendU32(text, &pos, command->params[0]);
            break;
        default:
            break;
    }
    text[pos] = '\n';
    context->log(context->log_user, text);
}

void MiaoyueRuntime_Init(MiaoyueRuntimeContext *context)
{
    if (context != 0) {
        memset(context, 0, sizeof(*context));
        MiaoyueTts_CanRxInit(&context->can_rx);
        MiaoyueAdp_InitContext(&context->adp);
    }
}

void MiaoyueRuntime_SetLog(MiaoyueRuntimeContext *context,
                           void (*log)(void *user, const char *text),
                           void *user)
{
    if (context != 0) {
        context->log = log;
        context->log_user = user;
    }
}

int MiaoyueRuntime_ProcessCanFrame(MiaoyueRuntimeContext *context,
                                   const MiaoyueAdpOps *ops,
                                   const MiaoyueCanFrame *frame)
{
    MiaoyueTtsCommand command;
    MiaoyueAdpAction action;
    int rx_status;
    int exec_status;

    if ((context == 0) || (ops == 0) || (frame == 0)) {
        return MIAOYUE_RUNTIME_ERROR;
    }

    rx_status = MiaoyueTts_CanRxAccept(&context->can_rx, frame, &command);
    if (rx_status != MIAOYUE_TTS_RX_COMMAND) {
        context->error_count++;
        context->last_result = MIAOYUE_RUNTIME_ERROR;
        RuntimeLog(context, TtsErrorReason(context->can_rx.last_error), 0);
        return MIAOYUE_RUNTIME_ERROR;
    }

    rx_status = MiaoyueAdp_TranslateCommand(&command, &action);
    if (rx_status != MIAOYUE_ADP_OK) {
        context->error_count++;
        context->last_command = command.command;
        context->last_command_bus = command.bus;
        context->last_result = MIAOYUE_RUNTIME_ERROR;
        RuntimeLog(context, AdpErrorReason(rx_status), &command);
        return MIAOYUE_RUNTIME_ERROR;
    }

    exec_status = MiaoyueAdp_ExecuteAction(&context->adp, ops, &action);
    context->last_command = command.command;
    context->last_command_bus = command.bus;
    if (exec_status != MIAOYUE_ADP_OK) {
        context->error_count++;
        context->last_result = exec_status;
        RuntimeLog(context, AdpErrorReason(exec_status), &command);
        return MIAOYUE_RUNTIME_ERROR;
    }

    context->command_count++;
    context->last_result = MIAOYUE_RUNTIME_EXECUTED;
    RuntimeLogOk(context, &command);
    return MIAOYUE_RUNTIME_EXECUTED;
}

int MiaoyueRuntime_ProcessLegacyCommand(MiaoyueRuntimeContext *context,
                                        const MiaoyueAdpOps *ops,
                                        const uint8_t *data,
                                        uint32_t length,
                                        uint8_t bus)
{
    MiaoyueTtsCommand command;
    MiaoyueAdpAction action;
    int exec_status;

    if ((context == 0) || (ops == 0) ||
        (ParseLegacyRollbackDiagnostic(data, length, bus, &command) != MIAOYUE_TTS_OK)) {
        if (context != 0) {
            context->error_count++;
            context->last_result = MIAOYUE_RUNTIME_ERROR;
            RuntimeLog(context, "parse", 0);
        }
        return MIAOYUE_RUNTIME_ERROR;
    }

    (void)memset(&action, 0, sizeof(action));
    action.type = MIAOYUE_ADP_ACTION_ROLLBACK;
    exec_status = MiaoyueAdp_ExecuteAction(&context->adp, ops, &action);
    context->last_command = command.command;
    context->last_command_bus = command.bus;
    if (exec_status != MIAOYUE_ADP_OK) {
        context->error_count++;
        context->last_result = exec_status;
        RuntimeLog(context, AdpErrorReason(exec_status), &command);
        return MIAOYUE_RUNTIME_ERROR;
    }

    context->command_count++;
    context->last_result = MIAOYUE_RUNTIME_EXECUTED;
    RuntimeLogOk(context, &command);
    return MIAOYUE_RUNTIME_EXECUTED;
}
