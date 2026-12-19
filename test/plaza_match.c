#include "global.h"
#include "host_interface.h"
#include "load_save.h"
#include "main.h"
#include "plaza_exhibition.h"
#include "plaza_transport.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/maps.h"
#include "test/test.h"
#include "plaza_match_cases.h"

// E04: the native exhibition lifecycle. The steps and session rows are the
// ones tools/host/host_catalog.py --fixtures writes to build/e04/fixtures.

#define ATLAS 0
#define NOVA 1
#define STAGE_SEQ 1000

struct MatchStep
{
    const char *name;
    u8 battle;
    u16 cmd;
    u32 a;
    u8 b, c, d, e, f, status, len;
    u8 reply[12];
};

#define MATCH_STEP(name, battle, cmd, a, b, c, d, e, f, status, len, r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11) \
    {#name, battle, cmd, a, b, c, d, e, f, status, len, {r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11}},
static const struct MatchStep sSteps[] = { PLAZA_MATCH_STEPS(MATCH_STEP) };

struct MatchSession
{
    const char *name;
    u8 after, active, dirty, box, party, battle, staged, exhibition, mode, localSide, stagedMask;
    u32 matchId;
    u8 opponents;
};

#define MATCH_SESSION(name, after, active, dirty, box, party, battle, staged, exhibition, mode, localSide, stagedMask, matchId, opponents) \
    {#name, after, active, dirty, box, party, battle, staged, exhibition, mode, localSide, stagedMask, matchId, opponents},
static const struct MatchSession sSessions[] = { PLAZA_MATCH_SESSIONS(MATCH_SESSION) };
static const struct MatchStep sGuestSteps[] = { PLAZA_MATCH_GUEST_STEPS(MATCH_STEP) };
static const struct MatchSession sGuestSessions[] = { PLAZA_MATCH_GUEST_SESSIONS(MATCH_SESSION) };

#define PARTY (gParties[B_TRAINER_PLAYER])
#define COUNT (gPartiesCount[B_TRAINER_PLAYER])
#define OPPONENTS (gParties[B_TRAINER_OPPONENT_A])
#define BOX (gPokemonStoragePtr->checkIn)

static u32 Fnv1a(const void *data, u32 size)
{
    const u8 *bytes = data;
    u32 hash = 0x811C9DC5;
    for (u32 i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * 0x01000193;
    return hash;
}

static void ResetHost(void)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = HOST_CAPS;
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

// A v1 team with the empty name World sends: 0xFF, then zeros.
static void LineupPayload(u8 *p, u32 side, u32 ban, u32 p0, u32 p1, u32 p2, u32 preset)
{
    struct RentalTeam team;
    struct PlazaWireTeam wire;

    memset(p, 0, PLAZA_LINEUP_SIZE);
    p[PLAZA_LINEUP_SIDE] = side;
    p[PLAZA_LINEUP_BAN] = ban;
    p[PLAZA_LINEUP_PICKS] = p0;
    p[PLAZA_LINEUP_PICKS + 1] = p1;
    p[PLAZA_LINEUP_PICKS + 2] = p2;
    PlazaPreset(&team, preset);
    memset(team.name, 0, sizeof(team.name));
    team.name[0] = EOS;
    PlazaPackTeam(&wire, &team);
    memcpy(&p[PLAZA_LINEUP_TEAM], wire.bytes, sizeof(wire.bytes));
}

static void MatchPayload(u8 *p, u32 a, u32 b, u32 c)
{
    memset(p, 0, PLAZA_MATCH_SIZE);
    p[0] = a;
    p[1] = a >> 8;
    p[2] = a >> 16;
    p[3] = a >> 24;
    p[4] = b;
    p[5] = c;
}

static u32 Lineup(u32 seq, u32 side, u32 ban, u32 p0, u32 p1, u32 p2, u32 preset)
{
    u8 p[PLAZA_LINEUP_SIZE];
    LineupPayload(p, side, ban, p0, p1, p2, preset);
    Send(seq, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE);
    return gHostMailbox.reply.status;
}

static u32 Match(u32 seq, u16 id, u32 a, u32 b, u32 c)
{
    u8 p[PLAZA_MATCH_SIZE];
    MatchPayload(p, a, b, c);
    Send(seq, id, p, PLAZA_MATCH_SIZE);
    return gHostMailbox.reply.status;
}

// The Sync 03 draft as a Plaza match: Atlas [3,0,5] against Nova [1,2,5].
static u32 StartAtlasNova(u32 seq, u32 matchId)
{
    if (Lineup(seq, 0, 4, 3, 0, 5, ATLAS) != HOST_OK || Lineup(seq + 1, 1, 2, 1, 2, 5, 1) != HOST_OK)
        return HOST_INVALID;
    return Match(seq + 2, HOST_CMD_START, matchId, PLAZA_MODE_PLAZA, 0);
}

static void AtCourt(void)
{
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = PLAZA_COURT_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_COURT_ENTRY_Y;
}

static void AtLobby(void)
{
    AtCourt();
    gSaveBlock1Ptr->pos.x = PLAZA_LOBBY_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_LOBBY_ENTRY_Y;
}

// The E03 `start` row: `size` originals in the box and `preset` checked in on the court.
static void CheckInPreset(u32 size, u32 preset)
{
    static const u16 species[] = {SPECIES_ZIGZAGOON, SPECIES_WURMPLE, SPECIES_TREECKO, SPECIES_TORCHIC, SPECIES_MUDKIP, SPECIES_RALTS};
    struct RentalTeam team;
    struct PlazaWireTeam wire;

    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    for (u32 i = 0; i < size; i++)
        CreateMon(&PARTY[i], species[i], 5, i, OTID_STRUCT_PLAYER_ID);
    CalculatePlayerPartyCount();
    gMain.inBattle = FALSE;
    AtLobby();
    ResetHost();
    PlazaPreset(&team, preset);
    PlazaPackTeam(&wire, &team);
    Send(STAGE_SEQ, HOST_CMD_STAGE_TEAM, wire.bytes, PLAZA_WIRE_TEAM_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    EXPECT(HostInterface_GetStagedTeam(&team));
    EXPECT(PlazaCheckIn(&team));
    AtCourt();
}

static void CheckInAtlas(u32 size)
{
    CheckInPreset(size, ATLAS);
}

// The runner clears the save blocks between tests but not storage or the host:
// leave no check-in, rental or host opt-in behind for later tests.
static void EndPlaza(void)
{
    gMain.inBattle = FALSE;
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    EXPECT(!PlazaActive());
}

static void ExpectSpecies(const struct Pokemon *party, u32 count, const u8 *rentals)
{
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        if (i < count)
        {
            EXPECT_EQ(GetMonData((struct Pokemon *)&party[i], MON_DATA_SPECIES), gPlazaSpecies[rentals[i]]);
            EXPECT_EQ(GetMonData((struct Pokemon *)&party[i], MON_DATA_HELD_ITEM), gPlazaSets[rentals[i]].item);
            EXPECT_EQ(party[i].level, PLAZA_LEVEL);
        }
        else
        {
            EXPECT_EQ(GetMonData((struct Pokemon *)&party[i], MON_DATA_SPECIES), SPECIES_NONE);
        }
    }
}

static void ExpectMatchSession(const struct MatchSession *m)
{
    u8 expected[sizeof(struct HostSession)] = {0};

    memcpy(expected, &gHostMailbox.session.seq, 4);
    expected[4] = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    expected[5] = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    expected[6] = PLAZA_COURT_ENTRY_X;
    expected[8] = PLAZA_COURT_ENTRY_Y;
    expected[10] = m->active;
    expected[11] = m->dirty;
    expected[12] = m->box;
    expected[13] = m->party;
    expected[14] = m->battle;
    expected[15] = m->staged;
    expected[16] = m->exhibition;
    expected[17] = m->mode;
    expected[18] = m->localSide;
    expected[19] = m->stagedMask;
    memcpy(&expected[20], &m->matchId, 4);
    expected[24] = m->opponents;
    if (memcmp(&gHostMailbox.session, expected, sizeof(expected)) != 0)
    {
        const u8 *live = (const u8 *)&gHostMailbox.session;
        Test_MgbaPrintf("match session %s: party %d battle %d exhibition %d mode %d side %d staged %d match %d opponents %d",
                        m->name, live[13], live[14], live[16], live[17], live[18], live[19], live[20], live[24]);
    }
    EXPECT(gHostMailbox.session.seq != 0 && gHostMailbox.session.seq % 2 == 0);
    EXPECT_EQ(memcmp(&gHostMailbox.session, expected, sizeof(expected)), 0);
}

// Runs the steps with command seq 1..stepCount from `preset` checked in and compares
// every reply and session row with the fixtures. Each START that succeeds builds
// the Sync 03 draft: Atlas [3,0,5] as side 0 and Nova [1,2,5] as side 1.
static void RunMatchSteps(const struct MatchStep *steps, u32 stepCount, const struct MatchSession *sessions,
                          u32 sessionCount, u32 preset)
{
    static const u8 home[][PARTY_SIZE] = {[ATLAS] = {0, 2, 5, 3, 14, 15}, [NOVA] = {6, 7, 9, 10, 4, 5}};
    static const u8 picks[PLAZA_SIDES][PLAZA_PICKS] = {{3, 0, 15}, {7, 9, 5}};
    struct Pokemon before[PARTY_SIZE], opponents[PARTY_SIZE], prematch[PARTY_SIZE];
    u32 session = 0;

    CheckInPreset(2, preset);
    memcpy(prematch, PARTY, sizeof(prematch));
    ExpectSpecies(PARTY, PARTY_SIZE, home[preset]);
    for (u32 i = 0; i < stepCount; i++)
    {
        const struct MatchStep *s = &steps[i];
        u8 payload[PLAZA_LINEUP_SIZE];
        u8 reply[HOST_REPLY_PAYLOAD] = {0};
        u8 count = COUNT, opponentCount = gPartiesCount[B_TRAINER_OPPONENT_A];

        memcpy(before, PARTY, sizeof(before));
        memcpy(opponents, OPPONENTS, sizeof(opponents));
        if (s->cmd == HOST_CMD_LINEUP)
        {
            LineupPayload(payload, s->a, s->b, s->c, s->d, s->e, s->f);
            gMain.inBattle = s->battle;
            Send(i + 1, s->cmd, payload, PLAZA_LINEUP_SIZE);
        }
        else
        {
            MatchPayload(payload, s->a, s->b, s->c);
            gMain.inBattle = s->battle;
            Send(i + 1, s->cmd, payload, PLAZA_MATCH_SIZE);
        }
        gMain.inBattle = FALSE;
        memcpy(reply, s->reply, sizeof(s->reply));
        if (gHostMailbox.reply.status != s->status || memcmp(gHostMailbox.reply.payload, reply, sizeof(reply)) != 0)
            Test_MgbaPrintf("match step %s: status %d len %d reply %d %d %d %d %d %d %d %d", s->name,
                            gHostMailbox.reply.status, gHostMailbox.reply.len, gHostMailbox.reply.payload[0],
                            gHostMailbox.reply.payload[1], gHostMailbox.reply.payload[2], gHostMailbox.reply.payload[3],
                            gHostMailbox.reply.payload[4], gHostMailbox.reply.payload[5], gHostMailbox.reply.payload[6],
                            gHostMailbox.reply.payload[7]);
        EXPECT_EQ(gHostMailbox.reply.seq, i + 1);
        EXPECT_EQ(gHostMailbox.reply.id, s->cmd);
        EXPECT_EQ(gHostMailbox.reply.status, s->status);
        EXPECT_EQ(gHostMailbox.reply.len, s->len);
        EXPECT_EQ(memcmp(gHostMailbox.reply.payload, reply, sizeof(reply)), 0);
        // Only START, FINISH and ABORT that succeed may touch a party.
        if (s->status != HOST_OK || s->cmd == HOST_CMD_LINEUP)
        {
            EXPECT_EQ(COUNT, count);
            EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], opponentCount);
            EXPECT_EQ(memcmp(PARTY, before, sizeof(before)), 0);
            EXPECT_EQ(memcmp(OPPONENTS, opponents, sizeof(opponents)), 0);
        }
        else if (s->cmd == HOST_CMD_START)
        {
            ExpectSpecies(PARTY, PLAZA_PICKS, picks[s->c]);
            ExpectSpecies(OPPONENTS, PLAZA_PICKS, picks[s->c ^ 1]);
            EXPECT_EQ(memcmp(gPlazaExhibition.party, prematch, sizeof(prematch)), 0);
        }
        else
        {
            EXPECT_EQ(memcmp(PARTY, prematch, sizeof(prematch)), 0);
            EXPECT_EQ(COUNT, PARTY_SIZE);
            EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], 0);
            EXPECT_EQ(GetMonData(&OPPONENTS[0], MON_DATA_SPECIES), SPECIES_NONE);
        }
        EXPECT_EQ(BOX.count, 2);
        EXPECT_EQ(GetMonData(&BOX.party[0], MON_DATA_SPECIES), SPECIES_ZIGZAGOON);
        EXPECT_EQ(GetMonData(&BOX.party[1], MON_DATA_SPECIES), SPECIES_WURMPLE);
        if (session < sessionCount && sessions[session].after == i + 1)
            ExpectMatchSession(&sessions[session++]);
    }
    EXPECT_EQ(session, sessionCount);
    EXPECT(!PlazaExhibitionActive());
    // Checkout is the E03 `finish` fixture: both originals back, the box empty.
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(COUNT, 2);
    EXPECT_EQ(BOX.count, 0);
    EndPlaza();
}

