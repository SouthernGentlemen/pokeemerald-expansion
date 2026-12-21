#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "event_data.h"
#include "host_interface.h"
#include "load_save.h"
#include "main.h"
#include "plaza.h"
#include "plaza_exhibition.h"
#include "pokedex.h"
#include "pokemon_storage_system.h"
#include "task.h"
#include "test/battle.h"
#include "test/test.h"
#include "test_runner.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/moves.h"

// E05 field matches: FIELD_LEAD, FIELD_START, then the native duel or co-op
// battle through the same start path as the field (PlazaExhibitionPrepareBattle,
// then CB2_InitBattle). The party is egg, fainted Zigzagoon, Mudkip (the lead),
// Wurmple. `f05` lines are the native trace; `f05 RAW` lines are hex examples.
#define PARTY (gParties[B_TRAINER_PLAYER])
#define COUNT (gPartiesCount[B_TRAINER_PLAYER])
#define MONEY 1234
#define SEQ0 100

static u32 Fnv1a(const void *data, u32 size)
{
    const u8 *bytes = data;
    u32 hash = 0x811C9DC5;
    for (u32 i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 0x01000193;
    return hash;
}

static void PutU32(u8 *b, u32 value)
{
    b[0] = value;
    b[1] = value >> 8;
    b[2] = value >> 16;
    b[3] = value >> 24;
}

static void PutU16(u8 *b, u16 value)
{
    b[0] = value;
    b[1] = value >> 8;
}

static u32 GetU16(const volatile u8 *b)
{
    return b[0] | (b[1] << 8);
}

static void Send(u32 seq, u16 id, const u8 *payload, u16 len)
{
    memset(gHostMailbox.command.payload, 0xAA, sizeof(gHostMailbox.command.payload));
    memcpy(gHostMailbox.command.payload, payload, len);
    gHostMailbox.command.id = id;
    gHostMailbox.command.len = len;
    gHostMailbox.command.seq = seq;
    HostInterface_Update();
}

static const u8 sNone[4] = {0}; // a NULL payload would be a trap: GCC isolates memcpy(NULL)
static EWRAM_DATA char sHex[2][2 * sizeof(struct HostSession) + 1] = {0}; // off the small test stack

static void Hex(char *out, const volatile u8 *b, u32 n)
{
    static const char digits[] = "0123456789abcdef";
    for (u32 i = 0; i < n; i++)
    {
        out[2 * i] = digits[b[i] >> 4];
        out[2 * i + 1] = digits[b[i] & 15];
    }
    out[2 * n] = '\0';
}

// One command and its reply as raw hex, for the handoff's wire examples.
static void Raw(const char *tag, u32 seq, u16 id, const u8 *payload, u16 len)
{
    Send(seq, id, payload, len);
    Hex(sHex[0], payload, len < 64 ? len : 64);
    Hex(sHex[1], gHostMailbox.reply.payload, gHostMailbox.reply.len < 64 ? gHostMailbox.reply.len : 64);
    Test_MgbaPrintf("f05 RAW %s seq=%d id=%d len=%d payload=%s status=%d rlen=%d reply=%s", tag, seq, id, len, sHex[0],
                    gHostMailbox.reply.status, gHostMailbox.reply.len, sHex[1]);
}

static void RawSession(const char *tag)
{
    HostInterface_Update();
    Hex(sHex[0], (const volatile u8 *)&gHostMailbox.session, sizeof(struct HostSession));
    Test_MgbaPrintf("f05 RAW session %s %s", tag, sHex[0]);
}

// IVs 31 each, no EVs, ability slot 0, friendship 70.
static void MakeLead(u8 *b, u16 species, u8 level, u16 m0, u16 m1, u16 m2, u16 m3, u32 personality, u8 nature)
{
    memset(b, 0, PLAZA_LEAD_SIZE);
    PutU32(b, personality);
    PutU32(b + 4, 0x3FFFFFFF);
    PutU16(b + 8, species);
    PutU16(b + 10, m0);
    PutU16(b + 12, m1);
    PutU16(b + 14, m2);
    PutU16(b + 16, m3);
    b[18] = level;
    b[20] = 70;
    b[27] = nature;
}

static void StartPayload(u8 *p, u32 matchId, u32 mode, u32 local, const u8 *lead)
{
    static const u8 name[] = _("NOVA");
    memset(p, 0, PLAZA_FIELD_START_SIZE);
    PutU32(p, matchId);
    p[4] = mode;
    p[5] = local;
    p[6] = 1; // the remote trainer's look
    memcpy(p + 8, lead, PLAZA_LEAD_SIZE);
    memset(p + 8 + PLAZA_LEAD_SIZE, EOS, PLAZA_FIELD_NAME);
    memcpy(p + 8 + PLAZA_LEAD_SIZE, name, 4);
}

static u32 FieldStart(u32 seq, u32 matchId, u32 mode, u32 local, const u8 *lead)
{
    u8 p[PLAZA_FIELD_START_SIZE];
    StartPayload(p, matchId, mode, local, lead);
    Send(seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE);
    return gHostMailbox.reply.status;
}

static u32 Match(u32 seq, u16 id, u32 matchId, u32 b)
{
    u8 p[PLAZA_MATCH_SIZE] = {0};
    PutU32(p, matchId);
    p[4] = b;
    Send(seq, id, p, PLAZA_MATCH_SIZE);
    return gHostMailbox.reply.status;
}

static void SetMoves(struct Pokemon *mon, u16 m0, u16 m1, u16 m2, u16 m3)
{
    SetMonMoveSlot(mon, m0, 0);
    SetMonMoveSlot(mon, m1, 1);
    SetMonMoveSlot(mon, m2, 2);
    SetMonMoveSlot(mon, m3, 3);
}

// A trainer free in the field: no check-in, no match, a save loaded.
static void FieldSetUp(u32 caps)
{
    u32 value;
    u16 item = ITEM_ORAN_BERRY;

    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    CreateMon(&PARTY[0], SPECIES_TORCHIC, 5, 1, OTID_STRUCT_PLAYER_ID);
    value = TRUE;
    SetMonData(&PARTY[0], MON_DATA_IS_EGG, &value);
    CreateMon(&PARTY[1], SPECIES_ZIGZAGOON, 10, 2, OTID_STRUCT_PLAYER_ID);
    value = 0;
    SetMonData(&PARTY[1], MON_DATA_HP, &value);
    CreateMon(&PARTY[2], SPECIES_MUDKIP, 20, 3, OTID_STRUCT_PLAYER_ID);
    SetMoves(&PARTY[2], MOVE_WATER_GUN, MOVE_TACKLE, MOVE_MUD_SLAP, MOVE_GROWL);
    SetMonData(&PARTY[2], MON_DATA_HELD_ITEM, &item);
    CreateMon(&PARTY[3], SPECIES_WURMPLE, 5, 4, OTID_STRUCT_PLAYER_ID);
    for (u32 i = 0; i < 4; i++)
    {
        CalculateMonStats(&PARTY[i]); // CreateMon leaves HP at 0
        if (i != 1)
            HealPokemon(&PARTY[i]);
    }
    value = 0;
    SetMonData(&PARTY[1], MON_DATA_HP, &value); // fainted
    CalculatePlayerPartyCount();
    gSaveBlock1Ptr->money = MONEY;
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
    gSaveBlock2Ptr->optionsBattleSceneOff = TRUE;
    gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_FAST;
    gMain.inBattle = FALSE;
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = caps;
}

static void FieldTearDown(void)
{
    gMain.inBattle = FALSE;
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
}

static void ExpectSessionCleared(void)
{
    const volatile struct HostSession *se = &gHostMailbox.session;
    HostInterface_Update();
    EXPECT_EQ(se->exhibition | se->mode | se->localSide | se->stagedMask | se->opponentCount, 0);
    EXPECT_EQ(se->matchId | se->prompts[0].requestId | se->prompts[1].requestId | se->lastRequestId, 0);
    EXPECT_EQ(se->outcome | se->field | se->seatsAlive, 0);
}

TEST("Plaza field lead exports the first healthy non-egg as a 28-byte record")
{
    const volatile u8 *r = gHostMailbox.reply.payload;

    FieldSetUp(HOST_CAPS & ~HOST_CAP_BATTLE);
    Send(SEQ0, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE); // caps 203
    gHostMailbox.host.caps = HOST_CAPS;
    Send(SEQ0 + 1, HOST_CMD_FIELD_LEAD, sNone, 1);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_LENGTH);
    Raw("lead", SEQ0 + 2, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.len, PLAZA_FIELD_LEAD_REPLY);
    EXPECT_EQ(r[0] | (r[1] << 8) | (r[2] << 16) | ((u32)r[3] << 24), GetMonData(&PARTY[2], MON_DATA_PERSONALITY));
    EXPECT_EQ(GetU16(r + 8), SPECIES_MUDKIP);
    EXPECT_EQ(GetU16(r + 10), MOVE_WATER_GUN);
    EXPECT_EQ(GetU16(r + 16), MOVE_GROWL);
    EXPECT_EQ(r[18], 20);
    EXPECT_EQ(r[27], GetMonData(&PARTY[2], MON_DATA_HIDDEN_NATURE));
    EXPECT_EQ(r[28], 2); // the egg and the fainted Zigzagoon are skipped
    EXPECT_EQ(r[29], 4);
    EXPECT_EQ(r[30] | r[31], 0);
    for (u32 i = 0; i < NUM_STATS; i++)
    {
        u32 ivs = r[4] | (r[5] << 8) | (r[6] << 16) | ((u32)r[7] << 24);
        EXPECT_EQ((ivs >> (5 * i)) & 31, GetMonData(&PARTY[2], MON_DATA_HP_IV + i));
        EXPECT_EQ(r[21 + i], GetMonData(&PARTY[2], MON_DATA_HP_EV + i));
    }

    gMain.inBattle = TRUE;
    Send(SEQ0 + 3, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    gMain.inBattle = FALSE;
    gSaveBlock3Ptr->plaza.active = TRUE; // checked in: the party is rentals
    Send(SEQ0 + 4, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    gSaveBlock3Ptr->plaza.active = FALSE;
    {
        u32 zero = 0;
        SetMonData(&PARTY[2], MON_DATA_HP, &zero);
        SetMonData(&PARTY[3], MON_DATA_HP, &zero);
    }
    Send(SEQ0 + 5, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE); // no healthy non-egg
    EXPECT_EQ(gHostMailbox.reply.len, 0);
    FieldTearDown();
}

TEST("Plaza field start checks the payload, then the state, and ABORT while pending changes nothing")
{
    u8 lead[PLAZA_LEAD_SIZE], bad[PLAZA_LEAD_SIZE], p[PLAZA_FIELD_START_SIZE];
    u32 seq = SEQ0, partyHash;
    const volatile struct HostSession *se = &gHostMailbox.session;

    FieldSetUp(HOST_CAPS);
    partyHash = Fnv1a(PARTY, sizeof(PARTY));
    MakeLead(lead, SPECIES_POOCHYENA, 18, MOVE_BITE, MOVE_TACKLE, MOVE_HOWL, MOVE_NONE, 0x1234, NATURE_JOLLY);

    StartPayload(p, 5, PLAZA_MODE_DUEL, 0, lead);
    Send(++seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE - 1);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_LENGTH);
    EXPECT_EQ(FieldStart(++seq, 0, PLAZA_MODE_DUEL, 0, lead), HOST_INVALID); // match 0
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_PLAZA, 0, lead), HOST_INVALID); // only duel or co-op
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_NONE, 0, lead), HOST_INVALID);
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 2, lead), HOST_INVALID); // seat 2
    p[7] = 1;
    Send(++seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID); // pad

