// E05 field matches (include/plaza_exhibition.h): a duel or a co-op double
// battle between trainers free in the field, one lead each, with no check-in.
// plaza_battle.h includes this in host and test builds only. Leads travel as
// 28-byte records; the engine makes temporary normalized mons from them only
// at the battle transition and puts the real party, bag, money and options
// back before the field returns, so nothing outside the battle sees them.
#include "constants/characters.h"

#define FIELD (EX.field)
#define OPPONENTS (gParties[B_TRAINER_OPPONENT_A])
#define FIELD_COOP (FIELD.on && EX.mode == PLAZA_MODE_COOP)

// Lead record offsets.
#define LEAD_PERSONALITY 0
#define LEAD_IVS         4
#define LEAD_SPECIES     8
#define LEAD_MOVES       10
#define LEAD_LEVEL       18
#define LEAD_ABILITY     19
#define LEAD_FRIENDSHIP  20
#define LEAD_EVS         21
#define LEAD_NATURE      27

static u16 ReadU16(const u8 *b)
{
    return b[0] | (b[1] << 8);
}

static void WriteU16(u8 *b, u16 value)
{
    b[0] = value;
    b[1] = value >> 8;
}

// Co-op CPU pairs, picked by matchId mod PLAZA_CPU_PAIRS: no pair is immune to
// Normal moves twice over. The left mon takes seat 0's level, the right seat 1's.
struct PlazaCpuPair
{
    u16 species[2];
    u16 moves[2][MAX_MON_MOVES];
    const u8 *name;
};

static const u8 sCpuName0[] = _("RYDER");
static const u8 sCpuName1[] = _("CALLA");
static const u8 sCpuName2[] = _("VOLT");
static const u8 sCpuName3[] = _("BRUNO");
static const u8 sCpuName4[] = _("MARSH");
static const u8 sCpuName5[] = _("FROST");

static const struct PlazaCpuPair sCpuPairs[PLAZA_CPU_PAIRS] =
{
    {{SPECIES_BAGON, SPECIES_SWABLU},
     {{MOVE_DRAGON_BREATH, MOVE_HEADBUTT, MOVE_BITE, MOVE_LEER}, {MOVE_PECK, MOVE_DISARMING_VOICE, MOVE_SING, MOVE_FURY_ATTACK}}, sCpuName0},
    {{SPECIES_NUMEL, SPECIES_WINGULL},
     {{MOVE_EMBER, MOVE_TACKLE, MOVE_FOCUS_ENERGY, MOVE_GROWL}, {MOVE_WATER_GUN, MOVE_WING_ATTACK, MOVE_SUPERSONIC, MOVE_GROWL}}, sCpuName1},
    {{SPECIES_ELECTRIKE, SPECIES_POOCHYENA},
     {{MOVE_SHOCK_WAVE, MOVE_QUICK_ATTACK, MOVE_HOWL, MOVE_BITE}, {MOVE_BITE, MOVE_TACKLE, MOVE_SAND_ATTACK, MOVE_HOWL}}, sCpuName2},
    {{SPECIES_MAKUHITA, SPECIES_MEDITITE},
     {{MOVE_FAKE_OUT, MOVE_ARM_THRUST, MOVE_SAND_ATTACK, MOVE_TACKLE}, {MOVE_CONFUSION, MOVE_DETECT, MOVE_WORK_UP, MOVE_FORCE_PALM}}, sCpuName3},
    {{SPECIES_DUSKULL, SPECIES_LOTAD},
     {{MOVE_NIGHT_SHADE, MOVE_ASTONISH, MOVE_DISABLE, MOVE_LEER}, {MOVE_WATER_GUN, MOVE_ABSORB, MOVE_ASTONISH, MOVE_GROWL}}, sCpuName4},
    {{SPECIES_SPHEAL, SPECIES_SNORUNT},
     {{MOVE_POWDER_SNOW, MOVE_WATER_GUN, MOVE_ENCORE, MOVE_GROWL}, {MOVE_POWDER_SNOW, MOVE_ICE_SHARD, MOVE_BITE, MOVE_LEER}}, sCpuName5},
};

#if TESTING
void PlazaFieldCpuPair(u32 index, u16 *species, const u16 **moves)
{
    const struct PlazaCpuPair *pair = &sCpuPairs[index % PLAZA_CPU_PAIRS];
    species[0] = pair->species[0];
    species[1] = pair->species[1];
    moves[0] = pair->moves[0];
    moves[1] = pair->moves[1];
}
#endif

bool32 PlazaFieldBattle(void)
{
    return PlazaBattleActive() && FIELD.on;
}