TEST("Plaza match steps reply and snapshot exactly as the fixtures")
{
    RunMatchSteps(sSteps, ARRAY_COUNT(sSteps), sSessions, ARRAY_COUNT(sSessions), ATLAS);
}

TEST("Plaza match steps from the guest side reply and snapshot exactly as the fixtures")
{
    RunMatchSteps(sGuestSteps, ARRAY_COUNT(sGuestSteps), sGuestSessions, ARRAY_COUNT(sGuestSessions), NOVA);
}

TEST("Plaza match keeps every original party size through finish, abort and checkout")
{
    for (u32 size = 1; size <= PARTY_SIZE; size++)
    {
        struct Pokemon originals[PARTY_SIZE], rentals[PARTY_SIZE];

        CheckInAtlas(size);
        memcpy(originals, BOX.party, sizeof(originals));
        memcpy(rentals, PARTY, sizeof(rentals));
        EXPECT_EQ(BOX.count, size);
        EXPECT_EQ(StartAtlasNova(1, 7), HOST_OK);
        EXPECT_EQ(Match(4, HOST_CMD_FINISH, 7, PLAZA_OUTCOME_DRAW, 0), HOST_OK);
        EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
        EXPECT_EQ(StartAtlasNova(5, 8), HOST_OK);
        EXPECT_EQ(Match(8, HOST_CMD_ABORT, 0, PLAZA_ABORT_TIMEOUT, 0), HOST_OK);
        EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
        EXPECT_EQ(memcmp(BOX.party, originals, sizeof(originals)), 0);
        EXPECT(PlazaCheckOut());
        EXPECT_EQ(COUNT, size);
        EXPECT_EQ(memcmp(PARTY, originals, sizeof(originals)), 0);
    }
    EndPlaza();
}