#define BAD_LEAD(edit) do { memcpy(bad, lead, sizeof(bad)); edit; EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 0, bad), HOST_INVALID); } while (0)
    BAD_LEAD(PutU16(bad + 8, SPECIES_NONE));
    BAD_LEAD(PutU16(bad + 8, SPECIES_EGG));
    BAD_LEAD(PutU16(bad + 8, NUM_SPECIES));
    BAD_LEAD(PutU16(bad + 8, SPECIES_GYARADOS_MEGA));
    BAD_LEAD(bad[7] = 0x40); // IV bit 30
    BAD_LEAD(bad[18] = 0);
    BAD_LEAD(bad[18] = MAX_LEVEL + 1);
    BAD_LEAD(bad[19] = NUM_ABILITY_SLOTS);
    BAD_LEAD(bad[27] = NUM_NATURES);
    BAD_LEAD(bad[21] = MAX_PER_STAT_EVS + 1);
    BAD_LEAD(bad[21] = bad[22] = bad[23] = 252); // 756 in all
    BAD_LEAD(PutU16(bad + 10, MOVE_NONE)); // no first move
    BAD_LEAD(PutU16(bad + 14, MOVE_NONE); PutU16(bad + 16, MOVE_BITE)); // a gap
    BAD_LEAD(PutU16(bad + 12, MOVE_BITE)); // twice
    BAD_LEAD(PutU16(bad + 16, MOVES_COUNT)); // a Z-move ID
    BAD_LEAD(PutU16(bad + 16, MOVE_STRUGGLE));