static void PackLead(u8 *b, struct Pokemon *mon)
{
    u32 ivs = 0;

    memset(b, 0, PLAZA_LEAD_SIZE);
    WriteU32(b + LEAD_PERSONALITY, GetMonData(mon, MON_DATA_PERSONALITY));
    for (u32 i = 0; i < NUM_STATS; i++)
        ivs |= (GetMonData(mon, MON_DATA_HP_IV + i) & 0x1F) << (5 * i);
    WriteU32(b + LEAD_IVS, ivs);
    WriteU16(b + LEAD_SPECIES, GetMonData(mon, MON_DATA_SPECIES));
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
        WriteU16(b + LEAD_MOVES + 2 * i, GetMonData(mon, MON_DATA_MOVE1 + i));
    b[LEAD_LEVEL] = GetMonData(mon, MON_DATA_LEVEL);
    b[LEAD_ABILITY] = GetMonData(mon, MON_DATA_ABILITY_NUM);
    b[LEAD_FRIENDSHIP] = GetMonData(mon, MON_DATA_FRIENDSHIP);
    for (u32 i = 0; i < NUM_STATS; i++)
        b[LEAD_EVS + i] = GetMonData(mon, MON_DATA_HP_EV + i);
    b[LEAD_NATURE] = GetMonData(mon, MON_DATA_HIDDEN_NATURE); // the nature stats use
}

static bool32 LeadValid(const u8 *b)
{
    u32 species = ReadU16(b + LEAD_SPECIES), evs = 0;
    const struct SpeciesInfo *info;

    if (species == SPECIES_NONE || species == SPECIES_EGG || species >= NUM_SPECIES || !IsSpeciesEnabled(species))
        return FALSE;
    info = &gSpeciesInfo[species];
    if (info->isMegaEvolution || info->isPrimalReversion || info->isUltraBurst || info->isGigantamax
     || info->isTeraForm || info->isTotem)
        return FALSE;
    if (ReadU32(b + LEAD_IVS) >> 30 || b[LEAD_LEVEL] < 1 || b[LEAD_LEVEL] > MAX_LEVEL
     || b[LEAD_ABILITY] >= NUM_ABILITY_SLOTS || b[LEAD_NATURE] >= NUM_NATURES)
        return FALSE;
    for (u32 i = 0; i < NUM_STATS; i++)
    {
        if (b[LEAD_EVS + i] > MAX_PER_STAT_EVS)
            return FALSE;
        evs += b[LEAD_EVS + i];
    }
    if (evs > MAX_TOTAL_EVS)
        return FALSE;
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        u32 move = ReadU16(b + LEAD_MOVES + 2 * i);
        if (move == MOVE_NONE)
        {
            if (i == 0)
                return FALSE;
            for (u32 j = i + 1; j < MAX_MON_MOVES; j++)
                if (ReadU16(b + LEAD_MOVES + 2 * j) != MOVE_NONE)
                    return FALSE; // moves are packed from slot 0
            break;
        }
        if (move >= MOVES_COUNT || move == MOVE_STRUGGLE) // Z and Max moves are numbered past MOVES_COUNT
            return FALSE;
        for (u32 j = 0; j < i; j++)
            if (ReadU16(b + LEAD_MOVES + 2 * j) == move)
                return FALSE;
    }
    return TRUE;
}

// A temporary battle mon: full HP and PP, no PP Ups, item or status.
static void CreateLead(struct Pokemon *mon, const u8 *b)
{
    u8 value;
    u32 ivs = ReadU32(b + LEAD_IVS);

    CreateMon(mon, ReadU16(b + LEAD_SPECIES), b[LEAD_LEVEL], ReadU32(b + LEAD_PERSONALITY), OTID_STRUCT_PLAYER_ID);
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &b[LEAD_NATURE]);
    SetMonData(mon, MON_DATA_ABILITY_NUM, &b[LEAD_ABILITY]);
    SetMonData(mon, MON_DATA_FRIENDSHIP, &b[LEAD_FRIENDSHIP]);
    for (u32 i = 0; i < NUM_STATS; i++)
    {
        value = (ivs >> (5 * i)) & 0x1F;
        SetMonData(mon, MON_DATA_HP_IV + i, &value);
        SetMonData(mon, MON_DATA_HP_EV + i, &b[LEAD_EVS + i]);
    }
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(mon, ReadU16(b + LEAD_MOVES + 2 * i), i);
    CalculateMonStats(mon);
    HealPokemon(mon);
}

