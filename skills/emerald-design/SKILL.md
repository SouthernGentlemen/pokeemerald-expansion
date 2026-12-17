---
name: emerald-design
description: Design or review original playable content in this fork, from a single encounter to a multi-map quest. Use for concepts, progression, balance, and cross-system implementation plans.
---

# Design a playable slice

Start with the requested player experience. For design-only work, deliver a concrete proposal in chat. For a build request, carry the same decisions into the relevant implementation skills in AGENTS.md. Keep decisions proportional to the change.

## Establish what the player can do

From the repository root, run `python3 skills/emerald-design/scripts/inspect_map.py Route102` with the actual map name or MAP constant. Compare the approach and exit maps if pacing matters. For a new location, inspect the intended entrance and a similar existing map.

The report shows source registrations, shared owners, static warps, zero-based event indices, and nominal encounter weights by method. It includes maps across versions. Verify active version, script warps, visibility, collision, and progression separately. Array positions are not object local IDs. Redirect long reports to build/ and inspect the tail.

Trace the first reachable visit using the entrance, story flags, available traversal moves, and one nearby trainer party. Separate confirmed facts from assumptions about levels, money, healing, and party composition. Identify what a returning player would already know or own.

## Make the design testable

- Describe the first cue, the decision or action it invites, the observable result, and what changes on return. For dialogue, write the actual short lines and fit them to the NPC's knowledge.
- Sketch the critical path and optional detour. Check what happens if the player skips the hint, approaches backwards, loses, leaves halfway, or arrives with the objective already met.
- Compare the reward to its earliest existing source and the next meaningful challenge. For rarity, compare combined slot weights and levels. For battles, name a counter available before the fight and a fallback for players who missed it.
- Map each changed behavior to a source file, persistent state if any, and a check a player can perform. Identify shared data and existing saves at risk. Keep optional extensions separate from the smallest complete version.

## Worked example for sizing a first change

A proposed Route 102 field lesson could let a child point out a rare local sighting. The existing LittleBoy interaction is a single NPC message. Inspect its text and other references before replacing anything. Ralts occupies land slot 9 at level 4 with nominal weight 4/100. Requiring a catch could take about 25 independent unmodified land encounters on average. A hint can teach rarity without blocking travel.

For a one-line hint, keep the object and encounter table intact. For a one-time prize, specify eligibility (seen, caught, or currently carried), success, bag-full retry, and repeat dialogue. Those are different scopes. Verify the original route remains traversable either way. Treat this as an example, not an approved change.
