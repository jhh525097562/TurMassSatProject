#include "miaoyue_upgrade_session.h"

#include <string.h>

static MiaoyueSlotId SelectTargetSlot(MiaoyueSlotId current_slot)
{
    if (current_slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) {
        return (MiaoyueSlotId)MIAOYUE_SLOT_APP_B;
    }
    if (current_slot == (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) {
        return (MiaoyueSlotId)MIAOYUE_SLOT_APP_A;
    }
    return (MiaoyueSlotId)MIAOYUE_SLOT_APP_A;
}

int MiaoyueUpgradeSession_Begin(MiaoyueUpgradeSession *session,
                                 const MiaoyueImageWriterOps *ops,
                                 MiaoyueSlotId current_slot,
                                 uint32_t image_size,
                                 uint32_t image_crc,
                                 uint32_t entry_address)
{
    return MiaoyueUpgradeSession_BeginWithVersion(session,
                                                  ops,
                                                  current_slot,
                                                  image_size,
                                                  image_crc,
                                                  entry_address,
                                                  0U);
}

int MiaoyueUpgradeSession_BeginWithVersion(MiaoyueUpgradeSession *session,
                                           const MiaoyueImageWriterOps *ops,
                                           MiaoyueSlotId current_slot,
                                           uint32_t image_size,
                                           uint32_t image_crc,
                                           uint32_t entry_address,
                                           uint32_t app_version)
{
    MiaoyueSlotId target_slot;

    if ((session == 0) ||
        ((current_slot != (MiaoyueSlotId)MIAOYUE_SLOT_NONE) &&
         (current_slot != (MiaoyueSlotId)MIAOYUE_SLOT_APP_A) &&
         (current_slot != (MiaoyueSlotId)MIAOYUE_SLOT_APP_B) &&
         (current_slot != (MiaoyueSlotId)MIAOYUE_SLOT_DEFAULT))) {
        return -1;
    }

    memset(session, 0, sizeof(*session));
    target_slot = SelectTargetSlot(current_slot);
    session->current_slot = current_slot;
    session->target_slot = target_slot;
    session->image_size = image_size;
    session->image_crc = image_crc;
    session->app_version = app_version;

    return MiaoyueImageWriter_BeginWithEntryAndVersion(&session->writer,
                                                       ops,
                                                       target_slot,
                                                       image_size,
                                                       image_crc,
                                                       entry_address,
                                                       app_version);
}

int MiaoyueUpgradeSession_Write(MiaoyueUpgradeSession *session,
                                const uint8_t *data,
                                uint32_t length)
{
    if (session == 0) {
        return -1;
    }
    return MiaoyueImageWriter_Write(&session->writer, data, length);
}

int MiaoyueUpgradeSession_Finish(MiaoyueUpgradeSession *session,
                                 MiaoyueAppToBoot *request)
{
    if ((session == 0) || (request == 0)) {
        return -1;
    }
    if (MiaoyueImageWriter_Finish(&session->writer) != MIAOYUE_IMAGE_WRITER_OK) {
        return -1;
    }
    session->image_crc = session->writer.expected_crc;

    memset(request, 0, sizeof(*request));
    request->upgrade_state = (uint8_t)MIAOYUE_UPGRADE_READY;
    request->current_slot = (uint8_t)session->current_slot;
    request->confirmed_slot = (uint8_t)session->current_slot;
    request->pending_slot = (uint8_t)session->target_slot;
    request->previous_slot = (uint8_t)session->current_slot;
    request->app_request = (uint8_t)MIAOYUE_APP_REQUEST_UPGRADE;
    request->new_image_version = session->app_version;
    request->image_size = session->image_size;
    request->image_crc = session->image_crc;
    request->image_crc_copy = session->image_crc;
    return 0;
}
