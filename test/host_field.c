#include "global.h"
#include "event_object_movement.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "host_field.h"
#include "main.h"
#include "overworld.h"
#include "plaza.h"
#include "plaza_exhibition.h"
#include "pokemon_storage_system.h"
#include "region_map.h"
#include "script.h"
#include "sprite.h"
#include "string_util.h"
#include "test/test.h"
#include "trainer_pokemon_sprites.h"
#include "constants/characters.h"
#include "constants/event_object_movement.h"
#include "constants/event_objects.h"
#include "constants/maps.h"
#include "constants/moves.h"
#include "constants/region_map_sections.h"

// E08 read-only commands. `e08 RAW` lines are the handoff's wire examples.
#define PARTY (gParties[B_TRAINER_PLAYER])
#define REPLY gHostMailbox.reply
#define FLAGS (REPLY.payload[HOST_FIELD_FLAGS])

static EWRAM_DATA u32 sSeq = 0;
static EWRAM_DATA struct HostMailbox sBefore = {0};
static EWRAM_DATA char sHex[2 * HOST_RENTALS_REPLY + 1] = {0};

static void ResetHost(u32 caps)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = caps;
    sSeq = 0;
}

static u32 Send(u16 id, const void *payload, u32 len)
{
    memset(gHostMailbox.command.payload, 0xAA, sizeof(gHostMailbox.command.payload));
    if (payload != NULL)
        memcpy(gHostMailbox.command.payload, payload, len);
    gHostMailbox.command.id = id;
    gHostMailbox.command.len = len;
    gHostMailbox.command.seq = ++sSeq;
    HostInterface_Update();
    EXPECT_EQ(REPLY.seq, sSeq);
    EXPECT_EQ(REPLY.id, id);
    if (REPLY.status != HOST_OK)
    {
        EXPECT_EQ(REPLY.len, 0);
        for (u32 i = 0; i < HOST_REPLY_PAYLOAD; i++)
            EXPECT_EQ(REPLY.payload[i], 0);
    }
    return REPLY.status;
}

static void Raw(const char *tag)
{
    static const char digits[] = "0123456789abcdef";
    u32 n = REPLY.len;
    for (u32 i = 0; i < n; i++)
    {
        sHex[2 * i] = digits[REPLY.payload[i] >> 4];
        sHex[2 * i + 1] = digits[REPLY.payload[i] & 15];
    }
    sHex[2 * n] = '\0';
    Test_MgbaPrintf("e08 RAW %s id=%d status=%d len=%d reply=%s", tag, REPLY.id, REPLY.status, n, sHex);
}

static s32 ReadS16(u32 offset)
{
    return (s16)(REPLY.payload[offset] | (REPLY.payload[offset + 1] << 8));
}

static u32 ReadCheck(void)
{
    const volatile u8 *b = &REPLY.payload[HOST_RENTALS_CHECK];
    return b[0] | (b[1] << 8) | (b[2] << 16) | ((u32)b[3] << 24);
}

// FIELD_VIEW as the field's own update would see it.
static u32 View(void)
{
    MainCallback callback = gMain.callback2;
    u32 status;

    gMain.callback2 = CB2_Overworld;
    status = Send(HOST_CMD_FIELD_VIEW, NULL, 0);
    gMain.callback2 = callback;
    EXPECT_EQ(REPLY.len, HOST_FIELD_VIEW_REPLY);
    for (u32 i = HOST_FIELD_VIEW_REPLY - 4; i < HOST_REPLY_PAYLOAD; i++)
        EXPECT_EQ(REPLY.payload[i], 0);
    return status;
}

static void SetUpField(void)
{
    ResetHost(HOST_CAPS);
    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetPokemonStorageSystem();
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    memset(&gPlayerAvatar, 0, sizeof(gPlayerAvatar));
    memset(gObjectEvents, 0, sizeof(gObjectEvents));
    gPlayerAvatar.objectEventId = OBJECT_EVENTS_COUNT; // no avatar yet
    gSpriteCoordOffsetX = gSpriteCoordOffsetY = 0;
    UnlockPlayerFieldControls();
    ScriptContext_Init();
    StringCopy(gSaveBlock2Ptr->playerName, COMPOUND_STRING("AgentA"));
    gMapHeader.regionMapSectionId = MAPSEC_LITTLEROOT_TOWN;
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN);
    ZeroPlayerPartyMons();
    CreateMon(&PARTY[0], SPECIES_TREECKO, 5, 0, OTID_STRUCT_PLAYER_ID);
    SetMonMoveSlot(&PARTY[0], MOVE_POUND, 0); // a lead without moves is not ready
    CalculateMonStats(&PARTY[0]); // CreateMon leaves HP at 0
    CalculatePlayerPartyCount();
}