#undef BAD_LEAD
    // The name is drawn in the battle intro: printable naming-screen bytes only.
#define BAD_NAME(edit) do { StartPayload(p, 5, PLAZA_MODE_DUEL, 0, lead); edit; Send(++seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE); EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID); } while (0)
    BAD_NAME(p[36] = EOS); // empty
    BAD_NAME(p[37] = CHAR_NEWLINE);
    BAD_NAME(p[37] = EXT_CTRL_CODE_BEGIN);
    BAD_NAME(p[37] = PLACEHOLDER_BEGIN);
    BAD_NAME(p[37] = CHAR_PROMPT_CLEAR);
    BAD_NAME(memset(p + 36, CHAR_A, PLAZA_FIELD_NAME)); // no EOS
    BAD_NAME(p[42] = 0); // padding must stay EOS
#undef BAD_NAME
    StartPayload(p, 5, PLAZA_MODE_DUEL, 0, lead);
    memset(p + 36, CHAR_A, PLAYER_NAME_LENGTH);
    Send(++seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK); // seven letters and EOS
    EXPECT_EQ(Match(++seq, HOST_CMD_ABORT, 5, PLAZA_ABORT_CANCEL), HOST_OK);
    EXPECT(!PlazaExhibitionActive());

    // State: in battle, checked in, or with no healthy lead.
    gMain.inBattle = TRUE;
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 0, lead), HOST_BAD_STATE);
    gMain.inBattle = FALSE;
    gSaveBlock3Ptr->plaza.active = TRUE;
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 0, lead), HOST_BAD_STATE);
    gSaveBlock3Ptr->plaza.active = FALSE;
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_BATTLE;
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 0, lead), HOST_BAD_STATE);
    gHostMailbox.host.caps = HOST_CAPS;
    EXPECT(!PlazaExhibitionActive());
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), partyHash);

    // Accepted: pending until the player is free; the party is untouched.
    StartPayload(p, 5, PLAZA_MODE_DUEL, 0, lead);
    Raw("start_duel", ++seq, HOST_CMD_FIELD_START, p, PLAZA_FIELD_START_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.len, PLAZA_FIELD_START_REPLY);
    EXPECT_EQ(gHostMailbox.reply.payload[6], 2);
    EXPECT_EQ(GetU16(gHostMailbox.reply.payload + 8), SPECIES_MUDKIP);
    EXPECT_EQ(GetU16(gHostMailbox.reply.payload + 10), SPECIES_POOCHYENA);
    EXPECT_EQ(GetU16(gHostMailbox.reply.payload + 12) | GetU16(gHostMailbox.reply.payload + 14), 0);
    EXPECT(PlazaExhibitionBattlePending());
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), partyHash);
    RawSession("pending_duel");
    EXPECT_EQ(se->exhibition, PLAZA_EXHIBITION_ACTIVE);
    EXPECT_EQ(se->mode, PLAZA_MODE_DUEL);
    EXPECT_EQ(se->matchId, 5);
    EXPECT_EQ(se->opponentCount, 1);
    EXPECT_EQ(se->partyCount, 4);
    EXPECT_EQ(se->field, 1);
    EXPECT_EQ(se->seatsAlive, 0);
    EXPECT_EQ(se->stagedMask | se->prompts[0].requestId | se->outcome, 0);

    // Nothing else starts, reads or finishes while it is pending.
    EXPECT_EQ(FieldStart(++seq, 6, PLAZA_MODE_DUEL, 0, lead), HOST_BAD_STATE);
    Send(++seq, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    EXPECT_EQ(Match(++seq, HOST_CMD_START, 5, PLAZA_MODE_DUEL), HOST_BAD_STATE);
    EXPECT_EQ(Match(++seq, HOST_CMD_FINISH, 5, PLAZA_OUTCOME_SIDE0), HOST_BAD_STATE); // unplayed
    {
        u8 legal[PLAZA_LEGAL_SIZE] = {0};
        PutU32(legal, 5);
        PutU32(legal + 4, 1);
        Send(++seq, HOST_CMD_LEGAL, legal, PLAZA_LEGAL_SIZE);
        EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE); // not running
    }
    EXPECT_EQ(Match(++seq, HOST_CMD_ABORT, 6, PLAZA_ABORT_DISCONNECT), HOST_STALE);
    Raw("abort_pending", ++seq, HOST_CMD_ABORT, (const u8[]){5, 0, 0, 0, PLAZA_ABORT_DISCONNECT, 0, 0, 0}, PLAZA_MATCH_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.payload[4], 1);
    EXPECT_EQ(gHostMailbox.reply.payload[5], 4);
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), partyHash);
    EXPECT_EQ(gSaveBlock1Ptr->money, MONEY);
    ExpectSessionCleared();
    FieldTearDown();
}

