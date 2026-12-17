#include "global.h"
#include "event_data.h"
#include "pokemon_storage_system.h"
#include "test/test.h"

#include "test_area.h"
#include "constants/event_objects.h"
#include "field_player_avatar.h"
#include "event_object_movement.h"
#include "constants/event_object_movement.h"
#include "bg.h"
#include "dma3.h"
#include "main.h"
#include "menu.h"
#include "sprite.h"
#include "task.h"
#include "text.h"
#include "trainer_pokemon_sprites.h"

TEST("Test area appearance leaves story gender unchanged")
{
    u8 gender;
    PARAMETRIZE { gender = MALE; }
    PARAMETRIZE { gender = FEMALE; }

    gSaveBlock2Ptr->playerGender = gender;
    gSaveBlock3Ptr->alternateTrainerLook = FALSE;
    EXPECT_EQ(GetPlayerAppearance(), gender);
    gSaveBlock3Ptr->alternateTrainerLook = TRUE;
    EXPECT_NE(GetPlayerAppearance(), gender);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, gender);
    gSaveBlock3Ptr->alternateTrainerLook = FALSE;
}

TEST("Test area PC seeds six level 50 Pokemon once per save")
{
    gSaveBlock3Ptr->testPCSignature = 0;
    InitTestPC();
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        struct BoxPokemon *box = &gSaveBlock3Ptr->testPC[i];
        EXPECT_NE(GetBoxMonData(box, MON_DATA_SPECIES), SPECIES_NONE);
        EXPECT_EQ(GetLevelFromBoxMonExp(box), 50);
        for (u32 stat = 0; stat < NUM_STATS; stat++)
            EXPECT_EQ(GetBoxMonData(box, MON_DATA_HP_IV + stat), MAX_PER_STAT_IVS);
        EXPECT_NE(GetBoxMonData(box, MON_DATA_MOVE1), MOVE_NONE);
        EXPECT_EQ(GetBoxMonData(box, MON_DATA_OT_ID), READ_OTID_FROM_SAVE);
        ZeroBoxMonData(box);
    }
    InitTestPC();
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_SPECIES), SPECIES_NONE);
}

TEST("Test area PC withdraws, deposits and protects the last usable Pokemon")
{
    struct Pokemon *party = gParties[B_TRAINER_PLAYER];
    ZeroPartyMons(party);
    CreateMon(party, SPECIES_WURMPLE, 5, 0, OTID_STRUCT_PRESET(0));
    gSaveBlock3Ptr->testPCSignature = 0;
    InitTestPC();
    gSpecialVar_0x8008 = 0;
    gSpecialVar_0x8004 = PARTY_SIZE;
    EXPECT(TransferTestPCMon());
    EXPECT_EQ(CalculatePlayerPartyCount(), 2);
    EXPECT_EQ(GetMonData(&party[1], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetMonData(&party[1], MON_DATA_SPECIES), SPECIES_SCEPTILE);
    EXPECT(!TransferTestPCMon());
    gSpecialVar_0x8004 = 0;
    EXPECT(TransferTestPCMon());
    EXPECT_EQ(CalculatePlayerPartyCount(), 1);
    EXPECT_EQ(GetMonData(party, MON_DATA_SPECIES), SPECIES_SCEPTILE);
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_SPECIES), SPECIES_WURMPLE);
    ZeroBoxMonData(&gSaveBlock3Ptr->testPC[0]);
    EXPECT(!TransferTestPCMon());
    EXPECT_EQ(CalculatePlayerPartyCount(), 1);
}

TEST("Test area PC swaps with a full party without touching regular storage")
{
    struct Pokemon *party = gParties[B_TRAINER_PLAYER];
    for (u32 i = 0; i < PARTY_SIZE; i++)
        CreateMon(&party[i], SPECIES_WURMPLE, 5, i, OTID_STRUCT_PRESET(0));
    SetBoxMonAt(0, 0, &party[0].box);
    gSaveBlock3Ptr->testPCSignature = 0;
    InitTestPC();
    gSpecialVar_0x8008 = 0;
    gSpecialVar_0x8004 = PARTY_SIZE;
    EXPECT(!TransferTestPCMon());
    gSpecialVar_0x8004 = 3;
    EXPECT(TransferTestPCMon());
    EXPECT_EQ(CalculatePlayerPartyCount(), PARTY_SIZE);
    EXPECT_EQ(GetMonData(&party[3], MON_DATA_SPECIES), SPECIES_SCEPTILE);
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_PERSONALITY), 3);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_PERSONALITY), 0);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_WURMPLE);
}

