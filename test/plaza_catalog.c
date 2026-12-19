#include "global.h"
#include "data.h"
#include "host_catalog.h"
#include "host_interface.h"
#include "item.h"
#include "load_save.h"
#include "move.h"
#include "plaza_transport.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "string_util.h"
#include "test_area.h"
#include "trainer.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/maps.h"
#include "constants/moves.h"
#include "constants/trainers.h"
#include "test/test.h"
#include "plaza_roster_cases.h"
#include "plaza_exhibition_cases.h"

// E03: the catalog descriptor read by tools/host/host_catalog.py, the v1
// transport records and the native save schema. The roster cases and the
// edited save are the ones the generator writes to build/e03/fixtures.

#define EDITED_SAVE_FNV1A 0xd77066a8 // plaza_save_edited.bin in build/e03/fixtures

enum RosterField
{
    ROSTER_FIELD_NONE,
    ROSTER_FIELD_ITEM,
    ROSTER_FIELD_MOVE,
    ROSTER_FIELD_SET,
    ROSTER_FIELD_NATURE,
    ROSTER_FIELD_ABILITY,
    ROSTER_FIELD_EV,
    ROSTER_FIELD_IV,
    ROSTER_FIELD_RESERVED,
    ROSTER_FIELD_PAD,
    ROSTER_FIELD_COPY,
    ROSTER_FIELD_TEAM_PAD,
    ROSTER_FIELD_NAME_FILL,
};

struct RosterCase
{
    const char *name;
    bool8 valid;
    u8 preset, slot, field, index;
    u16 value;
};

#define ROSTER_CASE(name, valid, preset, slot, field, index, value) {#name, valid, preset, slot, ROSTER_FIELD_##field, index, value},
static const struct RosterCase sRosterCases[] = { PLAZA_ROSTER_CASES(ROSTER_CASE) };

struct Fnv
{
    u32 hash;
};

static void FnvBytes(struct Fnv *fnv, const void *data, u32 size)
{
    const u8 *bytes = data;
    for (u32 i = 0; i < size; i++)
        fnv->hash = (fnv->hash ^ bytes[i]) * 0x01000193;
}

static void FnvU16(struct Fnv *fnv, u16 value)
{
    u8 bytes[] = {value & 0xFF, value >> 8};
    FnvBytes(fnv, bytes, sizeof(bytes));
}

static void FnvU8(struct Fnv *fnv, u8 value)
{
    FnvBytes(fnv, &value, 1);
}

static u32 Fnv1a(const void *data, u32 size)
{
    struct Fnv fnv = {0x811C9DC5};
    FnvBytes(&fnv, data, size);
    return fnv.hash;
}

static const void *TableEntry(const struct HostCatalogTable *table, u32 index)
{
    return (const u8 *)table->data + index * table->stride;
}

static void PutU16(u8 *dst, u16 value)
{
    dst[0] = value & 0xFF;
    dst[1] = value >> 8;
}

// Atlas with Primarina leading and Lopunny Adamant: E01's team_custom_saved.bin.
static void CustomTeam(struct RentalTeam *team)
{
    static const u8 name[] = {CHAR_C, CHAR_u, CHAR_s, CHAR_t, CHAR_o, CHAR_m, EOS};
    struct Rental lead;
    memset(team, 0, sizeof(*team));
    PlazaPreset(team, 0);
    lead = team->mons[0];
    team->mons[0] = team->mons[1];
    team->mons[1] = lead;
    team->mons[1].nature = NATURE_ADAMANT;
    memset(team->name, 0, sizeof(team->name));
    memcpy(team->name, name, sizeof(name));
}

static void PresetTeam(struct RentalTeam *team, u32 preset)
{
    memset(team, 0, sizeof(*team));
    PlazaPreset(team, preset);
}

static void StageWire(u32 seq, const struct PlazaWireTeam *wire)
{
    memset(gHostMailbox.command.payload, 0xAA, sizeof(gHostMailbox.command.payload));
    memcpy(gHostMailbox.command.payload, wire->bytes, sizeof(wire->bytes));
    gHostMailbox.command.id = HOST_CMD_STAGE_TEAM;
    gHostMailbox.command.len = PLAZA_WIRE_TEAM_SIZE;
    gHostMailbox.command.seq = seq;
    HostInterface_Update();
}

static void ResetHost(void)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = HOST_CAPS;
}