static void CreateCpu(struct Pokemon *mon, u32 pair, u32 slot, u32 level)
{
    static const u8 sIv = 20;
    u8 nature = NATURE_HARDY;

    CreateMon(mon, sCpuPairs[pair].species[slot], level, 0x5A5A0000 | (pair << 8) | slot, OTID_STRUCT_PRESET(0));
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nature);
    for (u32 i = 0; i < NUM_STATS; i++)
        SetMonData(mon, MON_DATA_HP_IV + i, &sIv);
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(mon, sCpuPairs[pair].moves[slot][i], i);
    CalculateMonStats(mon);
    HealPokemon(mon);
}

// Rendered in the battle intro, so only what the naming screen can type: 1-7
// characters of space, digits, punctuation and letters, then EOS padding.
static bool32 NameValid(const u8 *b)
{
    u32 n = 0;

    while (n < PLAZA_FIELD_NAME && b[n] != EOS)
    {
        u32 c = b[n++];
        if (c != CHAR_SPACE && (c < CHAR_0 || c > CHAR_z) && (c < CHAR_COLON || c > CHAR_u_DIAERESIS))
            return FALSE;
    }
    if (n == 0 || n > PLAYER_NAME_LENGTH)
        return FALSE;
    for (; n < PLAZA_FIELD_NAME; n++)
        if (b[n] != EOS)
            return FALSE;
    return TRUE;
}

// Free in the field with a save loaded: no battle, match, staging or check-in.
static bool32 FieldReady(void)
{
    return gSaveBlock1Ptr && gSaveBlock2Ptr && gSaveBlock3Ptr && gPokemonStoragePtr && !gMain.inBattle
        && EX.state == PLAZA_EXHIBITION_NONE && !PlazaActive();
}

// The first non-egg with HP left, as a valid record; PARTY_SIZE if none.
static u32 FieldLead(u8 *record)
{
    for (u32 i = 0; i < COUNT && i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &PARTY[i];
        if (GetMonData(mon, MON_DATA_SPECIES) == SPECIES_NONE || GetMonData(mon, MON_DATA_IS_EGG)
         || GetMonData(mon, MON_DATA_HP) == 0)
            continue;
        PackLead(record, mon);
        return LeadValid(record) ? i : PARTY_SIZE;
    }
    return PARTY_SIZE;
}

bool32 PlazaFieldMatchReady(void)
{
    u8 record[PLAZA_LEAD_SIZE];

    return FieldReady() && FieldLead(record) < PARTY_SIZE;
}

u32 PlazaFieldLead(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 slot;

    (void)p;
    if (!FieldReady())
        return HOST_BAD_STATE;
    slot = FieldLead(reply);
    if (slot >= PARTY_SIZE)
        return HOST_BAD_STATE;
    reply[PLAZA_LEAD_SIZE] = slot;
    reply[PLAZA_LEAD_SIZE + 1] = COUNT;
    reply[PLAZA_LEAD_SIZE + 2] = reply[PLAZA_LEAD_SIZE + 3] = 0;
    *replyLen = PLAZA_FIELD_LEAD_REPLY;
    return HOST_OK;
}

u32 PlazaFieldStart(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p), mode = p[4], local = p[5], slot;
    u8 own[PLAZA_LEAD_SIZE];

    if (!matchId || (mode != PLAZA_MODE_DUEL && mode != PLAZA_MODE_COOP) || local >= PLAZA_SIDES || p[7]
     || !LeadValid(p + 8) || !NameValid(p + 8 + PLAZA_LEAD_SIZE))
        return HOST_INVALID;
    if (!FieldReady())
        return HOST_BAD_STATE;
    slot = FieldLead(own);
    if (slot >= PARTY_SIZE)
        return HOST_BAD_STATE;

    memset(&EX, 0, sizeof(EX));
    EX.state = PLAZA_EXHIBITION_ACTIVE;
    EX.mode = mode;
    EX.localSide = local;
    EX.matchId = matchId;
    EX.battle.native = TRUE;
    EX.battle.phase = PLAZA_BATTLE_PENDING;
    FIELD.on = TRUE;
    FIELD.localSlot = slot;
    FIELD.look = p[6];
    FIELD.cpuPair = mode == PLAZA_MODE_COOP ? matchId % PLAZA_CPU_PAIRS : 0;
    memcpy(FIELD.name, p + 8 + PLAZA_LEAD_SIZE, PLAZA_FIELD_NAME);
    memcpy(FIELD.leads[local], own, PLAZA_LEAD_SIZE);
    memcpy(FIELD.leads[local ^ 1], p + 8, PLAZA_LEAD_SIZE);

    WriteU32(reply, matchId);
    reply[4] = mode;
    reply[5] = local;
    reply[6] = slot;
    reply[7] = FIELD.cpuPair;
    WriteU16(reply + 8, ReadU16(FIELD.leads[0] + LEAD_SPECIES));
    WriteU16(reply + 10, ReadU16(FIELD.leads[1] + LEAD_SPECIES));
    WriteU16(reply + 12, mode == PLAZA_MODE_COOP ? sCpuPairs[FIELD.cpuPair].species[0] : SPECIES_NONE);
    WriteU16(reply + 14, mode == PLAZA_MODE_COOP ? sCpuPairs[FIELD.cpuPair].species[1] : SPECIES_NONE);
    *replyLen = PLAZA_FIELD_START_REPLY;
    return HOST_OK;
}

