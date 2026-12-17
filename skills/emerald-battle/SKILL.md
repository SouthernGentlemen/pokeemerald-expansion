---
name: emerald-battle
description: Implement and test battle moves, abilities, held effects, and configurable combat rules in this fork. Use for changes to battle behavior.
---

# Change a battle rule

Describe when the effect triggers, legal targets, ordering, duration, failure message, and cleanup. Identify the closest existing effect and one interaction that must stay unchanged. Search the active configuration and guards in include/config/ before adding a switch. Follow docs/STYLEGUIDE.md for C changes.

## Trace the behavior

- Moves start in `include/constants/moves.h` and `src/data/moves_info.h`. Check targeting, category, accuracy, flags, description, and .battleAnimScript in `data/battle_anim_scripts.s`. Prefer an existing effect when the behavior matches. For new ordinary moves use the custom section. With the current enum, assign the first custom move to MOVES_COUNT_GEN9 and let MOVES_COUNT follow the final custom entry. Verify FIRST_Z_MOVE and subsequent ranges, indexing, saved IDs, and at least one intended access path.
- Distinguish main effects from additional effects. Example, EFFECT_SPIKES in `src/data/battle_move_effects.h` holds metadata. MOVE_EFFECT_SPIKES in the move's additionalEffects dispatches to HandleSetEffectSpikes in `src/battle_set_effect.c`. Follow callers, failure checks and later switch-in damage separately. Search shared handlers before changing all their users.
- For abilities start with `include/constants/abilities.h` and `src/data/abilities.h`. For held items follow .holdEffect and parameters in `src/data/items.h`. Miracle Seed uses HOLD_EFFECT_TYPE_POWER and .secondaryId for type. Check triggers, suppression, consumption, switching, AI evaluation, messages, and doubles where relevant.

## Prove the change

Check generation-specific consumers separately. For example, GetMetronomeMove in src/battle_move_resolution.c samples only through the selected generation's count minus one. Decide whether a custom move belongs in that pool before changing selection logic.

Find an adjacent test by name. Use `test/battle/move_effect/spikes.c` for ASSUMPTIONS, PARAMETRIZE, GIVEN, WHEN, SCENE and exact assertions. Use a shared name prefix. Test the desired observable effect and its nearest failure or immunity. For a cap, assert both rejection and unchanged subsequent damage. For timing, assert the turn or ordering. Avoid assuming the outcome under test. See `docs/tutorials/how_to_testing_system.md` for the harness.

Run the relevant filter from source using AGENTS.md. For example, from the root with the toolchain on PATH:

```sh
mkdir -p build
make -j8 check TESTS="Spikes" > build/battle-check.log 2>&1
result=$?
tail -15 build/battle-check.log
echo "make exit status: $result"
```

Check result and passed/total. Treat zero matches as unverified even on success. Broaden the run for shared logic and build the default ROM separately. Report the actual filter, failures, skips, and any unplayed interactions.