static void TearDownField(void)
{
    ResetSpriteData();
    memset(&gPlayerAvatar, 0, sizeof(gPlayerAvatar));
    memset(gObjectEvents, 0, sizeof(gObjectEvents));
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    memset(&gMapHeader, 0, sizeof(gMapHeader));
    gSpriteCoordOffsetX = gSpriteCoordOffsetY = 0;
    ResetPokemonStorageSystem();
    ZeroPlayerPartyMons();
    UnlockPlayerFieldControls();
    ScriptContext_Init();
    ResetHost(0);
}

static struct Sprite *PlacePlayer(u16 graphicsId, s32 x, s32 y)
{
    struct ObjectEvent *player = &gObjectEvents[0];

    player->active = player->isPlayer = TRUE;
    player->graphicsId = graphicsId;
    player->facingDirection = DIR_SOUTH;
    player->spriteId = CreateObjectGraphicsSprite(graphicsId, SpriteCallbackDummy, x, y, 0);
    ASSUME(player->spriteId < MAX_SPRITES);
    gPlayerAvatar.objectEventId = 0;
    return &gSprites[player->spriteId];
}

static void Court(void)
{
    struct RentalTeam team;

    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = PLAZA_COURT_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_COURT_ENTRY_Y;
    PlazaPreset(&team, 0);
    EXPECT(PlazaCheckIn(&team));
}

TEST("Host field commands check length, capability, payload and state in that order")
{
    u8 p[HOST_RENTALS_SIZE + 1] = {0};

    SetUpField();
    EXPECT_EQ(Send(HOST_CMD_FIELD_VIEW, p, 1), HOST_BAD_LENGTH);
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, 3), HOST_BAD_LENGTH);
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, 5), HOST_BAD_LENGTH);
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, HOST_RENTALS_SIZE), HOST_BAD_STATE); // not checked in
    Court();
    for (u32 first = 0; first < 256; first++)
    {
        p[0] = first;
        EXPECT_EQ(Send(HOST_CMD_RENTALS, p, HOST_RENTALS_SIZE), first == 0 || first == 3 ? HOST_OK : HOST_INVALID);
    }
    p[0] = 0;
    for (u32 i = 1; i < HOST_RENTALS_SIZE; i++)
    {
        p[i] = 1;
        EXPECT_EQ(Send(HOST_CMD_RENTALS, p, HOST_RENTALS_SIZE), HOST_INVALID);
        p[i] = 0;
    }
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_ROSTER;
    p[0] = 1; // the missing capability is reported before the bad payload
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, HOST_RENTALS_SIZE), HOST_BAD_STATE);
    EXPECT_EQ(Send(HOST_CMD_FIELD_VIEW, p, 0), HOST_OK);
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_SESSION;
    EXPECT_EQ(Send(HOST_CMD_FIELD_VIEW, p, 0), HOST_BAD_STATE);
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_COMMANDS;
    EXPECT_EQ(Send(HOST_CMD_FIELD_VIEW, p, 0), HOST_BAD_STATE);
    TearDownField();
}

TEST("Host field view is empty outside the field and in battle")
{
    SetUpField();
    PlacePlayer(OBJ_EVENT_GFX_BRENDAN_NORMAL, 120, 80);
    for (u32 i = 0; i < 2; i++)
    {
        if (i == 0)
        {
            EXPECT_EQ(Send(HOST_CMD_FIELD_VIEW, NULL, 0), HOST_OK); // the test runner's callback
            Raw("view-outside");
        }
        else
        {
            gMain.inBattle = TRUE;
            EXPECT_EQ(View(), HOST_OK);
            gMain.inBattle = FALSE;
        }
        EXPECT_EQ(REPLY.len, HOST_FIELD_VIEW_REPLY);
        for (u32 j = 0; j < HOST_FIELD_VIEW_REPLY; j++)
            EXPECT_EQ(REPLY.payload[j], j >= HOST_FIELD_NAME && j < HOST_FIELD_VIEW_REPLY - 4 ? EOS : 0);
    }
    TearDownField();
}

