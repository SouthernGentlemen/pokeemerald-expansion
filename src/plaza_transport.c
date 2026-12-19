#include "global.h"
#include "plaza_transport.h"
#include "constants/characters.h"

// Explicit conversion between the native save records (plaza.h) and the v1
// transport records (plaza_transport.h). Unpack checks structure only, so that
// a team staged by a host is judged by PlazaValid exactly as a saved team is.

#if PLAZA_EXPORTS

STATIC_ASSERT(PLAZA_WIRE_RENTAL_MOVES + 2 * MAX_MON_MOVES == PLAZA_WIRE_RENTAL_SET, PlazaWireMoves);
STATIC_ASSERT(PLAZA_WIRE_RENTAL_EV + NUM_STATS == PLAZA_WIRE_RENTAL_IV, PlazaWireEvs);
STATIC_ASSERT(PLAZA_WIRE_RENTAL_IV + NUM_STATS == PLAZA_WIRE_RENTAL_RESERVED, PlazaWireIvs);
STATIC_ASSERT(PLAZA_WIRE_RENTAL_PAD + 2 == PLAZA_WIRE_RENTAL_SIZE, PlazaWireRentalSize);
STATIC_ASSERT(PLAZA_WIRE_TEAM_NAME == PLAZA_WIRE_TEAM_MONS + PARTY_SIZE * PLAZA_WIRE_RENTAL_SIZE, PlazaWireTeamName);
STATIC_ASSERT(PLAZA_WIRE_TEAM_PAD == PLAZA_WIRE_TEAM_NAME + PLAZA_NAME, PlazaWireTeamPad);
STATIC_ASSERT(PLAZA_WIRE_TEAM_PAD + 2 == PLAZA_WIRE_TEAM_SIZE, PlazaWireTeamSize);
STATIC_ASSERT(sizeof(struct PlazaWireTeam) == PLAZA_WIRE_TEAM_SIZE, PlazaWireTeamStruct);

static void PutU16(u8 *dst, u16 value)
{
    dst[0] = value & 0xFF;
    dst[1] = value >> 8;
}

static u16 GetU16(const u8 *src)
{
    return src[0] | (src[1] << 8);
}

void PlazaPackRental(u8 *dst, const struct Rental *src)
{
    memset(dst, 0, PLAZA_WIRE_RENTAL_SIZE);
    PutU16(&dst[PLAZA_WIRE_RENTAL_ITEM], src->item);
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
        PutU16(&dst[PLAZA_WIRE_RENTAL_MOVES + 2 * i], src->moves[i]);
    dst[PLAZA_WIRE_RENTAL_SET] = src->set;
    dst[PLAZA_WIRE_RENTAL_NATURE] = src->nature;
    dst[PLAZA_WIRE_RENTAL_ABILITY] = src->ability;
    for (u32 i = 0; i < NUM_STATS; i++)
    {
        dst[PLAZA_WIRE_RENTAL_EV + i] = src->ev[i];
        dst[PLAZA_WIRE_RENTAL_IV + i] = src->iv[i];
    }
    dst[PLAZA_WIRE_RENTAL_RESERVED] = src->reserved;
}

bool32 PlazaUnpackRental(struct Rental *dst, const u8 *src)
{
    memset(dst, 0, sizeof(*dst));
    dst->item = GetU16(&src[PLAZA_WIRE_RENTAL_ITEM]);
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
        dst->moves[i] = GetU16(&src[PLAZA_WIRE_RENTAL_MOVES + 2 * i]);
    dst->set = src[PLAZA_WIRE_RENTAL_SET];
    dst->nature = src[PLAZA_WIRE_RENTAL_NATURE];
    dst->ability = src[PLAZA_WIRE_RENTAL_ABILITY];
    for (u32 i = 0; i < NUM_STATS; i++)
    {
        dst->ev[i] = src[PLAZA_WIRE_RENTAL_EV + i];
        dst->iv[i] = src[PLAZA_WIRE_RENTAL_IV + i];
    }
    dst->reserved = src[PLAZA_WIRE_RENTAL_RESERVED];
    return src[PLAZA_WIRE_RENTAL_PAD] == 0 && src[PLAZA_WIRE_RENTAL_PAD + 1] == 0;
}

void PlazaPackTeam(struct PlazaWireTeam *dst, const struct RentalTeam *src)
{
    memset(dst, 0, sizeof(*dst));
    for (u32 i = 0; i < PARTY_SIZE; i++)
        PlazaPackRental(&dst->bytes[PLAZA_WIRE_TEAM_MONS + i * PLAZA_WIRE_RENTAL_SIZE], &src->mons[i]);
    memcpy(&dst->bytes[PLAZA_WIRE_TEAM_NAME], src->name, PLAZA_NAME);
}

// The whole of *dst is written, so no stale byte reaches a save.
bool32 PlazaUnpackTeam(struct RentalTeam *dst, const struct PlazaWireTeam *src)
{
    bool32 ok = src->bytes[PLAZA_WIRE_TEAM_PAD] == 0 && src->bytes[PLAZA_WIRE_TEAM_PAD + 1] == 0;
    bool32 terminated = FALSE;

    memset(dst, 0, sizeof(*dst));
    for (u32 i = 0; i < PARTY_SIZE; i++)
        if (!PlazaUnpackRental(&dst->mons[i], &src->bytes[PLAZA_WIRE_TEAM_MONS + i * PLAZA_WIRE_RENTAL_SIZE]))
            ok = FALSE;
    memcpy(dst->name, &src->bytes[PLAZA_WIRE_TEAM_NAME], PLAZA_NAME);
    for (u32 i = 0; i < PLAZA_NAME; i++)
        if (dst->name[i] == EOS)
            terminated = TRUE;
    return ok && terminated;
}

#endif // PLAZA_EXPORTS
