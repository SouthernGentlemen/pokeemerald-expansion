#include "global.h"
#include "bg.h"
#include "dma3.h"
#include "event_data.h"
#include "host_interface.h"
#include "load_save.h"
#include "main.h"
#include "menu.h"
#include "host_catalog.h"
#include "data.h"
#include "decompress.h"
#include "palette.h"
#include "plaza.h"
#include "test_area.h"
#include "trainer.h"
#include "sprite.h"
#include "task.h"
#include "text.h"
#include "trainer_pokemon_sprites.h"
#include "plaza_exhibition.h"
#include "plaza_transport.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/maps.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "test/battle.h"
#include "test/test.h"
#include "test_runner.h"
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
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_BATTLE; // the E04 fixtures are caps 203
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

// E05 native battle decisions. Every scenario starts like cmd_start_duel.bin:
// match 2, Atlas [3,0,5] (side 0, local) against Nova [1,2,5] (side 1), here
// with caps 219, and runs the engine's own battle through the field's start path
// (PlazaExhibitionPrepareBattle, then CB2_InitBattle). A scripted host answers
// through the mailbox once per frame, where host builds run HostInterface_Update.
// Rows frozen in round05.json are asserted; the engine's other numbers are
// printed as `r05` trace lines.
#define MATCH_ID 2
#define TRACE_SEQ 23

enum { VARIANT_PLAY, VARIANT_FORFEIT, VARIANT_STRESS, VARIANT_PORTRAIT };

struct PlazaBattleScenario
{
    struct BattleTest battle; // the engine's test hooks read a battle test here
    u8 mode, z, variant;
    u8 look, localLook; // VARIANT_PORTRAIT: START byte 6 and the local player's own look
};

static EWRAM_DATA struct
{
    const struct PlazaBattleScenario *s;
    u32 seq, progress, lastProgress;
    u32 handled[PLAZA_SIDES];
    u8 tampered[PLAZA_SIDES];
    bool8 struggled;
    u16 portraits; // passes with both trainers' pixels and palettes on screen
    u8 legal[HOST_REPLY_PAYLOAD];
} sBot = {0};

void CB2_TestRunner(void);

static void PutU32(u8 *b, u32 value)
{
    b[0] = value;
    b[1] = value >> 8;
    b[2] = value >> 16;
    b[3] = value >> 24;
}

static u32 BotLegal(u32 seat, u32 requestId)
{
    u8 p[PLAZA_LEGAL_SIZE] = {0};
    char entries[4 * PLAZA_LEGAL_MAX + 1];
    u32 k = 0;

    PutU32(p, MATCH_ID);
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
    Test_MgbaPrintf("r05 LEGAL seq=%d req=%d seat=%d status=%d len=%d kind=%d count=%d flags=%d turn=%d active=%d entries=%s",
                    sBot.seq, requestId, seat, gHostMailbox.reply.status, gHostMailbox.reply.len, sBot.legal[9],
                    sBot.legal[10], sBot.legal[11], sBot.legal[12] | (sBot.legal[13] << 8), sBot.legal[14], entries);
    return gHostMailbox.reply.status;
}

static u32 BotAction(u32 seat, u32 requestId, u32 type, u32 arg)
{
    u8 p[PLAZA_ACTION_SIZE] = {0};

    PutU32(p, MATCH_ID);
    PutU32(p + 4, requestId);
    p[8] = seat;
    p[9] = type;
    p[10] = arg;
    Send(++sBot.seq, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE);
    Test_MgbaPrintf("r05 ACTION seq=%d req=%d seat=%d type=%d arg=%d status=%d len=%d", sBot.seq, requestId, seat,
                    type, arg, gHostMailbox.reply.status, gHostMailbox.reply.len);
    if (gHostMailbox.reply.status == HOST_OK)
    {
        EXPECT_EQ(gHostMailbox.reply.len, 12);
        EXPECT_EQ(gHostMailbox.reply.payload[8], seat);
        EXPECT_EQ(gHostMailbox.reply.payload[9], type);
        EXPECT_EQ(gHostMailbox.reply.payload[10], arg);
    }
    else
    {
        EXPECT_EQ(gHostMailbox.reply.len, 0);
    }
    return gHostMailbox.reply.status;
}

// prompts: requestId/kind/count/flags/active per seat.
static void TraceSession(void)
{
    const volatile struct HostSession *se = &gHostMailbox.session;
    Test_MgbaPrintf("r05 SESSION seq=%d prompts=[%d/%d/%d/%d/%d,%d/%d/%d/%d/%d] lastAccepted=[%d,%d] outcome=%d remaining=[%d,%d] endReason=%d turns=%d lastRequestId=%d inBattle=%d",
                    sBot.seq, se->prompts[0].requestId, se->prompts[0].kind, se->prompts[0].count, se->prompts[0].flags,
                    se->prompts[0].active, se->prompts[1].requestId, se->prompts[1].kind, se->prompts[1].count,
                    se->prompts[1].flags, se->prompts[1].active, se->lastAccepted[0], se->lastAccepted[1], se->outcome,
                    se->remaining[0], se->remaining[1], se->endReason, se->turns, se->lastRequestId, se->inBattle);
}