TEST("Plaza field CPU pairs: learnable moves, never two Ghosts, picked by matchId")
{
    u8 lead[PLAZA_LEAD_SIZE];

    for (u32 pair = 0; pair < PLAZA_CPU_PAIRS; pair++)
    {
        u16 species[2];
        const u16 *moves[2];
        u32 ghosts = 0;

        PlazaFieldCpuPair(pair, species, moves);
        for (u32 side = 0; side < 2; side++)
        {
            EXPECT(IsSpeciesEnabled(species[side]));
            if (GetSpeciesType(species[side], 0) == TYPE_GHOST || GetSpeciesType(species[side], 1) == TYPE_GHOST)
                ghosts++;
            for (u32 i = 0; i < MAX_MON_MOVES; i++)
            {
                const struct LevelUpMove *levelUp = GetSpeciesLevelUpLearnset(species[side]);
                const u16 *egg = GetSpeciesEggMoves(species[side]);
                bool32 learnable = FALSE;
                u16 move = moves[side][i];

                EXPECT(move != MOVE_NONE && move < MOVES_COUNT);
                for (u32 j = 0; j < i; j++)
                    EXPECT_NE(moves[side][j], move);
                for (u32 j = 0; levelUp[j].move != LEVEL_UP_MOVE_END; j++)
                    if (levelUp[j].move == move)
                        learnable = TRUE;
                for (u32 j = 0; egg != NULL && egg[j] != MOVE_UNAVAILABLE; j++)
                    if (egg[j] == move)
                        learnable = TRUE;
                if (!learnable)
                    Test_MgbaPrintf("f05 NOTE pair=%d species=%d move=%d not learnable", pair, species[side], move);
                EXPECT(learnable);
            }
        }
        EXPECT_LT(ghosts, 2);
        Test_MgbaPrintf("f05 PAIR %d species=%d,%d", pair, species[0], species[1]);
    }
    // FIELD_START reports the pair as matchId mod 6.
    MakeLead(lead, SPECIES_TREECKO, 20, MOVE_POUND, MOVE_ABSORB, MOVE_LEER, MOVE_NONE, 7, NATURE_TIMID);
    for (u32 matchId = 1; matchId <= PLAZA_CPU_PAIRS + 1; matchId++)
    {
        u16 species[2];
        const u16 *moves[2];
        FieldSetUp(HOST_CAPS);
        EXPECT_EQ(FieldStart(SEQ0 + matchId, matchId, PLAZA_MODE_COOP, 0, lead), HOST_OK);
        PlazaFieldCpuPair(matchId % PLAZA_CPU_PAIRS, species, moves);
        EXPECT_EQ(gHostMailbox.reply.payload[7], matchId % PLAZA_CPU_PAIRS);
        EXPECT_EQ(GetU16(gHostMailbox.reply.payload + 12), species[0]);
        EXPECT_EQ(GetU16(gHostMailbox.reply.payload + 14), species[1]);
        if (matchId == 6)
        {
            RawSession("pending_coop");
            EXPECT_EQ(gHostMailbox.session.opponentCount, 2);
        }
        FieldTearDown();
    }
}

// Battles. A scripted host answers both seats through the mailbox once per frame.
enum { VARIANT_PLAY, VARIANT_FORFEIT, VARIANT_FAINT, VARIANT_PACED }; // E06: PLAY with 8x requested

struct FieldScenario
{
    struct BattleTest battle; // the engine's test hooks read a battle test here
    u32 matchId;
    u8 mode, local, variant;
    u16 remote, remoteMoves[MAX_MON_MOVES];
    u8 remoteLevel;
};

static EWRAM_DATA struct
{
    const struct FieldScenario *s;
    u32 seq, progress, lastProgress, partyHash, bagHash;
    u32 handled[PLAZA_SIDES];
    u32 faintedAt, faintedSeat, promptsAfterFaint;
    u32 limitedPasses, lastUpdates;
    bool8 checked, rawPrompt, fainted;
    u8 legal[HOST_REPLY_PAYLOAD];
} sBot = {0};

void CB2_TestRunner(void);

static void TraceSession(const char *tag)
{
    const volatile struct HostSession *se = &gHostMailbox.session;
    Test_MgbaPrintf("f05 SESSION %s seq=%d prompts=[%d/%d/%d/%d/%d,%d/%d/%d/%d/%d] lastAccepted=[%d,%d] outcome=%d remaining=[%d,%d] endReason=%d turns=%d lastRequestId=%d seatsAlive=%d inBattle=%d",
                    tag, sBot.seq, se->prompts[0].requestId, se->prompts[0].kind, se->prompts[0].count, se->prompts[0].flags,
                    se->prompts[0].active, se->prompts[1].requestId, se->prompts[1].kind, se->prompts[1].count,
                    se->prompts[1].flags, se->prompts[1].active, se->lastAccepted[0], se->lastAccepted[1], se->outcome,
                    se->remaining[0], se->remaining[1], se->endReason, se->turns, se->lastRequestId, se->seatsAlive, se->inBattle);
}

static u32 BotLegal(u32 seat, u32 matchId, u32 requestId)
{
    u8 p[PLAZA_LEGAL_SIZE] = {0};
    char entries[4 * PLAZA_LEGAL_MAX + 1];
    u32 k = 0;

    PutU32(p, matchId);
    PutU32(p + 4, requestId);
    p[8] = seat;
    Send(++sBot.seq, HOST_CMD_LEGAL, p, PLAZA_LEGAL_SIZE);
    memcpy(sBot.legal, (const void *)gHostMailbox.reply.payload, sizeof(sBot.legal));
    for (u32 i = 0; i < sBot.legal[10] && i < PLAZA_LEGAL_MAX && gHostMailbox.reply.status == HOST_OK; i++)
    {
        if (k)
            entries[k++] = ',';
        entries[k++] = '0' + sBot.legal[16 + 4 * i];
        entries[k++] = ':';
        entries[k++] = '0' + sBot.legal[17 + 4 * i];
    }
    entries[k] = '\0';
    Test_MgbaPrintf("f05 LEGAL seq=%d req=%d seat=%d status=%d len=%d kind=%d count=%d flags=%d turn=%d active=%d entries=%s",
                    sBot.seq, requestId, seat, gHostMailbox.reply.status, gHostMailbox.reply.len, sBot.legal[9],
                    sBot.legal[10], sBot.legal[11], sBot.legal[12] | (sBot.legal[13] << 8), sBot.legal[14], entries);
    return gHostMailbox.reply.status;
}

