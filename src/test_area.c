#include "global.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "field_player_avatar.h"
#include "pokemon_storage_system.h"
#include "script.h"
#include "script_menu.h"
#include "string_util.h"
#include "task.h"
#include "trainer.h"
#include "trainer_pokemon_sprites.h"

#include "data.h"
#include "field_effect.h"
#include "main.h"
#include "party_menu.h"
#include "sound.h"
#include "test_area.h"
#include "window.h"
#include "constants/event_objects.h"
#include "constants/songs.h"

#include "data/trainer_looks.h"

#if PLAZA_EXPORTS
#include "host_catalog.h"
const struct HostCatalogTable gTrainerLookTable = {sTrainerLooks, ARRAY_COUNT(sTrainerLooks), sizeof(sTrainerLooks[0])};
#endif

static u32 CurrentLook(void)
{
    if (gSaveBlock3Ptr->trainerLook)
        for (u32 i = 0; i < ARRAY_COUNT(sTrainerLooks); i++)
            if (sTrainerLooks[i].graphics + 1 == gSaveBlock3Ptr->trainerLook)
                return i;
    return GetPlayerAppearance();
}

u32 PlazaLook(void)
{
    return CurrentLook();
}

enum TrainerPicID PlazaPic(u32 look)
{
    return sTrainerLooks[look < ARRAY_COUNT(sTrainerLooks) ? look : 0].pic;
}

u16 GetTrainerLookGraphics(void)
{
    return sTrainerLooks[CurrentLook()].graphics;
}

enum TrainerPicID GetTrainerLookPic(bool32 front)
{
    enum TrainerPicID pic = sTrainerLooks[CurrentLook()].pic;
    if (pic != TRAINER_PIC_NONE && (front || gTrainerPicInfo[pic].backPic != NULL))
        return pic;
    return GetPlayerTrainerPic(GetPlayerAppearance(), GAME_VERSION);
}

#define tWindow data[0]
#define tLook data[1]
#define tPortrait data[2]
#define tModel data[3]
#define tBack data[4]

static void PrintAt(u8 window, u8 x, u8 y, const u8 *text)
{
    AddTextPrinterParameterized(window, FONT_NORMAL, text, x, y, TEXT_SKIP_DRAW, NULL);
}

static void RemovePreview(struct Task *task)
{
    if ((u16)task->tBack < MAX_SPRITES)
        FreeAndDestroyTrainerPicSprite(task->tBack);
    if ((u16)task->tPortrait < MAX_SPRITES)
        FreeAndDestroyTrainerPicSprite(task->tPortrait);
    if ((u16)task->tModel < MAX_SPRITES)
    {
        struct Sprite *sprite = &gSprites[task->tModel];
        u8 palette = sprite->oam.paletteNum;
        DestroySprite(sprite);
        FieldEffectFreePaletteIfUnused(palette);
    }
}

static void PreviewLook(struct Task *task)
{
    const struct TrainerLook *look = &sTrainerLooks[task->tLook];
    u8 number[12];
    u8 *end = ConvertIntToDecimalStringN(number, task->tLook + 1, STR_CONV_MODE_LEFT_ALIGN, 3);
    end = StringCopy(end, COMPOUND_STRING(" / "));
    ConvertIntToDecimalStringN(end, ARRAY_COUNT(sTrainerLooks), STR_CONV_MODE_LEFT_ALIGN, 3);
    FillWindowPixelBuffer(task->tWindow, PIXEL_FILL(1));
    PrintAt(task->tWindow, 6, 3, look->name);
    PrintAt(task->tWindow, 6, 20, number);
    CopyWindowToVram(task->tWindow, COPYWIN_FULL);

    bool32 portrait = look->pic != TRAINER_PIC_NONE;
    task->tModel = CreateObjectGraphicsSprite(look->graphics, SpriteCallbackDummy, 54, 74, 0);
    if (task->tModel < MAX_SPRITES)
        gSprites[task->tModel].oam.priority = 0;
    task->tBack = CreateTrainerPicSprite(look->pic, FALSE, 183, 58, 0, GetTrainerPicTag(look->pic, FALSE));
    if ((u16)task->tBack < MAX_SPRITES)
        gSprites[task->tBack].oam.priority = 0;
    task->tPortrait = MAX_SPRITES;
    if (portrait)
    {
        task->tPortrait = CreateTrainerPicSprite(look->pic, TRUE, 115, 58, 0, GetTrainerPicTag(look->pic, TRUE));
        if ((u16)task->tPortrait < MAX_SPRITES)
            gSprites[task->tPortrait].oam.priority = 0;
    }
}