static void ApplyRosterEdit(struct PlazaWireTeam *wire, const struct RosterCase *c)
{
    for (u32 slot = 0; slot < PARTY_SIZE; slot++)
    {
        u8 *r = &wire->bytes[PLAZA_WIRE_TEAM_MONS + slot * PLAZA_WIRE_RENTAL_SIZE];
        if (c->slot != ROSTER_ALL && c->slot != slot)
            continue;
        switch (c->field)
        {
        case ROSTER_FIELD_ITEM:
            PutU16(&r[PLAZA_WIRE_RENTAL_ITEM], c->value);
            break;
        case ROSTER_FIELD_MOVE:
            PutU16(&r[PLAZA_WIRE_RENTAL_MOVES + 2 * c->index], c->value);
            break;
        case ROSTER_FIELD_SET:
            r[PLAZA_WIRE_RENTAL_SET] = c->value;
            break;
        case ROSTER_FIELD_NATURE:
            r[PLAZA_WIRE_RENTAL_NATURE] = c->value;
            break;
        case ROSTER_FIELD_ABILITY:
            r[PLAZA_WIRE_RENTAL_ABILITY] = c->value;
            break;
        case ROSTER_FIELD_EV:
            r[PLAZA_WIRE_RENTAL_EV + c->index] = c->value;
            break;
        case ROSTER_FIELD_IV:
            r[PLAZA_WIRE_RENTAL_IV + c->index] = c->value;
            break;
        case ROSTER_FIELD_RESERVED:
            r[PLAZA_WIRE_RENTAL_RESERVED] = c->value;
            break;
        case ROSTER_FIELD_PAD:
            r[PLAZA_WIRE_RENTAL_PAD + c->index] = c->value;
            break;
        case ROSTER_FIELD_COPY:
            memcpy(r, &wire->bytes[PLAZA_WIRE_TEAM_MONS + c->index * PLAZA_WIRE_RENTAL_SIZE], PLAZA_WIRE_RENTAL_SIZE);
            break;
        case ROSTER_FIELD_TEAM_PAD:
            wire->bytes[PLAZA_WIRE_TEAM_PAD + c->index] = c->value;
            break;
        case ROSTER_FIELD_NAME_FILL:
            memset(&wire->bytes[PLAZA_WIRE_TEAM_NAME], c->value, PLAZA_NAME);
            break;
        }
    }
}

TEST("Plaza catalog descriptor declares the save schema, format and limits")
{
    static const u8 magic[16] = HOST_CATALOG_MAGIC;

    EXPECT_EQ(memcmp(gHostCatalog.magic, magic, sizeof(magic)), 0);
    EXPECT_EQ(gHostCatalog.size, sizeof(struct HostCatalog));
    EXPECT_EQ(gHostCatalog.major, 1);
    EXPECT_EQ(gHostCatalog.minor, 0);
    EXPECT_EQ(gHostCatalog.fields, gHostCatalogFields);
    for (u32 i = 0; i < gHostCatalog.fieldCount; i++)
    {
        const char *name = gHostCatalog.fields[i].name;
        EXPECT(name[0] != '\0' && name[sizeof(gHostCatalog.fields[i].name) - 1] == '\0');
        EXPECT_EQ(HostCatalog_Field(name), gHostCatalog.fields[i].value); // Names are unique.
    }
    EXPECT_EQ(HostCatalog_Field("schema"), 0);
    EXPECT_EQ(HostCatalog_Field("singles"), TRUE);
    EXPECT_EQ(HostCatalog_Field("level"), MAX_LEVEL);
    EXPECT_EQ(HostCatalog_Field("rentals"), PARTY_SIZE);
    EXPECT_EQ(HostCatalog_Field("bans"), 1);
    EXPECT_EQ(HostCatalog_Field("picks"), 3);
    EXPECT_EQ(HostCatalog_Field("evPerStat"), 252);
    EXPECT_EQ(HostCatalog_Field("evTotal"), 510);
    EXPECT_EQ(HostCatalog_Field("ivMax"), 31);
    EXPECT_EQ(HostCatalog_Field("wireTeam"), 180);
    EXPECT_EQ(HostCatalog_Field("rulesDigest"), HOST_CATALOG_RULES_DIGEST);
    EXPECT_EQ(HostCatalog_Field("missing"), 0xFFFFFFFF);
    EXPECT_EQ(HostCatalog_Field("sets"), (u32)&gPlazaSetTable);
    EXPECT_EQ(gPlazaSetTable.data, gPlazaSets);
    EXPECT_EQ(gPlazaSetTable.stride, sizeof(struct Rental));
    EXPECT_EQ(gPlazaSpeciesTable.count, gPlazaSetTable.count);
    EXPECT_EQ(gPlazaPresetTable.count, PLAZA_TEAMS);
    EXPECT_EQ(gPlazaPresetTable.stride, PARTY_SIZE);
}