static void ExpectLegal(u32 kind, u32 flags, u32 turn, u32 active, const u8 (*entries)[2], u32 count)
{
    EXPECT_EQ(sBot.legal[9], kind);
    EXPECT_EQ(sBot.legal[10], count);
    EXPECT_EQ(sBot.legal[11], flags);
    EXPECT_EQ(sBot.legal[12] | (sBot.legal[13] << 8), turn);
    EXPECT_EQ(sBot.legal[14], active);
    for (u32 i = 0; i < count; i++)
    {
        EXPECT_EQ(sBot.legal[16 + 4 * i], entries[i][0]);
        EXPECT_EQ(sBot.legal[17 + 4 * i], entries[i][1]);
        EXPECT_EQ(sBot.legal[18 + 4 * i] | sBot.legal[19 + 4 * i], 0);
    }
}

static void ExpectPrompt(u32 seat, u32 id, u32 kind, u32 count, u32 flags, u32 active)
{
    EXPECT_EQ(gHostMailbox.session.prompts[seat].requestId, id);
    EXPECT_EQ(gHostMailbox.session.prompts[seat].kind, kind);
    EXPECT_EQ(gHostMailbox.session.prompts[seat].count, count);
    EXPECT_EQ(gHostMailbox.session.prompts[seat].flags, flags);
    EXPECT_EQ(gHostMailbox.session.prompts[seat].active, active);
}

static void ExpectAccepted(u32 seat0, u32 seat1)
{
    EXPECT_EQ(gHostMailbox.session.lastAccepted[0], seat0);
    EXPECT_EQ(gHostMailbox.session.lastAccepted[1], seat1);
}

// The default host: the listed move with the most base power, else the first entry.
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
    EXPECT_EQ(BotAction(seat, requestId, sBot.legal[16 + 4 * best], sBot.legal[17 + 4 * best]), HOST_OK);
}

static const u8 sTurn1[][2] = {{1, 0}, {1, 1}, {1, 2}, {1, 3}, {4, 1}, {4, 2}};
static const u8 sTurn1Z[][2] = {{1, 0}, {1, 1}, {1, 2}, {1, 3}, {3, 1}, {3, 3}, {4, 1}, {4, 2}};
static const u8 sReplace[][2] = {{4, 1}, {4, 2}};
static const u8 sTurn2Mega[][2] = {{1, 0}, {1, 1}, {1, 2}, {1, 3}, {2, 0}, {2, 1}, {2, 2}, {2, 3}, {4, 0}, {4, 2}};
static const u8 sTrappedDisabled[][2] = {{1, 1}, {1, 2}, {1, 3}};
static const u8 sStruggle[][2] = {{4, 1}, {4, 2}, {5, 0}};

