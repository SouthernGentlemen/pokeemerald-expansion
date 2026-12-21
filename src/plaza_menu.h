// The gate, terminal and specialists share one paged, keyboard-only field menu.
#include "main.h"
#include "menu.h"
#include "script_menu.h"
#include "task.h"
#include "window.h"
#include "random.h"
#include "malloc.h"
#include "battle_z_move.h"
#include "constants/characters.h"

enum Page { HOME, PRESETS, SLOTS, PREVIEW, MEMBERS, OPTIONS, REPLACE, NAMING, REMOVE, DEPOSITED };
enum Service { ENTRY, TERMINAL, GEAR, MEGAS, CRYSTALS, BERRIES, SUPPLIES, TMS, NATURES, TRAINING, MOVES, ABILITIES, SAVE_TEAM, EXIT_GATE, BUILD, RESET, RENAME, DELETE_TEAM, RESET_RENTALS };
struct PlazaMenu
{
    u16 previous;
    u8 window, desk, service, page, member, slot, letter;
    u16 cursor, count, move, entries[MOVES_COUNT + ITEMS_COUNT];
    bool8 all, iv;
    struct RentalTeam preview;
    const u8 *message;
};
static EWRAM_DATA struct PlazaMenu *sMenu = NULL;
#define M (*sMenu)
#define MEMBER (PLAZA.current.mons[M.member])
static const u8 *const sCounters[] = {
    COMPOUND_STRING("Check in"), COMPOUND_STRING("Team terminal"), COMPOUND_STRING("Held items"),
    COMPOUND_STRING("Mega Stones"), COMPOUND_STRING("Z-Crystals"), COMPOUND_STRING("Berries"),
    COMPOUND_STRING("Battle supplies"), COMPOUND_STRING("TM Library"), COMPOUND_STRING("Natures"),
    COMPOUND_STRING("Training"), COMPOUND_STRING("Move tutor"), COMPOUND_STRING("Abilities"),
    COMPOUND_STRING("Save team"), COMPOUND_STRING("Check out"), COMPOUND_STRING("Build team"),
    COMPOUND_STRING("Reset member"), COMPOUND_STRING("Rename"), COMPOUND_STRING("Delete team"),
    COMPOUND_STRING("Reset all sets"),
};
static const u8 *const sHome[] = {
    COMPOUND_STRING("Preset teams"), COMPOUND_STRING("My teams"), COMPOUND_STRING("Random team"),
    COMPOUND_STRING("Build team"), COMPOUND_STRING("Save team"), COMPOUND_STRING("Rename"),
    COMPOUND_STRING("Delete team"), COMPOUND_STRING("Reset member"), COMPOUND_STRING("Reset all sets"),
    COMPOUND_STRING("Check-in Box"),
};
static const u8 *const sStats[] = {
    COMPOUND_STRING("HP"), COMPOUND_STRING("Attack"), COMPOUND_STRING("Defense"),
    COMPOUND_STRING("Speed"), COMPOUND_STRING("Sp. Atk"), COMPOUND_STRING("Sp. Def"),
};

static void Print(u32 x, u32 y, const u8 *text)
{
    AddTextPrinterParameterized(M.window, FONT_SMALL, text, x, y, TEXT_SKIP_DRAW, NULL);
}

static void Number(u32 x, u32 y, u32 value)
{
    u8 temp[8];
    ConvertIntToDecimalStringN(temp, value, STR_CONV_MODE_LEFT_ALIGN, 4);
    Print(x, y, temp);
}

static bool32 Compatible(u32 id)
{
    enum Species sp = gPlazaSpecies[MEMBER.set];
    if (!id) return TRUE;
    if (M.service == MEGAS)
    {
        const struct FormChange *c = GetSpeciesFormChanges(sp);
        for (; c && c->method != FORM_CHANGE_TERMINATOR; c++)
            if (c->method == FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM && c->param1 == id)
                return TRUE;
        return FALSE;
    }
    if (M.service == CRYSTALS)
    {
        for (u32 i = 0; i < 4; i++)
            if ((id <= ITEM_FAIRIUM_Z && GetMoveType(MEMBER.moves[i]) == GetItemSecondaryId(id))
             || GetSignatureZMove(MEMBER.moves[i], sp, id))
                return TRUE;
        return FALSE;
    }
    if (M.service == TMS)
        return CanLearnTeachableMove(sp, GetItemTMHMMoveId(id));
    return TRUE;
}