TEST("Test area PC refuses eggs and mail without moving either Pokemon")
{
    struct Pokemon *party = gParties[B_TRAINER_PLAYER];
    u32 egg = TRUE, mail = 0, item = ITEM_ORANGE_MAIL;
    ZeroPartyMons(party);
    CreateMon(party, SPECIES_WURMPLE, 5, 0, OTID_STRUCT_PRESET(0));
    gSaveBlock3Ptr->testPCSignature = 0;
    InitTestPC();
    gSpecialVar_0x8008 = 0;
    gSpecialVar_0x8004 = 0;
    SetMonData(party, MON_DATA_IS_EGG, &egg);
    EXPECT(!TransferTestPCMon());
    egg = FALSE;
    SetMonData(party, MON_DATA_IS_EGG, &egg);
    SetMonData(party, MON_DATA_HELD_ITEM, &item);
    SetMonData(party, MON_DATA_MAIL, &mail);
    EXPECT(!TransferTestPCMon());
    EXPECT_EQ(GetMonData(party, MON_DATA_HELD_ITEM), ITEM_ORANGE_MAIL);
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_SPECIES), SPECIES_SCEPTILE);
}

TEST("Test area stylist uses available front and back pictures and restores walking models")
{
    gSaveBlock2Ptr->playerGender = MALE;
    gSaveBlock3Ptr->alternateTrainerLook = FALSE;
    gSaveBlock3Ptr->trainerLook = OBJ_EVENT_GFX_STEVEN + 1;
    EXPECT_EQ(GetTrainerLookPic(TRUE), TRAINER_PIC_STEVEN);
    EXPECT_EQ(GetTrainerLookPic(FALSE), TRAINER_PIC_STEVEN);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_NORMAL), OBJ_EVENT_GFX_STEVEN);
    gSaveBlock3Ptr->trainerLook = OBJ_EVENT_GFX_HIKER + 1;
    EXPECT_EQ(GetTrainerLookPic(TRUE), TRAINER_PIC_HIKER);
    EXPECT_EQ(GetTrainerLookPic(FALSE), TRAINER_PIC_BRENDAN);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_SURFING), OBJ_EVENT_GFX_BRENDAN_SURFING);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_NORMAL), OBJ_EVENT_GFX_HIKER);
    gSaveBlock3Ptr->trainerLook = 0;
}

TEST("Test area EV training can be reset and repeated with immediate stat changes")
{
    struct Pokemon mon;
    s16 spread[NUM_STATS] = {252, 252, 0, 6, 0, 0};
    s16 reset[NUM_STATS] = {};
    CreateMonWithIVs(&mon, SPECIES_SWAMPERT, 50, 0, OTID_STRUCT_PRESET(0), MAX_PER_STAT_IVS);
    u32 hp = GetMonData(&mon, MON_DATA_MAX_HP);
    EXPECT(ApplyTestEVs(&mon, spread));
    EXPECT_EQ(GetMonEVCount(&mon), 510);
    EXPECT_GT(GetMonData(&mon, MON_DATA_MAX_HP), hp);
    EXPECT(ApplyTestEVs(&mon, reset));
    EXPECT_EQ(GetMonEVCount(&mon), 0);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), hp);
    spread[0] = 0;
    spread[STAT_SPATK] = 252;
    EXPECT(ApplyTestEVs(&mon, spread));
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPATK_EV), 252);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 0);
}

TEST("Test area EV training rejects invalid spreads and eggs atomically")
{
    struct Pokemon mon;
    s16 spread[NUM_STATS] = {252, 252, 7};
    CreateMonWithIVs(&mon, SPECIES_SWAMPERT, 50, 0, OTID_STRUCT_PRESET(0), MAX_PER_STAT_IVS);
    EXPECT(!ApplyTestEVs(&mon, spread));
    spread[1] = 253;
    spread[0] = 0;
    EXPECT(!ApplyTestEVs(&mon, spread));
    spread[1] = -1;
    EXPECT(!ApplyTestEVs(&mon, spread));
    spread[1] = 4;
    u32 egg = TRUE;
    SetMonData(&mon, MON_DATA_IS_EGG, &egg);
    EXPECT(!ApplyTestEVs(&mon, spread));
    EXPECT_EQ(GetMonEVCount(&mon), 0);
}

