// Native exhibition lifecycle (include/plaza_exhibition.h). src/plaza.c includes
// this in host and test builds only, so the standalone cartridge links none of it.
#include "host_interface.h"
#include "main.h"
#include "plaza_exhibition.h"

EWRAM_DATA struct PlazaExhibition gPlazaExhibition = {0};
static EWRAM_DATA u32 sCaps = 0; // the caps negotiated for the command being handled
#define EX (gPlazaExhibition)
#define BOTH_SIDES ((1 << PLAZA_SIDES) - 1)
#define BATTLE_RULES (sCaps & HOST_CAP_BATTLE)

void PlazaExhibitionSetCaps(u32 caps)
{
    sCaps = caps;
}

static u32 ReadU32(const u8 *b)
{
    return b[0] | (b[1] << 8) | (b[2] << 16) | ((u32)b[3] << 24);
}

static void WriteU32(u8 *b, u32 value)
{
    b[0] = value;
    b[1] = value >> 8;
    b[2] = value >> 16;
    b[3] = value >> 24;
}

// FNV-1a over the pre-match state: the party through the battle options.
u32 PlazaExhibitionChecksum(void)
{
    const u8 *bytes = (const u8 *)EX.party;
    u32 hash = 0x811C9DC5;
    for (u32 i = 0; i < offsetof(struct PlazaExhibition, checksum) - offsetof(struct PlazaExhibition, party); i++)
        hash = (hash ^ bytes[i]) * 0x01000193;
    return hash;
}

// The party holds the six rentals of the checked-in build, as PlazaRecover sees them.
static bool32 RentalParty(void)
{
    if (!PLAZA.active || COUNT != PARTY_SIZE)
        return FALSE;
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        const struct Rental *r = &PLAZA.current.mons[i];
        if (r->set >= ARRAY_COUNT(gPlazaSets) || !PARTY[i].box.hasSpecies
         || PARTY[i].box.personality != RentalPersonality(r) || PARTY[i].level != MAX_LEVEL)
            return FALSE;
    }
    return TRUE;
}

// A match begins, changes and ends only checked in on the court, out of battle, with a safe box.
static bool32 Ready(void)
{
    return gSaveBlock1Ptr && gSaveBlock3Ptr && gPokemonStoragePtr && PLAZA.active && SafeBox()
        && InHall() && gSaveBlock1Ptr->pos.y < PLAZA_LOBBY_Y && !gMain.inBattle;
}

// The 168 build bytes of two teams, packed explicitly; the names may differ.
static bool32 SameBuild(const struct RentalTeam *a, const struct RentalTeam *b)
{
    struct PlazaWireTeam x, y;
    PlazaPackTeam(&x, a);
    PlazaPackTeam(&y, b);
    return memcmp(x.bytes, y.bytes, PLAZA_WIRE_TEAM_NAME) == 0;
}

static bool32 Picked(const struct PlazaLineup *lineup, u32 slot)
{
    for (u32 i = 0; i < PLAZA_PICKS; i++)
        if (lineup->picks[i] == slot)
            return TRUE;
    return FALSE;
}

static void BuildParty(u32 trainer, const struct PlazaLineup *lineup)
{
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        if (i < PLAZA_PICKS)
            PlazaCreate(&gParties[trainer][i], &lineup->team.mons[lineup->picks[i]]);
        else
            ZeroMonData(&gParties[trainer][i]);
    }
    gPartiesCount[trainer] = PLAZA_PICKS;
}

// Put the six pre-match rentals back and end the match. A damaged snapshot
// rebuilds the checked-in build instead; if even that is unusable the party is
// left for PlazaRecover, which returns the originals from the box.
static void Restore(void)
{
    if (EX.partyCount == PARTY_SIZE && EX.checksum == PlazaExhibitionChecksum())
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
        bool32 valid = TRUE;
        for (u32 i = 0; i < PARTY_SIZE; i++)
            if (!PlazaValid(&PLAZA.current.mons[i]))
                valid = FALSE;
        if (valid)
        {
            for (u32 i = 0; i < PARTY_SIZE; i++)
                PlazaCreate(&PARTY[i], &PLAZA.current.mons[i]);
            COUNT = PARTY_SIZE;
        }
    }
    ZeroEnemyPartyMons();
    memset(&EX, 0, sizeof(EX));
}

