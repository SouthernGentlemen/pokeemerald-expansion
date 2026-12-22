#include "global.h"
#include "battle_main.h"
#include "data.h"
#include "host_catalog.h"
#include "item.h"
#include "move.h"
#include "plaza_transport.h"
#include "test_area.h"
#include "constants/abilities.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/trainers.h"

// Only host-enabled and test builds link this file; see host_catalog.h.

#if PLAZA_EXPORTS

extern const struct MapHeader *const *const gMapGroups[];

#define TABLE(array, n) {array, n, sizeof(array[0])}
static const struct HostCatalogTable sSpeciesInfo = TABLE(gSpeciesInfo, NUM_SPECIES);
static const struct HostCatalogTable sMovesInfo = TABLE(gMovesInfo, MOVES_COUNT);
static const struct HostCatalogTable sItemsInfo = TABLE(gItemsInfo, ITEMS_COUNT);
static const struct HostCatalogTable sNaturesInfo = TABLE(gNaturesInfo, NUM_NATURES);
static const struct HostCatalogTable sAbilitiesInfo = TABLE(gAbilitiesInfo, ABILITIES_COUNT);
static const struct HostCatalogTable sTypesInfo = TABLE(gTypesInfo, NUMBER_OF_MON_TYPES);
static const struct HostCatalogTable sTrainerPics = TABLE(gTrainerPicInfo, TRAINER_PIC_COUNT);
static const struct HostCatalogTable sMapGroups = TABLE(gMapGroups, MAP_GROUPS_COUNT);

#define FIELD_SIZE(type, field) sizeof(((type *)0)->field)
#define ADDRESS(table) ((u32)&(table))

