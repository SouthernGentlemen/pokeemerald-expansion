#ifndef GUARD_PLAZA_H
#define GUARD_PLAZA_H

#define PLAZA_TEAMS 6
#define PLAZA_NAME 10
// Stable, pointer-free rental template. The build exports this exact format to the World.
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
#endif