bool32 PlazaCourtReady(void)
{
    return EX.state != PLAZA_EXHIBITION_ACTIVE && Ready();
}

u32 PlazaExhibitionLineup(const u8 *p, u8 *reply, u16 *replyLen)
{
    struct PlazaLineup lineup;
    struct PlazaWireTeam wire;
    u32 side = p[PLAZA_LINEUP_SIDE];

    if (!PlazaCourtReady())
        return HOST_BAD_STATE;
    memcpy(wire.bytes, &p[PLAZA_LINEUP_TEAM], sizeof(wire.bytes));
    if (side >= PLAZA_SIDES || p[PLAZA_LINEUP_BAN] >= PARTY_SIZE
     || p[PLAZA_LINEUP_PAD] || p[PLAZA_LINEUP_PAD + 1] || p[PLAZA_LINEUP_PAD + 2]
     || !PlazaUnpackTeam(&lineup.team, &wire))
        return HOST_INVALID;
    lineup.ban = p[PLAZA_LINEUP_BAN];
    for (u32 i = 0; i < PLAZA_PICKS; i++)
    {
        lineup.picks[i] = p[PLAZA_LINEUP_PICKS + i];
        if (lineup.picks[i] >= PARTY_SIZE)
            return HOST_INVALID;
        for (u32 j = 0; j < i; j++)
            if (lineup.picks[i] == lineup.picks[j])
                return HOST_INVALID;
    }
    for (u32 i = 0; i < PARTY_SIZE; i++)
        if (!PlazaValid(&lineup.team.mons[i]))
            return HOST_INVALID;

    EX.sides[side] = lineup;
    EX.staged |= 1 << side;
    EX.state = PLAZA_EXHIBITION_STAGING;
    reply[0] = side;
    reply[1] = EX.staged;
    for (u32 i = 0; i < PLAZA_PICKS; i++)
        reply[2 + i] = lineup.team.mons[lineup.picks[i]].set;
    reply[5] = lineup.ban;
    *replyLen = 8;
    return HOST_OK;
}

u32 PlazaExhibitionStart(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p);
    u32 mode = p[4], local = p[5];

    // E07: byte 6 is the opponent's look; one outside the table gives 4.
    if (!matchId || mode == PLAZA_MODE_NONE || mode >= PLAZA_MODE_COUNT || local >= PLAZA_SIDES
     || p[6] >= gTrainerLookTable.count || p[7])
        return HOST_INVALID;
    if (EX.state == PLAZA_EXHIBITION_ACTIVE || EX.staged != BOTH_SIDES || !Ready() || !RentalParty())
        return HOST_BAD_STATE;
    if (Picked(&EX.sides[0], EX.sides[1].ban) || Picked(&EX.sides[1], EX.sides[0].ban))
        return HOST_INVALID;
    if (!SameBuild(&EX.sides[local].team, &PLAZA.current))
        return HOST_STALE;

    memcpy(EX.party, PARTY, sizeof(EX.party));
    EX.partyCount = COUNT;
    EX.bag = gSaveBlock1Ptr->bag;
    EX.money = gSaveBlock1Ptr->money;
    EX.battleStyle = gSaveBlock2Ptr->optionsBattleStyle;
    EX.battleSceneOff = gSaveBlock2Ptr->optionsBattleSceneOff;
    EX.reserved = 0;
    EX.checksum = PlazaExhibitionChecksum();
    EX.matchId = matchId;
    EX.mode = mode;
    EX.localSide = local;
    EX.look = p[6];
    EX.state = PLAZA_EXHIBITION_ACTIVE;
    memset(&EX.battle, 0, sizeof(EX.battle));
    // With bit 4 the engine runs the battle itself as soon as the player is free.
    // Co-op keeps E04 behavior until Sync 05 agrees how both allies are prompted.
    EX.battle.native = BATTLE_RULES && mode != PLAZA_MODE_COOP;
    if (EX.battle.native)
        EX.battle.phase = PLAZA_BATTLE_PENDING;
    BuildParty(B_TRAINER_PLAYER, &EX.sides[local]);
    ZeroEnemyPartyMons();
    BuildParty(B_TRAINER_OPPONENT_A, &EX.sides[local ^ 1]);

    WriteU32(reply, matchId);
    reply[4] = mode;
    reply[5] = local;
    reply[6] = COUNT;
    reply[7] = gPartiesCount[B_TRAINER_OPPONENT_A];
    reply[8] = EX.sides[local].team.mons[EX.sides[local].picks[0]].set;
    reply[9] = EX.sides[local ^ 1].team.mons[EX.sides[local ^ 1].picks[0]].set;
    *replyLen = 12;
    return HOST_OK;
}