TEST("Plaza catalog rules digest matches PlazaValid for every rental, move and item")
{
    struct Fnv fnv = {0x811C9DC5};
    struct Rental probe;

    for (u32 set = 0; set < gPlazaSetTable.count; set++)
    {
        const struct Rental *template = TableEntry(&gPlazaSetTable, set);
        bool32 valid = PlazaValid(template);
        EXPECT(valid); // Every current rental is enabled; a retired one would stay with valid FALSE.
        FnvU16(&fnv, set);
        FnvU8(&fnv, valid);
        for (u32 move = 1; move < MOVES_COUNT; move++)
        {
            bool32 legal = PlazaLegalMove(set, move);
            if (legal)
                FnvU16(&fnv, move);
            // The digest's legality is exactly what PlazaValid accepts in the first move slot.
            probe = *template;
            probe.moves[0] = move;
            if (move != template->moves[1] && move != template->moves[2] && move != template->moves[3])
                EXPECT_EQ(PlazaValid(&probe), legal);
        }
        FnvU16(&fnv, 0xFFFF);
    }
    for (u32 item = 1; item < ITEMS_COUNT; item++)
    {
        u32 counter = PlazaItemCounter(item);
        if (counter)
        {
            FnvU16(&fnv, item);
            FnvU8(&fnv, counter);
        }
        probe = gPlazaSets[0];
        probe.item = item;
        EXPECT_EQ(PlazaValid(&probe), counter != 0);
    }
    EXPECT_EQ(fnv.hash, HOST_CATALOG_RULES_DIGEST);
}

TEST("Plaza catalog presets match PlazaPreset and stage as valid teams")
{
    ResetHost();
    for (u32 preset = 0; preset < gPlazaPresetTable.count; preset++)
    {
        const u8 *ids = TableEntry(&gPlazaPresetTable, preset);
        const u8 *name = TableEntry(&gPlazaPresetNameTable, preset);
        struct RentalTeam team;
        struct PlazaWireTeam wire;

        PresetTeam(&team, preset);
        for (u32 slot = 0; slot < PARTY_SIZE; slot++)
        {
            EXPECT_LT(ids[slot], gPlazaSetTable.count);
            EXPECT_EQ(memcmp(&team.mons[slot], TableEntry(&gPlazaSetTable, ids[slot]), sizeof(struct Rental)), 0);
            EXPECT_EQ(team.mons[slot].set, ids[slot]);
        }
        EXPECT_EQ(memcmp(team.name, name, StringLength(name) + 1), 0);
        PlazaPackTeam(&wire, &team);
        StageWire(preset + 1, &wire);
        EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    }
    EXPECT_EQ(gPlazaPresetNameTable.count, PLAZA_TEAMS);
}

TEST("Plaza catalog looks match the stylist's models and portraits")
{
    u16 savedLook = gSaveBlock3Ptr->trainerLook;
    u8 savedAlternate = gSaveBlock3Ptr->alternateTrainerLook;

    for (u32 i = 0; i < gTrainerLookTable.count; i++)
    {
        const struct TrainerLook *look = TableEntry(&gTrainerLookTable, i);
        bool32 back = look->pic != TRAINER_PIC_NONE && gTrainerPicInfo[look->pic].backPic != NULL;

        // Looks are identified by their model, which is unique.
        for (u32 j = 0; j < i; j++)
            EXPECT_NE(((const struct TrainerLook *)TableEntry(&gTrainerLookTable, j))->graphics, look->graphics);
        EXPECT_LT(look->pic, TRAINER_PIC_COUNT);
        EXPECT(look->gender == MALE || look->gender == FEMALE);

        gSaveBlock3Ptr->trainerLook = look->graphics + 1;
        gSaveBlock3Ptr->alternateTrainerLook = look->gender != gSaveBlock2Ptr->playerGender;
        EXPECT_EQ(PlazaLook(), i);
        EXPECT_EQ(GetTrainerLookGraphics(), look->graphics);
        EXPECT_EQ(PlazaPic(i), look->pic);
        if (look->pic != TRAINER_PIC_NONE)
            EXPECT_EQ(GetTrainerLookPic(TRUE), look->pic);
        if (back)
            EXPECT_EQ(GetTrainerLookPic(FALSE), look->pic);
        else
            EXPECT_EQ(GetTrainerLookPic(FALSE), GetPlayerTrainerPic(GetPlayerAppearance(), GAME_VERSION));
    }
    gSaveBlock3Ptr->trainerLook = savedLook;
    gSaveBlock3Ptr->alternateTrainerLook = savedAlternate;
}

