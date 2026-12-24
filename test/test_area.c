#include "global.h"
#include "load_save.h"
#include "item.h"
#include "constants/maps.h"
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

TEST("Test area team starts in Box 1 of regular storage at level 50")
{
    static const enum Species team[] =
    {
        SPECIES_SCEPTILE, SPECIES_BLAZIKEN, SPECIES_SWAMPERT,
        SPECIES_GARDEVOIR, SPECIES_FLYGON, SPECIES_METAGROSS,
    };
    ResetPokemonStorageSystem();
    SeedTestPCBox();
    for (u32 i = 0; i < ARRAY_COUNT(team); i++)
    {
        struct BoxPokemon *box = GetBoxedMonPtr(0, i);
        EXPECT_EQ(GetBoxMonData(box, MON_DATA_SPECIES_OR_EGG), team[i]);
        EXPECT_EQ(GetLevelFromBoxMonExp(box), 50);
        for (u32 stat = 0; stat < NUM_STATS; stat++)
            EXPECT_EQ(GetBoxMonData(box, MON_DATA_HP_IV + stat), MAX_PER_STAT_IVS);
        EXPECT_NE(GetBoxMonData(box, MON_DATA_MOVE1), MOVE_NONE);
        EXPECT_EQ(GetBoxMonData(box, MON_DATA_OT_ID), READ_OTID_FROM_SAVE);
    }
    EXPECT_EQ(CountStorageNonEggMons(), ARRAY_COUNT(team));
}

TEST("Test area stylist uses available front and back pictures and restores walking models")
{
    gSaveBlock2Ptr->playerGender = MALE;
    gPlayerAvatar.gender = MALE; // the test before can leave Leaf's
    gSaveBlock3Ptr->alternateTrainerLook = FALSE;
    gSaveBlock3Ptr->trainerLook = OBJ_EVENT_GFX_STEVEN + 1;
    EXPECT_EQ(GetTrainerLookPic(TRUE), TRAINER_PIC_STEVEN);
    EXPECT_EQ(GetTrainerLookPic(FALSE), TRAINER_PIC_STEVEN);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_NORMAL), OBJ_EVENT_GFX_STEVEN);
    gSaveBlock3Ptr->trainerLook = OBJ_EVENT_GFX_HIKER + 1;
    EXPECT_EQ(GetTrainerLookPic(TRUE), TRAINER_PIC_BRENDAN);
    EXPECT_EQ(GetTrainerLookPic(FALSE), TRAINER_PIC_BRENDAN);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_SURFING), OBJ_EVENT_GFX_BRENDAN_SURFING);
    EXPECT_EQ(GetPlayerAvatarGraphicsIdByStateId(PLAYER_AVATAR_STATE_NORMAL), OBJ_EVENT_GFX_BRENDAN_NORMAL);
    gSaveBlock3Ptr->trainerLook = 0;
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