static void Page(u8 page)
{
    M.page = page;
    M.cursor = 0;
    M.count = 6;
    M.message = NULL;
    M.previous = gMain.heldKeys;
    if (page == HOME)
        M.count = M.desk == ENTRY ? 3 : ARRAY_COUNT(sHome);
    if (page == DEPOSITED)
        M.count = BOX.count;
    if (page == REPLACE)
        M.count = 4;
    if (page == NAMING)
        M.letter = 0;
    if (page != OPTIONS)
        return;
    M.count = 0;
    if (M.service >= GEAR && M.service <= SUPPLIES)
    {
        M.entries[M.count++] = ITEM_NONE;
        // These act directly on the rental. Every move already has maximum PP.
        if (M.service == SUPPLIES)
            for (u32 i = ITEM_HP_UP; i <= ITEM_ABILITY_PATCH; i++)
                if (i != ITEM_PP_UP && i != ITEM_PP_MAX)
                    M.entries[M.count++] = i;
        for (u32 i = 1; i < ITEMS_COUNT; i++)
            if (Counter(i) == M.service && (M.all || Compatible(i)))
                M.entries[M.count++] = i;
    }
    else if (M.service == TMS)
    {
        for (u32 i = 0; i < NUM_TECHNICAL_MACHINES; i++)
            if (M.all || Compatible(GetTMHMItemId(i)))
                M.entries[M.count++] = GetTMHMItemId(i);
    }
    else if (M.service == MOVES)
    {
        const struct LevelUpMove *list = GetSpeciesLevelUpLearnset(gPlazaSpecies[MEMBER.set]);
        for (; list && list->move != LEVEL_UP_MOVE_END; list++)
            if (list->move && list->move < MOVES_COUNT)
                M.entries[M.count++] = list->move;
        const u16 *moves = GetSpeciesTeachableLearnset(gPlazaSpecies[MEMBER.set]);
        for (; moves && *moves != MOVE_UNAVAILABLE && *moves != MOVE_NONE; moves++)
        {
            bool32 known = FALSE;
            for (u32 i = 0; i < M.count; i++)
                known |= M.entries[i] == *moves;
            if (!known && *moves < MOVES_COUNT)
                M.entries[M.count++] = *moves;
        }
    }
    else if (M.service == ABILITIES)
    {
        for (u32 i = 0; i < NUM_ABILITY_SLOTS; i++)
            if (GetSpeciesAbility(gPlazaSpecies[MEMBER.set], i))
                M.entries[M.count++] = i;
    }
    else if (M.service == TRAINING)
        M.count = NUM_STATS;
    else if (M.service == NATURES)
        M.count = NUM_NATURES;
    else if (M.service == BUILD)
        M.count = ARRAY_COUNT(gPlazaSets);
}

static const u8 *Row(u32 i)
{
    u32 id = M.entries[i];
    switch (M.page)
    {
    case HOME: return sHome[i];
    case PRESETS: return sNames[i];
    case DEPOSITED: return GetSpeciesName(GetMonData(&BOX.party[i], MON_DATA_SPECIES));
    case SLOTS: return PLAZA.slots[i].name[0] ? PLAZA.slots[i].name : COMPOUND_STRING("- Empty -");
    case PREVIEW: return GetSpeciesName(gPlazaSpecies[M.preview.mons[i].set]);
    case MEMBERS: return GetSpeciesName(gPlazaSpecies[PLAZA.current.mons[i].set]);
    case REPLACE: return GetMoveName(MEMBER.moves[i]);
    case REMOVE: return COMPOUND_STRING("Delete this team? A Yes / B No");
    default: break;
    }
    switch (M.service)
    {
    case TMS: return GetMoveName(GetItemTMHMMoveId(id));
    case MOVES: return GetMoveName(id);
    case BUILD: return GetSpeciesName(gPlazaSpecies[i]);
    case ABILITIES: return gAbilitiesInfo[GetSpeciesAbility(gPlazaSpecies[MEMBER.set], id)].name;
    case NATURES: return gNaturesInfo[i].name;
    case TRAINING: return sStats[i];
    default: return id ? GetItemName(id) : COMPOUND_STRING("Remove item");
    }
}

