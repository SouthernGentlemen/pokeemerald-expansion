#ifndef GUARD_PLAZA_EXHIBITION_H
#define GUARD_PLAZA_EXHIBITION_H

#include "main.h"
#include "plaza_transport.h"

// Native exhibition lifecycle, E04. A match runs inside a Plaza check-in: the
// six rentals are in the party and the originals are in the Check-in Box. Each
// side sends a LINEUP (its locked six-rental build, the opponent slot it bans
// and its three ordered picks); START checks both sides against each other and
// against the checked-in build, saves the pre-match party, bag, money and
// battle options, and builds the two temporary battle parties with PlazaCreate.
// FINISH and ABORT put the six pre-match rentals back; only checkout or
// recovery off the court returns the adventure party. The match lives in EWRAM
// alone, never in the save or the Check-in Box: a reset ends it, and a save
// written during it stores the pre-match party. Only host and test builds link
// this (src/plaza_match.h, included by src/plaza.c).

// LINEUP command, little-endian, len PLAZA_LINEUP_SIZE.
#define PLAZA_LINEUP_SIDE  0 // u8 0 host, 1 guest
#define PLAZA_LINEUP_BAN   1 // u8 the opponent's slot this side bans
#define PLAZA_LINEUP_PICKS 2 // u8[PLAZA_PICKS] own slots, distinct, the lead first
#define PLAZA_LINEUP_PAD   5 // u8[3], zero
#define PLAZA_LINEUP_TEAM  8 // the side's v1 team record (plaza_transport.h)
#define PLAZA_LINEUP_SIZE  (PLAZA_LINEUP_TEAM + PLAZA_WIRE_TEAM_SIZE)

// START: u32 matchId (nonzero), u8 mode, u8 localSide, u8 look, u8 pad.
// look (E07) is the opponent's index in the catalog's looks, as in FIELD_START; 0 is Brendan.
// FINISH: u32 matchId, u8 outcome, u8 pad[3].
// ABORT: u32 matchId (0 for whichever is active), u8 reason, u8 pad[3].
#define PLAZA_MATCH_SIZE 8

#define PLAZA_SIDES 2

enum PlazaMode
{
    PLAZA_MODE_NONE,
    PLAZA_MODE_DUEL,  // two players, one per side
    PLAZA_MODE_COOP,  // players share a side; E05 assigns the controllers
    PLAZA_MODE_PLAZA, // the local side against a native opponent
    PLAZA_MODE_COUNT,
};

enum PlazaOutcome
{
    PLAZA_OUTCOME_NONE,
    PLAZA_OUTCOME_SIDE0,
    PLAZA_OUTCOME_SIDE1,
    PLAZA_OUTCOME_DRAW,
    PLAZA_OUTCOME_COUNT,
};

enum PlazaAbortReason
{
    PLAZA_ABORT_NONE,
    PLAZA_ABORT_CANCEL,
    PLAZA_ABORT_DISCONNECT,
    PLAZA_ABORT_TIMEOUT,
    PLAZA_ABORT_COUNT,
};

enum PlazaExhibitionState
{
    PLAZA_EXHIBITION_NONE,
    PLAZA_EXHIBITION_STAGING,
    PLAZA_EXHIBITION_ACTIVE,
};

struct PlazaLineup
{
    struct RentalTeam team;
    u8 ban, picks[PLAZA_PICKS];
};

// E05 battle decisions (HOST_CAP_BATTLE, bit 4). Seats are absolute sides;
// battle slots 0-2 follow LINEUP pick order with the lead at 0.
#define PLAZA_LEGAL_MAX 16
#define PLAZA_LEGAL_SIZE 12  // LEGAL: matchId u32, requestId u32, seat u8, pad u8[3]
#define PLAZA_ACTION_SIZE 16 // ACTION: matchId u32, requestId u32, seat, type, arg, target, pad u8[4]

enum PlazaPromptKind
{
    PLAZA_PROMPT_NONE,
    PLAZA_PROMPT_ACTION,
    PLAZA_PROMPT_REPLACE,
};

#define PLAZA_PROMPT_MEGA    (1 << 0)
#define PLAZA_PROMPT_Z       (1 << 1)
#define PLAZA_PROMPT_TRAPPED (1 << 2)

enum PlazaChoice
{
    PLAZA_CHOICE_NONE,
    PLAZA_CHOICE_MOVE,
    PLAZA_CHOICE_MEGA,
    PLAZA_CHOICE_Z,
    PLAZA_CHOICE_SWITCH,
    PLAZA_CHOICE_STRUGGLE,
    PLAZA_CHOICE_FORFEIT, // never listed
    PLAZA_CHOICE_COUNT,
};

enum PlazaEndReason
{
    PLAZA_END_NONE,
    PLAZA_END_KNOCKOUT,
    PLAZA_END_FORFEIT,
};

enum PlazaBattlePhase
{
    PLAZA_BATTLE_NONE,    // no battle for this match (caps without bit 4, or before START)
    PLAZA_BATTLE_PENDING, // START accepted with bit 4; the field starts it when the player is free
    PLAZA_BATTLE_RUNNING, // from the start transition until the battle returns
    PLAZA_BATTLE_DONE,    // the outcome is recorded
};

