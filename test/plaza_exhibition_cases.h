// Exhibition snapshots shared by test/plaza_catalog.c and tools/host/host_catalog.py
// --fixtures, which writes each row as one host mailbox region with seq 2 (any
// stable, even sequence number). Keep each X(...) on one line with numeric values.
//
// Session rows, session_<name>.bin (128 bytes), on MAP_LITTLEROOT_TOWN_TEST_AREA.
// The test runs them in order from a two-mon party (Zigzagoon and Wurmple at
// level 5) with the Atlas preset staged through HOST_CMD_STAGE_TEAM:
//   lobby_ready   Atlas staged, original party, at the lobby entry
//   start         PlazaCheckIn of the staged team, at the court entry
//   battle        the same during a battle
//   finish        PlazaCheckOut, at the lobby entry
//   abort_resume  checked in again; a reset on a court row keeps the rentals
//   abort_return  a reset on a lobby row returns the original party
// A reset clears EWRAM, so the staged team and the command region are gone.
// X(name, x, y, plazaActive, plazaDirty, checkInCount, partyCount, inBattle, staged)
#define PLAZA_EXHIBITION_CASES(X) \
    X(lobby_ready, 15, 19, 0, 0, 0, 2, 0, 1) \
    X(start, 15, 16, 1, 0, 2, 6, 0, 1) \
    X(battle, 15, 16, 1, 0, 2, 6, 1, 1) \
    X(finish, 15, 19, 0, 0, 0, 2, 0, 1) \
    X(abort_resume, 15, 16, 1, 0, 2, 6, 0, 0) \
    X(abort_return, 15, 19, 0, 0, 0, 2, 0, 0)

// Appearance rows, appearance_<name>.bin (64 bytes). look is the stylist's look
// order, which sets trainerLook to that look's graphicsId + 1, or 255 for the
// story pair (trainerLook 0). The stylist sets alternate when the look's gender
// differs from the story gender.
// X(name, look, storyGender, alternate)
#define PLAZA_APPEARANCE_CASES(X) \
    X(original_male, 255, 0, 0) \
    X(original_alternate, 255, 0, 1) \
    X(stylist_steven, 7, 0, 0)
