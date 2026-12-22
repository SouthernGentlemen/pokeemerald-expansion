#ifndef GUARD_PLAZA_H
#define GUARD_PLAZA_H

#include "constants/plaza.h"

#define PLAZA_TEAMS 6
#define PLAZA_NAME 10

// Host and test builds also export the tables that src/host_catalog.c describes.
#if (defined(HOST_INTERFACE) && HOST_INTERFACE) || TESTING
#define PLAZA_EXPORTS 1
#else
#define PLAZA_EXPORTS 0
#endif

// Native save records, schema PLAZA_SAVE_SCHEMA (constants/plaza.h). SaveBlock3
// stores these exact layouts and plaza.c asserts every offset. They are also the
// engine's in-memory form; the host never reads or writes them directly, only the
// transport records in plaza_transport.h, through explicit pack and unpack.
// `set` is a rental ID and indexes gPlazaSets. Rental and preset IDs are
// append-only and never reassigned: tools/host/plaza_ids.json is the ledger.
struct Rental
{
    u16 item, moves[4];
    u8 set, nature, ability, ev[6], iv[6], reserved;
};
struct RentalTeam
{
    struct Rental mons[PARTY_SIZE];
    u8 name[PLAZA_NAME];
};
struct PlazaSave
{
    struct RentalTeam current, slots[PLAZA_TEAMS];
    u8 active, dirty;
};
extern const struct Rental gPlazaSets[];
extern const u16 gPlazaSpecies[];
extern const u8 gPlazaTeams[PLAZA_TEAMS][PARTY_SIZE];
bool32 PlazaActive(void);
bool32 PlazaValid(const struct Rental *r);
bool32 PlazaCheckIn(const struct RentalTeam *team);
bool32 PlazaCheckOut(void);
void PlazaCreate(struct Pokemon *mon, const struct Rental *r);
void PlazaRecover(void);
void PlazaPreset(struct RentalTeam *team, u32 index);
void ShowPlazaMenu(void);
void PlazaGate(void);
u32 PlazaLook(void);
enum TrainerPicID PlazaPic(u32 look);

#if TESTING
// The rules PlazaValid applies, one at a time, for the catalog digest test.
u32 PlazaItemCounter(u32 item);
bool32 PlazaLegalMove(u32 set, u32 move);
#endif

#if PLAZA_EXPORTS
// E05 engine hooks (src/plaza_battle.h). Engine files call them through
// PLAZA_HOOK on an existing line, so the standalone cartridge keeps every
// line number its asserts embed and compiles none of this.
struct Trainer;
bool32 PlazaBattleActive(void);
void PlazaBattleFrame(void);
bool32 PlazaBattleTakeCommand(u32 battler);
const struct Trainer *PlazaBattleTrainer(u16 trainerId);
bool32 PlazaExhibitionBattlePending(void);
void BattleSetup_StartPlazaExhibition(void);
void PlazaBattleEndNow(void);
bool32 PlazaFieldBattle(void);
#define PLAZA_HOOK(...) __VA_ARGS__
#else
#define PLAZA_HOOK(...)
#endif

#endif
