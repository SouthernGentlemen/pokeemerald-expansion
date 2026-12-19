#ifndef GUARD_PLAZA_TRANSPORT_H
#define GUARD_PLAZA_TRANSPORT_H

// Plaza transport records, v1: the bytes a host stages with HOST_CMD_STAGE_TEAM
// and the catalog and fixtures describe. Little-endian, with fixed offsets that
// depend on neither the compiler nor the save layout. Padding must be zero and a
// team name must hold EOS. Only host-enabled and test builds link these
// (src/plaza_transport.c): the standalone cartridge has no transport.

#define PLAZA_WIRE_RENTAL_ITEM     0  // u16 item ID
#define PLAZA_WIRE_RENTAL_MOVES    2  // u16[MAX_MON_MOVES] move IDs
#define PLAZA_WIRE_RENTAL_SET      10 // u8 rental ID
#define PLAZA_WIRE_RENTAL_NATURE   11 // u8 nature ID
#define PLAZA_WIRE_RENTAL_ABILITY  12 // u8 ability slot, not an ability ID
#define PLAZA_WIRE_RENTAL_EV       13 // u8[NUM_STATS] in engine order: HP, Atk, Def, Spe, SpA, SpD
#define PLAZA_WIRE_RENTAL_IV       19 // u8[NUM_STATS]
#define PLAZA_WIRE_RENTAL_RESERVED 25 // u8, PlazaValid requires zero
#define PLAZA_WIRE_RENTAL_PAD      26 // u8[2], zero
#define PLAZA_WIRE_RENTAL_SIZE     28

#define PLAZA_WIRE_TEAM_MONS       0   // PARTY_SIZE rentals, the lead first
#define PLAZA_WIRE_TEAM_NAME       168 // u8[PLAZA_NAME] in the game charset
#define PLAZA_WIRE_TEAM_PAD        178 // u8[2], zero
#define PLAZA_WIRE_TEAM_SIZE       180

struct PlazaWireTeam
{
    u8 bytes[PLAZA_WIRE_TEAM_SIZE];
};

#if PLAZA_EXPORTS
void PlazaPackRental(u8 *dst, const struct Rental *src);
bool32 PlazaUnpackRental(struct Rental *dst, const u8 *src);
void PlazaPackTeam(struct PlazaWireTeam *dst, const struct RentalTeam *src);
bool32 PlazaUnpackTeam(struct RentalTeam *dst, const struct PlazaWireTeam *src);
#endif

#endif // GUARD_PLAZA_TRANSPORT_H