const struct HostCatalogField gHostCatalogFields[] =
{
    // Save schema and exhibition format.
    {"schema", PLAZA_SAVE_SCHEMA},
    {"singles", PLAZA_SINGLES},
    {"level", PLAZA_LEVEL},
    {"rentals", PLAZA_RENTALS},
    {"bans", PLAZA_BANS},
    {"picks", PLAZA_PICKS},
    {"teamSlots", PLAZA_TEAMS},
    {"nameLen", PLAZA_NAME},
    {"rulesDigest", HOST_CATALOG_RULES_DIGEST},

    // Limits PlazaValid applies to each rental.
    {"moveSlots", MAX_MON_MOVES},
    {"stats", NUM_STATS},
    {"evPerStat", MAX_PER_STAT_EVS},
    {"evTotal", MAX_TOTAL_EVS},
    {"ivMax", MAX_PER_STAT_IVS},
    {"natureCount", NUM_NATURES},
    {"abilitySlot", NUM_ABILITY_SLOTS},

    // Transport records.
    {"wireRental", PLAZA_WIRE_RENTAL_SIZE},
    {"wireTeam", PLAZA_WIRE_TEAM_SIZE},

    // Rental templates, presets and their names, by append-only ID.
    {"sets", ADDRESS(gPlazaSetTable)},
    {"setItem", offsetof(struct Rental, item)},
    {"setMoves", offsetof(struct Rental, moves)},
    {"setSet", offsetof(struct Rental, set)},
    {"setNature", offsetof(struct Rental, nature)},
    {"setAbility", offsetof(struct Rental, ability)},
    {"setEv", offsetof(struct Rental, ev)},
    {"setIv", offsetof(struct Rental, iv)},
    {"setReserved", offsetof(struct Rental, reserved)},
    {"species", ADDRESS(gPlazaSpeciesTable)},
    {"presets", ADDRESS(gPlazaPresetTable)},
    {"presetNames", ADDRESS(gPlazaPresetNameTable)},

    // Trainer looks: field model, portrait, gender and name.
    {"looks", ADDRESS(gTrainerLookTable)},
    {"lookGfx", offsetof(struct TrainerLook, graphics)},
    {"lookGfxSize", FIELD_SIZE(struct TrainerLook, graphics)},
    {"lookPic", offsetof(struct TrainerLook, pic)},
    {"lookPicSize", FIELD_SIZE(struct TrainerLook, pic)},
    {"lookGender", offsetof(struct TrainerLook, gender)},
    {"lookGenSize", FIELD_SIZE(struct TrainerLook, gender)},
    {"lookName", offsetof(struct TrainerLook, name)},
    {"trainerPics", ADDRESS(sTrainerPics)},
    {"picBack", offsetof(struct TrainerPicInfo, backPic)},

    // Species, learnsets, moves, items, natures, abilities and types.
    {"speciesInfo", ADDRESS(sSpeciesInfo)},
    {"spName", offsetof(struct SpeciesInfo, speciesName)},
    {"spNameSize", FIELD_SIZE(struct SpeciesInfo, speciesName)},
    {"spTypes", offsetof(struct SpeciesInfo, types)},
    {"spTypeSize", FIELD_SIZE(struct SpeciesInfo, types[0])},
    {"spAbilities", offsetof(struct SpeciesInfo, abilities)},
    {"spAbilSize", FIELD_SIZE(struct SpeciesInfo, abilities[0])},
    {"spBaseHP", offsetof(struct SpeciesInfo, baseHP)},
    {"spLevelUp", offsetof(struct SpeciesInfo, levelUpLearnset)},
    {"spTeachable", offsetof(struct SpeciesInfo, teachableLearnset)},
    {"levelUpSize", sizeof(struct LevelUpMove)},
    {"levelUpMove", offsetof(struct LevelUpMove, move)},
    {"levelUpMvSz", FIELD_SIZE(struct LevelUpMove, move)},
    {"levelUpEnd", LEVEL_UP_MOVE_END},
    {"moveUnavail", MOVE_UNAVAILABLE},
    {"speciesEgg", SPECIES_EGG},
    {"movesInfo", ADDRESS(sMovesInfo)},
    {"moveName", offsetof(struct MoveInfo, name)},
    {"itemsInfo", ADDRESS(sItemsInfo)},
    {"itemName", offsetof(struct ItemInfo, name)},
    {"itemHold", offsetof(struct ItemInfo, holdEffect)},
    {"naturesInfo", ADDRESS(sNaturesInfo)},
    {"natureName", offsetof(struct NatureInfo, name)},
    {"abilityInfo", ADDRESS(sAbilitiesInfo)},
    {"abilityName", offsetof(struct AbilityInfo, name)},
    {"typesInfo", ADDRESS(sTypesInfo)},
    {"typeName", offsetof(struct TypeInfo, name)},

    // The Plaza map and the court inside it.
    {"mapGroups", ADDRESS(sMapGroups)},
    {"map", MAP_LITTLEROOT_TOWN_TEST_AREA},
    {"hdrLayout", offsetof(struct MapHeader, mapLayout)},
    {"layoutW", offsetof(struct MapLayout, width)},
    {"layoutH", offsetof(struct MapLayout, height)},
    {"lobbyY", PLAZA_LOBBY_Y},
    {"courtEntryX", PLAZA_COURT_ENTRY_X},
    {"courtEntryY", PLAZA_COURT_ENTRY_Y},
    {"lobbyEntryX", PLAZA_LOBBY_ENTRY_X},
    {"lobbyEntryY", PLAZA_LOBBY_ENTRY_Y},
};

const struct HostCatalog gHostCatalog =
{
    .magic = HOST_CATALOG_MAGIC,
    .size = sizeof(struct HostCatalog),
    .major = HOST_CATALOG_MAJOR,
    .minor = HOST_CATALOG_MINOR,
    .fieldCount = ARRAY_COUNT(gHostCatalogFields),
    .fields = gHostCatalogFields,
};

STATIC_ASSERT(sizeof(struct HostCatalog) == 28, HostCatalogSize);
STATIC_ASSERT(sizeof(struct HostCatalogField) == 16, HostCatalogFieldSize);
STATIC_ASSERT(sizeof(struct HostCatalogTable) == 12, HostCatalogTableSize);

#if TESTING
// The value of a named field, or 0xFFFFFFFF when there is none.
u32 HostCatalog_Field(const char *name)
{
    for (u32 i = 0; i < gHostCatalog.fieldCount; i++)
    {
        const char *field = gHostCatalog.fields[i].name;
        u32 j = 0;
        while (j < sizeof(gHostCatalog.fields[i].name) && field[j] == name[j] && name[j] != '\0')
            j++;
        if (j < sizeof(gHostCatalog.fields[i].name) && field[j] == name[j])
            return gHostCatalog.fields[i].value;
    }
    return 0xFFFFFFFF;
}
#endif

#endif // PLAZA_EXPORTS