TEST("Test area plaza protects the exact party across all six teams and every party size")
{
    struct RentalTeam team = {};
    struct Pokemon original[PARTY_SIZE];
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    for (u32 count = 1; count <= PARTY_SIZE; count++)
    {
        ZeroPlayerPartyMons();
        for (u32 i = 0; i < count; i++)
            CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][i], SPECIES_MUDKIP, 6 + i, i, OTID_STRUCT_PRESET(0), 31);
        CalculatePlayerPartyCount();
        gParties[B_TRAINER_PLAYER][0].hp = 1;
        memcpy(original, gParties[B_TRAINER_PLAYER], sizeof(original));
        for (u32 t = 0; t < PLAZA_TEAMS; t++)
        {
            PlazaPreset(&team, t);
            for (u32 i = 0; i < PARTY_SIZE; i++)
                EXPECT(PlazaValid(&team.mons[i]));
            EXPECT(PlazaCheckIn(&team));
            EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], PARTY_SIZE);
            EXPECT_EQ(gPokemonStoragePtr->checkIn.count, count);
            for (u32 j = 0; j < PARTY_SIZE; j++)
            {
                struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][j];
                EXPECT_EQ(GetNature(mon), team.mons[j].nature);
                EXPECT_EQ(GetMonData(mon, MON_DATA_HIDDEN_NATURE), team.mons[j].nature);
                EXPECT_EQ(GetMonData(mon, MON_DATA_HELD_ITEM), team.mons[j].item);
                EXPECT_EQ(GetMonData(mon, MON_DATA_ABILITY_NUM), team.mons[j].ability);
            }
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_LEVEL), 100);
            EXPECT_EQ(CopyMonToPC(&gParties[B_TRAINER_PLAYER][0]), MON_CANT_GIVE);
        }
        team.mons[0].set = 255;
        EXPECT(!PlazaCheckIn(&team));
        gPokemonStoragePtr->checkIn.checksum ^= 1;
        EXPECT(!PlazaCheckOut());
        gPokemonStoragePtr->checkIn.checksum ^= 1;
        EXPECT(PlazaCheckOut());
        EXPECT(!PlazaActive());
        EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], count);
        EXPECT_EQ(memcmp(original, gParties[B_TRAINER_PLAYER], sizeof(original)), 0);
        EXPECT(!PlazaCheckOut());
    }
}

TEST("Test area plaza gate and vendors support rentals, editing, saving and recovery")
{
    InitRoomMenuTest();
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_MUDKIP, 5, 0, OTID_STRUCT_PRESET(0), 31);
    CalculatePlayerPartyCount();
    gSpecialVar_0x8004 = 0;
    ShowPlazaMenu();
    PressRoomKey(A_BUTTON);
    PressRoomKey(A_BUTTON);
    PressRoomKey(A_BUTTON);
    EXPECT(PlazaActive());
    for (u32 desk = 2; desk <= 11; desk++)
    {
        gSpecialVar_0x8004 = desk;
        ShowPlazaMenu();
        PressRoomKey(A_BUTTON);
        PressRoomKey(DPAD_DOWN);
        PressRoomKey(B_BUTTON);
        PressRoomKey(B_BUTTON);
    }
    gSpecialVar_0x8004 = 12;
    ShowPlazaMenu();
    PressRoomKey(A_BUTTON);
    PressRoomKey(A_BUTTON);
    EXPECT_EQ(gSaveBlock3Ptr->plaza.slots[0].mons[0].set, 0);
    EXPECT(gSaveBlock3Ptr->plaza.slots[0].name[0]);
    gSaveBlock1Ptr->location.mapGroup = 0;
    PlazaRecover();
    EXPECT(!PlazaActive());
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_MUDKIP);
    FreeAllOverworldWindowBuffers();
}

TEST("Test area check-in survives reloading the saved party and repairs an interrupted battle")
{
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    struct Pokemon *lead = &gParties[B_TRAINER_PLAYER][0];
    CreateMonWithIVs(lead, SPECIES_TREECKO, 17, 42, OTID_STRUCT_PRESET(1), 19);
    CalculatePlayerPartyCount();
    struct Pokemon original = *lead;
    struct RentalTeam team = {};
    PlazaPreset(&team, 2);
    EXPECT(PlazaCheckIn(&team));
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.y = 12;
    gSaveBlock3Ptr->plaza.slots[3] = team;
    SavePlayerParty();
    ZeroPlayerPartyMons();
    LoadPlayerParty();
    PlazaRecover();
    EXPECT(PlazaActive());
    EXPECT_EQ(memcmp(&team, &gSaveBlock3Ptr->plaza.slots[3], sizeof(team)), 0);
    SetBoxMonAt(0, 0, &lead->box);
    EXPECT(!gPokemonStoragePtr->boxes[0][0].hasSpecies);
    gPartiesCount[B_TRAINER_PLAYER] = 3;
    PlazaRecover();
    EXPECT(!PlazaActive());
    EXPECT_EQ(memcmp(&original, lead, sizeof(original)), 0);
    EXPECT(PlazaCheckIn(&team));
    gSaveBlock1Ptr->pos.y = 19;
    PlazaRecover();
    EXPECT(!PlazaActive());
    EXPECT_EQ(memcmp(&original, lead, sizeof(original)), 0);
}

