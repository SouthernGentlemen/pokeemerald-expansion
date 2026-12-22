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

#undef tWindow
#undef tLook
#undef tPortrait
#undef tModel
#undef tBack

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