static void Task_TrainerLook(u8 taskId)
{
    struct Task *task = &gTasks[taskId];
    const s32 count = ARRAY_COUNT(sTrainerLooks);
    s32 step = 0;
    if (JOY_NEW(A_BUTTON | B_BUTTON))
    {
        RemovePreview(task);
        if (JOY_NEW(A_BUTTON))
        {
            const struct TrainerLook *look = &sTrainerLooks[task->tLook];
            struct ObjectEvent *player = &gObjectEvents[gPlayerAvatar.objectEventId];
            gSaveBlock3Ptr->trainerLook = look->graphics + 1;
            gSaveBlock3Ptr->alternateTrainerLook = look->gender != gSaveBlock2Ptr->playerGender;
            gPlayerAvatar.gender = look->gender;
            ObjectEventSetGraphicsId(player, look->graphics);
            ObjectEventTurn(player, player->facingDirection);
            PlaySE(SE_SELECT);
        }
        ClearToTransparentAndRemoveWindow(task->tWindow);
        DestroyTask(taskId);
        ScriptContext_Enable();
        return;
    }
    if (JOY_REPEAT(DPAD_LEFT | DPAD_UP))
        step = -1;
    else if (JOY_REPEAT(DPAD_RIGHT | DPAD_DOWN))
        step = 1;
    else if (JOY_REPEAT(L_BUTTON))
        step = -2;
    else if (JOY_REPEAT(R_BUTTON))
        step = 2;
    if (step)
    {
        RemovePreview(task);
        task->tLook = (task->tLook + step + count) % count;
        PreviewLook(task);
        PlaySE(SE_SELECT);
    }
}

void ShowTrainerLookMenu(void)
{
    struct Task *task = &gTasks[CreateTask(Task_TrainerLook, 80)];
    task->tWindow = CreateWindowFromRect(2, 1, 24, 10);
    task->tLook = CurrentLook();
    SetStandardWindowBorderStyle(task->tWindow, FALSE);
    PreviewLook(task);
}

#undef tLook
#undef tPortrait
#undef tModel

// The test team goes into ordinary storage, Box 1, once per new game. Called
// only from NewGameInitData, right after the storage reset, so emptied slots
// stay empty.
void SeedTestPCBox(void)
{
    static const enum Species team[] =
    {
        SPECIES_SCEPTILE, SPECIES_BLAZIKEN, SPECIES_SWAMPERT,
        SPECIES_GARDEVOIR, SPECIES_FLYGON, SPECIES_METAGROSS,
    };
    struct Pokemon mon;

    for (u32 i = 0; i < ARRAY_COUNT(team); i++)
    {
        CreateRandomMonWithIVs(&mon, team[i], 50, MAX_PER_STAT_IVS);
        SetBoxMonAt(0, i, &mon.box);
    }
}

// Keep the draft in the task until START. B discards all edits, including reset.
#define tStat data[1]
#define tPartySlot data[2]
#define tEVs data[3]

static s32 TotalEVs(const s16 *evs)
{
    s32 total = 0;
    for (u32 i = 0; i < NUM_STATS; i++)
        total += evs[i];
    return total;
}

bool32 ApplyTestEVs(struct Pokemon *mon, const s16 *evs)
{
    if (!IsMonValidForBattle(mon) || TotalEVs(evs) > MAX_TOTAL_EVS)
        return FALSE;
    for (u32 i = 0; i < NUM_STATS; i++)
        if (evs[i] < 0 || evs[i] > MAX_PER_STAT_EVS)
            return FALSE;

    for (u32 i = 0; i < NUM_STATS; i++)
        SetMonData(mon, MON_DATA_HP_EV + i, &evs[i]);
    CalculateMonStats(mon);
    return TRUE;
}