TEST("Test area training supplies and natures edit the rental without touching adventure items")
{
    InitRoomMenuTest();
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    SetBagItemsPointers();
    ClearBag();
    EXPECT(AddBagItem(ITEM_HP_UP, 1));
    ZeroPlayerPartyMons();
    struct Pokemon *lead = &gParties[B_TRAINER_PLAYER][0];
    CreateMonWithIVs(lead, SPECIES_TORCHIC, 9, 7, OTID_STRUCT_PRESET(1), 30);
    CalculatePlayerPartyCount();
    struct RentalTeam team = {};
    PlazaPreset(&team, 0);
    EXPECT(PlazaCheckIn(&team));
    EXPECT(!RemoveBagItem(ITEM_HP_UP, 1));
    EXPECT(!AddBagItem(ITEM_FOCUS_SASH, 1));
    gSpecialVar_0x8004 = 6;
    ShowPlazaMenu();
    PressRoomKey(A_BUTTON);
    PressRoomKey(DPAD_DOWN);
    PressRoomKey(A_BUTTON);
    PressRoomKey(B_BUTTON);
    EXPECT_EQ(GetMonEVCount(lead), MAX_TOTAL_EVS);
    EXPECT_EQ(GetMonData(lead, MON_DATA_HP_EV), 2);
    EXPECT_EQ(GetMonData(lead, MON_DATA_HELD_ITEM), team.mons[0].item);
    gSpecialVar_0x8004 = 8;
    ShowPlazaMenu();
    PressRoomKey(A_BUTTON);
    PressRoomKey(A_BUTTON);
    PressRoomKey(B_BUTTON);
    EXPECT_EQ(GetNature(lead), NATURE_HARDY);
    EXPECT_EQ(GetMonData(lead, MON_DATA_HIDDEN_NATURE), NATURE_HARDY);
    EXPECT(gSaveBlock3Ptr->plaza.dirty);
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(GetMonData(lead, MON_DATA_SPECIES), SPECIES_TORCHIC);
    EXPECT(CheckBagHasItem(ITEM_HP_UP, 1));
    EXPECT(!CheckBagHasItem(ITEM_FOCUS_SASH, 1));
    FreeAllOverworldWindowBuffers();
}

TEST("Test area rental spreads reject 511 EVs, 253 in a stat and an IV of 32")
{
    struct RentalTeam team = {};
    PlazaPreset(&team, 0);
    struct Rental *r = &team.mons[0];
    static const u8 full[NUM_STATS] = {252, 252, 0, 6, 0, 0};
    memcpy(r->ev, full, sizeof(full));
    EXPECT(PlazaValid(r));
    r->ev[STAT_DEF] = 1;
    EXPECT(!PlazaValid(r));
    memset(r->ev, 0, sizeof(r->ev));
    EXPECT(PlazaValid(r));
    r->ev[STAT_ATK] = MAX_PER_STAT_EVS + 1;
    EXPECT(!PlazaValid(r));
    r->ev[STAT_ATK] = 0;
    r->iv[STAT_SPEED] = MAX_PER_STAT_IVS + 1;
    EXPECT(!PlazaValid(r));
}

// Opens the Training desk on the lead's HP row, with no EVs trained yet.
static struct Rental *OpenTraining(struct Pokemon *lead)
{
    struct Rental *r = &gSaveBlock3Ptr->plaza.current.mons[0];
    struct RentalTeam team = {};

