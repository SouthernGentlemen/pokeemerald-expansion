---
name: emerald-rosters
description: Build and balance wild encounter tables, trainer parties, overworld battles, and rematches in the Emerald fork. Use for availability and opponent difficulty.
---

# Build a route roster

Run `python3 skills/emerald-design/scripts/inspect_map.py Route102` from the root for the target and its approaches. Compare the first usable encounter methods, common levels, nearby healing, previous trainer and next boss. Check species enablement and the moves actually available at those levels. A late fishing catch is not a counter for an early route battle.

## Wild encounters

Edit the matching map and base_label under a for_maps group in `src/data/wild_encounters.json`. Preserve slot order, count, and min/max bounds. The Makefile generates wild_encounters.h. The group's field definitions supply weights for many maps. To change one route, change its slots without touching global weights.

Record baseline and proposed totals per species and method, including displaced species. Sum duplicate slots. Separate overall encounter_rate from conditional slot chance. Use each fishing group's own indices. Example on Route102, swapping land slot 10 from Zigzagoon to Ralts would shift nominal weights from 15 to 14 and 4 to 5 respectively, leaving the level at 4. Inspect `src/wild_encounter.c` for ability, lure, and other selection modifiers before claiming actual odds. Confirm terrain and rod access.

## Trainers

- Search a trainer constant end to end. For a simple fight use TRAINER_RICK in Route102, `include/constants/opponents.h`, and `src/data/trainers.party`. For rematches trace TRAINER_CALVIN_1 through `src/battle_setup.c`, `src/match_call.c` and the registration script. Preserve distinct rematch parties and progression.
- For a new opponent, recheck TRAINERS_COUNT_EMERALD and MAX_TRAINERS_COUNT_EMERALD. At review they were 855 and 864. Append an unused ID within capacity and advance the count without renumbering. Defeat flags use TRAINER_FLAGS_START + trainerId. Raising the maximum shifts system flags and needs a save compatibility plan. Check version, partner and debug tables before choosing a file.
- Follow the party header and a nearby working block. Keep the blank lines before and between Pokémon. Include Name, Pic and explicit levels (default 100). Review class, AI, battle format, items and IVs (default 31). Compare expected opening moves, speed, damage and recovery against a plausible local party. Check explicit moves for legality or document intended exceptions. `trainer_rules.mk` generates headers.
- Wire the map object's trainer type, facing, sight range and script. Match battle macro and dialogue labels to the format. For doubles check player eligibility, partner placement and fallback.

Rerun the inspector for changed slots. Build per AGENTS.md. Check sight and talk initiation, losing then retrying, victory, repeat dialogue, save/reload and any rematch. A party edit alone will not appear in the map report. Verify the compiled party or play the battle.
