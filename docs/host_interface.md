# Host-enabled cartridge and Battle Plaza

This fork builds two cartridges from the same source. The standalone cartridge plays on its own. The host-enabled cartridge adds a small mailbox in EWRAM that a program outside the game, such as a browser client, can read and write. Neither build needs a checkout of that program.

## Build and test

| Command | Output |
| --- | --- |
| `make -j8` | `pokeemerald.gba`, the standalone cartridge. The host sources are not linked into it. |
| `make -j8 HOST=1` | `pokeemerald-host.gba`, with `pokeemerald-host.manifest.json` and `pokeemerald-host.catalog.json`. |
| `make -j8 check` | The native tests, including the host commands and scripted matches. |

The manifest and catalog name the Git revision they came from, so `HOST=1` refuses to write them from a tree with uncommitted changes. Commit first.

These test filters cover this work. Each one runs with `make -j8 check TESTS="<filter>"`.

| Filter | What it covers |
| --- | --- |
| `Host` | Mailbox, commands, pacing, menus, catalog and field views |
| `Plaza` | Check-in, exhibition setup, battle decisions, recovery and field matches |
| `Test area` | The Plaza lobby desks and the new-game team |

Scripted matches start through the same LINEUP, START and FIELD_START commands as normal play. The scenario code lives in `test/` and is not part of either cartridge.

## Interface

The interface is version 1.0. A host finds it in this order:

1. Check the ROM's SHA-256 against `romSha256` in the manifest.
2. Read the mailbox address from `mailboxAddress`. It moves between builds, so never hard-code it.
3. Check `layoutSha256`, which covers the region names, offsets, sizes and writers.
4. Write the capability bits it supports. A feature is on only when both sides set its bit.

Each region has one writer. The host writes a command's fields first and its `seq` last. Engine snapshots have an odd `seq` while they are being written. The engine answers with one of the `HostStatus` values and rejects a bad command without changing the party.

The headers define every byte:

| Header | Contents |
| --- | --- |
| `include/host_interface.h` | Regions, capability bits, command IDs, status codes and pacing |
| `include/host_field.h` | FIELD_VIEW and RENTALS, which only read state |
| `include/host_platform.h` | Title, menu, trainer ID and dialog exchanges |
| `include/plaza_exhibition.h` | Match setup, battle decisions and field matches |
| `include/plaza_transport.h` | Rental and team records |

With no host attached, every menu is the native one and nothing waits for a reply.

## Catalog

`tools/host/host_catalog.py` reads the catalog back from the finished ROM: rentals, presets, trainer looks, species, moves, items, the Plaza map and the battle format. Species, moves, items and natures are keyed by constant name.

Rental and preset IDs are append-only. `tools/host/plaza_ids.json` is the ledger, and a `HOST=1` build fails if an existing ID changes.

## Saves

The native save schema is `PLAZA_SAVE_SCHEMA` in `include/constants/plaza.h`, currently 0. It is published in the catalog and is not stored in the save. Raise it whenever the meaning or layout of saved Plaza data changes, even if the size stays the same. Adding a rental or preset does not change it.

An emulator checkpoint works only with the exact ROM that made it. A native save also loads on another build with the same schema and save layout.

A match lives in memory only. A save made during a match stores the party from before it, and a reset ends the match.

## The Littleroot test area

- The old EV editor is gone. The Training desk in the Plaza sets EVs and IVs for rentals.
- A new game still puts six level 50 Pokémon in PC Box 1: Sceptile, Blaziken, Swampert, Gardevoir, Flygon and Metagross. `SeedTestPCBox` in `src/test_area.c` does this in both cartridges.
