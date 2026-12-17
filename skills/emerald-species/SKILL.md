---
name: emerald-species
description: Design and implement original species, forms, evolutions, learnsets, and species graphics integration in pokeemerald-expansion.
---

# Build a species or family

State the intended role, acquisition point, evolution timing, and what makes this choice distinct from local alternatives. Compare stats, speed, typing, abilities and available moves at acquisition and at the next major fight. For a narrow edit, follow only the affected links below.

## Identity and data

- Start with `git grep -n 'SPECIES_RALTS\|P_FAMILY_RALTS' -- include/constants/species.h include/config/species_enabled.h src/data/pokemon/species_info` substituting a comparable family. Follow family guards and shared macros. Check other forms before changing a shared definition.
- For a new species use the custom region in `include/constants/species.h`. SPECIES_CUSTOM_START aliases the preceding species. Add entries after it and before SPECIES_CUSTOM_END. Preserve existing IDs and check the moving egg sentinel. Use the custom example in `src/data/pokemon/species_info.h` and a live family entry. Check `include/constants/pokedex.h`, the active NATIONAL_DEX_COUNT, ordering, dex flags and save storage. A form may share the base dex number. Trace the closest form table and change method.
- Set growth, yield, catch rate, abilities, breeding, names, cry, dex text, evolution targets and conditions consistently. Review the reverse path from each target. Verify branching conditions are reachable and cannot shadow one another.

## Moves and graphics

Follow .levelUpLearnset through `src/pokemon.c` and P_LVL_UP_LEARNSETS in `include/config/pokemon.h`. GEN_LATEST resolves via `include/config/general.h`. Edit the selected table in `src/data/pokemon/level_up_learnsets/`. Check the moves known when caught, the evolution level and the relearner.

With P_LEARNSET_HELPER_TEACHABLE enabled, trace `tools/learnset_helpers/make_teachables.py`, special_movesets.json, TMs and tutors. The Makefile builds all_learnables.json from porymoves_files via make_learnables.py. Its target lacks input prerequisites. After source edits, explicitly regenerate affected intermediates and inspect the resulting teachable list. Avoid editing generated headers. Check how an absent custom species is handled before referencing a generated symbol.

Watch the generator's input boundary. `make_teaching_types.py` scans `src/data/pokemon/species_info/*_families.h`. A custom entry directly in species_info.h falls outside that glob. For generated teachables, use an included family file matching the glob and supply the expected learnable data. Check that the requested symbol actually appears after regeneration.

Follow graphics symbols into `src/data/graphics/pokemon.h` and the matching graphics/pokemon directory. Match indexed palette order, dimensions, frames, front/back offsets, shiny palette, icon and optional overworld guards. Use supplied or original assets. Label missing art or temporary references. Consult `docs/tutorials/how_to_new_pokemon.md` by section and verify older snippets against current source.

Build per AGENTS.md and verify availability through the intended encounter, gift or evolution. Check summary, dex, battle views, level-up, evolution, and save/reload. Report omitted configurations and untested views.
