---
name: emerald-events
description: Implement Emerald NPC dialogue, signs, story triggers, quest state, item pickups and scripted rewards. Use for interaction behavior and persistence.
---

# Script an interaction

Search by the object script label and map constant. Trace map.json → scripts.inc → shared routines in data/scripts/ and data/event_scripts.s. Check shared_events_map and shared_scripts_map independently. Read the relevant macro in `asm/macros/event.inc` before assuming it locks, returns, sets a flag, or preserves a result.

## Choose the smallest state model

- Simple dialogue or sign can follow Route102_EventScript_LittleBoy or Route102_EventScript_RouteSignOldale. Follow local text conventions including `\n`, `\l`, `\p`, substitutions, and final `$`. Check expanded player names and line breaks in game.
- For a one-time interaction, use a persistent completion flag. For multiple stages, list each current value, trigger, guard, next value and replay behavior. Check the active branch of `include/constants/flags.h` or `vars.h`. Search the candidate symbol, numeric aliases and range operations before naming an unused slot. Preserve numeric IDs. Temporary, daily, trainer and scratch ranges have other lifetimes or owners.
- Keep a visible NPC's completion flag separate from the object's hide flag. For automatic coordinate events, advance or disable the trigger before control returns to avoid replay loops. Check map-load callbacks for resets.
- Match lock/faceplayer with release and end on every terminal path, accounting for helpers. Use return for called subroutines. Inspect cancellation, movement waits, and departures during cutscenes.

## Reward path

For a sighting or collection challenge, use `getseenmon SPECIES_RALTS` or `getcaughtmon SPECIES_RALTS` and branch on VAR_RESULT before another command overwrites it. Scrcmd_getsetpokedexflag in src/scrcmd.c checks the national dex entry. This accepts earlier progress anywhere. A sighting on a particular route needs separate tracking. For current party membership, `checkspecies SPECIES_RALTS` checks the exact species via CheckPartyHasSpecies in src/field_specials.c. Check egg and form behavior if they matter.

Follow `PetalburgWoods_EventScript_Girl` for a single-item gift. Branch on prior completion, give the item, check VAR_RESULT immediately, and set completion only on success. The jump to Common_EventScript_ShowBagIsFull releases and ends. Common_EventScript_BagIsFull returns to a caller. For a pickup, inspect finditem and the object's own flag. For bundles, preflight space or track individual grants so retries cannot duplicate earlier rewards. Trace Std_ObtainItem in `data/scripts/obtain_item.inc` for scratch variables.

For a new item check `include/constants/items.h` and `src/data/items.h` for ID, price, pocket, sorting, description, icon, palette, field use and held effect. Distinguish awarding an existing item from changing its global effect. Use emerald-battle for combat behavior.

Build per AGENTS.md. Exercise first talk, ineligible or cancelled interaction, full bag followed by retry, successful grant, repeated talk, map re-entry, and save/reload as applicable. Record expected inventory deltas and state for each. Separate observed outcomes from pending playtests.