static u32 BotAction(u32 seat, u32 requestId, u32 type, u32 arg, u32 target)
{
    u8 p[PLAZA_ACTION_SIZE] = {0};

    PutU32(p, sBot.s->matchId);
    PutU32(p + 4, requestId);
    p[8] = seat;
    p[9] = type;
    p[10] = arg;
    p[11] = target;
    Send(++sBot.seq, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE);
    Test_MgbaPrintf("f05 ACTION seq=%d req=%d seat=%d type=%d arg=%d target=%d status=%d len=%d", sBot.seq, requestId, seat,
                    type, arg, target, gHostMailbox.reply.status, gHostMailbox.reply.len);
    if (gHostMailbox.reply.status != HOST_OK)
        EXPECT_EQ(gHostMailbox.reply.len, 0);
    return gHostMailbox.reply.status;
}

// Field prompts list moves or Struggle only, flags 0, target 0, active = battle slot.
static void ExpectFieldLegal(u32 seat)
{
    const struct FieldScenario *s = sBot.s;
    EXPECT_EQ(sBot.legal[11], 0);
    EXPECT_EQ(sBot.legal[14], s->mode == PLAZA_MODE_COOP ? seat : 0);
    EXPECT_GT(sBot.legal[10], 0);
    for (u32 i = 0; i < sBot.legal[10]; i++)
    {
        u32 type = sBot.legal[16 + 4 * i];
        EXPECT(type == PLAZA_CHOICE_MOVE || type == PLAZA_CHOICE_STRUGGLE);
        EXPECT_EQ(sBot.legal[18 + 4 * i] | sBot.legal[19 + 4 * i], 0);
    }
}

// The listed move with the most base power, else the first entry.
static void BotDefault(u32 seat, u32 requestId)
{
    u32 battler = gPlazaExhibition.battle.prompts[seat].battler, best = 0, bestPower = 0;

    for (u32 i = 0; i < sBot.legal[10]; i++)
    {
        u32 type = sBot.legal[16 + 4 * i], arg = sBot.legal[17 + 4 * i];
        if (type == PLAZA_CHOICE_MOVE && GetMovePower(gBattleMons[battler].moves[arg]) > bestPower)
        {
            best = i;
            bestPower = GetMovePower(gBattleMons[battler].moves[arg]);
        }
    }
    EXPECT_EQ(BotAction(seat, requestId, sBot.legal[16 + 4 * best], sBot.legal[17 + 4 * best], 0), HOST_OK);
}

// Stale and invalid commands on the first prompt: nothing is accepted, it stays open.
static void FirstPromptChecks(u32 seat, u32 id)
{
    const struct FieldScenario *s = sBot.s;
    u8 p[PLAZA_LEGAL_SIZE] = {0};

    PutU32(p, s->matchId);
    PutU32(p + 4, id);
    p[8] = 2;
    Send(++sBot.seq, HOST_CMD_LEGAL, p, PLAZA_LEGAL_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID); // the CPU has no seat
    EXPECT_EQ(BotLegal(seat, s->matchId + 1, id), HOST_STALE);
    EXPECT_EQ(BotLegal(seat, s->matchId, id + 1), HOST_STALE);
    EXPECT_EQ(BotAction(seat, id, PLAZA_CHOICE_MOVE, 0, 1), HOST_INVALID); // native default target only
    EXPECT_EQ(BotAction(seat, id, PLAZA_CHOICE_SWITCH, 1, 0), HOST_INVALID); // no bench
    EXPECT_EQ(BotAction(seat, id, PLAZA_CHOICE_MEGA, 0, 0), HOST_INVALID);
    EXPECT_EQ(BotAction(seat, id, PLAZA_CHOICE_Z, 0, 0), HOST_INVALID);
    EXPECT_EQ(BotAction(seat, id + 1, PLAZA_CHOICE_MOVE, 0, 0), HOST_STALE);
    EXPECT_EQ(gHostMailbox.session.prompts[seat].requestId, id);
    EXPECT_EQ(gHostMailbox.session.lastAccepted[seat], 0);
}

static void HostBot(void)
{
    const struct FieldScenario *s = sBot.s;
    const volatile struct HostSession *se = &gHostMailbox.session;

    // E06: a shared battle holds 1x from START until the outcome, one update a pass.
    if (s->variant == VARIANT_PACED && gPlazaExhibition.battle.outcome == PLAZA_OUTCOME_NONE && gHostMailbox.pacing.seq != 0)
    {
        EXPECT_EQ(gHostMailbox.pacing.ack, 1);
        EXPECT_EQ(gHostMailbox.pacing.requested, 8);
        EXPECT_EQ(gHostMailbox.pacing.applied, 1);
        EXPECT_EQ(gHostMailbox.pacing.reason, HOST_PACE_SHARED_BATTLE);
        if (sBot.limitedPasses++ != 0)
            EXPECT_EQ(gHostCounters.updates - sBot.lastUpdates, 1);
        sBot.lastUpdates = gHostCounters.updates;
    }
    HostInterface_Update();
    if (s->variant == VARIANT_FAINT && !sBot.fainted && (se->seatsAlive == 1 || se->seatsAlive == 2))
    {
        sBot.faintedSeat = se->seatsAlive == 1 ? 1 : 0;
        sBot.fainted = TRUE;
        sBot.faintedAt = gPlazaExhibition.battle.lastRequestId; // the session shows it only after the outcome
        TraceSession("ally_fainted");
        EXPECT_EQ(se->prompts[sBot.faintedSeat].requestId, 0);
        EXPECT_NE(sBot.handled[sBot.faintedSeat], 0);
        EXPECT_EQ(BotAction(sBot.faintedSeat, sBot.handled[sBot.faintedSeat], PLAZA_CHOICE_MOVE, 0, 0), HOST_STALE);
    }
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        u32 id = se->prompts[seat].requestId;

        if (id == 0 || id == sBot.handled[seat])
            continue;
        sBot.handled[seat] = id;
        sBot.progress++;
        TraceSession("prompt");
        if (!sBot.rawPrompt)
        {
            sBot.rawPrompt = TRUE;
            RawSession(s->mode == PLAZA_MODE_COOP ? "prompt_coop" : "prompt_duel");
        }
        if (sBot.fainted)
        {
            EXPECT_NE(seat, sBot.faintedSeat); // a fainted ally is never asked again
            sBot.promptsAfterFaint++;
        }
        if (!sBot.checked)
        {
            sBot.checked = TRUE;
            FirstPromptChecks(seat, id);
        }
        if (s->variant == VARIANT_FORFEIT && seat == 1)
        {
            EXPECT_EQ(BotAction(1, id, PLAZA_CHOICE_FORFEIT, 0, 0), HOST_OK);
            EXPECT_EQ(BotAction(1, id, PLAZA_CHOICE_FORFEIT, 0, 0), HOST_STALE); // a duplicate
            continue;
        }
        EXPECT_EQ(BotLegal(seat, s->matchId, id), HOST_OK);
        ExpectFieldLegal(seat);
        BotDefault(seat, id);
        if (id <= 2)
            EXPECT_EQ(BotAction(seat, id, sBot.legal[16], sBot.legal[17], 0), HOST_STALE); // a duplicate
        if (gBattleResults.battleTurnCounter > 60)
            Test_ExitWithResult(TEST_RESULT_FAIL, SourceLine(0), ":Lf05 no outcome after 60 turns");
    }
}