// The frozen trace, seq 28-38, then the forfeit branch at seq 39.
static bool32 DuelRequest(u32 seat, u32 id)
{
    const struct PlazaBattleScenario *s = sBot.s;

    if (id == 1)
    {
        ExpectPrompt(0, 1, PLAZA_PROMPT_ACTION, 6, 0, 0);
        ExpectPrompt(1, 2, PLAZA_PROMPT_ACTION, s->z ? 8 : 6, s->z ? PLAZA_PROMPT_Z : 0, 0);
        ExpectAccepted(0, 0);
        EXPECT_EQ(BotLegal(0, 1), HOST_OK);
        ExpectLegal(PLAZA_PROMPT_ACTION, 0, 1, 0, sTurn1, ARRAY_COUNT(sTurn1));
        EXPECT_EQ(BotLegal(1, 2), HOST_OK);
        if (s->z)
        {
            ExpectLegal(PLAZA_PROMPT_ACTION, PLAZA_PROMPT_Z, 1, 0, sTurn1Z, ARRAY_COUNT(sTurn1Z));
            EXPECT_EQ(BotAction(0, 1, PLAZA_CHOICE_MOVE, 2), HOST_OK);
            EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_Z, 0), HOST_INVALID); // Ceaseless Edge is not Water
            EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_Z, 1), HOST_OK);      // Aqua Cutter as Hydro Vortex
        }
        else
        {
            ExpectLegal(PLAZA_PROMPT_ACTION, 0, 1, 0, sTurn1, ARRAY_COUNT(sTurn1));
            EXPECT_EQ(BotAction(0, 1, PLAZA_CHOICE_MOVE, 2), HOST_OK);      // U-turn
            EXPECT_EQ(BotAction(0, 1, PLAZA_CHOICE_MOVE, 2), HOST_STALE);   // the same again
            EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_SWITCH, 0), HOST_INVALID); // slot 0 is active
            EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_MOVE, 3), HOST_OK);      // Aqua Jet
        }
        sBot.handled[1] = 2;
        return TRUE;
    }
    if (s->z)
    {
        // After Hydro Vortex the Z flag never comes back for seat 1.
        if (seat == 1 && gHostMailbox.session.prompts[1].kind == PLAZA_PROMPT_ACTION)
        {
            EXPECT(!(gHostMailbox.session.prompts[1].flags & PLAZA_PROMPT_Z));
            EXPECT(HasTrainerUsedGimmick(gPlazaExhibition.battle.prompts[1].battler, GIMMICK_Z_MOVE));
        }
        return FALSE;
    }
    if (id == 3)
    {
        ExpectPrompt(0, 3, PLAZA_PROMPT_REPLACE, 2, 0, 0);
        EXPECT_EQ(gHostMailbox.session.prompts[1].requestId, 0);
        ExpectAccepted(1, 2);
        EXPECT_EQ(BotLegal(0, 3), HOST_OK);
        ExpectLegal(PLAZA_PROMPT_REPLACE, 0, 1, 0, sReplace, ARRAY_COUNT(sReplace));
        EXPECT_EQ(BotAction(0, 4, PLAZA_CHOICE_SWITCH, 1), HOST_STALE); // request 4 is not issued yet
        EXPECT_EQ(BotAction(0, 3, PLAZA_CHOICE_SWITCH, 1), HOST_OK);    // Lopunny
        return TRUE;
    }
    if (id == 4)
    {
        ExpectPrompt(0, 4, PLAZA_PROMPT_ACTION, 10, PLAZA_PROMPT_MEGA, 1);
        ExpectPrompt(1, 5, PLAZA_PROMPT_ACTION, 6, 0, 0);
        ExpectAccepted(3, 2);
        EXPECT_EQ(BotLegal(0, 4), HOST_OK);
        ExpectLegal(PLAZA_PROMPT_ACTION, PLAZA_PROMPT_MEGA, 2, 1, sTurn2Mega, ARRAY_COUNT(sTurn2Mega));
        EXPECT_EQ(BotAction(0, 4, PLAZA_CHOICE_MEGA, 2), HOST_OK); // Mega Evolve, then Close Combat
        // The row round05.json leaves out: seat 1's turn-2 request.
        EXPECT_EQ(BotLegal(1, 5), HOST_OK);
        if (s->variant == VARIANT_FORFEIT)
            EXPECT_EQ(BotAction(1, 5, PLAZA_CHOICE_FORFEIT, 0), HOST_OK);
        else
            BotDefault(1, 5);
        sBot.handled[1] = 5;
        return TRUE;
    }
    return FALSE;
}

// Forced states the drafted rentals cannot reach: seat 1 trapped with its first
// move disabled, and seat 0 with no PP left. The engine enumerates them itself.
static void StressTamper(void)
{
    if (sBot.s->variant != VARIANT_STRESS || gBattleResults.battleTurnCounter != 0)
        return;
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        const struct PlazaPrompt *p = &gPlazaExhibition.battle.prompts[seat];
        if (p->waiting && p->kind == PLAZA_PROMPT_ACTION && !sBot.tampered[seat])
        {
            sBot.tampered[seat] = TRUE;
            if (seat == 0)
            {
                for (u32 i = 0; i < MAX_MON_MOVES; i++)
                    gBattleMons[p->battler].pp[i] = 0;
            }
            else
            {
                gBattleMons[p->battler].volatiles.escapePrevention = TRUE;
                gBattleMons[p->battler].volatiles.disabledMove = gBattleMons[p->battler].moves[0];
            }
        }
    }
}

static bool32 StressRequest(u32 seat, u32 id)
{
    if (id == 1)
    {
        EXPECT_EQ(BotLegal(0, 1), HOST_OK);
        ExpectLegal(PLAZA_PROMPT_ACTION, 0, 1, 0, sStruggle, ARRAY_COUNT(sStruggle));
        EXPECT_EQ(BotAction(0, 1, PLAZA_CHOICE_MOVE, 0), HOST_INVALID);
        EXPECT_EQ(BotAction(0, 1, PLAZA_CHOICE_STRUGGLE, 0), HOST_OK);
        EXPECT_EQ(BotLegal(1, 2), HOST_OK);
        ExpectLegal(PLAZA_PROMPT_ACTION, PLAZA_PROMPT_TRAPPED, 1, 0, sTrappedDisabled, ARRAY_COUNT(sTrappedDisabled));
        EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_SWITCH, 1), HOST_INVALID); // trapped
        EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_MOVE, 0), HOST_INVALID);   // disabled
        EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_MOVE, 3), HOST_OK);
        sBot.handled[1] = 2;
        return TRUE;
    }
    if (!sBot.struggled && seat == 0)
    {
        sBot.struggled = TRUE;
        Test_MgbaPrintf("r05 NOTE seat0LastMove=%d struggle=%d", gLastMoves[gPlazaExhibition.battle.prompts[0].battler], MOVE_STRUGGLE);
        EXPECT_EQ(gLastMoves[gPlazaExhibition.battle.prompts[0].battler], MOVE_STRUGGLE);
    }
    return FALSE;
}