TEST("Plaza match puts back the bag, money and battle options")
{
    struct Bag bag;
    u32 money, style, scene;

    CheckInAtlas(2);
    gSaveBlock1Ptr->bag.items[0].itemId = ITEM_POTION;
    gSaveBlock1Ptr->bag.items[0].quantity = 3;
    gSaveBlock1Ptr->money = 1234;
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
    gSaveBlock2Ptr->optionsBattleSceneOff = FALSE;
    bag = gSaveBlock1Ptr->bag;
    money = gSaveBlock1Ptr->money;
    style = gSaveBlock2Ptr->optionsBattleStyle;
    scene = gSaveBlock2Ptr->optionsBattleSceneOff;
    for (u32 end = 0; end < 2; end++)
    {
        EXPECT_EQ(StartAtlasNova(1 + end * 4, 3), HOST_OK);
        gSaveBlock1Ptr->bag.items[0].quantity = 1;
        gSaveBlock1Ptr->money = 0;
        gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SET;
        gSaveBlock2Ptr->optionsBattleSceneOff = TRUE;
        if (end == 0)
            EXPECT_EQ(Match(4, HOST_CMD_FINISH, 3, PLAZA_OUTCOME_SIDE1, 0), HOST_OK);
        else
            EXPECT_EQ(Match(8, HOST_CMD_ABORT, 3, PLAZA_ABORT_DISCONNECT, 0), HOST_OK);
        EXPECT_EQ(memcmp(&gSaveBlock1Ptr->bag, &bag, sizeof(bag)), 0);
        EXPECT_EQ(gSaveBlock1Ptr->money, money);
        EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleStyle, style);
        EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleSceneOff, scene);
    }
    EndPlaza();
}

