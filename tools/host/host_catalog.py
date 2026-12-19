#!/usr/bin/env python3
"""Write the v1.0 game catalog from the descriptor compiled into a HOST=1 ROM.

usage: host_catalog.py [--cc CC] [--cppflags FLAGS] ROM MAP OUT
       host_catalog.py [--cc CC] [--cppflags FLAGS] --check ROM MAP
       host_catalog.py [--cc CC] [--cppflags FLAGS] --fixtures DIR ROM MAP

The first form writes OUT. Like the manifest it names the committed revision,
so it is refused for a tree with uncommitted or untracked changes. --check runs
every check on any tree and prints the rules digest; --fixtures also writes the
roster and save fixtures shared with test/plaza_roster_cases.h.

Every value is read back from the ROM through gHostCatalog (include/host_catalog.h):
rental templates, presets, looks and portraits, species, learnsets, names, item
hold effects, the map and the format. The compiler only names constants, by
evaluating the engine's headers. The rules PlazaValid applies are evaluated here
from that data and must reproduce HOST_CATALOG_RULES_DIGEST, which the native
"Host catalog" test checks against the engine itself. Rental and preset IDs must
match the append-only ledger plaza_ids.json.
"""
import argparse
import hashlib
import json
import os
import re
import shlex
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from host_manifest import revision, symbols  # noqa: E402


def fail(message, out=None):
    if out and os.path.exists(out):
        os.remove(out)
    sys.exit(f"host_catalog: {message}")

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LEDGER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "plaza_ids.json")
ROSTER_CASES = os.path.join(ROOT, "test", "plaza_roster_cases.h")
EXHIBITION_CASES = os.path.join(ROOT, "test", "plaza_exhibition_cases.h")
MATCH_CASES = os.path.join(ROOT, "test", "plaza_match_cases.h")
MAGIC = b"EXPHOSTCAT-v1".ljust(16, b"\0")
ROM_BASE = 0x08000000
HEADER = struct.Struct("<16sHHHHI")
FIELD = struct.Struct("<12sI")
EOS = 0xFF
CHAR_QUESTION_MARK = 0xAC
STAT_ORDER = ["hp", "atk", "def", "spe", "spa", "spd"]
COUNTERS = {2: "heldItems", 3: "megaStones", 4: "zCrystals", 5: "berries", 6: "battleSupplies"}
REQUIRED = """schema singles level rentals bans picks teamSlots nameLen rulesDigest moveSlots stats
evPerStat evTotal ivMax natureCount abilitySlot wireRental wireTeam sets setItem setMoves setSet
setNature setAbility setEv setIv setReserved species presets presetNames looks lookGfx lookGfxSize
lookPic lookPicSize lookGender lookGenSize lookName trainerPics picBack speciesInfo spName spNameSize
spTypes spTypeSize spAbilities spAbilSize spBaseHP spLevelUp spTeachable levelUpSize levelUpMove
levelUpMvSz levelUpEnd moveUnavail speciesEgg movesInfo moveName itemsInfo itemName itemHold
naturesInfo natureName abilityInfo abilityName typesInfo typeName mapGroups map hdrLayout layoutW
layoutH lobbyY courtEntryX courtEntryY lobbyEntryX lobbyEntryY""".split()

# Wire layout v1 (include/plaza_transport.h).
W_ITEM, W_MOVES, W_SET, W_NATURE, W_ABILITY, W_EV, W_IV, W_RESERVED, W_PAD = 0, 2, 10, 11, 12, 13, 19, 25, 26
W_RENTAL, W_NAME, W_TEAM_PAD, W_TEAM = 28, 168, 178, 180

# Items Counter() in src/plaza.c sells at the battle supplies desk.
SUPPLY_RANGES = [("ITEM_NORMAL_GEM", "ITEM_FAIRY_GEM"), ("ITEM_ELECTRIC_SEED", "ITEM_GRASSY_SEED"),
                 ("ITEM_ABSORB_BULB", "ITEM_SNOWBALL")]
SUPPLY_ITEMS = """ITEM_ADRENALINE_ORB ITEM_BLUNDER_POLICY ITEM_ROOM_SERVICE ITEM_BERRY_JUICE ITEM_FOCUS_SASH
ITEM_WEAKNESS_POLICY ITEM_EJECT_BUTTON ITEM_EJECT_PACK ITEM_RED_CARD ITEM_THROAT_SPRAY ITEM_POWER_HERB
ITEM_WHITE_HERB ITEM_MENTAL_HERB ITEM_MIRROR_HERB ITEM_BOOSTER_ENERGY ITEM_AIR_BALLOON""".split()
UNSOLD_EFFECTS = """HOLD_EFFECT_NONE HOLD_EFFECT_EXP_SHARE HOLD_EFFECT_FRIENDSHIP_UP HOLD_EFFECT_DOUBLE_PRIZE
HOLD_EFFECT_REPEL HOLD_EFFECT_CAN_ALWAYS_RUN HOLD_EFFECT_PREVENT_EVOLVE HOLD_EFFECT_LUCKY_EGG""".split()
EXTRA_NAMES = ["FIRST_BERRY_INDEX", "LAST_BERRY_INDEX", "ITEMS_COUNT", "MOVES_COUNT", "NUM_SPECIES",
               "ITEM_ENIGMA_BERRY_E_READER", "HOLD_EFFECT_MEGA_STONE", "HOLD_EFFECT_Z_CRYSTAL"]
EXTRA_NAMES += [n for pair in SUPPLY_RANGES for n in pair] + SUPPLY_ITEMS + UNSOLD_EFFECTS
# Engine constants the World uses outside the Plaza (its existing NPC leads). They join the
# species and moves tables even when no rental needs them; "world" lists their canonical keys.
WORLD_CONSTANTS = {"species": ["SPECIES_ZIGZAGOON", "SPECIES_WURMPLE"],
                   "moves": ["MOVE_TACKLE", "MOVE_GROWL", "MOVE_TAIL_WHIP", "MOVE_STRING_SHOT"]}

STUB = "".join(f'#include "{h}"\n' for h in (
    "global.h", "constants/abilities.h", "constants/characters.h", "constants/event_objects.h",
    "constants/hold_effects.h", "constants/items.h", "constants/map_groups.h", "constants/moves.h",
    "constants/pokemon.h", "constants/species.h", "constants/trainers.h"))

