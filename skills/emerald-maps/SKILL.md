---
name: emerald-maps
description: Build or review Emerald locations, map layouts, connections, warps, tiles, and object placement. Use for physical world changes and navigation.
---

# Build a location

1. Run `python3 skills/emerald-design/scripts/inspect_map.py OldaleTown` from the root, substituting the target. Inspect both ends of each affected link. Sketch walkable entry, exit, intended obstacle, and return route with coordinates and elevation.
2. Resolve `data/maps/<Name>/map.json` to its layout in `data/layouts/layouts.json`. Check other owners of the layout, blockdata, border, tilesets, shared_events_map and shared_scripts_map. A local NPC usually needs only an event edit. For a unique floor plan on a shared layout, give it separate blockdata and a distinct layout entry. Keep the shared original intact.
3. For a new map, follow a nearby map of the same version. Register the name in the appropriate group in `data/maps/map_groups.json`, preserve existing indices, check `tools/mapjson/required_map_defines.json`, and match the active layout_version. Wire the MapScripts label through the relevant include chain (Emerald example in `data/event_scripts.s`). A map with no callbacks still needs a valid table, as in Route102. Confirm map section, music, weather, battle scene, and movement permissions.
4. Use the destination map constant and its zero-based warp index for a fixed warp. Check incoming references before reordering or deleting any warp. Preserve special destinations and scripted returns. For seamless connections check opposite directions, offset signs, and matching walkable edges. Test both ways.
5. Check placement against existing objects, movements, sight lines, coordinate triggers, and door landings. Track any local IDs used by movement or removal scripts. Use emerald-events for behavior.

## Terrain and verification

For binary edits, decode the original grid first. Each map.bin cell occupies two bytes, little-endian, in row order. See `include/global.fieldmap.h` for metatile bits 0–9, collision 10–11, elevation 12–15. Preserve unrelated bits. Verify file size equals width × height × 2 and report changed coordinates and before/after values. Check the selected tilesets' behaviors, including ledges and water. A valid cell number alone cannot prove walkability.

Build the ROM per AGENTS.md. Check `map_data_rules.mk` when diagnosing generated headers, events or connections. Review the diff for unrelated map rewrites. Walk in and back from each entrance, check edge seams and camera borders, save and reload inside, and try leaving after the event. Clearly mark unplayed paths.