static void DrawMenu(void)
{
    FillWindowPixelBuffer(M.window, PIXEL_FILL(1));
    Print(3, 0, M.page == DEPOSITED ? COMPOUND_STRING("Check-in Box") :
          M.page == PREVIEW ? M.preview.name : sCounters[M.service]);
    const u8 *hint = COMPOUND_STRING("A Choose   B Back   Left/Right Page");
    if (M.page == NAMING)
    {
        Print(5, 28, COMPOUND_STRING("Up/Down: letter    Left/Right: position"));
        for (u32 i = 0; i < PLAZA_NAME - 1; i++)
        {
            u8 letter[] = {M.preview.name[i], EOS};
            Print(12 + i * 18, 57, letter);
        }
        Print(12 + M.letter * 18, 69, COMPOUND_STRING("-"));
        hint = M.service == SAVE_TEAM && PLAZA.slots[M.slot].name[0] ?
            COMPOUND_STRING("A Overwrite team   B Cancel") : COMPOUND_STRING("A Save name   B Cancel");
    }
    else
    {
        Number(164, 0, M.count ? M.cursor + 1 : 0);
        Print(182, 0, COMPOUND_STRING("/"));
        Number(190, 0, M.count);
        u32 base = M.cursor / 6 * 6;
        for (u32 i = base; i < min(base + 6, M.count); i++)
        {
            u32 y = 16 + (i - base) * 14;
            if (i == M.cursor)
                Print(2, y, COMPOUND_STRING(">"));
            Print(13, y, Row(i));
            if (M.page == DEPOSITED)
            {
                Number(102, y, BOX.party[i].level);
                Print(126, y, GetItemName(GetMonData(&BOX.party[i], MON_DATA_HELD_ITEM)));
                hint = COMPOUND_STRING("Withdraw all at the gate.   B Back");
            }
            if (M.page == MEMBERS || M.page == PREVIEW)
            {
                struct Rental *r = M.page == MEMBERS ? &PLAZA.current.mons[i] : &M.preview.mons[i];
                Print(104, y, r->item ? GetItemName(r->item) : COMPOUND_STRING("-"));
            }
            if (M.page == OPTIONS && M.service == TRAINING)
            {
                Number(88, y, MEMBER.ev[i]);
                Number(127, y, MEMBER.iv[i]);
                Number(164, y, GetMonData(&PARTY[M.member], MON_DATA_MAX_HP + i));
            }
        }
        if (M.page == PREVIEW || M.page == MEMBERS)
        {
            const struct Rental *r = M.page == PREVIEW ? &M.preview.mons[M.cursor] : &PLAZA.current.mons[M.cursor];
            Print(4, 100, gNaturesInfo[r->nature].name);
            Print(91, 100, gAbilitiesInfo[GetSpeciesAbility(gPlazaSpecies[r->set], r->ability)].name);
            hint = M.page == PREVIEW ? COMPOUND_STRING("A Rent six   B Back   L/R Moves") : COMPOUND_STRING("A Edit   B Back   L/R Moves");
            if (JOY_HELD(L_BUTTON | R_BUTTON))
            {
                FillWindowPixelBuffer(M.window, PIXEL_FILL(1));
                Print(4, 0, GetSpeciesName(gPlazaSpecies[r->set]));
                for (u32 i = 0; i < 4; i++)
                    Print(4, 18 + 16 * i, GetMoveName(r->moves[i]));
                for (u32 i = 0; i < 6; i++)
                {
                    Number(88 + 21 * i, 87, r->ev[i]);
                    Number(88 + 21 * i, 103, r->iv[i]);
                }
                Print(4, 87, COMPOUND_STRING("EVs"));
                Print(4, 103, COMPOUND_STRING("IVs"));
            }
        }
        if (M.page == OPTIONS)
        {
            if (M.service == TRAINING)
            {
                Print(4, 102, M.iv ? COMPOUND_STRING("Editing IVs      EV       IV      Stat") : COMPOUND_STRING("Editing EVs     EV       IV      Stat"));
                hint = COMPOUND_STRING("Left/Right Adjust   A EV/IV   B Done");
            }
            else if (M.service >= GEAR && M.service <= TMS)
            {
                u32 id = M.entries[M.cursor];
                Print(4, 100, !M.count ? COMPOUND_STRING("No matches") : id && !Compatible(id) ? COMPOUND_STRING("Incompatible") : M.all ? COMPOUND_STRING("All items") : COMPOUND_STRING("Compatible items"));
                hint = COMPOUND_STRING("A Apply  B Back  R Info  SELECT Filter");
                if (M.count && id && JOY_HELD(R_BUTTON) && GetItemDescription(id))
                {
                    FillWindowPixelBuffer(M.window, PIXEL_FILL(1));
                    Print(4, 0, GetItemName(id));
                    Print(4, 20, GetItemDescription(id));
                    Print(4, 86, COMPOUND_STRING("Currently holding"));
                    Print(4, 102, GetItemName(MEMBER.item));
                }
            }
        }
    }
    Print(3, 126, M.message ? M.message : hint);
    CopyWindowToVram(M.window, COPYWIN_FULL);
}

