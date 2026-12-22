#include "global.h"
#include "host_field.h"

// E08 read-only views for the host: FIELD_VIEW and RENTALS (host_field.h).
// Neither changes any state; both answer from the state of the update before.

#if HOST_INTERFACE || TESTING
#include "event_object_movement.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "main.h"
#include "overworld.h"
#include "plaza_exhibition.h"
#include "region_map.h"
#include "script.h"
#include "sprite.h"
#include "constants/characters.h"

STATIC_ASSERT(HOST_FIELD_LABEL_LEN + HOST_FIELD_LABEL + 4 == HOST_FIELD_VIEW_REPLY, HostFieldViewSize);
STATIC_ASSERT(HOST_FIELD_VIEW_REPLY <= HOST_REPLY_PAYLOAD, HostFieldViewFitsReply);
STATIC_ASSERT(HOST_RENTALS_REPLY == HOST_RENTALS_ROWS + HOST_RENTALS_COUNT * PLAZA_WIRE_RENTAL_SIZE, HostRentalsSize);
STATIC_ASSERT(HOST_RENTALS_REPLY <= HOST_REPLY_PAYLOAD, HostRentalsFitReply);

static void Put16(u8 *b, u32 value)
{
    b[0] = value;
    b[1] = value >> 8;
}

static void PutText(u8 *dst, const u8 *src, u32 size)
{
    memset(dst, EOS, size);
    for (u32 i = 0; i < size - 1 && src[i] != EOS; i++)
        dst[i] = src[i];
}

// The same frame and position BuildOamBuffer draws, or FALSE when none is drawn.
static bool32 Avatar(u8 *reply)
{
    const struct ObjectEvent *player;
    const struct ObjectEventGraphicsInfo *info;
    const struct Sprite *sprite;
    const union AnimCmd *cmd;
    s32 x, y;

    if (gPlayerAvatar.objectEventId >= OBJECT_EVENTS_COUNT)
        return FALSE;
    player = &gObjectEvents[gPlayerAvatar.objectEventId];
    if (!player->active || !player->isPlayer || player->spriteId >= MAX_SPRITES)
        return FALSE;
    sprite = &gSprites[player->spriteId];
    if (!sprite->inUse || sprite->invisible)
        return FALSE;
    cmd = &sprite->anims[sprite->animNum][sprite->animCmdIndex];
    if (cmd->type < 0) // a loop, jump or end is never the current command once it has run
        return FALSE;
    x = sprite->x + sprite->x2 + sprite->centerToCornerVecX;
    y = sprite->y + sprite->y2 + sprite->centerToCornerVecY;
    if (sprite->coordOffsetEnabled)
    {
        x += gSpriteCoordOffsetX;
        y += gSpriteCoordOffsetY;
    }
    info = GetObjectEventGraphicsInfo(player->graphicsId);
    reply[HOST_FIELD_FACING] = player->facingDirection;
    reply[HOST_FIELD_FRAME] = cmd->frame.imageValue;
    reply[HOST_FIELD_FLIP] = cmd->frame.hFlip ^ sprite->hFlip;
    Put16(&reply[HOST_FIELD_SX], x);
    Put16(&reply[HOST_FIELD_SY], y);
    reply[HOST_FIELD_WIDTH] = info->width;
    reply[HOST_FIELD_HEIGHT] = info->height;
    Put16(&reply[HOST_FIELD_GRAPHICS], player->graphicsId);
    return TRUE;
}

u32 HostField_View(const u8 *payload, u8 *reply, u16 *replyLen)
{
    u8 label[32];

    (void)payload;
    memset(reply, 0, HOST_FIELD_VIEW_REPLY);
    memset(&reply[HOST_FIELD_NAME], EOS, HOST_FIELD_NAME_LEN + HOST_FIELD_LABEL_LEN);
    *replyLen = HOST_FIELD_VIEW_REPLY;
    if (gMain.callback2 != CB2_Overworld || gMain.inBattle || !gSaveBlock1Ptr || !gSaveBlock2Ptr)
        return HOST_OK;

    reply[HOST_FIELD_FLAGS] = HOST_FIELD_LOADED;
    // CB1_Overworld's own condition for starting a pending match battle.
    if (!ArePlayerFieldControlsLocked() && !ScriptContext_IsEnabled() && IsPlayerStandingStill())
        reply[HOST_FIELD_FLAGS] |= HOST_FIELD_FREE;
    if (PlazaFieldMatchReady())
        reply[HOST_FIELD_FLAGS] |= HOST_FIELD_DUEL_READY;
    if (PlazaCourtReady())
        reply[HOST_FIELD_FLAGS] |= HOST_FIELD_COURT_READY;
    if (Avatar(reply))
        reply[HOST_FIELD_FLAGS] |= HOST_FIELD_AVATAR;
    PutText(&reply[HOST_FIELD_NAME], gSaveBlock2Ptr->playerName, HOST_FIELD_NAME_LEN);
    GetMapNameGeneric(label, gMapHeader.regionMapSectionId);
    PutText(&reply[HOST_FIELD_LABEL], label, HOST_FIELD_LABEL_LEN);
    return HOST_OK;
}

u32 HostField_Rentals(const u8 *payload, u8 *reply, u16 *replyLen)
{
    const struct PlazaSave *plaza = &gSaveBlock3Ptr->plaza;
    u32 first = payload[0], check = 0x811C9DC5;
    u8 row[PLAZA_WIRE_RENTAL_SIZE];

    if ((first != 0 && first != HOST_RENTALS_COUNT) || payload[1] || payload[2] || payload[3])
        return HOST_INVALID;
    if (!PlazaActive())
        return HOST_BAD_STATE;
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        PlazaPackRental(row, &plaza->current.mons[i]);
        for (u32 j = 0; j < sizeof(row); j++)
            check = (check ^ row[j]) * 0x01000193;
        if (i >= first && i < first + HOST_RENTALS_COUNT)
            memcpy(&reply[HOST_RENTALS_ROWS + (i - first) * sizeof(row)], row, sizeof(row));
    }
    reply[0] = first;
    reply[1] = HOST_RENTALS_COUNT;
    reply[2] = plaza->dirty;
    reply[3] = 0;
    Put16(&reply[HOST_RENTALS_CHECK], check);
    Put16(&reply[HOST_RENTALS_CHECK + 2], check >> 16);
    *replyLen = HOST_RENTALS_REPLY;
    return HOST_OK;
}

#endif // HOST_INTERFACE || TESTING