// The trainer sprites as the intro draws them, checked in VRAM: the opponent's
// front picture is START's look and the player's back picture is their own.
static EWRAM_DATA ALIGNED(4) u8 sFrontPic[TRAINER_PIC_SIZE] = {0};

static bool32 PortraitShown(u32 battler, enum TrainerPicID pic, bool32 front)
{
    const struct Sprite *sprite = &gSprites[gBattleStruct->trainerSlideSpriteIds[battler]];
    const u8 *vram = (const u8 *)OBJ_VRAM0 + TILE_SIZE_4BPP * sprite->oam.tileNum;
    const u16 *palette = front ? GetTrainerFrontPicPalette(pic) : GetTrainerBackPicPalette(pic);
    const void *pixels = front ? (const void *)sFrontPic : GetTrainerBackPicImage(pic)[0].data;

    return sprite->inUse && !sprite->invisible
        && memcmp(vram, pixels, TRAINER_PIC_SIZE) == 0
        && memcmp(&gPlttBufferUnfaded[OBJ_PLTT_ID(sprite->oam.paletteNum)], palette, PLTT_SIZE_4BPP) == 0;
}

static void WatchPortraits(void)
{
    if (sBot.s->variant == VARIANT_PORTRAIT && gBattleStruct != NULL
     && PortraitShown(1, PlazaPic(sBot.s->look), TRUE)
     && PortraitShown(0, PlazaPic(sBot.s->localLook), FALSE))
        sBot.portraits++;
}

static void HostBot(void)
{
    HostInterface_Update(); // the session as the engine left this frame
    WatchPortraits();
    StressTamper();
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        u32 id = gHostMailbox.session.prompts[seat].requestId;
        bool32 done;

        if (id == 0 || id == sBot.handled[seat])
            continue;
        sBot.handled[seat] = id;
        sBot.progress++;
        TraceSession();
        if (sBot.s->mode == PLAZA_MODE_PLAZA && id == 1)
            EXPECT_EQ(BotAction(1, 2, PLAZA_CHOICE_MOVE, 0), HOST_BAD_STATE); // the AI seat never prompts
        if (sBot.s->variant == VARIANT_STRESS)
            done = StressRequest(seat, id);
        else if (sBot.s->variant == VARIANT_PORTRAIT)
            done = seat == 1 && BotAction(1, id, PLAZA_CHOICE_FORFEIT, 0) == HOST_OK;
        else if (sBot.s->mode == PLAZA_MODE_DUEL)
            done = DuelRequest(seat, id);
        else
            done = FALSE;
        if (!done && gHostMailbox.session.prompts[seat].requestId == id)
        {
            EXPECT_EQ(BotLegal(seat, id), HOST_OK);
            BotDefault(seat, id);
        }
        if (gBattleResults.battleTurnCounter > 60)
            Test_ExitWithResult(TEST_RESULT_FAIL, SourceLine(0), ":Lr05 no outcome after 60 turns");
    }
}

static const u8 *LookName(u32 look)
{
    return ((const struct TrainerLook *)gTrainerLookTable.data)[look].name;
}