TEST("Plaza catalog court rows match where checked-in rentals survive")
{
    struct RentalTeam team;

    EXPECT_EQ(HostCatalog_Field("map"), MAP_LITTLEROOT_TOWN_TEST_AREA);
    EXPECT_EQ(HostCatalog_Field("lobbyY"), PLAZA_LOBBY_Y);
    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_TREECKO, 5, 0, OTID_STRUCT_PLAYER_ID);
    CalculatePlayerPartyCount();
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    PresetTeam(&team, 1);

    // The last court row keeps the rentals; the first lobby row returns them.
    EXPECT(PlazaCheckIn(&team));
    gSaveBlock1Ptr->pos.y = HostCatalog_Field("lobbyY") - 1;
    PlazaRecover();
    EXPECT(PlazaActive());
    gSaveBlock1Ptr->pos.y = HostCatalog_Field("lobbyY");
    PlazaRecover();
    EXPECT(!PlazaActive());
    EXPECT_LT(HostCatalog_Field("courtEntryY"), PLAZA_LOBBY_Y);
    EXPECT_GE(HostCatalog_Field("lobbyEntryY"), PLAZA_LOBBY_Y);
}

TEST("Plaza roster fixtures stage exactly as the catalog rules predict")
{
    u32 seq = 0;
    ResetHost();
    for (u32 i = 0; i < ARRAY_COUNT(sRosterCases); i++)
    {
        const struct RosterCase *c = &sRosterCases[i];
        struct RentalTeam team, unpacked;
        struct PlazaWireTeam wire, repacked;
        bool32 accepted = TRUE;

        PresetTeam(&team, c->preset);
        PlazaPackTeam(&wire, &team);
        ApplyRosterEdit(&wire, c);

        if (!PlazaUnpackTeam(&unpacked, &wire))
            accepted = FALSE;
        for (u32 slot = 0; slot < PARTY_SIZE && accepted; slot++)
            accepted = PlazaValid(&unpacked.mons[slot]);
        StageWire(++seq, &wire);
        if (accepted != c->valid || gHostMailbox.reply.status != (c->valid ? HOST_OK : HOST_INVALID))
            Test_MgbaPrintf("roster case %s", c->name);
        EXPECT_EQ(accepted, c->valid);
        EXPECT_EQ(gHostMailbox.reply.status, c->valid ? HOST_OK : HOST_INVALID);
        if (c->valid)
        {
            // An accepted team keeps every byte through unpack and pack.
            PlazaPackTeam(&repacked, &unpacked);
            EXPECT_EQ(memcmp(&repacked, &wire, sizeof(wire)), 0);
            EXPECT(HostInterface_GetStagedTeam(&team));
            EXPECT_EQ(memcmp(&team, &unpacked, sizeof(team)), 0);
        }
    }
}

TEST("Plaza save schema 0 keeps the E01 layout")
{
    EXPECT_EQ(PLAZA_SAVE_SCHEMA, 0);
    EXPECT_EQ(sizeof(struct Rental), 28);
    EXPECT_EQ(offsetof(struct Rental, reserved), 25);
    EXPECT_EQ(sizeof(struct RentalTeam), 180);
    EXPECT_EQ(offsetof(struct RentalTeam, name), 168);
    EXPECT_EQ(sizeof(struct PlazaSave), 1264);
    EXPECT_EQ(offsetof(struct PlazaSave, active), 1260);
    EXPECT_EQ(offsetof(struct SaveBlock3, plaza), 0);
    EXPECT_EQ(sizeof(struct CheckInBox), 604);
}