static void EndMenu(u8 taskId, bool32 success)
{
    gSpecialVar_Result = success;
    ClearToTransparentAndRemoveWindow(M.window);
    Free(sMenu);
    sMenu = NULL;
    DestroyTask(taskId);
    ScriptContext_Enable();
}

static void Changed(void)
{
    PlazaCreate(&PARTY[M.member], &MEMBER);
    PLAZA.dirty = TRUE;
}

static void StartName(void)
{
    u8 *name = M.preview.name;
    for (u32 i = 0; i < PLAZA_NAME - 1; i++)
    {
        if (name[i] == EOS)
            memset(name + i, CHAR_SPACE, PLAZA_NAME - 1 - i);
        if (name[i] >= CHAR_a && name[i] <= CHAR_z)
            name[i] -= CHAR_a - CHAR_A;
    }
    name[PLAZA_NAME - 1] = EOS;
    Page(NAMING);
}

static bool32 UseSupply(u32 item)
{
    if (item == ITEM_ABILITY_CAPSULE || item == ITEM_ABILITY_PATCH)
    {
        if (MEMBER.ability == 2 && item == ITEM_ABILITY_CAPSULE)
            return FALSE;
        u32 slot = item == ITEM_ABILITY_PATCH ? (MEMBER.ability == 2 ? 0 : 2) : 1 - MEMBER.ability;
        enum Species species = gPlazaSpecies[MEMBER.set];
        if (!GetSpeciesAbility(species, slot) || GetSpeciesAbility(species, slot) == GetSpeciesAbility(species, MEMBER.ability))
            return FALSE;
        MEMBER.ability = slot;
        return TRUE;
    }
    static const u8 statOrder[] = {0, 1, 2, 4, 5, 3};
    bool32 vitamin = item <= ITEM_CARBOS;
    u32 index = item - (vitamin ? ITEM_HP_UP : ITEM_HEALTH_FEATHER);
    if (index >= ARRAY_COUNT(statOrder))
        return FALSE;
    u8 *ev = &MEMBER.ev[statOrder[index]];
    u32 remaining = MAX_TOTAL_EVS;
    for (u32 j = 0; j < 6; j++)
        remaining -= MEMBER.ev[j];
    u32 increase = min(remaining, (u32)(MAX_PER_STAT_EVS - *ev));
    if (!increase)
        return FALSE;
    *ev += min(increase, vitamin ? 10u : 1u);
    return TRUE;
}