static void DrawEVEditor(struct Task *task)
{
    static const u8 *const stats[] =
    {
        COMPOUND_STRING("HP"), COMPOUND_STRING("Attack"), COMPOUND_STRING("Defense"),
        COMPOUND_STRING("Speed"), COMPOUND_STRING("Sp. Atk"), COMPOUND_STRING("Sp. Def"),
    };
    u8 window = task->tWindow;
    s16 *evs = &task->tEVs;
    u8 text[32];
    FillWindowPixelBuffer(window, PIXEL_FILL(1));
    GetMonNickname(&gParties[B_TRAINER_PLAYER][task->tPartySlot], text);
    PrintAt(window, 4, 0, text);
    u8 *end = StringCopy(text, COMPOUND_STRING("EVs  "));
    end = ConvertIntToDecimalStringN(end, TotalEVs(evs), STR_CONV_MODE_LEFT_ALIGN, 3);
    StringCopy(end, COMPOUND_STRING(" / 510"));
    PrintAt(window, 103, 0, text);

    for (u32 i = 0; i < NUM_STATS; i++)
    {
        u8 y = 16 + i * 16;
        if (i == task->tStat)
            PrintAt(window, 3, y, COMPOUND_STRING("{RIGHT_ARROW}"));
        PrintAt(window, 15, y, stats[i]);
        ConvertIntToDecimalStringN(text, evs[i], STR_CONV_MODE_RIGHT_ALIGN, 3);
        PrintAt(window, 74, y, text);
        u32 width = (evs[i] * 80 + MAX_PER_STAT_EVS - 1) / MAX_PER_STAT_EVS;
        FillWindowPixelRect(window, 3, 105, y + 6, 80, 4);
        if (width)
            FillWindowPixelRect(window, 2, 105, y + 6, width, 4);
    }
    PrintAt(window, 3, 112, COMPOUND_STRING("{DPAD_LEFTRIGHT} 1   L/R 4   {A_BUTTON} Max/Zero"));
    PrintAt(window, 3, 128, COMPOUND_STRING("{SELECT_BUTTON} Reset   {START_BUTTON} Apply   {B_BUTTON} Cancel"));
    CopyWindowToVram(window, COPYWIN_FULL);
}

static void Task_EditEVs(u8 taskId)
{
    struct Task *task = &gTasks[taskId];
    s16 *evs = &task->tEVs;
    s16 *value = &evs[task->tStat];
    s32 cap = min(MAX_PER_STAT_EVS, MAX_TOTAL_EVS - TotalEVs(evs) + *value);

    if (JOY_NEW(B_BUTTON | START_BUTTON))
    {
        gSpecialVar_Result = JOY_NEW(START_BUTTON) && ApplyTestEVs(&gParties[B_TRAINER_PLAYER][task->tPartySlot], evs);
        ClearToTransparentAndRemoveWindow(task->tWindow);
        DestroyTask(taskId);
        ScriptContext_Enable();
        return;
    }
    if (JOY_NEW(SELECT_BUTTON))
        memset(evs, 0, NUM_STATS * sizeof(*evs));
    else if (JOY_NEW(A_BUTTON))
        *value = *value == cap ? 0 : cap;
    else if (JOY_REPEAT(DPAD_UP))
        task->tStat = (task->tStat + NUM_STATS - 1) % NUM_STATS;
    else if (JOY_REPEAT(DPAD_DOWN))
        task->tStat = (task->tStat + 1) % NUM_STATS;
    else if (JOY_REPEAT(DPAD_LEFT | L_BUTTON))
        *value = max(0, *value - (JOY_REPEAT(L_BUTTON) ? 4 : 1));
    else if (JOY_REPEAT(DPAD_RIGHT | R_BUTTON))
        *value = min(cap, *value + (JOY_REPEAT(R_BUTTON) ? 4 : 1));
    else
        return;
    PlaySE(SE_SELECT);
    DrawEVEditor(task);
}

void ShowTestEVEditor(void)
{
    struct Task *task = &gTasks[CreateTask(Task_EditEVs, 80)];
    task->tWindow = CreateWindowFromRect(2, 0, 24, 18);
    task->tPartySlot = gSpecialVar_0x8004;
    struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][task->tPartySlot];
    for (u32 i = 0; i < NUM_STATS; i++)
        (&task->tEVs)[i] = GetMonData(mon, MON_DATA_HP_EV + i);
    SetStandardWindowBorderStyle(task->tWindow, FALSE);
    DrawEVEditor(task);
}