TEST("Plaza transport packs every field explicitly and rejects stray bytes")
{
    struct RentalTeam team, back;
    struct PlazaWireTeam wire, bad;
    struct Rental edited;

    CustomTeam(&team);
    edited = team.mons[2];
    edited.item = ITEM_LEFTOVERS;
    edited.moves[3] = MOVE_PROTECT;
    edited.ability = 1;
    edited.ev[5] = 0x12;
    edited.iv[0] = 0x1E;
    team.mons[2] = edited;
    PlazaPackTeam(&wire, &team);

    // Schema 0 saves and v1 transport records happen to share bytes; pack still writes each field.
    EXPECT_EQ(memcmp(wire.bytes, &team, sizeof(team)), 0);
    EXPECT_EQ(wire.bytes[2 * PLAZA_WIRE_RENTAL_SIZE + PLAZA_WIRE_RENTAL_ITEM], ITEM_LEFTOVERS & 0xFF);
    EXPECT_EQ(wire.bytes[2 * PLAZA_WIRE_RENTAL_SIZE + PLAZA_WIRE_RENTAL_ITEM + 1], ITEM_LEFTOVERS >> 8);
    EXPECT_EQ(wire.bytes[2 * PLAZA_WIRE_RENTAL_SIZE + PLAZA_WIRE_RENTAL_MOVES + 6], MOVE_PROTECT & 0xFF);
    EXPECT_EQ(wire.bytes[2 * PLAZA_WIRE_RENTAL_SIZE + PLAZA_WIRE_RENTAL_EV + 5], 0x12);
    EXPECT_EQ(wire.bytes[PLAZA_WIRE_TEAM_NAME], CHAR_C);
    EXPECT(PlazaUnpackTeam(&back, &wire));
    EXPECT_EQ(memcmp(&back, &team, sizeof(team)), 0);

    bad = wire;
    bad.bytes[3 * PLAZA_WIRE_RENTAL_SIZE + PLAZA_WIRE_RENTAL_PAD] = 1;
    EXPECT(!PlazaUnpackTeam(&back, &bad));
    bad = wire;
    bad.bytes[PLAZA_WIRE_TEAM_PAD + 1] = 1;
    EXPECT(!PlazaUnpackTeam(&back, &bad));
    bad = wire;
    memset(&bad.bytes[PLAZA_WIRE_TEAM_NAME], CHAR_A, PLAZA_NAME);
    EXPECT(!PlazaUnpackTeam(&back, &bad));
    // Unpack fills the whole native record, padding included.
    memset(&back, 0xCC, sizeof(back));
    EXPECT(PlazaUnpackTeam(&back, &wire));
    EXPECT_EQ(memcmp(&back, &team, sizeof(team)), 0);
}

TEST("Plaza save keeps edited teams and the checked-in party through a flash save and reload")
{
    struct RentalTeam custom, preset;
    struct PlazaSave expected;
    struct CheckInBox box;
    struct Pokemon original;
    struct Pokemon *lead = &gParties[B_TRAINER_PLAYER][0];

    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    CreateMonWithIVs(lead, SPECIES_TREECKO, 17, 42, OTID_STRUCT_PRESET(1), 19);
    CalculatePlayerPartyCount();
    original = *lead;
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = PLAZA_COURT_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_COURT_ENTRY_Y;

    // The edited save of build/e03/fixtures/plaza_save_edited.bin.
    CustomTeam(&custom);
    EXPECT(PlazaCheckIn(&custom));
    gSaveBlock3Ptr->plaza.slots[0] = custom;
    for (u32 i = 1; i < PLAZA_TEAMS; i++)
    {
        PresetTeam(&preset, i);
        gSaveBlock3Ptr->plaza.slots[i] = preset;
    }
    gSaveBlock3Ptr->plaza.dirty = TRUE;
    expected = gSaveBlock3Ptr->plaza;
    box = gPokemonStoragePtr->checkIn;
    EXPECT_EQ(Fnv1a(&expected, sizeof(expected)), EDITED_SAVE_FNV1A);

    EXPECT(gFlashMemoryPresent);
    HandleSavingData(SAVE_NORMAL);
    memset(&gSaveBlock3Ptr->plaza, 0xA5, sizeof(gSaveBlock3Ptr->plaza));
    memset(&gPokemonStoragePtr->checkIn, 0x5A, sizeof(gPokemonStoragePtr->checkIn));
    ZeroPlayerPartyMons();
    EXPECT_EQ(LoadGameSave(SAVE_NORMAL), SAVE_STATUS_OK);

    EXPECT_EQ(memcmp(&gSaveBlock3Ptr->plaza, &expected, sizeof(expected)), 0);
    EXPECT_EQ(memcmp(&gPokemonStoragePtr->checkIn, &box, sizeof(box)), 0);
    PlazaRecover();
    EXPECT(PlazaActive());
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], PARTY_SIZE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), gPlazaSpecies[custom.mons[0].set]);
    EXPECT(PlazaCheckOut());
    EXPECT_EQ(memcmp(&original, lead, sizeof(original)), 0);
}

