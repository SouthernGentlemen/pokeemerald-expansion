#ifndef GUARD_HOST_CATALOG_H
#define GUARD_HOST_CATALOG_H

// Game catalog descriptor, v1.0. Host-enabled and test builds compile it into
// ROM (src/host_catalog.c); tools/host/host_catalog.py reads it back from a
// HOST=1 ROM and writes pokeemerald-host.catalog.json. Every field is a name and
// a little-endian u32: a value, a struct offset or size, or the ROM address of a
// struct HostCatalogTable that points at the engine's own table.

#define HOST_CATALOG_MAGIC "EXPHOSTCAT-v1"
#define HOST_CATALOG_MAJOR 1
#define HOST_CATALOG_MINOR 0

// FNV-1a (32-bit) over the legality PlazaValid applies, so the generator's
// reading of the rules and the engine agree, and both match this value:
//   for each rental ID r: u16 r, u8 PlazaValid(gPlazaSets[r]), u16 m for each
//   move m in 1..MOVES_COUNT-1 with PlazaLegalMove(r, m), then u16 0xFFFF;
//   then u16 i and u8 PlazaItemCounter(i) for each item i in 1..ITEMS_COUNT-1
//   with a nonzero counter. All integers little-endian.
// Update it deliberately when rentals, learnsets or held items change: the
// "Host catalog" test and the generator both print the value they computed.
#define HOST_CATALOG_RULES_DIGEST 0xc77372a0

struct HostCatalogTable
{
    const void *data;
    u32 count, stride;
};

struct HostCatalogField
{
    char name[12];
    u32 value;
};

struct HostCatalog
{
    char magic[16];
    u16 size, major, minor, fieldCount;
    const struct HostCatalogField *fields;
};

#if PLAZA_EXPORTS
extern const struct HostCatalog gHostCatalog;
extern const struct HostCatalogField gHostCatalogFields[];
extern const struct HostCatalogTable gPlazaSetTable;
extern const struct HostCatalogTable gPlazaSpeciesTable;
extern const struct HostCatalogTable gPlazaPresetTable;
extern const struct HostCatalogTable gPlazaPresetNameTable;
extern const struct HostCatalogTable gTrainerLookTable;
#if TESTING
u32 HostCatalog_Field(const char *name);
#endif
#endif

#endif // GUARD_HOST_CATALOG_H