static void Choose(u8 taskId)
{
    u32 i = M.cursor, id = M.entries[i];
    if (!M.count)
        return;
    switch (M.page)
    {
    case HOME:
        M.service = M.desk;
        if (i == 9)
        {
            if (SafeBox()) Page(DEPOSITED);
            else M.message = COMPOUND_STRING("Check-in Box error.");
        }
        else if (i == 0) Page(PRESETS);
        else if (i == 1) Page(SLOTS);
        else if (i == 2)
        {
            PlazaPreset(&M.preview, Random() % PLAZA_TEAMS);
            Page(PREVIEW);
        }
        else
        {
            static const u8 actions[] = {BUILD, SAVE_TEAM, RENAME, DELETE_TEAM, RESET, RESET_RENTALS};
            M.service = actions[i - 3];
            if (M.service == RESET_RENTALS)
            {
                for (M.member = 0; M.member < PARTY_SIZE; M.member++)
                {
                    MEMBER = gPlazaSets[MEMBER.set];
                    Changed();
                }
                M.member = 0;
                EndMenu(taskId, TRUE);
            }
            else Page(M.service == BUILD || M.service == RESET ? MEMBERS : SLOTS);
        }
        break;
    case DEPOSITED:
        Page(HOME);
        break;
    case PRESETS:
        PlazaPreset(&M.preview, i);
        Page(PREVIEW);
        break;
    case SLOTS:
        M.slot = i;
        if (M.service == SAVE_TEAM)
        {
            M.preview = PLAZA.current;
            StartName();
        }
        else if (PLAZA.slots[i].name[0])
        {
            M.preview = PLAZA.slots[i];
            if (M.service == DELETE_TEAM) { Page(REMOVE); M.count = 1; }
            else if (M.service == RENAME) StartName();
            else
            {
                for (u32 j = 0; j < PARTY_SIZE; j++)
                    if (!PlazaValid(&M.preview.mons[j]))
                    {
                        M.message = COMPOUND_STRING("Invalid saved team.");
                        return;
                    }
                Page(PREVIEW);
            }
        }
        break;
    case NAMING:
        if (M.preview.name[0] == CHAR_SPACE)
        {
            M.message = COMPOUND_STRING("Start with a letter.");
            break;
        }
        for (s32 j = PLAZA_NAME - 2; j > 0 && M.preview.name[j] == CHAR_SPACE; j--)
            M.preview.name[j] = EOS;
        PLAZA.slots[M.slot] = M.preview;
        if (M.service == SAVE_TEAM)
        {
            StringCopy(PLAZA.current.name, M.preview.name);
            PLAZA.dirty = FALSE;
        }
        EndMenu(taskId, TRUE);
        break;
    case REMOVE:
        memset(&PLAZA.slots[M.slot], 0, sizeof(M.preview));
        EndMenu(taskId, TRUE);
        break;
    case PREVIEW:
        if (PlazaCheckIn(&M.preview))
            EndMenu(taskId, TRUE);
        else
            M.message = COMPOUND_STRING("Invalid rental or Check-in Box.");
        break;
    case MEMBERS:
        M.member = i;
        if (M.service == RESET)
        {
            MEMBER = gPlazaSets[MEMBER.set];
            Changed();
            EndMenu(taskId, TRUE);
        }
        else Page(OPTIONS);
        break;
    case REPLACE:
        MEMBER.moves[i] = M.move;
        Changed();
        EndMenu(taskId, TRUE);
        break;
    case OPTIONS:
        if (M.service == TRAINING) { M.iv ^= 1; break; }
        if (!Compatible(id)) { M.message = COMPOUND_STRING("Incompatible with this set."); break; }
        if (M.service == TMS || M.service == MOVES)
        {
            M.move = M.service == TMS ? GetItemTMHMMoveId(id) : id;
            for (u32 j = 0; j < 4; j++)
                if (MEMBER.moves[j] == M.move) { M.message = COMPOUND_STRING("Already known."); return; }
            Page(REPLACE);
            break;
        }
        if (M.service == BUILD) MEMBER = gPlazaSets[i];
        else if (M.service == ABILITIES) MEMBER.ability = id;
        else if (M.service == NATURES) MEMBER.nature = i;
        else if (M.service == SUPPLIES && id >= ITEM_HP_UP && id <= ITEM_ABILITY_PATCH)
        {
            if (!UseSupply(id))
            {
                M.message = COMPOUND_STRING("No effect on this rental.");
                break;
            }
        }
        else MEMBER.item = id;
        Changed();
        Page(MEMBERS);
        M.cursor = M.member;
        M.message = COMPOUND_STRING("Applied. A Edit   B Back");
        break;
    }
}