struct ExhibitionCase
{
    const char *name;
    u8 x, y, active, dirty, checkIn, party, inBattle, staged;
};

#define EXHIBITION_CASE(name, x, y, active, dirty, checkIn, party, inBattle, staged) \
    {#name, x, y, active, dirty, checkIn, party, inBattle, staged},
static const struct ExhibitionCase sExhibitionCases[] = { PLAZA_EXHIBITION_CASES(EXHIBITION_CASE) };

struct AppearanceCase
{
    const char *name;
    u8 look, storyGender, alternate;
};

#define APPEARANCE_CASE(name, look, storyGender, alternate) {#name, look, storyGender, alternate},
static const struct AppearanceCase sAppearanceCases[] = { PLAZA_APPEARANCE_CASES(APPEARANCE_CASE) };

// One pass of the main loop, then the session region the host reads, against its row.
static void ExpectSession(u32 step, s16 x, s16 y)
{
    const struct ExhibitionCase *c = &sExhibitionCases[step];
    u8 expected[sizeof(struct HostSession)] = {0};

    gSaveBlock1Ptr->pos.x = x;
    gSaveBlock1Ptr->pos.y = y;
    HostInterface_Update();
    memcpy(expected, &gHostMailbox.session.seq, 4);
    expected[4] = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    expected[5] = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    PutU16(&expected[6], c->x);
    PutU16(&expected[8], c->y);
    expected[10] = c->active;
    expected[11] = c->dirty;
    expected[12] = c->checkIn;
    expected[13] = c->party;
    expected[14] = c->inBattle;
    expected[15] = c->staged;
    if (memcmp(&gHostMailbox.session, expected, sizeof(expected)) != 0)
    {
        const u8 *live = (const u8 *)&gHostMailbox.session;
        Test_MgbaPrintf("exhibition case %s: x %d y %d active %d dirty %d box %d party %d battle %d staged %d",
                        c->name, live[6], live[8], live[10], live[11], live[12], live[13], live[14], live[15]);
    }
    EXPECT(gHostMailbox.session.seq != 0 && gHostMailbox.session.seq % 2 == 0);
    EXPECT_EQ(memcmp(&gHostMailbox.session, expected, sizeof(expected)), 0);
}

static void ExpectOriginalParty(void)
{
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 2);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_ZIGZAGOON);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_WURMPLE);
    EXPECT_EQ(gParties[B_TRAINER_PLAYER][0].level, 5);
    EXPECT_EQ(gParties[B_TRAINER_PLAYER][1].level, 5);
    EXPECT_EQ(gPokemonStoragePtr->checkIn.count, 0);
}

static void ExpectRentalParty(const struct RentalTeam *team)
{
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], PARTY_SIZE);
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES), gPlazaSpecies[team->mons[i].set]);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_HELD_ITEM), team->mons[i].item);
        EXPECT_EQ(gParties[B_TRAINER_PLAYER][i].level, PLAZA_LEVEL);
    }
    EXPECT_EQ(gPokemonStoragePtr->checkIn.count, 2);
    EXPECT_EQ(GetMonData(&gPokemonStoragePtr->checkIn.party[0], MON_DATA_SPECIES), SPECIES_ZIGZAGOON);
    EXPECT_EQ(GetMonData(&gPokemonStoragePtr->checkIn.party[1], MON_DATA_SPECIES), SPECIES_WURMPLE);
}