# Constant families: (enum tag or None for any enum, name prefix).
FAMILIES = {
    "species": ("Species", "SPECIES_"),
    "move": ("Move", "MOVE_"),
    "item": ("Item", "ITEM_"),
    "ability": ("Ability", "ABILITY_"),
    "type": ("Type", "TYPE_"),
    "holdEffect": ("HoldEffect", "HOLD_EFFECT_"),
    "trainerPic": ("TrainerPicID", "TRAINER_PIC_"),
    "gender": ("Gender", ""),
    "gfx": (None, "OBJ_EVENT_GFX_"),
    "map": (None, "MAP_"),
}


class CatalogError(ValueError):
    pass


def fnv1a(data, h=0x811C9DC5):
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def load_charmap():
    """Map each single game byte to its first Latin spelling in charmap.txt."""
    chars = {}
    with open(os.path.join(ROOT, "charmap.txt"), encoding="utf-8") as f:
        for line in f:
            m = re.match(r"^'(\\'|[^'])'\s*=\s*([0-9A-Fa-f]{2})\s*(?:@.*)?$", line.rstrip("\n"))
            if not m:
                continue
            ch = "'" if m.group(1) == "\\'" else m.group(1)
            if ch == "あ":
                break
            code = int(m.group(2), 16)
            chars.setdefault(code, ch)
    chars[0xB4] = "'"  # Both ' and ’ encode as B4; the catalog uses ASCII.
    return chars


class Rom:
    def __init__(self, data, charmap):
        self.data = data
        self.charmap = charmap

    def off(self, address, size=1):
        o = address - ROM_BASE
        if not 0 <= o <= len(self.data) - size:
            raise CatalogError(f"address {address:#x} is outside the ROM")
        return o

    def uint(self, address, size):
        o = self.off(address, size)
        return int.from_bytes(self.data[o:o + size], "little")

    def sint(self, address, size):
        o = self.off(address, size)
        return int.from_bytes(self.data[o:o + size], "little", signed=True)

    def raw(self, address, size):
        o = self.off(address, size)
        return self.data[o:o + size]

    def table(self, address):
        data, count, stride = struct.unpack("<III", self.raw(address, 12))
        if count and stride:
            self.off(data, count * stride)
        return data, count, stride

    def text(self, address, limit=64):
        out = []
        for i in range(limit):
            b = self.uint(address + i, 1)
            if b == EOS:
                return "".join(out)
            out.append(self.charmap.get(b, f"{{{b:02X}}}"))
        raise CatalogError(f"string at {address:#x} has no terminator within {limit} bytes")

    def text_at(self, pointer_address):
        pointer = self.uint(pointer_address, 4)
        return self.text(pointer) if pointer else None