    InitRoomMenuTest();
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    CreateMonWithIVs(lead, SPECIES_TORCHIC, 9, 7, OTID_STRUCT_PRESET(1), 30);
    CalculatePlayerPartyCount();
    PlazaPreset(&team, 0);
    memset(team.mons[0].ev, 0, sizeof(team.mons[0].ev));
    EXPECT(PlazaCheckIn(&team));
    gSpecialVar_0x8004 = 9;
    ShowPlazaMenu();
    PressRoomKey(A_BUTTON);
    return r;
}

TEST("Test area training desk applies EVs and IVs at once, and Reset member restores the set")
{
    struct Pokemon *lead = &gParties[B_TRAINER_PLAYER][0];
    struct Rental *r = OpenTraining(lead);
    u32 hp = GetMonData(lead, MON_DATA_MAX_HP);

    PressRoomKey(DPAD_LEFT);
    EXPECT_EQ(r->ev[STAT_HP], 0);
    PressRoomKey(DPAD_RIGHT);
    EXPECT_EQ(r->ev[STAT_HP], 4);
    EXPECT_EQ(GetMonData(lead, MON_DATA_HP_EV), 4);
    EXPECT_EQ(GetMonData(lead, MON_DATA_MAX_HP), hp + 1);
    PressRoomKey(DPAD_LEFT);
    EXPECT_EQ(GetMonData(lead, MON_DATA_MAX_HP), hp);
    PressRoomKey(A_BUTTON);
    PressRoomKey(DPAD_RIGHT);
    EXPECT_EQ(r->iv[STAT_HP], MAX_PER_STAT_IVS);
    PressRoomKey(DPAD_LEFT);
    EXPECT_EQ(r->iv[STAT_HP], MAX_PER_STAT_IVS - 1);
    EXPECT_EQ(GetMonData(lead, MON_DATA_HP_IV), MAX_PER_STAT_IVS - 1);
    EXPECT_EQ(GetMonData(lead, MON_DATA_MAX_HP), hp - 1);
    EXPECT(gSaveBlock3Ptr->plaza.dirty);
    PressRoomKey(B_BUTTON);
    PressRoomKey(B_BUTTON);

    gSpecialVar_0x8004 = 1;
    ShowPlazaMenu();
    for (u32 i = 0; i < 7; i++)
        PressRoomKey(DPAD_DOWN);
    PressRoomKey(A_BUTTON);
    PressRoomKey(A_BUTTON);
    EXPECT_EQ(memcmp(r, &gPlazaSets[r->set], sizeof(*r)), 0);
    for (u32 i = 0; i < NUM_STATS; i++)
        EXPECT_EQ(GetMonData(lead, MON_DATA_HP_EV + i), r->ev[i]);
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(GetMonData(lead, MON_DATA_SPECIES), SPECIES_TORCHIC);
    EXPECT_EQ(GetMonEVCount(lead), 0);
    FreeAllOverworldWindowBuffers();
}

TEST("Test area training desk stops at 252 in a stat and 510 in total")
{
    struct Pokemon *lead = &gParties[B_TRAINER_PLAYER][0];
    struct Rental *r = OpenTraining(lead);

    for (u32 stat = 0; stat < 2; stat++)
    {
        for (u32 i = 0; i < 64; i++)
            PressRoomKey(DPAD_RIGHT);
        EXPECT_EQ(r->ev[stat], MAX_PER_STAT_EVS);
        PressRoomKey(DPAD_DOWN);
    }
    PressRoomKey(DPAD_RIGHT);
    EXPECT_EQ(r->ev[STAT_DEF], 4);
    PressRoomKey(DPAD_RIGHT);
    EXPECT_EQ(r->ev[STAT_DEF], 4);
    EXPECT_EQ(GetMonEVCount(lead), 508);
    EXPECT(PlazaValid(r));
    PressRoomKey(B_BUTTON);
    PressRoomKey(B_BUTTON);
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(GetMonEVCount(lead), 0);
    FreeAllOverworldWindowBuffers();
}