TEST("Host field view reports free and ready exactly when the match commands and battle start would")
{
    u8 eggs = TRUE;

    SetUpField();
    EXPECT_EQ(View(), HOST_OK);
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE | HOST_FIELD_DUEL_READY);
    EXPECT_EQ(Send(HOST_CMD_FIELD_LEAD, NULL, 0), HOST_OK);

    LockPlayerFieldControls();
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_DUEL_READY);
    UnlockPlayerFieldControls();
    ScriptContext_Enable();
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_DUEL_READY);
    ScriptContext_Init();
    UnlockPlayerFieldControls(); // enabling the script locked them
    gPlayerAvatar.tileTransitionState = T_TILE_TRANSITION;
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_DUEL_READY);
    gPlayerAvatar.tileTransitionState = T_TILE_CENTER;

    SetMonData(&PARTY[0], MON_DATA_IS_EGG, &eggs); // no healthy lead
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE);
    EXPECT_EQ(Send(HOST_CMD_FIELD_LEAD, NULL, 0), HOST_BAD_STATE);

    Court();
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE | HOST_FIELD_COURT_READY);
    gPlazaExhibition.state = PLAZA_EXHIBITION_STAGING; // a lineup may still be replaced
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE | HOST_FIELD_COURT_READY);
    gPlazaExhibition.state = PLAZA_EXHIBITION_ACTIVE;
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE);
    gPlazaExhibition.state = PLAZA_EXHIBITION_NONE;
    gSaveBlock1Ptr->pos.y = PLAZA_LOBBY_Y;
    View();
    EXPECT_EQ(FLAGS, HOST_FIELD_LOADED | HOST_FIELD_FREE);
    TearDownField();
}

TEST("Host field view gives the avatar's drawn position, facing, frame and flip")
{
    static const u16 graphics[] = {
        OBJ_EVENT_GFX_BRENDAN_NORMAL, OBJ_EVENT_GFX_MAY_NORMAL, OBJ_EVENT_GFX_RED, OBJ_EVENT_GFX_LEAF,
        OBJ_EVENT_GFX_LINK_RS_BRENDAN, OBJ_EVENT_GFX_LINK_RS_MAY, OBJ_EVENT_GFX_WALLY, OBJ_EVENT_GFX_STEVEN,
        OBJ_EVENT_GFX_BRENDAN_MACH_BIKE,
    };
    static const struct { u8 anim, facing, frame, flip; } poses[] = {
        {ANIM_STD_FACE_SOUTH, DIR_SOUTH, 0, 0},
        {ANIM_STD_FACE_NORTH, DIR_NORTH, 1, 0},
        {ANIM_STD_FACE_WEST, DIR_WEST, 2, 0},
        {ANIM_STD_FACE_EAST, DIR_EAST, 2, 1},
        {ANIM_STD_GO_SOUTH, DIR_SOUTH, 3, 0},
        {ANIM_STD_GO_EAST, DIR_EAST, 7, 1},
    };

    for (u32 g = 0; g < ARRAY_COUNT(graphics); g++)
    {
        SetUpField();
        struct Sprite *sprite = PlacePlayer(graphics[g], 120, 80);
        const struct ObjectEventGraphicsInfo *info = GetObjectEventGraphicsInfo(graphics[g]);
        sprite->coordOffsetEnabled = TRUE;
        for (u32 i = 0; i < ARRAY_COUNT(poses); i++)
        {
            gObjectEvents[0].facingDirection = poses[i].facing;
            StartSpriteAnim(sprite, poses[i].anim);
            sprite->x2 = i;
            sprite->y2 = -2 * (s32)i;
            gSpriteCoordOffsetX = -30 * (s32)i; // off the left edge at the end
            gSpriteCoordOffsetY = 5 * i;
            AnimateSprites();
            BuildOamBuffer();
            EXPECT_EQ(View(), HOST_OK);
            EXPECT(FLAGS & HOST_FIELD_AVATAR);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_FACING], poses[i].facing);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_FRAME], poses[i].frame);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_FLIP], poses[i].flip);
            EXPECT_EQ(ReadS16(HOST_FIELD_SX), 120 + (s32)i - 30 * (s32)i - info->width / 2);
            EXPECT_EQ(ReadS16(HOST_FIELD_SY), 80 - 2 * (s32)i + 5 * (s32)i - info->height / 2);
            // What the hardware is given.
            EXPECT_EQ(ReadS16(HOST_FIELD_SX) & 0x1FF, sprite->oam.x);
            EXPECT_EQ(ReadS16(HOST_FIELD_SY) & 0xFF, sprite->oam.y);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_FLIP], (sprite->oam.matrixNum >> 3) & 1);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_WIDTH], info->width);
            EXPECT_EQ(REPLY.payload[HOST_FIELD_HEIGHT], info->height);
            EXPECT_EQ(ReadS16(HOST_FIELD_GRAPHICS), graphics[g]);
            if (g == 0)
                Raw("view-avatar");
        }
        sprite->invisible = TRUE;
        View();
        EXPECT(!(FLAGS & HOST_FIELD_AVATAR));
        for (u32 i = HOST_FIELD_FACING; i < HOST_FIELD_NAME; i++)
            EXPECT_EQ(REPLY.payload[i], 0);
        TearDownField();
    }
}