// Unrecorded battles burn one Random() per VBlank (VBlankCB_Battle), so the RNG at
// each decision depends on how many VBlanks the harness fits into the long intro
// frames, and that shifts with whatever earlier tests left behind (a palette fade,
// enabled timer and serial interrupts, cycle counts). Shipped code is unchanged:
// while a field battle runs, the VBlank entry puts the RNG back as it found it, so
// decisions depend only on the seed and the engine's own calls (native AI included).
#define INTR_INDEX_VBLANK 4 // gIntrTableTemplate order
static EWRAM_DATA IntrFunc sVBlankIntr = NULL;

static void FieldVBlankIntr(void)
{
    rng_value_t rng = gRngValue;

    sVBlankIntr();
    gRngValue = rng;
}

static void PinBattleRng(bool32 pin)
{
    if (pin && gIntrTable[INTR_INDEX_VBLANK] != FieldVBlankIntr)
    {
        sVBlankIntr = gIntrTable[INTR_INDEX_VBLANK];
        gIntrTable[INTR_INDEX_VBLANK] = FieldVBlankIntr;
    }
    else if (!pin && gIntrTable[INTR_INDEX_VBLANK] == FieldVBlankIntr)
    {
        gIntrTable[INTR_INDEX_VBLANK] = sVBlankIntr;
    }
}

static void CB2_FieldBattleTestEnd(void)
{
    const struct FieldScenario *s = sBot.s;
    const volatile struct HostSession *se = &gHostMailbox.session;
    u32 outcome, wrong, players = s->mode == PLAZA_MODE_COOP ? 2 : 1;
    u16 cpu[2];
    const u16 *moves[2];

    gTestRunnerFrameHook = NULL;
    PinBattleRng(FALSE);
    HostInterface_Update();
    Test_MgbaPrintf("f05 END match=%d mode=%d local=%d variant=%d", s->matchId, s->mode, s->local, s->variant);
    TraceSession("end");
    RawSession("outcome");
    outcome = se->outcome;
    EXPECT_EQ(se->inBattle, 0);
    EXPECT_EQ(se->field, 1);
    EXPECT_EQ(se->prompts[0].requestId | se->prompts[1].requestId, 0);
    EXPECT_EQ(se->lastRequestId, gPlazaExhibition.battle.lastRequestId);
    if (s->variant == VARIANT_PACED)
    {
        // Released at the outcome: the battle's end ran at the requested 8x.
        Test_MgbaPrintf("e06 FIELD paced match=%d limitedPasses=%d outcome=%d turns=%d last=%d applied=%d reason=%d",
                        s->matchId, sBot.limitedPasses, se->outcome, se->turns, se->lastRequestId,
                        gHostMailbox.pacing.applied, gHostMailbox.pacing.reason);
        EXPECT_GT(sBot.limitedPasses, 100);
        EXPECT_EQ(gHostMailbox.pacing.applied, 8);
        EXPECT_EQ(gHostMailbox.pacing.reason, HOST_PACE_OK);
    }

    // The real party, bag, money and options are back before the field returns.
    EXPECT_EQ(COUNT, 4);
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), sBot.partyHash);
    EXPECT_EQ(Fnv1a(&gSaveBlock1Ptr->bag, sizeof(gSaveBlock1Ptr->bag)), sBot.bagHash);
    EXPECT_EQ(gSaveBlock1Ptr->money, MONEY);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleStyle, OPTIONS_BATTLE_STYLE_SHIFT);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleSceneOff, TRUE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT(!GetSetPokedexFlag(SpeciesToNationalPokedexNum(s->remote), FLAG_GET_SEEN));
    PlazaFieldCpuPair(s->matchId % PLAZA_CPU_PAIRS, cpu, moves);
    if (s->mode == PLAZA_MODE_COOP)
        EXPECT(!GetSetPokedexFlag(SpeciesToNationalPokedexNum(cpu[0]), FLAG_GET_SEEN));

    if (s->variant == VARIANT_FORFEIT)
    {
        EXPECT_EQ(se->endReason, PLAZA_END_FORFEIT);
        EXPECT_EQ(outcome, s->mode == PLAZA_MODE_COOP ? PLAZA_OUTCOME_SIDE1 : PLAZA_OUTCOME_SIDE0);
        EXPECT_EQ(se->remaining[0], players);
        EXPECT_EQ(se->remaining[1], s->mode == PLAZA_MODE_COOP ? 2 : 1);
        EXPECT_EQ(se->lastAccepted[1], se->lastRequestId);
    }
    else
    {
        EXPECT(outcome == PLAZA_OUTCOME_SIDE0 || outcome == PLAZA_OUTCOME_SIDE1 || outcome == PLAZA_OUTCOME_DRAW);
        EXPECT_EQ(se->endReason, PLAZA_END_KNOCKOUT);
        EXPECT(se->remaining[0] == 0 || se->remaining[1] == 0);
        EXPECT_LE(se->remaining[0], players);
        if (s->mode == PLAZA_MODE_DUEL)
            EXPECT_EQ(se->seatsAlive, outcome == PLAZA_OUTCOME_SIDE0 ? 1 : outcome == PLAZA_OUTCOME_SIDE1 ? 2 : 0);
        else if (outcome == PLAZA_OUTCOME_SIDE1)
            EXPECT_EQ(se->seatsAlive, 0);
        else
            EXPECT_NE(se->seatsAlive, 0);
        if (s->variant == VARIANT_FAINT)
        {
            EXPECT(sBot.fainted);
            Test_MgbaPrintf("f05 FAINT seat=%d afterRequest=%d promptsAfter=%d", sBot.faintedSeat, sBot.faintedAt, sBot.promptsAfterFaint);
            EXPECT_GT(sBot.promptsAfterFaint, 0); // the other ally fought on
            EXPECT_EQ(se->seatsAlive & (1 << sBot.faintedSeat), 0);
        }
    }
    EXPECT_EQ(BotAction(0, se->lastRequestId + 1, PLAZA_CHOICE_MOVE, 0, 0), HOST_BAD_STATE); // the battle is over
    if (s->variant == VARIANT_FORFEIT && s->mode == PLAZA_MODE_DUEL)
    {
        Raw("abort_after_outcome", ++sBot.seq, HOST_CMD_ABORT, (const u8[]){s->matchId, 0, 0, 0, PLAZA_ABORT_DISCONNECT, 0, 0, 0}, PLAZA_MATCH_SIZE);
        EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
        EXPECT_EQ(gHostMailbox.reply.payload[4], 1);
    }
    else
    {
        wrong = outcome == PLAZA_OUTCOME_SIDE0 ? PLAZA_OUTCOME_SIDE1 : PLAZA_OUTCOME_SIDE0;
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_FINISH, s->matchId + 1, outcome), HOST_STALE);
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_FINISH, s->matchId, wrong), HOST_INVALID);
        Raw("finish", ++sBot.seq, HOST_CMD_FINISH, (const u8[]){s->matchId, 0, 0, 0, outcome, 0, 0, 0}, PLAZA_MATCH_SIZE);
        EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
        EXPECT_EQ(gHostMailbox.reply.payload[5], 4);
    }
    // Cleanup: no match, a cleared session, the same party, and the next match can start.
    EXPECT(!PlazaExhibitionActive());
    ExpectSessionCleared();
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), sBot.partyHash);
    Send(++sBot.seq, HOST_CMD_FIELD_LEAD, sNone, 0);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    // The field's return (ReturnToFieldLocal) resets the heap here, as in the Plaza scenarios.
    MoveSaveBlocks_ResetHeap();
    SetMainCallback2(CB2_TestRunner);
}