u32 PlazaExhibitionFinish(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p);
    u32 outcome = p[4];

    if (outcome == PLAZA_OUTCOME_NONE || outcome >= PLAZA_OUTCOME_COUNT || p[5] || p[6] || p[7])
        return HOST_INVALID;
    if (EX.state == PLAZA_EXHIBITION_ACTIVE && EX.field.on)
    {
        // A field match is over once its outcome is recorded: the party is already back.
        if (gMain.inBattle || EX.battle.phase != PLAZA_BATTLE_DONE)
            return HOST_BAD_STATE;
        if (matchId != EX.matchId)
            return HOST_STALE;
        if (outcome != EX.battle.outcome)
            return HOST_INVALID;
        memset(&EX, 0, sizeof(EX));
        WriteU32(reply, matchId);
        reply[4] = outcome;
        reply[5] = COUNT;
        reply[6] = BOX.count;
        *replyLen = 8;
        return HOST_OK;
    }
    if (EX.state != PLAZA_EXHIBITION_ACTIVE || !Ready())
        return HOST_BAD_STATE;
    // Bit 4: only a recorded outcome can be finished; an unplayed match ends through ABORT.
    if (EX.battle.native && EX.battle.phase != PLAZA_BATTLE_DONE)
        return HOST_BAD_STATE;
    if (matchId != EX.matchId)
        return HOST_STALE;
    if (EX.battle.native && outcome != EX.battle.outcome)
        return HOST_INVALID;
    Restore();
    WriteU32(reply, matchId);
    reply[4] = outcome;
    reply[5] = COUNT;
    reply[6] = BOX.count;
    *replyLen = 8;
    return HOST_OK;
}

// Safe to repeat: with no match active it only clears the staged lineups.
u32 PlazaExhibitionAbort(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p);
    u32 reason = p[4], aborted = 0;

    if (reason == PLAZA_ABORT_NONE || reason >= PLAZA_ABORT_COUNT || p[5] || p[6] || p[7])
        return HOST_INVALID;
    if (gMain.inBattle || EX.battle.phase == PLAZA_BATTLE_RUNNING || !gSaveBlock1Ptr || !gSaveBlock3Ptr || !gPokemonStoragePtr)
        return HOST_BAD_STATE;
    if (EX.state == PLAZA_EXHIBITION_ACTIVE && matchId && matchId != EX.matchId)
        return HOST_STALE;
    if (EX.state == PLAZA_EXHIBITION_ACTIVE)
    {
        aborted = EX.matchId;
        if (!EX.field.on) // a field match never holds the party outside its battle
            Restore();
    }
    memset(&EX, 0, sizeof(EX));
    WriteU32(reply, aborted);
    reply[4] = aborted != 0;
    reply[5] = COUNT;
    reply[6] = BOX.count;
    reply[7] = reason;
    *replyLen = 8;
    return HOST_OK;
}

bool32 PlazaExhibitionActive(void)
{
    return EX.state == PLAZA_EXHIBITION_ACTIVE;
}

bool32 PlazaExhibitionHold(bool32 onCourt)
{
    if (EX.field.on)
        return FALSE; // not a court match: nothing to hold or put back
    if (EX.state != PLAZA_EXHIBITION_ACTIVE)
    {
        // Staged lineups do not survive leaving the court.
        if (EX.state != PLAZA_EXHIBITION_NONE && !onCourt)
            memset(&EX, 0, sizeof(EX));
        return FALSE;
    }
    if (gMain.inBattle || onCourt || EX.battle.phase == PLAZA_BATTLE_RUNNING)
        return TRUE;
    Restore();
    return FALSE;
}

const struct Pokemon *PlazaExhibitionSavedParty(u8 *count)
{
    if (EX.state != PLAZA_EXHIBITION_ACTIVE || EX.field.on || EX.checksum != PlazaExhibitionChecksum())
        return NULL;
    *count = EX.partyCount;
    return EX.party;
}