TEST("Plaza match commands need the exhibition capability, a check-in, the court and a safe box")
{
    struct Pokemon rentals[PARTY_SIZE];
    u8 p[PLAZA_LINEUP_SIZE];

    CheckInAtlas(2);
    memcpy(rentals, PARTY, sizeof(rentals));
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_EXHIBITION;
    EXPECT_EQ(Lineup(1, 0, 4, 3, 0, 5, ATLAS), HOST_BAD_STATE);
    EXPECT_EQ(Match(2, HOST_CMD_ABORT, 0, PLAZA_ABORT_CANCEL, 0), HOST_BAD_STATE);
    EXPECT_EQ(gHostMailbox.reply.len, 0);
    gHostMailbox.host.caps = HOST_CAPS;
    memset(p, 0, sizeof(p));
    // Wrong lengths, nonzero padding and an invalid rental.
    Send(3, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE - 1);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_LENGTH);
    Send(4, HOST_CMD_START, p, PLAZA_MATCH_SIZE + 1);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_LENGTH);
    LineupPayload(p, 0, 4, 3, 0, 5, ATLAS);
    p[PLAZA_LINEUP_PAD + 2] = 1;
    Send(5, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    LineupPayload(p, 0, 4, 3, 0, 5, ATLAS);
    p[PLAZA_LINEUP_TEAM + PLAZA_WIRE_RENTAL_SET] = 99;
    Send(6, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    LineupPayload(p, 0, 4, 3, 0, 5, ATLAS);
    memset(&p[PLAZA_LINEUP_TEAM + PLAZA_WIRE_TEAM_NAME], 0, PLAZA_NAME);
    Send(7, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    MatchPayload(p, 1, PLAZA_MODE_DUEL, 0);
    p[7] = 1;
    Send(8, HOST_CMD_START, p, PLAZA_MATCH_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    EXPECT_EQ(gPlazaExhibition.staged, 0);
    // The lobby, a damaged box and a party that is not the six rentals.
    AtLobby();
    EXPECT_EQ(Lineup(9, 0, 4, 3, 0, 5, ATLAS), HOST_BAD_STATE);
    AtCourt();
    EXPECT_EQ(Lineup(10, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    EXPECT_EQ(Lineup(11, 1, 2, 1, 2, 5, 1), HOST_OK);
    BOX.checksum ^= 1;
    EXPECT_EQ(Match(12, HOST_CMD_START, 1, PLAZA_MODE_PLAZA, 0), HOST_BAD_STATE);
    EXPECT(!PlazaCheckOut());
    BOX.checksum ^= 1;
    COUNT = 5;
    EXPECT_EQ(Match(13, HOST_CMD_START, 1, PLAZA_MODE_PLAZA, 0), HOST_BAD_STATE);
    COUNT = PARTY_SIZE;
    EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
    // Not checked in: the adventure party is never touched.
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(Match(14, HOST_CMD_START, 1, PLAZA_MODE_PLAZA, 0), HOST_BAD_STATE);
    EXPECT_EQ(Lineup(15, 0, 4, 3, 0, 5, ATLAS), HOST_BAD_STATE);
    EXPECT_EQ(Match(16, HOST_CMD_ABORT, 0, PLAZA_ABORT_CANCEL, 0), HOST_OK);
    EXPECT_EQ(COUNT, 2);
    EndPlaza();
}

TEST("Plaza match recovery: cancelling or resetting before START clears the lineups")
{
    struct Pokemon rentals[PARTY_SIZE];

    CheckInAtlas(2);
    memcpy(rentals, PARTY, sizeof(rentals));
    EXPECT_EQ(Lineup(1, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    EXPECT_EQ(Lineup(2, 1, 2, 1, 2, 5, 1), HOST_OK);
    EXPECT_EQ(Match(3, HOST_CMD_ABORT, 0, PLAZA_ABORT_CANCEL, 0), HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.payload[4], 0);
    EXPECT_EQ(Match(4, HOST_CMD_START, 1, PLAZA_MODE_PLAZA, 0), HOST_BAD_STATE);
    // A reset between the lineups and START: the boot clears the match, and the
    // host does not resend commands written before it.
    EXPECT_EQ(Lineup(5, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    EXPECT_EQ(Lineup(6, 1, 2, 1, 2, 5, 1), HOST_OK);
    ResetHost();
    PlazaRecover();
    EXPECT_EQ(gPlazaExhibition.state, PLAZA_EXHIBITION_NONE);
    EXPECT_EQ(Match(1, HOST_CMD_START, 1, PLAZA_MODE_PLAZA, 0), HOST_BAD_STATE);
    // Staged lineups do not survive leaving the court.
    EXPECT_EQ(Lineup(2, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    AtLobby();
    PlazaRecover();
    EXPECT_EQ(gPlazaExhibition.staged, 0);
    EXPECT(!PlazaActive());
    EXPECT_EQ(COUNT, 2);
    (void)rentals;
    EndPlaza();
}

TEST("Plaza match recovery: a save during a match keeps the six rentals for either reset row")
{
    for (u32 lobby = 0; lobby < 2; lobby++)
    {
        struct Pokemon rentals[PARTY_SIZE], originals[PARTY_SIZE];

        CheckInAtlas(2);
        memcpy(rentals, PARTY, sizeof(rentals));
        memcpy(originals, BOX.party, sizeof(originals));
        EXPECT_EQ(StartAtlasNova(1, 5), HOST_OK);
        EXPECT_EQ(COUNT, PLAZA_PICKS);
        PlazaRecover(); // On the court the temporary party stays.
        EXPECT_EQ(COUNT, PLAZA_PICKS);
        EXPECT(gFlashMemoryPresent);
        HandleSavingData(SAVE_NORMAL);
        // A reset: EWRAM is cleared and the save is loaded again.
        ResetHost();
        ZeroPlayerPartyMons();
        ZeroEnemyPartyMons();
        EXPECT_EQ(LoadGameSave(SAVE_NORMAL), SAVE_STATUS_OK);
        if (lobby)
            AtLobby();
        else
            AtCourt();
        PlazaRecover();
        if (!lobby)
        {
            // abort_resume: six rentals and two originals on the court.
            EXPECT(PlazaActive());
            EXPECT_EQ(COUNT, PARTY_SIZE);
            for (u32 i = 0; i < PARTY_SIZE; i++)
                EXPECT_EQ(PARTY[i].box.personality, rentals[i].box.personality);
            EXPECT_EQ(BOX.count, 2);
        }
        else
        {
            // abort_return: both originals off the court.
            EXPECT(!PlazaActive());
            EXPECT_EQ(COUNT, 2);
            for (u32 i = 0; i < 2; i++)
                EXPECT_EQ(PARTY[i].box.personality, originals[i].box.personality);
        }
    }
    EndPlaza();
}

TEST("Plaza match recovery: leaving the court mid-match restores the rentals, then the originals")
{
    for (u32 exit = 0; exit < 2; exit++)
    {
        struct Pokemon originals[PARTY_SIZE];

        CheckInAtlas(2);
        memcpy(originals, BOX.party, sizeof(originals));
        EXPECT_EQ(StartAtlasNova(1, 9), HOST_OK);
        if (exit == 0)
            AtLobby();
        else
            gSaveBlock1Ptr->location.mapNum ^= 1;
        PlazaRecover();
        EXPECT(!PlazaExhibitionActive());
        EXPECT(!PlazaActive());
        EXPECT_EQ(COUNT, 2);
        EXPECT_EQ(memcmp(PARTY, originals, 2 * sizeof(struct Pokemon)), 0);
        EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], 0);
        PlazaRecover(); // Repeating recovery changes nothing.
        EXPECT_EQ(COUNT, 2);
        EXPECT_EQ(Match(4, HOST_CMD_FINISH, 9, PLAZA_OUTCOME_SIDE0, 0), HOST_BAD_STATE);
        EXPECT_EQ(Match(5, HOST_CMD_ABORT, 9, PLAZA_ABORT_DISCONNECT, 0), HOST_OK);
        EXPECT_EQ(COUNT, 2);
    }
    EndPlaza();
}

TEST("Plaza match recovery: a damaged snapshot rebuilds the checked-in build")
{
    static const u8 atlas[] = {0, 2, 5, 3, 14, 15};
    u8 count;

    CheckInAtlas(2);
    EXPECT_EQ(StartAtlasNova(1, 4), HOST_OK);
    EXPECT(PlazaExhibitionSavedParty(&count) != NULL);
    ((u8 *)gPlazaExhibition.party)[17] ^= 0x40;
    EXPECT(PlazaExhibitionSavedParty(&count) == NULL);
    EXPECT_EQ(Match(4, HOST_CMD_FINISH, 4, PLAZA_OUTCOME_SIDE0, 0), HOST_OK);
    EXPECT_EQ(COUNT, PARTY_SIZE);
    ExpectSpecies(PARTY, PARTY_SIZE, atlas);
    EXPECT_EQ(BOX.count, 2);
    PlazaRecover();
    EXPECT(PlazaActive());
    EXPECT_EQ(COUNT, PARTY_SIZE);
    EndPlaza();
}

TEST("Plaza match with full storage leaks no rental to the PC")
{
    struct Pokemon filler;
    u32 boxes;

    CheckInAtlas(2);
    EXPECT(PlazaCheckOut());
    CreateMon(&filler, SPECIES_POOCHYENA, 3, 0, OTID_STRUCT_PLAYER_ID);
    for (u32 b = 0; b < TOTAL_BOXES_COUNT; b++)
        for (u32 i = 0; i < IN_BOX_COUNT; i++)
            gPokemonStoragePtr->boxes[b][i] = filler.box;
    boxes = Fnv1a(gPokemonStoragePtr->boxes, sizeof(gPokemonStoragePtr->boxes));
    {
        struct RentalTeam team;
        PlazaPreset(&team, ATLAS);
        AtLobby();
        EXPECT(PlazaCheckIn(&team));
        AtCourt();
    }
    EXPECT_EQ(StartAtlasNova(1, 6), HOST_OK);
    EXPECT_EQ(CopyMonToPC(&PARTY[0]), MON_CANT_GIVE);
    EXPECT_EQ(Match(4, HOST_CMD_FINISH, 6, PLAZA_OUTCOME_SIDE0, 0), HOST_OK);
    EXPECT_EQ(StartAtlasNova(5, 7), HOST_OK);
    EXPECT_EQ(Match(8, HOST_CMD_ABORT, 7, PLAZA_ABORT_CANCEL, 0), HOST_OK);
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(Fnv1a(gPokemonStoragePtr->boxes, sizeof(gPokemonStoragePtr->boxes)), boxes);
    EXPECT_EQ(COUNT, 2);
    EndPlaza();
}
