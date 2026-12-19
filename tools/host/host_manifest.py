#!/usr/bin/env python3
"""Write the v1 host manifest from the descriptor compiled into a HOST=1 ROM.

usage: host_manifest.py ROM MAP OUT       write OUT for a host-enabled ROM
       host_manifest.py --standalone ROM  confirm a default ROM has no interface

The manifest names the committed revision, so it is refused for a tree with
uncommitted or untracked changes. Every value is read back from the ROM and
cross-checked against the linker map and the layout agreed at Sync 01.
"""
import hashlib
import json
import os
import re
import struct
import subprocess
import sys

MAGIC = b"EXPHOSTIF-v1".ljust(16, b"\0")
LEGACY = struct.pack("<I", 0x57474D50)
AGREED_LAYOUT_SHA256 = "5a2c0dd6eecca9399d53543ef315d922fda5db0fbcfd56ec60dbb3ef0c13e8ec"
ROM_BASE = 0x08000000
EWRAM = (0x02000000, 0x02040000)
DESCRIPTOR = struct.Struct("<16sHHHHIIII32s")
REGION = struct.Struct("<12sHHB3s")
WRITERS = {0: "engine", 1: "host"}
KNOWN_CAPS = (1 << 7) - 1


def fail(message, out=None):
    if out and os.path.exists(out):
        os.remove(out)
    sys.exit(f"host_manifest: {message}")


def symbols(map_path, names):
    found = {}
    pattern = re.compile(r"^\s+0x([0-9a-f]{8})\s+(\w+)\s*$")
    with open(map_path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = pattern.match(line)
            if m and m.group(2) in names:
                found[m.group(2)] = int(m.group(1), 16)
    missing = set(names) - set(found)
    if missing:
        raise ValueError(f"{', '.join(sorted(missing))} not in {map_path}")
    return found


def revision():
    head = subprocess.run(["git", "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
    dirty = subprocess.run(["git", "status", "--porcelain"], capture_output=True, text=True, check=True).stdout
    if dirty.strip():
        raise ValueError("the tree has uncommitted or untracked changes; commit them first "
                         "(`make HOST=1 pokeemerald-host.gba` builds the ROM alone)")
    if not re.fullmatch(r"[0-9a-f]{40}", head):
        raise ValueError(f"unexpected revision {head!r}")
    return head


def read_manifest(rom, syms):
    hits = [m.start() for m in re.finditer(re.escape(MAGIC), rom)]
    if len(hits) != 1:
        raise ValueError(f"expected one descriptor magic, found {len(hits)}")
    offset = hits[0]
    if offset != syms["gHostDescriptor"] - ROM_BASE or offset % 4:
        raise ValueError(f"descriptor at {offset:#x} does not match gHostDescriptor {syms['gHostDescriptor']:#x}")
    (magic, size, major, minor, count, caps, mailbox, mailbox_size, table, digest) = DESCRIPTOR.unpack_from(rom, offset)
    if (size, major, minor, count, mailbox_size) != (DESCRIPTOR.size, 1, 0, 8, 768):
        raise ValueError(f"descriptor header {(size, major, minor, count, mailbox_size)} is not v1")
    if caps & ~KNOWN_CAPS:
        raise ValueError(f"unknown capability bits in {caps:#x}")
    if mailbox != syms["gHostMailbox"] or mailbox % 32 or not EWRAM[0] <= mailbox <= EWRAM[1] - mailbox_size:
        raise ValueError(f"mailbox {mailbox:#x} is misplaced (gHostMailbox {syms['gHostMailbox']:#x})")
    start = table - ROM_BASE
    if table % 4 or not 0 <= start <= len(rom) - REGION.size * count:
        raise ValueError(f"region table {table:#x} is outside the ROM")

    regions, end = [], 0
    for i in range(count):
        raw, off, length, writer, pad = REGION.unpack_from(rom, start + i * REGION.size)
        name = raw.rstrip(b"\0")
        if b"\0" in name or not name.isascii() or pad != b"\0\0\0" or writer not in WRITERS:
            raise ValueError(f"region entry {i} is malformed")
        if off != end or off % 4 or length % 4 or length == 0:
            raise ValueError(f"region {name.decode()} at {off} size {length} overlaps or leaves a gap")
        end = off + length
        regions.append([name.decode(), off, length, WRITERS[writer]])
    if end != mailbox_size:
        raise ValueError(f"regions cover {end} of {mailbox_size} bytes")

    layout = hashlib.sha256(json.dumps(regions, separators=(",", ":")).encode()).hexdigest()
    if layout != digest.hex() or layout != AGREED_LAYOUT_SHA256:
        raise ValueError(f"layout digest {layout} disagrees with the descriptor or the agreed v1 layout")
    interface = rom[offset:offset + DESCRIPTOR.size] + rom[start:start + REGION.size * count]
    if LEGACY in interface:
        raise ValueError("the descriptor contains the legacy signature")

    return {
        "major": major,
        "minor": minor,
        "endianness": "little",
        "revision": None,
        "romSha256": hashlib.sha256(rom).hexdigest(),
        "descriptorOffset": offset,
        "mailboxAddress": mailbox,
        "mailboxSize": mailbox_size,
        "capabilities": caps,
        "layoutSha256": layout,
        "regions": regions,
    }


def main(argv):
    if len(argv) == 3 and argv[1] == "--standalone":
        rom = open(argv[2], "rb").read()
        if b"EXPHOSTIF" in rom:
            sys.exit("host_manifest: the standalone ROM contains a host descriptor")
        print(f"standalone {hashlib.sha256(rom).hexdigest()} has no host descriptor")
        return
    if len(argv) != 4:
        sys.exit(__doc__)
    rom_path, map_path, out = argv[1:]
    try:
        manifest = read_manifest(open(rom_path, "rb").read(), symbols(map_path, {"gHostDescriptor", "gHostMailbox"}))
        manifest["revision"] = revision()
    except (OSError, ValueError, subprocess.CalledProcessError) as e:
        fail(str(e), out)
    with open(out, "w", encoding="utf-8") as f:
        f.write(json.dumps(manifest, indent=2) + "\n")
    print(f"{out}: {manifest['revision']} rom {manifest['romSha256']}")


if __name__ == "__main__":
    main(sys.argv)
