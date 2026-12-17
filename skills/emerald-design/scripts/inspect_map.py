#!/usr/bin/env python3
"""Report map dependencies and nominal encounter weights from checkout sources."""
import argparse
from collections import defaultdict
import json
from pathlib import Path


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def encounters(group, entry):
    print("Encounter table", entry["base_label"])
    for field in group["fields"]:
        method = field["type"]
        if method not in entry:
            continue
        table = entry[method]
        slots = table["mons"]
        weights = field["encounter_rates"]
        if len(slots) != len(weights):
            raise ValueError(f"{method}: {len(slots)} slots for {len(weights)} weights")
        for label, indices in field.get("groups", {method: range(len(slots))}).items():
            by_species = defaultdict(list)
            for i in indices:
                mon = slots[i]
                low, high = mon["min_level"], mon["max_level"]
                if low > high:
                    raise ValueError(f"{method} slot {i}: inverted level range")
                levels = str(low) if low == high else f"{low}-{high}"
                by_species[mon["species"]].append((i, levels, weights[i]))
            total = sum(weights[i] for i in indices)
            print(f"  {label} (encounter_rate={table['encounter_rate']}, nominal weight total={total})")
            for species, rows in by_species.items():
                detail = ", ".join(f"#{i} Lv{level} w{w}" for i, level, w in rows)
                print(f"    {species} {sum(row[2] for row in rows)}/{total}  {detail}")


def inspect(root, query):
    maps = {}
    for path in sorted((root / "data/maps").glob("*/map.json")):
        m = read(path)
        maps[m["name"]] = m
    matches = [m for m in maps.values() if query in (m["id"], m["name"])]
    if len(matches) != 1:
        raise ValueError(f"expected one map for {query!r}, found {len(matches)}")
    m = matches[0]
    name = m["name"]
    groups = read(root / "data/maps/map_groups.json")
    membership = [g for g in groups["group_order"] if name in groups[g]]
    print(name, m["id"], ", ".join(membership) or "(unregistered)")
    layouts = read(root / "data/layouts/layouts.json")["layouts"]
    selected = [item for item in layouts if item["id"] == m["layout"]]
    if len(selected) != 1:
        raise ValueError(f"expected one layout for {m['layout']}, found {len(selected)}")
    layout = selected[0]
    print(m["layout"], layout["width"], "x", layout["height"], layout["blockdata_filepath"],
          layout.get("layout_version", "(implicit version)"))
    print("tilesets", layout["primary_tileset"], layout["secondary_tileset"])
    for key, default in (("layout", m["layout"]), ("shared_events_map", name),
                         ("shared_scripts_map", name)):
        owner = m.get(key, default)
        others = [n for n, data in maps.items()
                  if n != name and data.get(key, n) == owner]
        print(key, owner, "also used by", ", ".join(others) or "no other maps")
    events = maps[m.get("shared_events_map", name)]
    for c in m.get("connections") or []:
        print("connection", c["direction"], c["map"], "offset", c["offset"])
    for key in ("warp_events", "object_events", "coord_events", "bg_events"):
        for i, e in enumerate(events.get(key, [])):
            fields = ("script", "item", "quantity", "weather", "secret_base_id", "local_id",
                      "target_map", "target_local_id", "dest_map", "dest_warp_id",
                      "elevation", "flag", "var", "var_value")
            if e.get("trainer_type", "TRAINER_TYPE_NONE") != "TRAINER_TYPE_NONE":
                fields += ("trainer_type", "trainer_sight_or_berry_tree_id", "movement_type")
            print(f"{key}[{i}] ({e['x']},{e['y']})",
                  " ".join(f"{k}={e[k]}" for k in fields if k in e))
    for n, other in maps.items():
        source = maps[other.get("shared_events_map", n)]
        for i, w in enumerate(source.get("warp_events", [])):
            if w["dest_map"] == m["id"]:
                print(f"incoming {n} warp[{i}] -> {w['dest_warp_id']}")
    found = False
    for group in read(root / "src/data/wild_encounters.json")["wild_encounter_groups"]:
        if group["for_maps"]:
            for entry in group["encounters"]:
                if entry["map"] == m["id"]:
                    encounters(group, entry)
                    found = True
    if not found:
        print("No direct map encounter table")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map", help="exact map name or constant, e.g. Route102 or MAP_ROUTE102")
    args = parser.parse_args()
    try:
        inspect(Path.cwd(), args.map)
    except (OSError, KeyError, ValueError, IndexError, TypeError) as error:
        parser.error(f"{error} (run from repository root and check source data)")