TEST("Test area PC upgrades its old team without refilling or replacing deposits")
{
    gSaveBlock3Ptr->testPCSignature = 0;
    InitTestPC();
    u32 low = 1;
    SetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_IVS, &low);
    ZeroBoxMonData(&gSaveBlock3Ptr->testPC[1]);
    struct Pokemon deposit;
    CreateMon(&deposit, SPECIES_WURMPLE, 5, 0, OTID_STRUCT_PRESET(0));
    gSaveBlock3Ptr->testPC[2] = deposit.box;
    gSaveBlock3Ptr->testPCSignature = 0x54504331;
    InitTestPC();
    for (u32 i = 0; i < NUM_STATS; i++)
        EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[0], MON_DATA_HP_IV + i), MAX_PER_STAT_IVS);
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[1], MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT_EQ(GetBoxMonData(&gSaveBlock3Ptr->testPC[2], MON_DATA_IVS), GetMonData(&deposit, MON_DATA_IVS));
}

static void InitRoomMenuTest(void)
{
    static const struct BgTemplate bg = {.bg = 0, .mapBaseIndex = 31};
    ResetBgsAndClearDma3BusyFlags(FALSE);
    InitBgsFromTemplates(0, &bg, 1);
    SetDefaultFontsPointer();
    InitStandardTextBoxWindows();
    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetAllPicSprites();
}

static void PressRoomKey(u16 key)
{
    gMain.newKeys = gMain.newAndRepeatedKeys = key;
    RunTasks();
    gMain.newKeys = gMain.newAndRepeatedKeys = 0;
    ClearDma3Requests();
    ClearSpriteCopyRequests();
}

TEST("Test area EV editor discards drafts, applies spreads and resets on demand")
{
    struct Pokemon *mon = gParties[B_TRAINER_PLAYER];
    CreateMon(mon, SPECIES_SWAMPERT, 50, 0, OTID_STRUCT_PRESET(0));
    gSpecialVar_0x8004 = 0;
    InitRoomMenuTest();
    ShowTestEVEditor();
    PressRoomKey(A_BUTTON);
    PressRoomKey(B_BUTTON);
    EXPECT_EQ(GetMonEVCount(mon), 0);
    ShowTestEVEditor();
    PressRoomKey(A_BUTTON);
    PressRoomKey(DPAD_DOWN);
    PressRoomKey(A_BUTTON);
    PressRoomKey(DPAD_DOWN);
    PressRoomKey(R_BUTTON);
    PressRoomKey(DPAD_RIGHT);
    PressRoomKey(START_BUTTON);
    EXPECT_EQ(GetMonEVCount(mon), 509);
    ShowTestEVEditor();
    PressRoomKey(SELECT_BUTTON);
    PressRoomKey(START_BUTTON);
    EXPECT_EQ(GetMonEVCount(mon), 0);
    FreeAllOverworldWindowBuffers();
}

TEST("Test area stylist cycles every preview and cancels without changing the player")
{
    InitRoomMenuTest();
    ShowTrainerLookMenu();
    for (u32 i = 0; i < 115; i++)
        PressRoomKey(DPAD_RIGHT);
    PressRoomKey(L_BUTTON);
    PressRoomKey(B_BUTTON);
    EXPECT_EQ(gSaveBlock3Ptr->trainerLook, 0);
    for (u32 i = 0; i < MAX_SPRITES; i++)
        EXPECT(!gSprites[i].inUse);
    FreeAllOverworldWindowBuffers();
}

TEST("Test area stylist confirms a different model and restores it after surfing")
{
    InitRoomMenuTest();
    gSaveBlock2Ptr->playerGender = MALE;
    gPlayerAvatar.objectEventId = 0;
    struct ObjectEvent *player = &gObjectEvents[0];
    player->isPlayer = TRUE;
    player->graphicsId = OBJ_EVENT_GFX_BRENDAN_NORMAL;
    player->facingDirection = DIR_NORTH;
    player->spriteId = CreateObjectGraphicsSprite(player->graphicsId, SpriteCallbackDummy, 80, 80, 0);
    ShowTrainerLookMenu();
    PressRoomKey(DPAD_RIGHT);
    PressRoomKey(DPAD_RIGHT);
    PressRoomKey(DPAD_RIGHT);
    PressRoomKey(A_BUTTON);
    EXPECT_EQ(player->graphicsId, OBJ_EVENT_GFX_LEAF);
    EXPECT_EQ(GetTrainerLookPic(FALSE), TRAINER_PIC_LEAF);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, MALE);
    EXPECT_EQ(GetPlayerAppearance(), FEMALE);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_SURFING), OBJ_EVENT_GFX_MAY_SURFING);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_NORMAL), OBJ_EVENT_GFX_LEAF);
    DestroySprite(&gSprites[player->spriteId]);
    FreeAllOverworldWindowBuffers();
}
