#ifndef GUARD_CONSTANTS_PLAZA_H
#define GUARD_CONSTANTS_PLAZA_H

// Battle Plaza rules shared by the engine, the event scripts and the host
// catalog (tools/host/host_catalog.py). Plain values only: assembly includes this.

// Native save schema of struct PlazaSave and struct CheckInBox. It is build
// metadata, published in the catalog, and is not stored in the save: no old
// save has been shown to hold zero in a padding byte. Bump it whenever a
// persisted meaning or layout changes, even at equal size (a reused rental ID,
// a moved field, a value with a new meaning), and record the change below for a
// fresh save namespace decision. Appending a rental or preset keeps the schema.
//   0  Baseline: the Plaza save layout of E01 (rentals 0-21, presets 0-5).
#define PLAZA_SAVE_SCHEMA 0

// Exhibition format: level 100 singles from six rentals; the opponent bans one
// and each side picks three in order, the first pick leading.
#define PLAZA_SINGLES 1
#define PLAZA_LEVEL   100
#define PLAZA_RENTALS 6
#define PLAZA_BANS    1
#define PLAZA_PICKS   3

// LittlerootTown_TestArea is split by row. The court, rows 0 to
// PLAZA_LOBBY_Y - 1, holds checked-in rentals across the full map width; the
// lobby from PLAZA_LOBBY_Y down holds the player's own party.
#define PLAZA_LOBBY_Y       17
#define PLAZA_COURT_ENTRY_X 15
#define PLAZA_COURT_ENTRY_Y 16
#define PLAZA_LOBBY_ENTRY_X 15
#define PLAZA_LOBBY_ENTRY_Y 19

#endif // GUARD_CONSTANTS_PLAZA_H