static void MenuKeys(u8 taskId)
{
    if (!(JOY_REPEAT(DPAD_ANY) || JOY_NEW(A_BUTTON | B_BUTTON | SELECT_BUTTON | L_BUTTON | R_BUTTON)
        || ((gMain.heldKeys ^ M.previous) & (L_BUTTON | R_BUTTON))))
        return;
    M.message = NULL;
    M.previous = gMain.heldKeys;
    s32 dx = !!JOY_REPEAT(DPAD_RIGHT) - !!JOY_REPEAT(DPAD_LEFT);
    s32 dy = !!JOY_REPEAT(DPAD_DOWN) - !!JOY_REPEAT(DPAD_UP);
    if (JOY_NEW(B_BUTTON))
    {
        if (M.page == REPLACE) Page(OPTIONS);
        else if (M.page == OPTIONS) Page(MEMBERS);
        else if (M.page == REMOVE || M.page == NAMING) Page(SLOTS);
        else if (M.page != HOME && M.desk <= TERMINAL) { M.service = M.desk; Page(HOME); }
        else { EndMenu(taskId, FALSE); return; }
    }
    else if (JOY_NEW(A_BUTTON)) Choose(taskId);
    else if (M.page == NAMING)
    {
        M.letter = (M.letter + dx + PLAZA_NAME - 1) % (PLAZA_NAME - 1);
        u8 *c = &M.preview.name[M.letter];
        s32 v = *c == CHAR_SPACE ? 26 : *c - CHAR_A;
        v = (v - dy + 27) % 27;
        *c = v == 26 ? CHAR_SPACE : CHAR_A + v;
    }
    else if (M.page == OPTIONS && M.service == TRAINING && dx)
    {
        u8 *v = M.iv ? MEMBER.iv : MEMBER.ev;
        s32 value = v[M.cursor] + dx * (M.iv ? 1 : (JOY_HELD(R_BUTTON) ? 32 : 4));
        value = max(0, min(value, M.iv ? 31 : MAX_PER_STAT_EVS));
        u32 old = v[M.cursor];
        v[M.cursor] = value;
        if (PlazaValid(&MEMBER)) Changed();
        else v[M.cursor] = old;
    }
    else if (M.page == OPTIONS && M.service >= GEAR && M.service <= TMS && JOY_NEW(SELECT_BUTTON))
    {
        M.all ^= 1;
        Page(OPTIONS);
    }
    else if (M.count)
        M.cursor = (M.cursor + dy + dx * 6 + M.count * 7) % M.count;
    if (sMenu)
        DrawMenu();
}

static void ResumeGate(u8 taskId)
{
    DestroyTask(taskId);
    ScriptContext_Enable();
}

void ShowPlazaMenu(void)
{
    u32 service = gSpecialVar_0x8004;
    gSpecialVar_Result = FALSE;
    if (PlazaBusy() || service >= EXIT_GATE || (service != ENTRY && !PlazaActive()) || (service == ENTRY && PlazaActive()))
    {
        if (service == EXIT_GATE && !PlazaBusy())
            gSpecialVar_Result = PlazaCheckOut();
        CreateTask(ResumeGate, 80);
        return;
    }
    sMenu = AllocZeroed(sizeof(*sMenu));
    if (!sMenu) { CreateTask(ResumeGate, 80); return; }
    M.desk = M.service = service;
    M.window = CreateWindowFromRect(1, 1, 28, 18);
    SetStandardWindowBorderStyle(M.window, FALSE);
    Page(service <= TERMINAL ? HOME : service == SAVE_TEAM ? SLOTS : MEMBERS);
    DrawMenu();
    CreateTask(MENU_KEYS, 80);
}
