#ifndef GUARD_PLAZA_EXHIBITION_H
#define GUARD_PLAZA_EXHIBITION_H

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

// START: u32 matchId (nonzero), u8 mode, u8 localSide, u8 pad[2].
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

struct PlazaExhibition
{
    u8 state, mode, localSide, staged; // staged: bit per side
    u32 matchId;
    struct PlazaLineup sides[PLAZA_SIDES];
    // The pre-match state, checked by `checksum` before it is put back.
    struct Pokemon party[PARTY_SIZE];
    struct Bag bag;
    u32 money;
    u8 partyCount, battleStyle, battleSceneOff, reserved;
    u32 checksum;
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
#endif

#endif // GUARD_PLAZA_EXHIBITION_H