class Constants:
    """Constant names the engine's headers declare, with values the compiler computes."""

    def __init__(self, cc, cppflags, extra=()):
        # The build's ABI: arm-none-eabi otherwise shortens enums and rejects their bitfields.
        flags = shlex.split(cppflags) + ["-mabi=apcs-gnu", "-mthumb"]
        pre = self.run([cc, "-E", *flags, "-x", "c", "-"], STUB)
        macros = self.run([cc, "-E", "-dM", *flags, "-x", "c", "-"], STUB)
        self.order = {}
        names = []
        for m in re.finditer(r"\benum\s+(?:__attribute__\(\(packed\)\)\s*)?(\w*)\s*\{([^{}]*)\}", pre):
            tag = m.group(1) or None
            for part in m.group(2).split(","):
                n = re.match(r"\s*([A-Za-z_]\w*)", part)
                if n:
                    names.append(n.group(1))
                    self.order.setdefault(n.group(1), (tag, len(self.order)))
        natures = re.findall(r"^#define (NATURE_[A-Z_]+) (\S.*)$", macros, re.M)
        names += [n for n, _ in natures]
        for n, _ in natures:
            self.order.setdefault(n, ("nature", len(self.order)))
        names += [n for n in list(EXTRA_NAMES) + list(extra) if n not in self.order]
        names = list(dict.fromkeys(names))
        self.values = dict(zip(names, self.evaluate(cc, flags, names)))
        self.reverse, self.others = {}, {}
        for family, (tag, prefix) in list(FAMILIES.items()) + [("nature", ("nature", "NATURE_"))]:
            table, others = {}, {}
            for name, (t, _) in sorted(self.order.items(), key=lambda kv: kv[1][1]):
                if (tag is None or t == tag) and name.startswith(prefix):
                    if table.setdefault(self.values[name], name) != name:
                        others.setdefault(self.values[name], []).append(name)
            self.reverse[family], self.others[family] = table, others

    @staticmethod
    def run(cmd, source):
        p = subprocess.run(cmd, input=source, capture_output=True, text=True, cwd=ROOT)
        if p.returncode:
            raise CatalogError(f"{' '.join(cmd[:2])} failed: {p.stderr.strip()[:2000]}")
        return p.stdout

    def evaluate(self, cc, flags, names):
        body = STUB + "const int gCatalogValues[] = {\n" + "".join(f"    {n},\n" for n in names) + "};\n"
        asm = self.run([cc, "-S", "-O0", "-o", "-", *flags, "-x", "c", "-"], body)
        start = asm.index("gCatalogValues:\n")
        values = []
        for line in asm[start:].splitlines()[1:]:
            line = line.strip()
            if line.startswith(".word"):
                values.append(int(line.split()[1], 0) & 0xFFFFFFFF)
            elif line.startswith(".space"):
                values += [0] * (int(line.split()[1], 0) // 4)
            elif line.startswith(".size") or line.endswith(":"):
                break
        if len(values) != len(names):
            raise CatalogError(f"compiler gave {len(values)} values for {len(names)} constants")
        return values

    def __getitem__(self, name):
        return self.values[name]

    def aliases(self, family, value):
        """Later names for the same value, such as SPECIES_AEGISLASH for SPECIES_AEGISLASH_SHIELD."""
        return self.others[family].get(value, [])

    def name(self, family, value):
        try:
            return self.reverse[family][value]
        except KeyError:
            raise CatalogError(f"no {family} constant has value {value}") from None


def read_descriptor(rom, syms):
    hits = [m.start() for m in re.finditer(re.escape(MAGIC), rom.data)]
    if len(hits) != 1:
        raise CatalogError(f"expected one catalog magic, found {len(hits)}")
    offset = hits[0]
    if offset != syms["gHostCatalog"] - ROM_BASE or offset % 4:
        raise CatalogError(f"catalog at {offset:#x} does not match gHostCatalog {syms['gHostCatalog']:#x}")
    magic, size, major, minor, count, fields = HEADER.unpack_from(rom.data, offset)
    if (size, major, minor) != (HEADER.size, 1, 0):
        raise CatalogError(f"catalog header {(size, major, minor)} is not v1.0")
    if fields != syms["gHostCatalogFields"]:
        raise CatalogError("catalog field table does not match gHostCatalogFields")
    values = {}
    for i in range(count):
        raw, value = FIELD.unpack(rom.raw(fields + i * FIELD.size, FIELD.size))
        name = raw.split(b"\0")[0].decode("ascii")
        if raw[len(name):].strip(b"\0") or name in values:
            raise CatalogError(f"catalog field {i} is malformed or repeated")
        values[name] = value
    missing = [n for n in REQUIRED if n not in values]
    if missing:
        raise CatalogError(f"catalog lacks {', '.join(missing)}")
    return offset, values


class Engine:
    """The engine's tables as the ROM holds them, and the rules PlazaValid applies."""

    def __init__(self, rom, f, k):
        self.rom, self.f, self.k = rom, f, k
        self.sets = rom.table(f["sets"])
        self.species_table = rom.table(f["species"])
        self.presets = rom.table(f["presets"])
        self.preset_names = rom.table(f["presetNames"])
        self.looks = rom.table(f["looks"])
        self.species_info = rom.table(f["speciesInfo"])
        self.moves_info = rom.table(f["movesInfo"])
        self.items_info = rom.table(f["itemsInfo"])
        self.natures_info = rom.table(f["naturesInfo"])
        self.abilities_info = rom.table(f["abilityInfo"])
        self.types_info = rom.table(f["typesInfo"])
        self.trainer_pics = rom.table(f["trainerPics"])
        if self.sets[1] != self.species_table[1] or self.sets[2] != f["wireRental"]:
            raise CatalogError("rental tables disagree with each other or with the wire size")
        for name, value in (("ITEMS_COUNT", self.items_info[1]), ("MOVES_COUNT", self.moves_info[1]),
                            ("NUM_SPECIES", self.species_info[1])):
            if k[name] != value:
                raise CatalogError(f"{name} is {k[name]} in the headers but {value} in the ROM")
        self._teach, self._level = {}, {}

    # --- raw records -------------------------------------------------------
    def rental(self, set_id):
        f, base = self.f, self.sets[0] + set_id * self.sets[2]
        return self.decode_rental(self.rom.raw(base, self.sets[2]), f)

    @staticmethod
    def decode_rental(b, f=None):
        o = f or {"setItem": W_ITEM, "setMoves": W_MOVES, "setSet": W_SET, "setNature": W_NATURE,
                  "setAbility": W_ABILITY, "setEv": W_EV, "setIv": W_IV, "setReserved": W_RESERVED}
        u16 = lambda i: b[i] | b[i + 1] << 8
        return {"item": u16(o["setItem"]), "moves": [u16(o["setMoves"] + 2 * i) for i in range(4)],
                "set": b[o["setSet"]], "nature": b[o["setNature"]], "ability": b[o["setAbility"]],
                "ev": list(b[o["setEv"]:o["setEv"] + 6]), "iv": list(b[o["setIv"]:o["setIv"] + 6]),
                "reserved": b[o["setReserved"]]}

    def species_of(self, set_id):
        return self.rom.uint(self.species_table[0] + set_id * self.species_table[2], self.species_table[2])

    def info(self, species):
        return self.species_info[0] + species * self.species_info[2]

    def enabled(self, species):
        return 0 < species < self.species_info[1] and (
            self.rom.uint(self.info(species) + self.f["spBaseHP"], 1) > 0 or species == self.f["speciesEgg"])

    def sanitize(self, species):
        return species if species <= self.species_info[1] and (species == 0 or self.enabled(species)) else 0

    def ability(self, species, slot):
        size = self.f["spAbilSize"]
        return self.rom.uint(self.info(self.sanitize(species)) + self.f["spAbilities"] + slot * size, size)

    def types(self, species):
        size = self.f["spTypeSize"]
        base = self.info(species) + self.f["spTypes"]
        return list(dict.fromkeys(self.rom.uint(base + i * size, size) for i in range(2)))

    def teachable(self, species):
        species = self.sanitize(species)
        if species not in self._teach:
            pointer = self.rom.uint(self.info(species) + self.f["spTeachable"], 4) or \
                self.rom.uint(self.info(0) + self.f["spTeachable"], 4)
            moves = set()
            while (m := self.rom.uint(pointer, 2)) != self.f["moveUnavail"]:
                moves.add(m)
                pointer += 2
            self._teach[species] = moves
        return self._teach[species]

    def level_up(self, species):
        species = self.sanitize(species)
        if species not in self._level:
            pointer = self.rom.uint(self.info(species) + self.f["spLevelUp"], 4) or \
                self.rom.uint(self.info(0) + self.f["spLevelUp"], 4)
            moves, size = set(), self.f["levelUpMvSz"]
            while (m := self.rom.uint(pointer + self.f["levelUpMove"], size)) != self.f["levelUpEnd"]:
                moves.add(m)
                pointer += self.f["levelUpSize"]
            self._level[species] = moves
        return self._level[species]

    def item_name(self, item):
        return self.rom.text_at(self.items_info[0] + item * self.items_info[2] + self.f["itemName"])

    def hold_effect(self, item):
        return self.rom.uint(self.items_info[0] + item * self.items_info[2] + self.f["itemHold"], 1)

    # --- the rules of src/plaza.c ------------------------------------------
    def counter(self, item):
        """Counter(): the desk that sells an item, or 0 when a rental cannot hold it."""
        k = self.k
        if not item or item >= self.items_info[1] or item == k["ITEM_ENIGMA_BERRY_E_READER"]:
            return 0
        pointer = self.rom.uint(self.items_info[0] + item * self.items_info[2] + self.f["itemName"], 4)
        if not pointer or self.rom.uint(pointer, 1) == CHAR_QUESTION_MARK:
            return 0
        if k["FIRST_BERRY_INDEX"] <= item <= k["LAST_BERRY_INDEX"]:
            return 5
        effect = self.hold_effect(item)
        if effect == k["HOLD_EFFECT_MEGA_STONE"]:
            return 3
        if effect == k["HOLD_EFFECT_Z_CRYSTAL"]:
            return 4
        if effect in {k[n] for n in UNSOLD_EFFECTS}:
            return 0
        if any(k[a] <= item <= k[b] for a, b in SUPPLY_RANGES) or item in {k[n] for n in SUPPLY_ITEMS}:
            return 6
        return 2

    def legal_move(self, set_id, move):
        """LegalMove(): the template's moves, the level-up learnset or the teachable learnset."""
        if not move or move >= self.moves_info[1] or set_id >= self.sets[1]:
            return False
        if move in self.rental(set_id)["moves"]:
            return True
        species = self.species_of(set_id)
        if species != self.f["speciesEgg"] and move in self.teachable(species):
            return True
        return move in self.level_up(species)

    def valid(self, r):
        """PlazaValid()."""
        f = self.f
        if r["set"] >= self.sets[1] or r["nature"] >= f["natureCount"] or r["ability"] >= f["abilitySlot"]:
            return False
        species = self.species_of(r["set"])
        if not self.enabled(species) or not self.ability(species, r["ability"]):
            return False
        if (r["item"] and not self.counter(r["item"])) or r["reserved"]:
            return False
        if any(v > f["ivMax"] for v in r["iv"]) or any(v > f["evPerStat"] for v in r["ev"]):
            return False
        moves = r["moves"]
        if not all(self.legal_move(r["set"], m) for m in moves) or len(set(moves)) != len(moves):
            return False
        return sum(r["ev"]) <= f["evTotal"]

    def legal_moves(self, set_id):
        return [m for m in range(1, self.moves_info[1]) if self.legal_move(set_id, m)]

    def rules_digest(self):
        stream = bytearray()
        for set_id in range(self.sets[1]):
            stream += struct.pack("<HB", set_id, self.valid(self.rental(set_id)))
            for m in self.legal_moves(set_id):
                stream += struct.pack("<H", m)
            stream += struct.pack("<H", 0xFFFF)
        for item in range(1, self.items_info[1]):
            if c := self.counter(item):
                stream += struct.pack("<HB", item, c)
        return fnv1a(stream)

    # --- wire records ------------------------------------------------------
    def preset_wire(self, preset):
        ids = self.rom.raw(self.presets[0] + preset * self.presets[2], self.presets[2])
        team = bytearray(W_TEAM)
        for slot, set_id in enumerate(ids):
            team[slot * W_RENTAL:slot * W_RENTAL + W_PAD] = self.rom.raw(self.sets[0] + set_id * self.sets[2], W_PAD)
        name = self.rom.raw(self.preset_names[0] + preset * self.preset_names[2], self.preset_names[2])
        end = name.index(EOS) if EOS in name else len(name)
        team[W_NAME:W_NAME + end + 1] = name[:end + 1]
        return team

    def stage_status(self, team):
        """HOST_CMD_STAGE_TEAM: 0 when the engine stages the team, 4 when it is invalid."""
        if team[W_TEAM_PAD] or team[W_TEAM_PAD + 1] or EOS not in team[W_NAME:W_NAME + self.f["nameLen"]]:
            return 4
        for slot in range(self.f["rentals"]):
            rec = team[slot * W_RENTAL:(slot + 1) * W_RENTAL]
            if rec[W_PAD] or rec[W_PAD + 1] or not self.valid(self.decode_rental(rec)):
                return 4
        return 0


def check_ledger(rentals, presets):
    with open(LEDGER, encoding="utf-8") as f:
        ledger = json.load(f)
    for kind, compiled in (("rentals", rentals), ("presets", presets)):
        known = ledger[kind]
        for i, entry in enumerate(known):
            if i >= len(compiled):
                raise CatalogError(f"{kind[:-1]} {i} ({entry}) was removed; IDs are append-only, so keep it")
            if compiled[i] != entry:
                raise CatalogError(f"{kind[:-1]} {i} is {compiled[i]} but plaza_ids.json records {entry}; "
                                   "IDs are never reassigned")
        if len(compiled) > len(known):
            raise CatalogError(f"{kind} {len(known)}..{len(compiled) - 1} are new: append "
                               f"{compiled[len(known):]} to tools/host/plaza_ids.json")


def build(rom, f, k):
    e = Engine(rom, f, k)
    digest = e.rules_digest()
    if digest != f["rulesDigest"]:
        raise CatalogError(f"the rules digest is {digest:#010x} but the ROM declares {f['rulesDigest']:#010x}; "
                           "if rentals, learnsets or items changed on purpose, set HOST_CATALOG_RULES_DIGEST "
                           f"to {digest:#010x} in include/host_catalog.h")

    rentals, species, moves, items, abilities, types = [], {}, {}, {}, {}, {}

    def add_species(sp):
        sp_name = k.name("species", sp)
        if sp_name not in species:
            slots = []
            for slot in range(f["abilitySlot"]):
                if a := e.ability(sp, slot):
                    a_name = k.name("ability", a)
                    abilities[a_name] = {"id": a, "name": rom.text(e.abilities_info[0] + a * e.abilities_info[2]
                                                                  + f["abilityName"], e.abilities_info[2])}
                    slots.append({"slot": slot, "ability": a_name, "hidden": slot == f["abilitySlot"] - 1})
            t_names = []
            for t in e.types(sp):
                t_name = k.name("type", t)
                types[t_name] = {"id": t, "name": rom.text(e.types_info[0] + t * e.types_info[2] + f["typeName"],
                                                           e.types_info[2])}
                t_names.append(t_name)
            species[sp_name] = {"id": sp, "name": rom.text(e.info(sp) + f["spName"], f["spNameSize"]),
                                "aliases": k.aliases("species", sp), "enabled": e.enabled(sp),
                                "types": t_names, "abilities": slots}
        return sp_name

    def add_move(m):
        if (m_name := k.name("move", m)) not in moves:
            moves[m_name] = {"id": m, "name": rom.text_at(e.moves_info[0] + m * e.moves_info[2] + f["moveName"])}
        return m_name

    for set_id in range(e.sets[1]):
        r = e.rental(set_id)
        if r["set"] != set_id:
            raise CatalogError(f"rental template {set_id} names set {r['set']}")
        sp_name = add_species(e.species_of(set_id))
        legal = e.legal_moves(set_id)
        for m in legal:
            add_move(m)
        rentals.append({
            "id": set_id,
            "species": sp_name,
            "enabled": e.valid(r),
            "template": {
                "item": k.name("item", r["item"]) if r["item"] else None,
                "moves": [k.name("move", m) for m in r["moves"]],
                "nature": k.name("nature", r["nature"]),
                "abilitySlot": r["ability"],
                "evs": dict(zip(STAT_ORDER, r["ev"])),
                "ivs": dict(zip(STAT_ORDER, r["iv"])),
            },
            "legalMoves": [k.name("move", m) for m in legal],
        })
    world = {}
    for family, names in WORLD_CONSTANTS.items():
        add = add_species if family == "species" else add_move
        try:
            world[family] = [add(k[name]) for name in names]
        except KeyError as missing:
            raise CatalogError(f"the World constant {missing} is not declared by the engine") from None
    for item in range(1, e.items_info[1]):
        if c := e.counter(item):
            items[k.name("item", item)] = {"id": item, "name": e.item_name(item), "counter": COUNTERS[c],
                                           "holdEffect": k.name("holdEffect", e.hold_effect(item))}
    natures = {k.name("nature", n): {"id": n, "name": rom.text_at(e.natures_info[0] + n * e.natures_info[2]
                                                                  + f["natureName"])}
               for n in range(e.natures_info[1])}

    presets = []
    for p in range(e.presets[1]):
        ids = list(rom.raw(e.presets[0] + p * e.presets[2], e.presets[2]))
        if any(i >= e.sets[1] for i in ids):
            raise CatalogError(f"preset {p} names a missing rental")
        name = rom.text(e.preset_names[0] + p * e.preset_names[2], e.preset_names[2])
        presets.append({"id": p, "name": name, "rentals": ids,
                        "valid": e.stage_status(e.preset_wire(p)) == 0})

    looks, seen = [], set()
    pic_size, gender_size = f["lookPicSize"], f["lookGenSize"]
    for order in range(e.looks[1]):
        base = e.looks[0] + order * e.looks[2]
        gfx = rom.uint(base + f["lookGfx"], f["lookGfxSize"])
        pic = rom.uint(base + f["lookPic"], pic_size)
        gender = rom.uint(base + f["lookGender"], gender_size)
        if gfx in seen:
            raise CatalogError(f"look {order} repeats graphicsId {gfx}; looks are identified by graphicsId")
        seen.add(gfx)
        if pic >= e.trainer_pics[1]:
            raise CatalogError(f"look {order} has trainer pic {pic} beyond the table")
        none = k["TRAINER_PIC_NONE"]
        back = pic != none and rom.uint(e.trainer_pics[0] + pic * e.trainer_pics[2] + f["picBack"], 4) != 0
        looks.append({
            "graphicsId": gfx,
            "graphics": k.name("gfx", gfx),
            "trainerLook": gfx + 1,
            "order": order,
            "name": rom.text_at(base + f["lookName"]),
            "gender": k.name("gender", gender),
            "frontPic": None if pic == none else {"id": pic, "pic": k.name("trainerPic", pic)},
            "backPic": {"id": pic, "pic": k.name("trainerPic", pic)} if back else None,
        })

    map_value = f["map"]
    group, num = map_value >> 8, map_value & 0xFF
    groups, group_count, _ = rom.table(f["mapGroups"])
    if group >= group_count:
        raise CatalogError(f"map group {group} is beyond the {group_count} groups")
    header = rom.uint(rom.uint(groups + 4 * group, 4) + 4 * num, 4)
    layout = rom.uint(header + f["hdrLayout"], 4)
    width, height = rom.sint(layout + f["layoutW"], 4), rom.sint(layout + f["layoutH"], 4)
    lobby_y = f["lobbyY"]
    if not 0 < lobby_y < height or not (0 <= f["courtEntryY"] < lobby_y <= f["lobbyEntryY"] < height):
        raise CatalogError("court and lobby rows do not fit the map")

    check_ledger([r["species"] for r in rentals], [p["name"] for p in presets])

    return {
        "catalog": {"major": 1, "minor": 0},
        "revision": None,
        "romSha256": hashlib.sha256(rom.data).hexdigest(),
        "saveSchema": f["schema"],
        "rulesDigest": f"{digest:#010x}",
        "format": {
            "battle": "singles" if f["singles"] else "doubles",
            "level": f["level"],
            "rentals": f["rentals"],
            "bans": f["bans"],
            "picks": f["picks"],
            "pickOrder": "ordered",
            "leadFirst": True,
        },
        "constraints": {
            "movesPerRental": f["moveSlots"],
            "distinctMoves": True,
            "moveSources": ["template", "levelUp", "teachable"],
            "statOrder": STAT_ORDER,
            "evPerStat": f["evPerStat"],
            "evTotal": f["evTotal"],
            "ivMax": f["ivMax"],
            "natureCount": f["natureCount"],
            "abilitySlots": f["abilitySlot"],
            "itemOptional": True,
            "reservedMustBeZero": True,
            "duplicatesAcrossSlots": True,
            "teamNameBytes": f["nameLen"],
            "savedTeamSlots": f["teamSlots"],
            "wire": {"rentalBytes": f["wireRental"], "teamBytes": f["wireTeam"], "byteOrder": "little",
                     "header": "include/plaza_transport.h"},
        },
        "map": {
            "id": k.name("map", map_value),
            "value": map_value,
            "group": group,
            "num": num,
            "width": width,
            "height": height,
            "court": {"x0": 0, "y0": 0, "x1": width - 1, "y1": lobby_y - 1},
            "lobby": {"x0": 0, "y0": lobby_y, "x1": width - 1, "y1": height - 1},
            "courtEntry": {"x": f["courtEntryX"], "y": f["courtEntryY"]},
            "lobbyEntry": {"x": f["lobbyEntryX"], "y": f["lobbyEntryY"]},
        },
        "rentals": rentals,
        "presets": presets,
        "looks": looks,
        "world": world,
        "species": species,
        "moves": dict(sorted(moves.items(), key=lambda kv: kv[1]["id"])),
        "items": items,
        "natures": natures,
        "abilities": dict(sorted(abilities.items(), key=lambda kv: kv[1]["id"])),
        "types": dict(sorted(types.items(), key=lambda kv: kv[1]["id"])),
    }, e


# --- fixtures ---------------------------------------------------------------
CASE = re.compile(r"X\(\s*(\w+)\s*,\s*(TRUE|FALSE)\s*,\s*(\d+)\s*,\s*(\w+)\s*,\s*(\w+)\s*,\s*(\d+)\s*,\s*([^)]+?)\s*\)")


def roster_cases():
    with open(ROSTER_CASES, encoding="utf-8") as f:
        cases = CASE.findall(f.read())
    if not cases:
        raise CatalogError(f"no cases in {ROSTER_CASES}")
    return cases


def roster_value_names():
    return [c[6] for c in roster_cases() if not re.fullmatch(r"(0x[0-9A-Fa-f]+|\d+)", c[6])]


def apply_edit(team, slot, field, index, value):
    def rentals():
        return range(6) if slot == "ROSTER_ALL" else [int(slot)]
    for s in rentals():
        b = s * W_RENTAL
        if field == "NONE":
            pass
        elif field == "ITEM":
            team[b + W_ITEM:b + W_ITEM + 2] = struct.pack("<H", value)
        elif field == "MOVE":
            team[b + W_MOVES + 2 * index:b + W_MOVES + 2 * index + 2] = struct.pack("<H", value)
        elif field in ("SET", "NATURE", "ABILITY", "RESERVED"):
            team[b + {"SET": W_SET, "NATURE": W_NATURE, "ABILITY": W_ABILITY, "RESERVED": W_RESERVED}[field]] = value
        elif field == "EV":
            team[b + W_EV + index] = value
        elif field == "IV":
            team[b + W_IV + index] = value
        elif field == "PAD":
            team[b + W_PAD + index] = value
        elif field == "COPY":
            team[b:b + W_RENTAL] = team[index * W_RENTAL:(index + 1) * W_RENTAL]
        elif field == "TEAM_PAD":
            team[W_TEAM_PAD + index] = value
        elif field == "NAME_FILL":
            team[W_NAME:W_NAME + 10] = bytes([value]) * 10
        else:
            raise CatalogError(f"unknown roster field {field}")


def exhibition_rows(macro, columns, path=EXHIBITION_CASES):
    with open(path, encoding="utf-8") as fh:
        text = fh.read()
    body = re.search(rf"#define {macro}\(X\)((?:.*\\\n)*.*)", text)
    rows = re.findall(r"X\(([^)]*)\)", body.group(1)) if body else []
    if not rows:
        raise CatalogError(f"no {macro} rows in {path}")
    out = []
    for row in rows:
        values = [v.strip() for v in row.split(",")]
        if len(values) != len(columns) + 1 or not all(v.isdigit() for v in values[1:]):
            raise CatalogError(f"{macro} row {row!r} needs a name and {len(columns)} numbers")
        out.append({"case": values[0], **dict(zip(columns, map(int, values[1:])))})
    return out


def exhibition_snapshots(files, catalog):
    """Session and appearance regions test/plaza_catalog.c compares with the engine's own."""
    seq = 2
    m = catalog["map"]
    atlas = next(p for p in catalog["presets"] if p["id"] == 0)
    rentals = {r["id"]: r for r in catalog["rentals"]}
    original = [{"species": "SPECIES_ZIGZAGOON", "level": 5}, {"species": "SPECIES_WURMPLE", "level": 5}]
    rented = [{"species": rentals[i]["species"], "level": catalog["format"]["level"],
               "item": rentals[i]["template"]["item"], "rental": i} for i in atlas["rentals"]]
    sessions = []
    for row in exhibition_rows("PLAZA_EXHIBITION_CASES", ["x", "y", "plazaActive", "plazaDirty", "checkInCount",
                                                          "partyCount", "inBattle", "staged"]):
        b = bytearray(128)
        struct.pack_into("<IBBhhBBBBBB", b, 0, seq, m["group"], m["num"], row["x"], row["y"], row["plazaActive"],
                         row["plazaDirty"], row["checkInCount"], row["partyCount"], row["inBattle"], row["staged"])
        name = f"session_{row['case']}.bin"
        files[name] = bytes(b)
        active = row["plazaActive"] == 1
        sessions.append({**row, "file": name, "seq": seq, "map": m["id"], "mapGroup": m["group"], "mapNum": m["num"],
                         "party": rented if active else original, "checkIn": original if active else []})
    appearances = []
    looks = catalog["looks"]
    for row in exhibition_rows("PLAZA_APPEARANCE_CASES", ["look", "storyGender", "alternate"]):
        gender = row["storyGender"] ^ (row["alternate"] == 1)
        order = gender if row["look"] == 255 else row["look"]
        look = looks[order]
        if look["frontPic"] is None:
            raise CatalogError(f"appearance case {row['case']} uses look {order}, which has no front portrait")
        trainer_look = 0 if row["look"] == 255 else look["trainerLook"]
        b = bytearray(64)
        struct.pack_into("<IHHHHBB", b, 0, seq, trainer_look, look["graphicsId"], order, look["frontPic"]["id"],
                         gender, row["storyGender"])
        name = f"appearance_{row['case']}.bin"
        files[name] = bytes(b)
        appearances.append({**row, "file": name, "seq": seq, "trainerLook": trainer_look,
                            "graphicsId": look["graphicsId"], "graphics": look["graphics"], "lookIndex": order,
                            "frontPic": look["frontPic"]["id"], "frontPicKey": look["frontPic"]["pic"],
                            "appearanceGender": gender, "name": look["name"]})
    return {"source": "test/plaza_exhibition_cases.h", "staged": "preset 0 (Atlas) through HOST_CMD_STAGE_TEAM",
            "session": sessions, "appearance": appearances,
            "note": "seq is any stable even value; a reset clears the staged team"}


MATCH_COMMANDS = {32: ("LINEUP", 0x0020), 33: ("START", 0x0021), 34: ("FINISH", 0x0022), 35: ("ABORT", 0x0023)}
MATCH_STATUS = {0: "OK", 3: "bad state, nothing changed", 4: "invalid payload, nothing changed",
                5: "stale build or match id, nothing changed"}
MODES = {1: "duel", 2: "co-op", 3: "Plaza"}
EMPTY_NAME = bytes([EOS] + [0] * 9)


def match_fixtures(files, catalog, e):
    """E04 command, reply and session regions that test/plaza_match.c checks against the engine."""
    rentals = {r["id"]: r for r in catalog["rentals"]}
    presets = {p["id"]: p for p in catalog["presets"]}
    level = catalog["format"]["level"]
    m = catalog["map"]
    original = [{"species": "SPECIES_ZIGZAGOON", "level": 5}, {"species": "SPECIES_WURMPLE", "level": 5}]

    def mons(ids):
        return [{"rental": i, "species": rentals[i]["species"], "item": rentals[i]["template"]["item"],
                 "level": level} for i in ids]

    columns = ["battle", "cmd", "a", "b", "c", "d", "e", "f", "status", "len"] + [f"r{i}" for i in range(12)]

    def table(steps_macro, sessions_macro, home):
        """One run of steps with seq 1..n from preset `home` checked in, and its session rows."""
        sides, active, snapshot_party = {}, None, {}
        steps = []
        for seq, row in enumerate(exhibition_rows(steps_macro, columns, MATCH_CASES), 1):
            name, cmd = MATCH_COMMANDS[row["cmd"]]
            if row["cmd"] == 32:
                team = e.preset_wire(row["f"])
                team[W_NAME:W_NAME + len(EMPTY_NAME)] = EMPTY_NAME
                payload = bytes([row["a"], row["b"], row["c"], row["d"], row["e"], 0, 0, 0]) + bytes(team)
                fields = {"side": row["a"], "ban": row["b"], "picks": [row["c"], row["d"], row["e"]],
                          "preset": row["f"], "team": "preset with the empty name 0xFF + 9 zero bytes"}
            else:
                payload = struct.pack("<IBB2x", row["a"], row["b"], row["c"])
                key = {33: "mode", 34: "outcome", 35: "reason"}[row["cmd"]]
                fields = {"matchId": row["a"], key: row["b"]}
                if row["cmd"] == 33:
                    fields["localSide"] = row["c"]
            reply = bytes(row[f"r{i}"] for i in range(12))
            if any(reply[row["len"]:]):
                raise CatalogError(f"match step {row['case']} has reply bytes past its length")
            command = bytearray(256)
            struct.pack_into("<IHH", command, 0, seq, cmd, len(payload))
            command[8:8 + len(payload)] = payload
            region = bytearray(160)
            struct.pack_into("<IHHHH", region, 0, seq, cmd, row["status"], row["len"], 0)
            region[12:24] = reply
            files[f"cmd_{row['case']}.bin"] = bytes(command)
            files[f"reply_{row['case']}.bin"] = bytes(region)
            if row["status"] == 0 and row["cmd"] == 32:
                sides[row["a"]] = [presets[row["f"]]["rentals"][i] for i in fields["picks"]]
            elif row["status"] == 0 and row["cmd"] == 33:
                active = (sides[row["c"]], sides[row["c"] ^ 1])
            elif row["status"] == 0:
                active = None
            snapshot_party[seq] = active
            steps.append({"case": row["case"], "seq": seq, "command": name, "id": cmd, "len": len(payload),
                          "fields": fields, "inBattle": row["battle"], "status": row["status"],
                          "statusMeaning": MATCH_STATUS[row["status"]], "replyLen": row["len"],
                          "reply": list(reply[:row["len"]]), "file": f"cmd_{row['case']}.bin",
                          "replyFile": f"reply_{row['case']}.bin"})

        sessions = []
        for row in exhibition_rows(sessions_macro, ["after", "plazaActive", "plazaDirty", "checkInCount",
                                                    "partyCount", "inBattle", "staged", "exhibition", "mode",
                                                    "localSide", "stagedMask", "matchId", "opponentCount"],
                                   MATCH_CASES):
            b = bytearray(128)
            struct.pack_into("<IBBhhBBBBBBBBBBIB", b, 0, 2, m["group"], m["num"], 15, 16, row["plazaActive"],
                             row["plazaDirty"], row["checkInCount"], row["partyCount"], row["inBattle"], row["staged"],
                             row["exhibition"], row["mode"], row["localSide"], row["stagedMask"], row["matchId"],
                             row["opponentCount"])
            name = f"match_{row['case']}.bin"
            files[name] = bytes(b)
            lineup = snapshot_party[row["after"]]
            sessions.append({**row, "file": name, "seq": 2, "x": 15, "y": 16,
                             "afterStep": steps[row["after"] - 1]["case"],
                             "party": mons(lineup[0] if lineup else presets[home]["rentals"]),
                             "opponents": mons(lineup[1]) if lineup else [], "checkIn": original})
        return steps, sessions

    steps, sessions = table("PLAZA_MATCH_STEPS", "PLAZA_MATCH_SESSIONS", 0)
    guest_steps, guest_sessions = table("PLAZA_MATCH_GUEST_STEPS", "PLAZA_MATCH_GUEST_SESSIONS", 1)
    # The header region with HOST_CAP_EXHIBITION: caps 203 replaces the E02 header.bin's 75.
    files["header.bin"] = struct.pack("<IHHIIII", 0x31485845, 1, 0, 768, 203, 1, 0)

    recovery = [
        {"case": "cancel_before_start", "test": "Plaza match recovery: cancelling or resetting before START clears the lineups",
         "from": "two lineups staged", "action": "ABORT matchId 0", "reply": "OK, restored 0",
         "after": "lineups cleared; START gives 3; six rentals and two originals unchanged"},
        {"case": "reset_before_start", "test": "Plaza match recovery: cancelling or resetting before START clears the lineups",
         "from": "two lineups staged", "action": "reset", "after": "nothing staged; the host resends nothing older than the boot"},
        {"case": "leave_court_staged", "test": "Plaza match recovery: cancelling or resetting before START clears the lineups",
         "from": "a lineup staged", "action": "walk to a lobby row", "after": "lineup cleared, then the E03 abort_return checkout"},
        {"case": "save_reset_court", "test": "Plaza match recovery: a save during a match keeps the six rentals for either reset row",
         "from": "match active, saved", "action": "reset on a court row",
         "after": "abort_resume: six rentals and two originals on the court; the save never held the temporary party"},
        {"case": "save_reset_lobby", "test": "Plaza match recovery: a save during a match keeps the six rentals for either reset row",
         "from": "match active, saved", "action": "reset on a lobby row", "after": "abort_return: both originals, box empty"},
        {"case": "warp_lobby", "test": "Plaza match recovery: leaving the court mid-match restores the rentals, then the originals",
         "from": "match active", "action": "unexpected warp to a lobby row",
         "after": "six rentals restored, then checkout: both originals, box empty, no opponents; FINISH 3, ABORT OK"},
        {"case": "warp_off_map", "test": "Plaza match recovery: leaving the court mid-match restores the rentals, then the originals",
         "from": "match active", "action": "unexpected warp to another map", "after": "as warp_lobby"},
        {"case": "damaged_snapshot", "test": "Plaza match recovery: a damaged snapshot rebuilds the checked-in build",
         "from": "match active, pre-match copy damaged", "action": "FINISH",
         "after": "OK; the six Atlas rentals rebuilt from the checked-in build; saves keep the live party"},
        {"case": "damaged_box", "test": "Plaza match commands need the exhibition capability, a check-in, the court and a safe box",
         "from": "lineups staged, box checksum damaged", "action": "START",
         "after": "3; the party and box are unchanged and checkout refuses until the box is safe"},
        {"case": "full_storage", "test": "Plaza match with full storage leaks no rental to the PC",
         "from": "all 14 boxes full", "action": "match, FINISH, match, ABORT, checkout",
         "after": "boxes byte-identical; CopyMonToPC refuses during the match"},
        {"case": "party_sizes", "test": "Plaza match keeps every original party size through finish, abort and checkout",
         "from": "1 to 6 originals", "action": "match, FINISH, match, ABORT, checkout", "after": "originals byte-identical"},
        {"case": "inventory", "test": "Plaza match puts back the bag, money and battle options",
         "from": "bag, money and options changed during the match", "action": "FINISH or ABORT", "after": "all restored"},
    ]
    return {"source": "test/plaza_match_cases.h", "start": "E03 start row: Atlas staged and checked in at (15, 16)",
            "sides": {"0": "host (Atlas, preset 0)", "1": "guest (Nova, preset 1)"},
            "commands": {v[0]: v[1] for v in MATCH_COMMANDS.values()}, "status": MATCH_STATUS, "modes": MODES,
            "capability": 1 << 7, "steps": steps, "session": sessions, "recovery": recovery,
            "guest": {"start": "Nova (preset 1) staged and checked in at (15, 16), in a run of its own",
                      "localSide": 1, "steps": guest_steps, "session": guest_sessions,
                      "note": "START leads are [local lead, other lead]; FINISH outcome stays absolute"},
            "note": "steps use seq 1..n after one reset; session seq is any stable even value"}


def write_fixtures(out, catalog, e, k):
    os.makedirs(out, exist_ok=True)
    files, cases = {}, []
    for name, valid, preset, slot, field, index, value in roster_cases():
        team = e.preset_wire(int(preset))
        number = int(value, 0) if re.fullmatch(r"(0x[0-9A-Fa-f]+|\d+)", value) else k[value]
        apply_edit(team, slot, field, int(index), number)
        status = e.stage_status(team)
        if status != (0 if valid == "TRUE" else 4):
            raise CatalogError(f"roster case {name} expects {'valid' if valid == 'TRUE' else 'invalid'} "
                               f"but the rules give status {status}")
        files[f"roster_{name}.bin"] = bytes(team)
        cases.append({"case": name, "file": f"roster_{name}.bin", "preset": int(preset), "slot": slot,
                      "field": field, "index": int(index), "value": value, "valueId": number,
                      "stageStatus": status})

    # The edited save of test/plaza_catalog.c: Atlas with Primarina leading and an
    # Adamant Lopunny (E01's custom team) checked in and in slot 0, the other
    # presets in slots 1-5, and unsaved edits pending.
    custom = e.preset_wire(0)
    lead = custom[0:W_RENTAL]
    custom[0:W_RENTAL] = custom[W_RENTAL:2 * W_RENTAL]
    custom[W_RENTAL:2 * W_RENTAL] = lead
    custom[W_RENTAL + W_NATURE] = k["NATURE_ADAMANT"]
    custom[W_NAME:W_NAME + 10] = bytes([0xBD, 0xE9, 0xE7, 0xE8, 0xE3, 0xE1, EOS, 0, 0, 0])  # "Custom"
    save = bytearray(1264)
    save[0:W_TEAM] = custom
    save[W_TEAM:2 * W_TEAM] = custom
    for p in range(1, 6):
        save[(p + 1) * W_TEAM:(p + 2) * W_TEAM] = e.preset_wire(p)
    save[1260], save[1261] = 1, 1
    files["team_custom.bin"] = bytes(custom)
    files["plaza_save_edited.bin"] = bytes(save)

    snapshots = exhibition_snapshots(files, catalog)
    match = match_fixtures(files, catalog, e)

    digests = {}
    for n, b in files.items():
        with open(os.path.join(out, n), "wb") as fh:
            fh.write(b)
        digests[n] = {"bytes": len(b), "sha256": hashlib.sha256(b).hexdigest(), "fnv1a": f"{fnv1a(b):#010x}"}
    doc = {
        "binding": {"revision": catalog["revision"], "romSha256": catalog["romSha256"],
                    "saveSchema": catalog["saveSchema"], "rulesDigest": catalog["rulesDigest"]},
        "stageStatus": {"0": "OK, staged", "4": "invalid payload, staged team unchanged"},
        "rosterSource": "test/plaza_roster_cases.h",
        "roster": cases,
        "save": {
            "file": "plaza_save_edited.bin",
            "schema": catalog["saveSchema"],
            "layout": {"PlazaSave": {"size": 1264, "current": 0, "slots": [W_TEAM * (i + 1) for i in range(6)],
                                     "active": 1260, "dirty": 1261, "pad": [1262, 1263]},
                       "RentalTeam": "same bytes as the v1 transport record in schema 0"},
            "contents": {"current": "team_custom.bin", "slots": ["team_custom.bin", "Nova", "Orion", "Apex",
                                                                "Zenith", "Vanguard"],
                         "active": 1, "dirty": 1},
            "note": "test/plaza_catalog.c builds this save, writes it to flash, reloads it and checks this FNV-1a",
        },
        "snapshots": snapshots,
        "match": match,
        "digests": digests,
    }
    with open(os.path.join(out, "fixtures.json"), "w", encoding="utf-8") as fh:
        fh.write(json.dumps(doc, indent=2) + "\n")
    return doc


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--cc", default="arm-none-eabi-gcc")
    ap.add_argument("--cppflags", default="-iquote include -Wno-trigraphs -DMODERN=1 -DTESTING=0 -DEMERALD "
                                          "-std=gnu17 -DHOST_INTERFACE=1")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--fixtures", metavar="DIR")
    ap.add_argument("rom")
    ap.add_argument("map")
    ap.add_argument("out", nargs="?")
    args = ap.parse_args(argv[1:])
    if bool(args.out) == bool(args.check or args.fixtures):
        ap.error("give OUT, or --check or --fixtures without it")
    try:
        rom = Rom(open(args.rom, "rb").read(), load_charmap())
        syms = symbols(args.map, {"gHostCatalog", "gHostCatalogFields"})
        _, fields = read_descriptor(rom, syms)
        k = Constants(args.cc, args.cppflags, roster_value_names() + ["TRAINER_PIC_NONE", "NATURE_ADAMANT"])
        catalog, engine = build(rom, fields, k)
        if args.out:
            catalog["revision"] = revision()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as err:
        fail(str(err), args.out)
    if args.check:
        print(f"catalog ok: {len(catalog['rentals'])} rentals, {len(catalog['presets'])} presets, "
              f"{len(catalog['looks'])} looks, {len(catalog['moves'])} moves, {len(catalog['items'])} items; "
              f"rules {catalog['rulesDigest']}")
        return
    if args.fixtures:
        try:
            doc = write_fixtures(args.fixtures, catalog, engine, k)
        except (OSError, ValueError, KeyError) as err:
            fail(str(err))
        print(f"{args.fixtures}: {len(doc['roster'])} roster cases, save fnv1a "
              f"{doc['digests']['plaza_save_edited.bin']['fnv1a']}")
        return
    with open(args.out, "w", encoding="utf-8") as fh:
        fh.write(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n")
    print(f"{args.out}: {catalog['revision']} rom {catalog['romSha256']}")


if __name__ == "__main__":
    main(sys.argv)