static void CB2_PlazaBattleTestEnd(void)
{
    const struct PlazaBattleScenario *s = sBot.s;
    const volatile struct HostSession *se = &gHostMailbox.session;
    u8 p[PLAZA_MATCH_SIZE];

    gTestRunnerFrameHook = NULL;
    HostInterface_Update();
    Test_MgbaPrintf("r05 END mode=%d variant=%d z=%d", s->mode, s->variant, s->z);
    TraceSession();
    EXPECT_EQ(se->inBattle, 0);
    EXPECT_EQ(se->prompts[0].requestId | se->prompts[1].requestId, 0);
    EXPECT_EQ(se->lastRequestId, gPlazaExhibition.battle.lastRequestId);
    if (s->variant == VARIANT_FORFEIT)
    {
        // r05_session_outcome_forfeit.bin, then ABORT after the outcome: no contest.
        EXPECT_EQ(se->outcome, PLAZA_OUTCOME_SIDE0);
        EXPECT_EQ(se->remaining[0], 3);
        EXPECT_EQ(se->remaining[1], 3);
        EXPECT_EQ(se->endReason, PLAZA_END_FORFEIT);
        EXPECT_EQ(se->turns, 2);
        EXPECT_EQ(se->lastRequestId, 5);
        ExpectAccepted(4, 5);
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_ABORT, MATCH_ID, PLAZA_ABORT_DISCONNECT, 0), HOST_OK);
        EXPECT_EQ(gHostMailbox.reply.payload[4], 1);
    }
    else if (s->variant == VARIANT_PORTRAIT)
    {
        Test_MgbaPrintf("e07 PORTRAIT mode=%d start look=%d front pic=%d %S | local look=%d back pic=%d %S | passes=%d",
                        s->mode, s->look, PlazaPic(s->look), LookName(s->look), s->localLook, PlazaPic(s->localLook),
                        LookName(s->localLook), sBot.portraits);
        EXPECT_GT(sBot.portraits, 0);
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_ABORT, MATCH_ID, PLAZA_ABORT_CANCEL, 0), HOST_OK);
        EXPECT_EQ(gPlazaExhibition.look, 0);
    }
    else
    {
        u32 outcome = se->outcome, wrong = outcome == PLAZA_OUTCOME_SIDE0 ? PLAZA_OUTCOME_SIDE1 : PLAZA_OUTCOME_SIDE0;
        EXPECT(outcome == PLAZA_OUTCOME_SIDE0 || outcome == PLAZA_OUTCOME_SIDE1 || outcome == PLAZA_OUTCOME_DRAW);
        EXPECT_EQ(se->endReason, PLAZA_END_KNOCKOUT);
        EXPECT(se->remaining[0] == 0 || se->remaining[1] == 0);
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_FINISH, MATCH_ID, wrong, 0), HOST_INVALID);
        EXPECT_EQ(Match(++sBot.seq, HOST_CMD_FINISH, MATCH_ID, outcome, 0), HOST_OK);
        EXPECT_EQ(BotAction(0, se->lastRequestId + 1, PLAZA_CHOICE_MOVE, 0), HOST_BAD_STATE); // the match is over
    }
    // FINISH or ABORT put the six rentals and the options back and cleared 28-63.
    EXPECT(!PlazaExhibitionActive());
    EXPECT_EQ(COUNT, PARTY_SIZE);
    EXPECT_EQ(se->outcome | se->lastAccepted[0] | se->lastAccepted[1] | se->lastRequestId, 0);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleStyle, 0);
    (void)p;
    // The field's return (ReturnToFieldLocal) resets the heap here, which is
    // what frees the parties every unrecorded battle saves (RecordedBattle_SaveParties).
    MoveSaveBlocks_ResetHeap();
    SetMainCallback2(CB2_TestRunner);
}

// No config override: CB2_InitBattle resets the heap for a battle that is not
// recorded, as this field battle is, so nothing the test allocates before it
// survives (the battle would reuse the block and teardown would free it twice).
static void PlazaBattle_SetUp(void *data)
{
    (void)data;
    SeedRng(0);
}

