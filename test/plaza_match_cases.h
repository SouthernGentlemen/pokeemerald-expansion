// E04 exhibition steps shared by test/plaza_match.c and tools/host/host_catalog.py
// --fixtures. Keep each X(...) on one line with numeric values.
//
// The steps run in order, step n with command seq n, from the E03 `start` row:
// the Atlas preset staged and checked in on the court entry, Zigzagoon and
// Wurmple (level 5) in the Check-in Box. Atlas is side 0 (host) and Nova side 1
// (guest). Each LINEUP carries preset `f` as a v1 team with an empty name, 0xFF
// then nine zero bytes, and two zero pad bytes; the engine compares only the
// 168 build bytes with the checked-in team.
//   cmd 32 LINEUP  a side, b ban (the opponent's slot), c d e picks, f preset
//   cmd 33 START   a matchId, b mode (1 duel, 2 co-op, 3 Plaza), c localSide
//   cmd 34 FINISH  a matchId, b outcome (1 side 0 won, 2 side 1 won, 3 draw)
//   cmd 35 ABORT   a matchId (0 for any), b reason (1 cancel, 2 disconnect, 3 timeout)
// battle is gMain.inBattle during the step. status is the reply status (0 OK,
// 3 bad state, 4 invalid, 5 stale), followed by the reply length and its first
// 12 payload bytes; the rest of the reply payload is zero.
// X(name, battle, cmd, a, b, c, d, e, f, status, len, r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11)
#define PLAZA_MATCH_STEPS(X) \
    X(start_unstaged, 0, 33, 1, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_repeated_pick, 0, 32, 0, 4, 3, 3, 5, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_pick_range, 0, 32, 0, 4, 3, 0, 6, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_ban_range, 0, 32, 1, 6, 1, 2, 5, 1, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_side_range, 0, 32, 2, 4, 3, 0, 5, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_atlas, 0, 32, 0, 4, 3, 0, 5, 0, 0, 8, 0, 1, 3, 0, 15, 4, 0, 0, 0, 0, 0, 0) \
    X(lineup_nova_bans_pick, 0, 32, 1, 3, 1, 2, 5, 1, 0, 8, 1, 3, 7, 9, 5, 3, 0, 0, 0, 0, 0, 0) \
    X(start_banned_pick, 0, 33, 1, 3, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_nova, 0, 32, 1, 2, 1, 2, 5, 1, 0, 8, 1, 3, 7, 9, 5, 2, 0, 0, 0, 0, 0, 0) \
    X(lineup_orion_local, 0, 32, 0, 4, 3, 0, 5, 2, 0, 8, 0, 3, 8, 12, 10, 4, 0, 0, 0, 0, 0, 0) \
    X(start_stale_build, 0, 33, 1, 3, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(lineup_atlas_again, 0, 32, 0, 4, 3, 0, 5, 0, 0, 8, 0, 3, 3, 0, 15, 4, 0, 0, 0, 0, 0, 0) \
    X(start_mode_range, 0, 33, 1, 4, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(start_zero_id, 0, 33, 0, 3, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(start_plaza, 0, 33, 1, 3, 0, 0, 0, 0, 0, 12, 1, 0, 0, 0, 3, 0, 3, 3, 3, 7, 0, 0) \
    X(lineup_during_match, 0, 32, 0, 4, 3, 0, 5, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(start_during_match, 0, 33, 2, 3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(finish_in_battle, 1, 34, 1, 1, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(abort_in_battle, 1, 35, 1, 1, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(finish_stale_id, 0, 34, 2, 1, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(finish_match, 0, 34, 1, 1, 0, 0, 0, 0, 0, 8, 1, 0, 0, 0, 1, 6, 2, 0, 0, 0, 0, 0) \
    X(finish_repeated, 0, 34, 1, 1, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(abort_idle, 0, 35, 1, 1, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 6, 2, 1, 0, 0, 0, 0) \
    X(lineup_atlas_rematch, 0, 32, 0, 4, 3, 0, 5, 0, 0, 8, 0, 1, 3, 0, 15, 4, 0, 0, 0, 0, 0, 0) \
    X(lineup_nova_rematch, 0, 32, 1, 2, 1, 2, 5, 1, 0, 8, 1, 3, 7, 9, 5, 2, 0, 0, 0, 0, 0, 0) \
    X(start_duel, 0, 33, 2, 1, 0, 0, 0, 0, 0, 12, 2, 0, 0, 0, 1, 0, 3, 3, 3, 7, 0, 0) \
    X(abort_stale_id, 0, 35, 3, 2, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(abort_match, 0, 35, 2, 2, 0, 0, 0, 0, 0, 8, 2, 0, 0, 0, 1, 6, 2, 2, 0, 0, 0, 0) \
    X(abort_repeated, 0, 35, 2, 2, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 6, 2, 2, 0, 0, 0, 0)

// Session rows, match_<name>.bin (128 bytes, seq 2), at the court entry (15, 16)
// on MAP_LITTLEROOT_TOWN_TEST_AREA, read after step `after` (1-based). Bytes 0-15
// are the E03 fields; 16-24 are the exhibition fields, zero while no lineup is
// staged and no match is active.
// X(name, after, plazaActive, plazaDirty, checkInCount, partyCount, inBattle, staged, exhibition, mode, localSide, stagedMask, matchId, opponentCount)
#define PLAZA_MATCH_SESSIONS(X) \
    X(ready, 1, 1, 0, 2, 6, 0, 1, 0, 0, 0, 0, 0, 0) \
    X(staged, 12, 1, 0, 2, 6, 0, 1, 1, 0, 0, 3, 0, 0) \
    X(start, 15, 1, 0, 2, 3, 0, 1, 2, 3, 0, 3, 1, 3) \
    X(battle, 19, 1, 0, 2, 3, 1, 1, 2, 3, 0, 3, 1, 3) \
    X(finish, 21, 1, 0, 2, 6, 0, 1, 0, 0, 0, 0, 0, 0) \
    X(duel, 26, 1, 0, 2, 3, 0, 1, 2, 1, 0, 3, 2, 3) \
    X(abort, 28, 1, 0, 2, 6, 0, 1, 0, 0, 0, 0, 0, 0)

// The same draft from the guest side, in its own run with command seq 1..n from
// the Nova preset staged and checked in on the court entry (Zigzagoon and
// Wurmple in the Check-in Box). Nova is side 1 and the local side, so START's
// leads are [Nova's lead, Atlas's lead] and FINISH's outcome stays absolute
// (2 = side 1 won). The columns are those of PLAZA_MATCH_STEPS.
#define PLAZA_MATCH_GUEST_STEPS(X) \
    X(guest_lineup_atlas, 0, 32, 0, 4, 3, 0, 5, 0, 0, 8, 0, 1, 3, 0, 15, 4, 0, 0, 0, 0, 0, 0) \
    X(guest_lineup_nova, 0, 32, 1, 2, 1, 2, 5, 1, 0, 8, 1, 3, 7, 9, 5, 2, 0, 0, 0, 0, 0, 0) \
    X(guest_start_wrong_side, 0, 33, 3, 1, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) \
    X(guest_start_duel, 0, 33, 3, 1, 1, 0, 0, 0, 0, 12, 3, 0, 0, 0, 1, 1, 3, 3, 7, 3, 0, 0) \
    X(guest_finish_local_won, 0, 34, 3, 2, 0, 0, 0, 0, 0, 8, 3, 0, 0, 0, 2, 6, 2, 0, 0, 0, 0, 0)

// Session rows of that run, match_<name>.bin, with the columns of PLAZA_MATCH_SESSIONS.
#define PLAZA_MATCH_GUEST_SESSIONS(X) \
    X(guest_staged, 2, 1, 0, 2, 6, 0, 1, 1, 0, 0, 3, 0, 0) \
    X(guest_start, 4, 1, 0, 2, 3, 0, 1, 2, 1, 1, 3, 3, 3) \
    X(guest_finish, 5, 1, 0, 2, 6, 0, 1, 0, 0, 0, 0, 0, 0)