struct PlazaPrompt
{
    u32 requestId;           // 0 while no prompt is open
    u8 kind, count, flags, active;
    u16 turn;                // battleTurnCounter + 1 when the prompt opened
    u8 waiting;              // the engine asked this seat and no ID is assigned yet
    u8 pending;              // the controller request held for the host (CONTROLLER_CHOOSE*)
    u8 answered;             // an ACTION was accepted and the controller has not answered yet
    u8 followUp;             // the next engine request answered from the same ACTION
    u8 battler, choice, arg, pad;
    u8 legal[PLAZA_LEGAL_MAX][2];
};

struct PlazaBattle
{
    u8 phase, outcome, remaining[PLAZA_SIDES];
    u8 endReason, forfeit, native, pad; // forfeit: seat + 1 once accepted; native: bit-4 rules for this match
    u16 turns, reserved;
    u32 lastRequestId;
    u32 lastAccepted[PLAZA_SIDES];
    struct PlazaPrompt prompts[PLAZA_SIDES];
};

// E05 field matches (FIELD_LEAD 0x0024, FIELD_START 0x0025). No check-in: each
// seat's lead is its trainer's first healthy non-egg, as a 28-byte record.
#define PLAZA_LEAD_SIZE 28 // personality u32, IVs u32, species u16, moves u16[4], level, ability slot, friendship, EVs[6], nature
#define PLAZA_FIELD_LEAD_REPLY 32
#define PLAZA_FIELD_NAME 8 // game charset, EOS-padded
#define PLAZA_FIELD_START_SIZE (8 + PLAZA_LEAD_SIZE + PLAZA_FIELD_NAME) // matchId, mode, localSide, look, pad, lead, name
#define PLAZA_FIELD_START_REPLY 16
#define PLAZA_CPU_PAIRS 6

struct PlazaField
{
    u8 on, seatsAlive, cpuPair, localSlot;
    u8 look, pad[3];
    u8 name[PLAZA_FIELD_NAME];
    u8 leads[PLAZA_SIDES][PLAZA_LEAD_SIZE]; // by seat
};

struct PlazaExhibition
{
    u8 state, mode, localSide, staged; // staged: bit per side
    u8 look, pad[3];                   // the opponent's look from START (E07); 0 elsewhere
    u32 matchId;
    struct PlazaBattle battle;
    struct PlazaLineup sides[PLAZA_SIDES];
    // The pre-match state, checked by `checksum` before it is put back.
    struct Pokemon party[PARTY_SIZE];
    struct Bag bag;
    u32 money;
    u8 partyCount, battleStyle, battleSceneOff, reserved;
    u32 checksum;
    struct PlazaField field; // field matches only; zero for Plaza
};

#if PLAZA_EXPORTS
extern struct PlazaExhibition gPlazaExhibition;

// Command handlers for host_interface.c: each returns an enum HostStatus and
// changes nothing unless it returns HOST_OK.
u32 PlazaExhibitionLineup(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaExhibitionStart(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaExhibitionFinish(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaExhibitionAbort(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaExhibitionChecksum(void);

// Engine hooks. PlazaExhibitionHold keeps a match's temporary party on the
// court (TRUE) or ends the match and puts the six rentals back (FALSE).
bool32 PlazaExhibitionActive(void);
bool32 PlazaExhibitionHold(bool32 onCourt);
const struct Pokemon *PlazaExhibitionSavedParty(u8 *count);

// E05. The host caps negotiated for the command being handled (host_interface.c sets them).
void PlazaExhibitionSetCaps(u32 caps);
u32 PlazaExhibitionLegal(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaExhibitionAction(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaFieldLead(const u8 *payload, u8 *reply, u16 *replyLen);
u32 PlazaFieldStart(const u8 *payload, u8 *reply, u16 *replyLen);
// The CPU pair a co-op match faces (matchId mod PLAZA_CPU_PAIRS), for tests.
#if TESTING
void PlazaFieldCpuPair(u32 index, u16 *species, const u16 **moves);
#endif
// E08, for the host's view: the state checks of FIELD_START and LINEUP, by themselves.
bool32 PlazaFieldMatchReady(void);
bool32 PlazaCourtReady(void);
bool32 PlazaFieldBattle(void); // TRUE inside a field match's battle

// The one battle start path, for the field and for automated scenarios: set the
// battle up (the caller then runs CB2_InitBattle) and return through `after` once
// the outcome is recorded.
bool32 PlazaExhibitionBattlePending(void);
void PlazaExhibitionPrepareBattle(MainCallback after);
void BattleSetup_StartPlazaExhibition(void); // battle_setup.c: the field transition
// TRUE only inside an exhibition battle: every engine override checks this.
bool32 PlazaBattleActive(void);
// BattleMainCB1 calls this before the engine each frame: request IDs, forfeits.
void PlazaBattleFrame(void);
// Controllers hand the three choice requests of a host seat to the exhibition.
bool32 PlazaBattleTakeCommand(u32 battler);
// battle_main.c: jump straight to the end-of-battle handler for gBattleOutcome.
void PlazaBattleEndNow(void);
#endif

#endif // GUARD_PLAZA_EXHIBITION_H