TEST("Plaza exhibition start, finish and abort snapshots match the fixtures")
{
    struct RentalTeam team;
    struct PlazaWireTeam wire;

    ResetPokemonStorageSystem();
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ZeroPlayerPartyMons();
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_ZIGZAGOON, 5, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_WURMPLE, 5, 0, OTID_STRUCT_PLAYER_ID);
    CalculatePlayerPartyCount();
    gMain.inBattle = FALSE;
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = PLAZA_LOBBY_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_LOBBY_ENTRY_Y;
    ResetHost();
    PresetTeam(&team, 0);
    PlazaPackTeam(&wire, &team);
    StageWire(1, &wire);
    EXPECT_EQ(gHostMailbox.reply.status, HOST_OK);
    ExpectSession(0, PLAZA_LOBBY_ENTRY_X, PLAZA_LOBBY_ENTRY_Y);
    ExpectOriginalParty();

    EXPECT(HostInterface_GetStagedTeam(&team));
    EXPECT(PlazaCheckIn(&team));
    ExpectSession(1, PLAZA_COURT_ENTRY_X, PLAZA_COURT_ENTRY_Y);
    ExpectRentalParty(&team);
    gMain.inBattle = TRUE;
    ExpectSession(2, PLAZA_COURT_ENTRY_X, PLAZA_COURT_ENTRY_Y);
    gMain.inBattle = FALSE;
    EXPECT(PlazaCheckOut());
    ExpectSession(3, PLAZA_LOBBY_ENTRY_X, PLAZA_LOBBY_ENTRY_Y);
    ExpectOriginalParty();

    // A reset clears all of EWRAM, the mailbox included; the host has written its
    // caps again, but no command, by the first snapshot.
    EXPECT(PlazaCheckIn(&team));
    gSaveBlock1Ptr->pos.y = PLAZA_COURT_ENTRY_Y;
    ResetHost();
    PlazaRecover();
    ExpectSession(4, PLAZA_COURT_ENTRY_X, PLAZA_COURT_ENTRY_Y);
    ExpectRentalParty(&team);
    gSaveBlock1Ptr->pos.y = PLAZA_LOBBY_ENTRY_Y;
    ResetHost();
    PlazaRecover();
    ExpectSession(5, PLAZA_LOBBY_ENTRY_X, PLAZA_LOBBY_ENTRY_Y);
    ExpectOriginalParty();
    EXPECT(!PlazaActive());
}

TEST("Plaza exhibition appearance snapshots match the fixtures")
{
    u16 savedLook = gSaveBlock3Ptr->trainerLook;
    u8 savedAlternate = gSaveBlock3Ptr->alternateTrainerLook;
    u8 savedGender = gSaveBlock2Ptr->playerGender;

    for (u32 i = 0; i < ARRAY_COUNT(sAppearanceCases); i++)
    {
        const struct AppearanceCase *c = &sAppearanceCases[i];
        u8 expected[sizeof(struct HostAppearance)] = {0};
        u32 order = c->look;
        const struct TrainerLook *look;

        gSaveBlock2Ptr->playerGender = c->storyGender;
        gSaveBlock3Ptr->alternateTrainerLook = c->alternate;
        if (order == 255)
        {
            order = c->storyGender ^ (c->alternate == 1);
            gSaveBlock3Ptr->trainerLook = 0;
        }
        look = TableEntry(&gTrainerLookTable, order);
        if (c->look != 255)
            gSaveBlock3Ptr->trainerLook = look->graphics + 1;

        ResetHost();
        HostInterface_Update();
        memcpy(expected, &gHostMailbox.appearance.seq, 4);
        PutU16(&expected[4], gSaveBlock3Ptr->trainerLook);
        PutU16(&expected[6], look->graphics);
        PutU16(&expected[8], order);
        PutU16(&expected[10], look->pic);
        expected[12] = c->storyGender ^ (c->alternate == 1);
        expected[13] = c->storyGender;
        if (memcmp(&gHostMailbox.appearance, expected, sizeof(expected)) != 0)
            Test_MgbaPrintf("appearance case %s", c->name);
        EXPECT_EQ(gHostMailbox.appearance.seq, 2);
        EXPECT_EQ(memcmp(&gHostMailbox.appearance, expected, sizeof(expected)), 0);
    }
    gSaveBlock3Ptr->trainerLook = savedLook;
    gSaveBlock3Ptr->alternateTrainerLook = savedAlternate;
    gSaveBlock2Ptr->playerGender = savedGender;
}