static void PlazaBattle_Run(void *data)
{
    const struct PlazaBattleScenario *s = data;
    struct RentalTeam team;
    struct PlazaWireTeam wire;
    u8 p[PLAZA_LINEUP_SIZE];

    memset(gBattleTestRunnerState, 0, sizeof(*gBattleTestRunnerState));
    gBattleTestRunnerState->data.turns = 1; // no TURNs: AfterLastTurn expects none
    memset(&sBot, 0, sizeof(sBot));
    sBot.s = s;
    sBot.seq = TRACE_SEQ;
    CheckInPreset(2, ATLAS);
    gHostMailbox.host.caps = HOST_CAPS; // 219
    gSaveBlock2Ptr->optionsBattleSceneOff = TRUE;
    gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_FAST;
    EXPECT_EQ(Lineup(++sBot.seq, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    LineupPayload(p, 1, 2, 1, 2, 5, NOVA);
    if (s->z)
    {
        // r05_cmd_lineup_nova_z.bin: rental 1 (Samurott-Hisui) holds Waterium Z.
        PlazaPreset(&team, NOVA);
        memset(team.name, 0, sizeof(team.name));
        team.name[0] = EOS;
        team.mons[1].item = ITEM_WATERIUM_Z;
        PlazaPackTeam(&wire, &team);
        memcpy(&p[PLAZA_LINEUP_TEAM], wire.bytes, sizeof(wire.bytes));
    }
    Send(++sBot.seq, HOST_CMD_LINEUP, p, PLAZA_LINEUP_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    if (s->variant == VARIANT_PORTRAIT)
    {
        const struct TrainerLook *own = &((const struct TrainerLook *)gTrainerLookTable.data)[s->localLook];
        gSaveBlock3Ptr->trainerLook = own->graphics + 1;
        EXPECT_EQ(PlazaLook(), s->localLook);
        DecompressDataWithHeaderWram(GetTrainerFrontPicData(PlazaPic(s->look)), sFrontPic);
    }
    MatchPayload(p, MATCH_ID, s->mode, 0);
    p[6] = s->look;
    Send(++sBot.seq, HOST_CMD_START, p, PLAZA_MATCH_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    EXPECT(PlazaExhibitionBattlePending());
    EXPECT_EQ(Match(++sBot.seq, HOST_CMD_FINISH, MATCH_ID, PLAZA_OUTCOME_SIDE0, 0), HOST_BAD_STATE); // unplayed
    EXPECT_EQ(BotLegal(0, 1), HOST_BAD_STATE); // the battle is not running yet
    gBattleOutcome = B_OUTCOME_WON; // left over from an earlier battle, as in the full suite
    PlazaExhibitionPrepareBattle(CB2_PlazaBattleTestEnd);
    EXPECT(PlazaBattleActive());
    gTestRunnerFrameHook = HostBot;
    SetMainCallback2(CB2_InitBattle);
}

static void PlazaBattle_TearDown(void *data)
{
    (void)data;
    gTestRunnerFrameHook = NULL;
    EndPlaza();
    TestFreeConfigData();
}

static bool32 PlazaBattle_CheckProgress(void *data)
{
    bool32 progress = sBot.progress != sBot.lastProgress;
    (void)data;
    sBot.lastProgress = sBot.progress;
    return progress;
}

// TestRunner_Battle_AfterLastTurn ends by calling the battle test's function
// for its THEN block; a NULL one jumps to 0 and restarts the ROM.
static void PlazaBattle_Then(void *results, const u32 i, struct BattlePokemon *player, struct BattlePokemon *opponent)
{
    (void)results, (void)i, (void)player, (void)opponent;
}

static const struct TestRunner sPlazaBattleRunner =
{
    .setUp = PlazaBattle_SetUp,
    .run = PlazaBattle_Run,
    .tearDown = PlazaBattle_TearDown,
    .checkProgress = PlazaBattle_CheckProgress,
};

#define PLAZA_BATTLE_TEST(_name, _mode, _z, _variant, ...) \
    static const struct PlazaBattleScenario CAT(sScenario, __LINE__) = \
    { \
        .battle = {.type = BATTLE_TEST_SINGLES, .function = {.singles = PlazaBattle_Then}}, \
        .mode = _mode, \
        .z = _z, \
        .variant = _variant, \
        __VA_ARGS__ \
    }; \
    __attribute__((section(".tests"), used)) static const struct Test CAT(sTest, __LINE__) = \
    { \
        .name = _name, \
        .filename = __FILE__, \
        .runner = &sPlazaBattleRunner, \
        .sourceLine = __LINE__, \
        .data = (void *)&CAT(sScenario, __LINE__), \
    }

PLAZA_BATTLE_TEST("Plaza battle duel: frozen trace through U-turn, a stale reply and Mega, then to a knockout", PLAZA_MODE_DUEL, FALSE, VARIANT_PLAY);
PLAZA_BATTLE_TEST("Plaza battle duel: seat 1 forfeits request 5, then ABORT is no contest", PLAZA_MODE_DUEL, FALSE, VARIANT_FORFEIT);
PLAZA_BATTLE_TEST("Plaza battle duel: Waterium Z lists Water Z-moves and Hydro Vortex is used once", PLAZA_MODE_DUEL, TRUE, VARIANT_PLAY);
PLAZA_BATTLE_TEST("Plaza battle duel: trapped, disabled and Struggle choices come from the battle state", PLAZA_MODE_DUEL, FALSE, VARIANT_STRESS);
PLAZA_BATTLE_TEST("Plaza battle Plaza mode: the local seat is prompted and seat 1 is the native AI", PLAZA_MODE_PLAZA, FALSE, VARIANT_PLAY);

// E07: START byte 6. Eight pairs cover every look once as the opponent's front and
// once as the player's own back picture; the last two are the same look on both sides.
#define PORTRAIT_TEST(_name, _mode, _look, _local) \
    PLAZA_BATTLE_TEST("Plaza battle portraits: " _name, _mode, FALSE, VARIANT_PORTRAIT, .look = _look, .localLook = _local)

PORTRAIT_TEST("Brendan faces Steven", PLAZA_MODE_DUEL, 0, 7);
PORTRAIT_TEST("May faces Wally", PLAZA_MODE_DUEL, 1, 6);
PORTRAIT_TEST("Red faces RS May", PLAZA_MODE_DUEL, 2, 5);
PORTRAIT_TEST("Leaf faces RS Brendan", PLAZA_MODE_DUEL, 3, 4);
PORTRAIT_TEST("RS Brendan faces Leaf", PLAZA_MODE_DUEL, 4, 3);
PORTRAIT_TEST("RS May faces Red", PLAZA_MODE_DUEL, 5, 2);
PORTRAIT_TEST("Wally faces May", PLAZA_MODE_DUEL, 6, 1);
PORTRAIT_TEST("Steven faces Brendan", PLAZA_MODE_DUEL, 7, 0);
PORTRAIT_TEST("Brendan faces Brendan", PLAZA_MODE_DUEL, 0, 0);
PORTRAIT_TEST("Steven faces Steven", PLAZA_MODE_DUEL, 7, 7);

TEST("Plaza match START takes looks 0 to 7 in byte 6 and refuses the rest and byte 7")
{
    u8 p[PLAZA_MATCH_SIZE];
    u32 seq = 10;

    CheckInAtlas(2);
    EXPECT_EQ(gTrainerLookTable.count, 8);
    EXPECT_EQ(Lineup(1, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    EXPECT_EQ(Lineup(2, 1, 2, 1, 2, 5, NOVA), HOST_OK);
    MatchPayload(p, MATCH_ID, PLAZA_MODE_DUEL, 0);
    for (u32 look = 8; look < 256; look++)
    {
        p[6] = look;
        Send(++seq, HOST_CMD_START, p, sizeof(p));
        EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    }
    p[6] = 3;
    p[7] = 1;
    Send(++seq, HOST_CMD_START, p, sizeof(p));
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    EXPECT(!PlazaExhibitionActive());
    p[7] = 0;
    for (u32 look = 0; look < 8; look++)
    {
        p[6] = look;
        Send(++seq, HOST_CMD_START, p, sizeof(p));
        EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
        EXPECT_EQ(gPlazaExhibition.look, look);
        EXPECT_EQ(Match(++seq, HOST_CMD_ABORT, MATCH_ID, PLAZA_ABORT_CANCEL, 0), HOST_OK);
        EXPECT_EQ(gPlazaExhibition.look, 0);
        EXPECT_EQ(Lineup(++seq, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
        EXPECT_EQ(Lineup(++seq, 1, 2, 1, 2, 5, NOVA), HOST_OK);
    }
    EndPlaza();
}

TEST("Plaza battle co-op from START has no native battle: no prompts, and FINISH ends it")
{
    u8 p[PLAZA_LEGAL_SIZE] = {0};

    CheckInAtlas(2);
    gHostMailbox.host.caps = HOST_CAPS;
    EXPECT_EQ(Lineup(24, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    EXPECT_EQ(Lineup(25, 1, 2, 1, 2, 5, NOVA), HOST_OK);
    EXPECT_EQ(Match(26, HOST_CMD_START, MATCH_ID, PLAZA_MODE_COOP, 0), HOST_OK);
    EXPECT(!PlazaExhibitionBattlePending());
    PutU32(p, MATCH_ID);
    PutU32(p + 4, 1);
    Send(27, HOST_CMD_LEGAL, p, PLAZA_LEGAL_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    EXPECT_EQ(Match(28, HOST_CMD_FINISH, MATCH_ID, PLAZA_OUTCOME_SIDE1, 0), HOST_OK);
    EndPlaza();
}

TEST("Plaza battle commands need bit 4 and check payload before state")
{
    u8 p[PLAZA_ACTION_SIZE] = {0};

    CheckInAtlas(2);
    PutU32(p, MATCH_ID);
    PutU32(p + 4, 1);
    p[9] = PLAZA_CHOICE_MOVE;
    Send(30, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE); // caps 203
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    gHostMailbox.host.caps = HOST_CAPS;
    Send(31, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE - 1);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_LENGTH);
    p[10] = 4; // move slot out of range
    Send(32, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    p[10] = 0;
    p[11] = 1; // target must be 0 in singles
    Send(33, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    p[11] = 0;
    p[9] = PLAZA_CHOICE_FORFEIT + 1;
    Send(34, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_INVALID);
    p[9] = PLAZA_CHOICE_FORFEIT;
    Send(35, HOST_CMD_ACTION, p, PLAZA_ACTION_SIZE); // no match
    EXPECT_EQ(gHostMailbox.reply.status, HOST_BAD_STATE);
    EXPECT(!PlazaBattleActive());
    EndPlaza();
}

// Sync 06 gate guard. A staged lineup or a match owns the party: the gate gives 3
// and checks nothing out, the desks open nothing, and a desk left open closes.
// FINISH or ABORT releases the gate. Desk numbers are plaza_menu.h's services.
#define DESK_GEAR 2
#define DESK_SAVE_TEAM 12
#define DESK_EXIT_GATE 13

static u32 Gate(void)
{
    gSpecialVar_Result = 0xFF;
    PlazaGate();
    return gSpecialVar_Result;
}

static u32 ActiveTasks(void)
{
    u32 n = 0;
    for (u32 i = 0; i < NUM_TASKS; i++)
        n += gTasks[i].isActive;
    return n;
}

// ShowPlazaMenu as a desk or the gate script calls it, then one frame of tasks:
// a refused or finished call leaves no task; an open menu leaves its key task.
static u32 Desk(u32 service)
{
    gSpecialVar_0x8004 = service;
    gSpecialVar_Result = 0xFF;
    ShowPlazaMenu();
    RunTasks();
    return gSpecialVar_Result;
}

static void ExpectGateHeld(const struct Pokemon *party, u32 count, const struct CheckInBox *box)
{
    EXPECT_EQ(Gate(), 3);
    EXPECT_EQ(Desk(DESK_EXIT_GATE), FALSE);
    EXPECT_EQ(Desk(DESK_SAVE_TEAM), FALSE);
    EXPECT_EQ(Desk(DESK_GEAR), FALSE);
    EXPECT_EQ(ActiveTasks(), 0);
    EXPECT(PlazaActive());
    EXPECT_EQ(COUNT, count);
    EXPECT_EQ(memcmp(PARTY, party, count * sizeof(*party)), 0);
    EXPECT_EQ(memcmp(&BOX, box, sizeof(*box)), 0);
}

TEST("Plaza gate refuses check-out and the desks from LINEUP until FINISH or ABORT")
{
    struct Pokemon originals[PARTY_SIZE], rentals[PARTY_SIZE], match[PARTY_SIZE];
    struct CheckInBox box;

    CheckInAtlas(2);
    memcpy(originals, BOX.party, sizeof(originals));
    memcpy(rentals, PARTY, sizeof(rentals));
    box = BOX;
    EXPECT_EQ(Gate(), 1);
    // One lineup, then both, then the match: the gate holds throughout.
    EXPECT_EQ(Lineup(1, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    ExpectGateHeld(rentals, PARTY_SIZE, &box);
    EXPECT_EQ(Lineup(2, 1, 2, 1, 2, 5, 1), HOST_OK);
    ExpectGateHeld(rentals, PARTY_SIZE, &box);
    EXPECT_EQ(Match(3, HOST_CMD_START, 7, PLAZA_MODE_PLAZA, 0), HOST_OK);
    EXPECT_EQ(COUNT, PLAZA_PICKS);
    memcpy(match, PARTY, sizeof(match));
    ExpectGateHeld(match, PLAZA_PICKS, &box);
    EXPECT_EQ(gPlazaExhibition.state, PLAZA_EXHIBITION_ACTIVE);
    EXPECT_EQ(gPlazaExhibition.partyCount, PARTY_SIZE);
    // FINISH puts the rentals back and releases the gate.
    EXPECT_EQ(Match(4, HOST_CMD_FINISH, 7, PLAZA_OUTCOME_SIDE0, 0), HOST_OK);
    EXPECT_EQ(COUNT, PARTY_SIZE);
    EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
    EXPECT_EQ(Gate(), 1);
    // ABORT releases it too: staged only, then mid-match.
    EXPECT_EQ(Lineup(5, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    ExpectGateHeld(rentals, PARTY_SIZE, &box);
    EXPECT_EQ(Match(6, HOST_CMD_ABORT, 0, PLAZA_ABORT_CANCEL, 0), HOST_OK);
    EXPECT_EQ(Gate(), 1);
    EXPECT_EQ(StartAtlasNova(7, 8), HOST_OK);
    memcpy(match, PARTY, sizeof(match));
    ExpectGateHeld(match, PLAZA_PICKS, &box);
    EXPECT_EQ(Match(10, HOST_CMD_ABORT, 8, PLAZA_ABORT_DISCONNECT, 0), HOST_OK);
    EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
    EXPECT_EQ(Gate(), 1);
    // Released: the gate checks out the two originals.
    EXPECT_EQ(Desk(DESK_EXIT_GATE), TRUE);
    EXPECT(!PlazaActive());
    EXPECT_EQ(COUNT, 2);
    EXPECT_EQ(memcmp(PARTY, originals, 2 * sizeof(*originals)), 0);
    EXPECT_EQ(Gate(), 0);
    EndPlaza();
}

TEST("Plaza desk left open when a lineup arrives closes without touching the party")
{
    static const struct BgTemplate bg = {.bg = 0, .mapBaseIndex = 31};
    struct Pokemon rentals[PARTY_SIZE];

    ResetBgsAndClearDma3BusyFlags(FALSE);
    InitBgsFromTemplates(0, &bg, 1);
    SetDefaultFontsPointer();
    InitStandardTextBoxWindows();
    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetAllPicSprites();
    CheckInAtlas(2);
    memcpy(rentals, PARTY, sizeof(rentals));
    EXPECT_EQ(Desk(DESK_GEAR), FALSE);
    EXPECT_EQ(ActiveTasks(), 1); // the menu is open and waits for keys
    EXPECT_EQ(Lineup(1, 0, 4, 3, 0, 5, ATLAS), HOST_OK);
    gSpecialVar_Result = 0xFF;
    gMain.newKeys = gMain.newAndRepeatedKeys = A_BUTTON;
    RunTasks();
    gMain.newKeys = gMain.newAndRepeatedKeys = 0;
    ClearDma3Requests();
    ClearSpriteCopyRequests();
    EXPECT_EQ(gSpecialVar_Result, FALSE);
    EXPECT_EQ(ActiveTasks(), 0);
    EXPECT_EQ(memcmp(PARTY, rentals, sizeof(rentals)), 0);
    EXPECT_EQ(Match(2, HOST_CMD_ABORT, 0, PLAZA_ABORT_CANCEL, 0), HOST_OK);
    EXPECT_EQ(Gate(), 1);
    EndPlaza();
    FreeAllOverworldWindowBuffers();
}