TEST("Host field view pads the trainer name and every map label")
{
    u8 want[32];
    u32 longest = 0;

    SetUpField();
    for (u32 section = 0; section < MAPSEC_NONE; section++)
    {
        gMapHeader.regionMapSectionId = section;
        GetMapNameGeneric(want, section);
        View();
        u32 n = StringLength(want);
        longest = max(longest, n);
        EXPECT_LT(n, HOST_FIELD_LABEL_LEN);
        for (u32 i = 0; i < HOST_FIELD_LABEL_LEN; i++)
            EXPECT_EQ(REPLY.payload[HOST_FIELD_LABEL + i], i < n ? want[i] : EOS);
        for (u32 i = 0; i < HOST_FIELD_NAME_LEN; i++)
            EXPECT_EQ(REPLY.payload[HOST_FIELD_NAME + i], i < 6 ? gSaveBlock2Ptr->playerName[i] : EOS);
    }
    EXPECT_GT(longest, 0);
    TearDownField();
}

TEST("Host rentals return the live edited build in two chunks that START accepts")
{
    struct PlazaWireTeam wire = {0};
    struct RentalTeam team;
    u8 p[HOST_RENTALS_SIZE] = {0};
    u32 check[2], old;

    SetUpField();
    Court();
    gSaveBlock3Ptr->plaza.current.mons[4].nature = NATURE_ADAMANT;
    gSaveBlock3Ptr->plaza.dirty = TRUE;
    HostInterface_Update(); // the session as it stands before the first command
    sBefore = gHostMailbox;
    for (u32 chunk = 0; chunk < 2; chunk++)
    {
        p[0] = 3 * chunk;
        EXPECT_EQ(Send(HOST_CMD_RENTALS, p, sizeof(p)), HOST_OK);
        Raw(chunk ? "rentals-3" : "rentals-0");
        EXPECT_EQ(REPLY.len, HOST_RENTALS_REPLY);
        EXPECT_EQ(REPLY.payload[0], 3 * chunk);
        EXPECT_EQ(REPLY.payload[1], 3);
        EXPECT_EQ(REPLY.payload[2], TRUE);
        EXPECT_EQ(REPLY.payload[3], 0);
        check[chunk] = ReadCheck();
        for (u32 i = 0; i < 3 * PLAZA_WIRE_RENTAL_SIZE; i++)
            wire.bytes[3 * chunk * PLAZA_WIRE_RENTAL_SIZE + i] = REPLY.payload[HOST_RENTALS_ROWS + i];
    }
    old = 0x811C9DC5;
    for (u32 i = 0; i < PLAZA_WIRE_TEAM_NAME; i++)
        old = (old ^ wire.bytes[i]) * 0x01000193;
    EXPECT_EQ(check[0], old);
    EXPECT_EQ(check[1], old);
    // The session region keeps its layout: only its sequence number moved.
    sBefore.session.seq = gHostMailbox.session.seq;
    EXPECT_EQ(memcmp(&sBefore.session, (const void *)&gHostMailbox.session, sizeof(sBefore.session)), 0);

    wire.bytes[PLAZA_WIRE_TEAM_NAME] = EOS;
    EXPECT(PlazaUnpackTeam(&team, &wire));
    EXPECT_EQ(memcmp(team.mons, gSaveBlock3Ptr->plaza.current.mons, sizeof(team.mons)), 0);

    // An edit between the chunks shows in the check.
    gSaveBlock3Ptr->plaza.current.mons[0].nature = NATURE_BOLD;
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, sizeof(p)), HOST_OK);
    EXPECT_NE(ReadCheck(), old);
    gSaveBlock3Ptr->plaza.current.mons[0].nature = team.mons[0].nature;

    // Those bytes, sent back as both lineups, start a match.
    u8 lineup[PLAZA_LINEUP_SIZE] = {0, 5, 0, 1, 2};
    u8 start[PLAZA_MATCH_SIZE] = {9, 0, 0, 0, PLAZA_MODE_DUEL};
    memcpy(&lineup[PLAZA_LINEUP_TEAM], wire.bytes, sizeof(wire.bytes));
    EXPECT_EQ(Send(HOST_CMD_LINEUP, lineup, sizeof(lineup)), HOST_OK);
    lineup[PLAZA_LINEUP_SIDE] = 1;
    EXPECT_EQ(Send(HOST_CMD_LINEUP, lineup, sizeof(lineup)), HOST_OK);
    EXPECT_EQ(Send(HOST_CMD_START, start, sizeof(start)), HOST_OK);
    EXPECT_EQ(Send(HOST_CMD_RENTALS, p, sizeof(p)), HOST_OK); // still the six, not the match's three
    EXPECT_EQ(ReadCheck(), old);
    u8 abort[PLAZA_MATCH_SIZE] = {9, 0, 0, 0, PLAZA_ABORT_CANCEL};
    EXPECT_EQ(Send(HOST_CMD_ABORT, abort, sizeof(abort)), HOST_OK);
    TearDownField();
}