// A bit per seat whose lead still stands.
static void FieldAlive(void)
{
    u32 mask = 0;

    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        struct Pokemon *mon = FIELD_COOP ? &PARTY[seat] : seat == EX.localSide ? &PARTY[0] : &OPPONENTS[0];
        if (GetMonData(mon, MON_DATA_HP) != 0)
            mask |= 1 << seat;
    }
    FIELD.seatsAlive = mask;
}

// The battle transition: keep the real state, then field the temporary leads.
static void FieldPrepare(struct Trainer *trainer)
{
    u32 i;

    memcpy(EX.party, PARTY, sizeof(EX.party));
    EX.partyCount = COUNT;
    EX.bag = gSaveBlock1Ptr->bag;
    EX.money = gSaveBlock1Ptr->money;
    EX.battleStyle = gSaveBlock2Ptr->optionsBattleStyle;
    EX.battleSceneOff = gSaveBlock2Ptr->optionsBattleSceneOff;
    EX.reserved = 0;
    EX.checksum = PlazaExhibitionChecksum();

    for (i = 0; i < PARTY_SIZE; i++)
        ZeroMonData(&PARTY[i]);
    ZeroEnemyPartyMons();
    trainer->trainerClass = TRAINER_CLASS_PKMN_TRAINER_1;
    if (FIELD_COOP)
    {
        const struct PlazaCpuPair *pair = &sCpuPairs[FIELD.cpuPair];
        CreateLead(&PARTY[0], FIELD.leads[0]);
        CreateLead(&PARTY[1], FIELD.leads[1]);
        CreateCpu(&OPPONENTS[0], FIELD.cpuPair, 0, FIELD.leads[0][LEAD_LEVEL]);
        CreateCpu(&OPPONENTS[1], FIELD.cpuPair, 1, FIELD.leads[1][LEAD_LEVEL]);
        COUNT = gPartiesCount[B_TRAINER_OPPONENT_A] = 2;
        trainer->trainerPic = TRAINER_PIC_COOLTRAINER_M;
        trainer->partySize = 2;
        trainer->battleType = TRAINER_BATTLE_TYPE_DOUBLES;
        trainer->aiFlags = AI_FLAG_BASIC_TRAINER; // the CPU side only
        for (i = 0; i < TRAINER_NAME_LENGTH && pair->name[i] != EOS; i++)
            trainer->trainerName[i] = pair->name[i];
    }
    else
    {
        CreateLead(&PARTY[0], FIELD.leads[EX.localSide]);
        CreateLead(&OPPONENTS[0], FIELD.leads[EX.localSide ^ 1]);
        COUNT = gPartiesCount[B_TRAINER_OPPONENT_A] = 1;
        trainer->trainerPic = PlazaPic(FIELD.look);
        trainer->partySize = 1;
        trainer->aiFlags = 0; // both seats are players
        for (i = 0; i < TRAINER_NAME_LENGTH && i < PLAZA_FIELD_NAME && FIELD.name[i] != EOS; i++)
            trainer->trainerName[i] = FIELD.name[i];
    }
    trainer->trainerName[i] = EOS;
    FIELD.seatsAlive = (1 << PLAZA_SIDES) - 1;
}

// Before the field returns: the real party, bag, money and options come back.
// A damaged snapshot never leaves a temporary lead behind.
static void FieldRestore(void)
{
    if (EX.partyCount <= PARTY_SIZE && EX.checksum == PlazaExhibitionChecksum())
    {
        memcpy(PARTY, EX.party, sizeof(EX.party));
        COUNT = EX.partyCount;
        gSaveBlock1Ptr->bag = EX.bag;
        gSaveBlock1Ptr->money = EX.money;
        gSaveBlock2Ptr->optionsBattleStyle = EX.battleStyle;
        gSaveBlock2Ptr->optionsBattleSceneOff = EX.battleSceneOff;
    }
    else
    {
        for (u32 i = 0; i < PARTY_SIZE; i++)
            ZeroMonData(&PARTY[i]);
        COUNT = 0;
    }
    ZeroEnemyPartyMons();
    memset(EX.party, 0, offsetof(struct PlazaExhibition, field) - offsetof(struct PlazaExhibition, party));
}