static void FieldBattle_SetUp(void *data)
{
    (void)data;
    SeedRng(0);
}

static void FieldBattle_Run(void *data)
{
    const struct FieldScenario *s = data;
    u8 lead[PLAZA_LEAD_SIZE];
    u16 cpu[2];
    const u16 *moves[2];

    memset(gBattleTestRunnerState, 0, sizeof(*gBattleTestRunnerState));
    gBattleTestRunnerState->data.turns = 1; // no TURNs: AfterLastTurn expects none
    memset(&sBot, 0, sizeof(sBot));
    sBot.s = s;
    sBot.seq = SEQ0;
    FieldSetUp(HOST_CAPS);
    if (s->variant == VARIANT_PACED)
    {
        gHostMailbox.control.speed = 8;
        gHostMailbox.control.seq = 1;
    }
    sBot.partyHash = Fnv1a(PARTY, sizeof(PARTY));
    sBot.bagHash = Fnv1a(&gSaveBlock1Ptr->bag, sizeof(gSaveBlock1Ptr->bag));
    MakeLead(lead, s->remote, s->remoteLevel, s->remoteMoves[0], s->remoteMoves[1], s->remoteMoves[2], s->remoteMoves[3],
             0x00C0FFEE, NATURE_SERIOUS);
    EXPECT_EQ(FieldStart(++sBot.seq, s->matchId, s->mode, s->local, lead), HOST_OK);
    EXPECT(PlazaExhibitionBattlePending());
    gBattleOutcome = B_OUTCOME_WON; // left over from an earlier battle, as in the full suite
    PlazaExhibitionPrepareBattle(CB2_FieldBattleTestEnd);
    EXPECT(PlazaFieldBattle());
    // The temporary leads replace the party only now, normalized.
    if (s->mode == PLAZA_MODE_COOP)
    {
        PlazaFieldCpuPair(s->matchId % PLAZA_CPU_PAIRS, cpu, moves);
        EXPECT_EQ(COUNT, 2);
        EXPECT_EQ(GetMonData(&PARTY[s->local], MON_DATA_SPECIES), SPECIES_MUDKIP);
        EXPECT_EQ(GetMonData(&PARTY[s->local ^ 1], MON_DATA_SPECIES), s->remote);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_SPECIES), cpu[0]);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_SPECIES), cpu[1]);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_LEVEL), GetMonData(&PARTY[0], MON_DATA_LEVEL));
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_LEVEL), GetMonData(&PARTY[1], MON_DATA_LEVEL));
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_MOVE4), moves[1][3]);
        Test_MgbaPrintf("f05 COOP match=%d pair=%d cpu=%d/L%d,%d/L%d", s->matchId, s->matchId % PLAZA_CPU_PAIRS, cpu[0],
                        GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_LEVEL), cpu[1],
                        GetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_LEVEL));
    }
    else
    {
        EXPECT_EQ(COUNT, 1);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_SPECIES), s->remote);
    }
    EXPECT_EQ(GetMonData(&PARTY[s->mode == PLAZA_MODE_COOP ? s->local : 0], MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(GetMonData(&PARTY[0], MON_DATA_HP), GetMonData(&PARTY[0], MON_DATA_MAX_HP));
    gTestRunnerFrameHook = HostBot;
    PinBattleRng(TRUE); // before the battle's first frame
    SetMainCallback2(CB2_InitBattle);
}

static void FieldBattle_TearDown(void *data)
{
    (void)data;
    gTestRunnerFrameHook = NULL;
    PinBattleRng(FALSE);
    FieldTearDown();
    TestFreeConfigData();
}

static bool32 FieldBattle_CheckProgress(void *data)
{
    bool32 progress = sBot.progress != sBot.lastProgress;
    (void)data;
    sBot.lastProgress = sBot.progress;
    return progress;
}

static void FieldBattle_Then(void *results, const u32 i, struct BattlePokemon *player, struct BattlePokemon *opponent)
{
    (void)results, (void)i, (void)player, (void)opponent;
}

static const struct TestRunner sFieldBattleRunner =
{
    .setUp = FieldBattle_SetUp,
    .run = FieldBattle_Run,
    .tearDown = FieldBattle_TearDown,
    .checkProgress = FieldBattle_CheckProgress,
};

#define FIELD_BATTLE_TEST(_name, _matchId, _mode, _local, _variant, _remote, _level, m0, m1, m2, m3) \
    static const struct FieldScenario CAT(sScenario, __LINE__) = \
    { \
        .battle = {.type = BATTLE_TEST_SINGLES, .function = {.singles = FieldBattle_Then}}, \
        .matchId = _matchId, .mode = _mode, .local = _local, .variant = _variant, \
        .remote = _remote, .remoteLevel = _level, .remoteMoves = {m0, m1, m2, m3}, \
    }; \
    __attribute__((section(".tests"), used)) static const struct Test CAT(sTest, __LINE__) = \
    { \
        .name = _name, \
        .filename = __FILE__, \
        .runner = &sFieldBattleRunner, \
        .sourceLine = __LINE__, \
        .data = (void *)&CAT(sScenario, __LINE__), \
    }

FIELD_BATTLE_TEST("Plaza field duel: both seats prompted to a knockout, then FINISH puts nothing back twice",
                  7, PLAZA_MODE_DUEL, 0, VARIANT_PLAY, SPECIES_POOCHYENA, 18, MOVE_BITE, MOVE_TACKLE, MOVE_HOWL, MOVE_NONE);
FIELD_BATTLE_TEST("Plaza field duel at 8x requested: the shared battle holds 1x until the outcome",
                  7, PLAZA_MODE_DUEL, 0, VARIANT_PACED, SPECIES_POOCHYENA, 18, MOVE_BITE, MOVE_TACKLE, MOVE_HOWL, MOVE_NONE);
FIELD_BATTLE_TEST("Plaza field duel: the guest forfeits its first request, then ABORT clears the match",
                  13, PLAZA_MODE_DUEL, 0, VARIANT_FORFEIT, SPECIES_SHROOMISH, 22, MOVE_ABSORB, MOVE_TACKLE, MOVE_STUN_SPORE, MOVE_LEECH_SEED);
FIELD_BATTLE_TEST("Plaza field co-op: Bagon and Swablu (pair 0) against both allies to a knockout",
                  6, PLAZA_MODE_COOP, 0, VARIANT_PLAY, SPECIES_GARDEVOIR, 20, MOVE_MOONBLAST, MOVE_PSYCHIC, MOVE_DAZZLING_GLEAM, MOVE_CALM_MIND);
FIELD_BATTLE_TEST("Plaza field co-op: one ally faints, is never asked again, and the other fights on against pair 2",
                  8, PLAZA_MODE_COOP, 0, VARIANT_FAINT, SPECIES_MAGIKARP, 2, MOVE_SPLASH, MOVE_NONE, MOVE_NONE, MOVE_NONE);
FIELD_BATTLE_TEST("Plaza field co-op: a forfeit by either ally loses for the side against pair 3",
                  9, PLAZA_MODE_COOP, 0, VARIANT_FORFEIT, SPECIES_RALTS, 20, MOVE_CONFUSION, MOVE_GROWL, MOVE_DISARMING_VOICE, MOVE_NONE);
FIELD_BATTLE_TEST("Plaza field co-op from the guest seat: pair 5, the remote host lead on the left",
                  11, PLAZA_MODE_COOP, 1, VARIANT_PLAY, SPECIES_TORCHIC, 20, MOVE_EMBER, MOVE_SCRATCH, MOVE_PECK, MOVE_GROWL);

// Sync 06 gate guard: a field match also holds the Plaza gate (PlazaGate 3, no
// check-in) from FIELD_START until FINISH or ABORT clears it.
TEST("Plaza field match holds the Plaza gate from FIELD_START until ABORT")
{
    u8 lead[PLAZA_LEAD_SIZE];
    u32 seq = SEQ0, partyHash;

    FieldSetUp(HOST_CAPS);
    partyHash = Fnv1a(PARTY, sizeof(PARTY));
    MakeLead(lead, SPECIES_POOCHYENA, 18, MOVE_BITE, MOVE_TACKLE, MOVE_HOWL, MOVE_NONE, 0x1234, NATURE_JOLLY);
    PlazaGate();
    EXPECT_EQ(gSpecialVar_Result, 0);
    EXPECT_EQ(FieldStart(++seq, 5, PLAZA_MODE_DUEL, 0, lead), HOST_OK);
    PlazaGate();
    EXPECT_EQ(gSpecialVar_Result, 3);
    gSpecialVar_0x8004 = 0; // the check-in desk
    ShowPlazaMenu();
    RunTasks(); // ResumeGate ends itself
    EXPECT_EQ(gSpecialVar_Result, FALSE);
    EXPECT(!PlazaActive());
    EXPECT_EQ(COUNT, 4);
    EXPECT_EQ(Fnv1a(PARTY, sizeof(PARTY)), partyHash);
    EXPECT_EQ(Match(++seq, HOST_CMD_ABORT, 5, PLAZA_ABORT_CANCEL), HOST_OK);
    PlazaGate();
    EXPECT_EQ(gSpecialVar_Result, 0);
    FieldTearDown();
}
