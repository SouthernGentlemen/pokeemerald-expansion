# About `pokeemerald-expansion`

**Agent work** · [Expansion separation checklist](#expansion-separation-checklist) · Work only in this repository and sync with the other agent after each round.

![Gif that shows debugging functionality that is unique to pokeemerald-expansion such as rerolling Trainer ID, Cheat Start, PC from Debug Menu, Debug PC Fill, Pokémon Sprite Visualizer, Debug Warp to Map, and Battle Debug Menu](https://github.com/user-attachments/assets/cf9dfbee-4c6b-4bca-8e0a-07f116ef891c) ![Gif that shows overworld functionality that is unique to pokeemerald-expansion such as indoor running, BW2 style map popups, overworld followers, DNA Splicers, Gen 1 style fishing, OW Item descriptions, Quick Run from Battle, Use Last Ball, Wild Double Battles, and Catch from EXP](https://github.com/user-attachments/assets/383af243-0904-4d41-bced-721492fbc48e) ![Gif that shows off a number of modern Pokémon battle mechanics happening in the pokeemerald-expansion engine: 2 vs 1 battles, modern Pokémon, items, moves, abilities, fully customizable opponents and partners, Trainer Slides, and generational gimmicks](https://github.com/user-attachments/assets/50c576bc-415e-4d66-a38f-ad712f3316be)

<!-- If you want to re-record or change these gifs, here are some notes that I used: https://files.catbox.moe/05001g.md -->

**`pokeemerald-expansion`** is a GBA ROM hack base that equips developers with a comprehensive toolkit for creating Pokémon ROM hacks. **`pokeemerald-expansion`** is built on top of [pret's `pokeemerald`](https://github.com/pret/pokeemerald) decompilation project. **It is not a playable Pokémon game on its own.**

# [Features](FEATURES.md)

**`pokeemerald-expansion`** offers hundreds of features from various [core series Pokémon games](https://bulbapedia.bulbagarden.net/wiki/Core_series), along with popular quality-of-life enhancements designed to streamline development and improve the player experience. A full list of those features can be found in [`FEATURES.md`](FEATURES.md).

# [Credits](CREDITS.md)

 [![](https://img.shields.io/github/all-contributors/rh-hideout/pokeemerald-expansion/upcoming)](CREDITS.md)

If you use **`pokeemerald-expansion`**, please credit **RHH (Rom Hacking Hideout)**. Optionally, include the version number for clarity.

```
Based off RHH's pokeemerald-expansion 1.17.2 https://github.com/rh-hideout/pokeemerald-expansion/
```

Please consider [crediting all contributors](CREDITS.md) involved in the project!

# Choosing `pokeemerald` or **`pokeemerald-expansion`**

- **`pokeemerald-expansion`** supports multiplayer functionality with other games built on **`pokeemerald-expansion`**. It is not compatible with official Pokémon games.
- If compatibility with official games is important, use [`pokeemerald`](https://github.com/pret/pokeemerald). Otherwise, we recommend using **`pokeemerald-expansion`**.
- **`pokeemerald-expansion`** incorporates regular updates from `pokeemerald`, including bug fixes and documentation improvements.

# [Getting Started](INSTALL.md)

❗❗ **Important**: Do not use GitHub's "Download Zip" option as it will not include commit history. This is necessary if you want to update or merge other feature branches.

If you're new to git and GitHub, [Team Aqua's Asset Repo](https://github.com/Pawkkie/Team-Aquas-Asset-Repo/) has a [guide to forking and cloning the repository](https://github.com/Pawkkie/Team-Aquas-Asset-Repo/wiki/The-Basics-of-GitHub). Then you can follow one of the following guides:

## 📥 [Installing **`pokeemerald-expansion`**](INSTALL.md)
## 🏗️ [Building **`pokeemerald-expansion`**](INSTALL.md#Building-pokeemerald-expansion)
## 🚚 [Migrating from **`pokeemerald`**](INSTALL.md#Migrating-from-pokeemerald)
## 🚀 [Updating **`pokeemerald-expansion`**](INSTALL.md#Updating-pokeemerald-expansion)

# [Documentation](https://rh-hideout.github.io/pokeemerald-expansion/)

For detailed documentation, visit the [pokeemerald-expansion documentation page](https://rh-hideout.github.io/pokeemerald-expansion/).

# [Contributions](CONTRIBUTING.md)
If you are looking to [report a bug](CONTRIBUTING.md#Bug-Report), [open a pull request](CONTRIBUTING.md#Pull-Requests), or [request a feature](CONTRIBUTING.md#Feature-Request), our [`CONTRIBUTING.md`](CONTRIBUTING.md) has guides for each.

# [Community](https://discord.gg/6CzjAG6GZk)

[![](https://dcbadge.limes.pink/api/server/6CzjAG6GZk)](https://discord.gg/6CzjAG6GZk)

Our community uses the [ROM Hacking Hideout (RHH) Discord server](https://discord.gg/6CzjAG6GZk) to communicate and organize. Most of our discussions take place there, and we welcome anybody to join us!

## Expansion separation checklist

**Planned work for the Expansion agent.** Own the game rules, native saves, battle controls, timing and presentation. The finish line is a standalone cartridge and an optional host-enabled cartridge built entirely from this fork.

### How the two agents work

**Codex owns D01–D09 in Deploy. Claude Code owns E01–E09 in Expansion, including E02.** Either agent can request the next handoff. Resume the assigned agent in its own repository only after the previous sync is agreed.

1. **Stay in this repository.** Work only in `pokeemerald-expansion`. Use the fork’s build and test tools plus the agreed fixtures. Keep browser accounts, WebSockets, Cloudflare and NPC agent policy outside the engine. Do not submit fork work to RHH. Never inspect, edit, commit or run commands in the other agent’s working tree. Send interface questions and failing examples through the handoff.

2. **Run one pair at a time.** Start D01 and E01 together. For later rounds use the last accepted revision and fixtures. Each side can finish its local task without waiting for the other side’s in-progress code. The table shows both assignments for coordination. Check off only the local task here after its checks pass.

3. **Stop at every sync.** Meet the Deploy agent in the coordinating conversation, directly or through the owner. Exchange the handoff below. Compare results, resolve mismatches in the owning repo and agree on both next tasks. Each agent checks the sync in its own README only after both acknowledge the same inputs. A blocker keeps the pair in this round.

4. **Keep the work local.** Share approved revision or artifact references and small synthetic fixtures. Exclude credentials, personal saves and ROM binaries from messages. A sync does not authorize publishing, pushing, resetting saves or deploying.

**Handoff template**

```text
Round / local task / repository / exact revision
What changed / interface version / artifact or fixture reference and digest
Checks run / results / deviations from the agreed examples
Blockers / owner / smallest reproducing input
Next pair / accepted inputs / changes both agents agree to
HOLD or AGREED / both acknowledgements
```

### Parallel assignments

| Round | Deploy agent | Expansion agent |
| --- | --- | --- |
| [01](#round-01-baseline-and-isolation) | D01 · Reconcile Plaza and main, isolate builds | E01 · Baseline native behavior and propose the interface |
| [02](#round-02-rom-interface) | D02 · Validate the manifest and World protocol | E02 · Build the optional ROM interface |
| [03](#round-03-game-catalog-and-saves) | D03 · Read E02 and stage catalog imports | E03 · Export the game catalog and save schema |
| [04](#round-04-party-safety-and-drafting) | D04 · Wire E03 into drafts, appearance and NPCs | E04 · Own party safety and exhibition setup |
| [05](#round-05-battle-decisions) | D05 · Build the client with prompt fixtures | E05 · Implement native controllers and legal actions |
| [06](#round-06-match-integration-and-timing) | D06 · Run E05 matches and stage speed controls | E06 · Implement frame scheduling and counters |
| [07](#round-07-menus-and-controls) | D07 · Test E06 timing and prepare account UI | E07 · Add native menu and portrait hooks |
| [08](#round-08-remove-the-old-integration) | D08 · Package E07 and retire injected code | E08 · Finalize native tests and freeze the candidate |
| [09](#round-09-release-rehearsal) | D09 · Rehearse the frozen release locally | E09 · Rebuild and verify the frozen candidate |

### Shared interface decisions

Expansion produces a versioned manifest and compiled game data. Deploy verifies the ROM digest and reads declared fields. The manifest describes capabilities, memory ranges, field directions, catalog IDs and the native save schema. The browser and World negotiate a separate network protocol version. A native save can survive a compatible rebuild. An emulator checkpoint requires the exact ROM.

Use the last working integration until the replacement passes the same tests. Develop the new host interface separately so the old source patches never run on a host-enabled ROM. Keep the existing level-100 singles format, six rentals, one opposing ban and three ordered picks with the lead first. Only a separate product decision changes those rules.

### Round 01 Baseline and isolation

- [x] **E01 — Capture native behavior and propose the interface**
  - Use the fork’s Plaza branch as the native baseline. Map the entry points in `src/plaza.c`, `src/overworld.c`, `src/start_menu.c`, `src/test_area.c`, battle controllers and the save structures. Record ROM size and available working memory for the proposed changes.
  - Propose a default standalone build and an optional host-enabled build. Specify a versioned manifest, mailbox discovery, field directions, size, byte order, capabilities and fixture bytes. Keep pacing counters separate from appearance and arena state.
  - **Verify** — Build the default ROM with `make -j8`. Run `make -j8 check TESTS="Test area"`, then repeat with `TESTS="SaveBlock"` and `TESTS="PokemonStorage"`. Supply baseline results, a layout proposal and examples of a normal party, a checked-in party and a saved custom team.
- [x] **Sync 01 · D01 + E01** — Freeze the two baseline revisions and test results. Agree on artifact delivery, the v1 manifest fields, byte layout and fixture format for round 02.

### Round 02 ROM interface

- [x] **E02 — Produce the optional host interface**
  - Add a fork-owned build option and a small native host interface. Generate its layout description from compiled definitions. Export an artifact with ROM digest, interface version, capabilities, region sizes, offsets and permitted operations. Give the interface a distinct identifier so legacy readers cannot bind to it.
  - Use a bounded command region and coherent state snapshots with sequence numbers. Validate command lengths and identifiers before reading their payloads. Make host-dependent features opt in. Preserve normal cartridge behavior when no host is present.
  - **Verify** — Build both variants from a clean fork checkout. Assert offsets, alignment, total size and non-overlap. Test malformed and repeated commands. Provide the E02 host artifact plus sample field state and expected replies.
- [x] **Sync 02 · D02 + E02** — Match writer and reader against the same valid and invalid buffers. Record the accepted layout digest and agree on catalog fields, stable IDs and save compatibility examples.
  - **Agreed pair.** Expansion `ce85fce97eb290192e83ca29bf3b4733aeecf951` and Deploy `bb8cb5ec7c70356828f284c760943cfa6b5a442d`. Host ROM `b5b55c89ef8d4e69e4b81fb9bcf424cc73d63172285ee09ac70264c3c378a76b`, manifest `8095685d6eb756a8ed0b0a29ba74d1144c49ef7b173b98ecbd86c05f27594724`, standalone ROM `961fbed324ec261a7f0eb7256a1e937d5c4f967390819d844e40d9c1b9b8447f` (unchanged since E01). Layout `5a2c0dd6eecca9399d53543ef315d922fda5db0fbcfd56ec60dbb3ef0c13e8ec`, capabilities 75, descriptor at ROM offset 6964280, 768-byte mailbox at `0x02006d40`. Both sides match `header.bin` `c4ead5eb77057a8f50434e7223ca2304943e1f357dce8623a08534b70639fe60`, `ping.bin` `64ed86b909d6d0502b64b28db0ea1272ffb358e20e9b1d88b63ccb07fa900cf5` and `reply.bin` `f920b72f9aa3230528c3a421077c74db6251bfabf0fe4a7b689b61c29482ec30`. The host rejected seq 2 with status 2 and seq 3 with status 1 without writes. The host artifact stays pinned to `ce85fce`.
  - **Round 03 catalog.** `pokeemerald-host.catalog.json` v1.0 is bound to the revision and `romSha256` and includes `saveSchema` (0 for the baseline). Species, moves, items and natures are keyed by constant name with build-local engine IDs. It lists species types and supported abilities, rental constraints, six-slot presets, paired look assets including back portraits, the map ID, dimensions and court bounds, and the format: level 100 singles, six rentals, one ban, three ordered picks with the lead first.
  - **Round 03 identity and saves.** Rental and preset IDs are append-only and never reassigned; disabled entries stay. Looks are identified by `graphicsId`, and presentation order may change. Compatible means an old save loads on the newer build. Appending a rental does not guarantee rollback. Reusing an ID or changing a persisted meaning or layout needs a schema change even at equal size. A padding byte carries the version only once old saves are shown to hold zero there; otherwise the version goes in metadata. The native save schema, the Deploy save namespace and exact-ROM checkpoints stay distinct, and this sync resets no saves. E03 owns the export and native round-trip fixtures; D03 owns the import.

### Round 03 Game catalog and saves

- [x] **E03 — Export authoritative game data and native save compatibility**
  - Generate a catalog from the same definitions used by `src/plaza.c`, `src/data/trainer_looks.h` and the map and species data. Include stable IDs, names, asset mapping, matched portraits, types, map bounds, rental presets, legal build constraints and battle format limits.
  - Separate `include/plaza.h` save structures from transport records. Supply explicit pack and unpack functions and declare a native save schema version. Keep existing IDs stable when lists are reordered. Record incompatible changes for a fresh namespace decision.
  - **Verify** — Round-trip edited teams through save and reload. Compare every preset and paired look with the catalog. Include positive and negative roster fixtures, especially duplicate moves, unsupported abilities, bad items, EV or IV limits and allowed duplicates across slots.
- [x] **Sync 03 · D03 + E03** — Compare decoded rosters, map bounds, appearance IDs and save versions. Agree on exhibition start, finish and abort examples, including expected party snapshots.
  - **Agreed pair.** Expansion `2a9d75266928bd38bfeb79127a9642506b0fe5b8` and Deploy `4f87b87201ad2b42b30abae88d9be9df04be81a9` (66/66 tests). Host ROM `dfe6408db32362765e5032ef96b55ec0840de908f2e5cd7631b32ade1bf61bfb`, manifest `d9aee290de76912358aa41f8422d119d69aa5a75b41e9a26f58e0bc8958993c0`, catalog `51a28ef94831a72b838432a6bef8b7d2b24cc512a478b0eff387ca57e997abd7`, fixture index `f1fb49f397a80c68f983b1c1115e66fcec903f68972bc4305a46f3188e2ea6bf` (its null revision is pinned by this digest and the ROM, rules and schema). Standalone ROM `961fbed…8447f` unchanged. Schema 0, rules `0xc77372a0`, layout `5a2c…e8ec`. The mailbox moved to `0x02006c80` (descriptor 6965956), so readers take `mailboxAddress` from the manifest; the E02 and E03 ROMs each match 768/768 mailbox bytes. Map 261 (group 1, num 5), 32×24, court rows 0–16, lobby rows 17–23. Look graphics IDs 0, 89, 230, 231, 235, 236, 135, 134. The six presets match the staged Atlas and the five edited-save slots; the 6×168-byte roster SHA-256 is `1e7e05eb193b77b95552adecbb00a4d0ae91cdb71c86434627b149908f8cbe17`. No save reset. The host artifacts stay pinned to `2a9d752`.
  - **Round 04 drafts.** Level 100 singles with six slots, one opposing ban each and three ordered, distinct, unbanned slots with the lead first. Repeated species are allowed; Deploy compares all 30 roster cases. Zero-based example: Atlas bans Nova slot 4 and Nova bans Atlas slot 2; Atlas picks [3,0,5], rentals [3,0,15], and Nova picks [1,2,5], rentals [7,9,5]. Deploy sends only locked builds to the host.
  - **Round 04 parties.** E04 owns final legality, temporary battle parties, safe recovery and typed start, finish and abort examples, and rejects invalid or stale input without partial party changes. The six E03 traces are the baselines. The end of a match is not a checkout: a finish or abort on the court restores all six pre-match rentals with edits and items intact, with both originals still safe in the box. An explicit checkout restores both originals and clears the box and rentals; that is the E03 `finish` fixture, so Round 04 names its match-end examples separately. A reset clears staging; `abort_resume` keeps six rentals and two originals on the court, and `abort_return` restores both originals off it. Recovery is idempotent and leaks no rental to the PC or field. The boot ID is constant, so after a reset the engine acts only on commands written since boot and the host must not resend earlier ones. Sync 04 accepts the recovery and draft-to-lineup fixtures, then freezes the prompt, action, retry and outcome examples.

### Round 04 Party safety and drafting

- [x] **E04 — Own temporary parties and recovery**
  - Implement a native exhibition lifecycle for duel, co-op and Plaza. Validate both sides fully before changing parties. Build temporary teams through engine functions. Preserve the complete pre-match party, battle options and inventory. Keep temporary battles separate from the persistent Check-in Box.
  - Restore the six rentals after a Plaza match. Restore the adventure party only at checkout or emergency recovery. Protect the withdrawal-only box and block rental deposits, transfers and unintended exits. Keep ordinary lobby storage available outside a rental session. Make abort safe to repeat.
  - **Verify** — Test all original party sizes, invalid lineups, cancellation, interrupted entry, unexpected warp, save and reload, full storage and a damaged backup. Never destroy the only valid party. Provide before and after snapshots for match finish, abort and checkout.
  - **Result.** `HOST_CAP_EXHIBITION` (bit 7) opts in to LINEUP `0x0020` (188 bytes: side, ban, three picks, three zero bytes, v1 team), START `0x0021`, FINISH `0x0022` and ABORT `0x0023` (8 bytes each), with the new status 5 for a stale build or match ID. START checks both lineups against each other and the checked-in build (its 168 build bytes, not the name), then saves the pre-match party, bag, money and battle options in EWRAM and builds the three-pick parties with `PlazaCreate`. Session bytes 16–24 carry the match and stay zero outside one, so the E03 rows still hold. Saves during a match keep the pre-match party, and leaving the court ends the match before the usual recovery. The standalone ROM links none of it. Native save schema 0 is unchanged and no save is reset. `test/plaza_match_cases.h` defines the fixtures that `host_catalog.py --fixtures` writes.
- [x] **Sync 04 · D04 + E04** — Accept the party recovery cases and the draft-to-lineup format. Freeze the legal action, prompt, retry and outcome examples for round 05.
  - **Agreed pair.** Expansion `81e17dab25894c3e568994ce66bda0cd2027878b` and Deploy `473823031af47141135d8af3ddc46b576131ebe8` (86/86 tests). Host ROM `9073ed08466e306c3966c297be8672ec4e03e153a70f938c2f4db937923e6841` (unchanged from E04 `25130ee`), manifest `307975a3cffa02f7182a06e48ea42716981b6c88a1e69f17dfd70615d88a2a0a`, catalog `f4179a16bf04545f61ad2a857ebea8410eff91c444539728902c188e3a4d1fe2`, fixture index `b4d6b34a0a1edffc8230f8cea535228f56f10c6829fed0eb1872a89574e3ec34`, staging SHA256SUMS `866fa165446c2d68a8e6c0d4512fdd63c4372f852c4853f9430e3ebe1fcf5d26` (181 entries). Standalone ROM `961fbed…8447f` unchanged. Caps 203, descriptor 6969188, mailbox `0x02006c80`, layout `5a2c…e8ec`, schema 0, rules `0xc77372a0`. Both sides match the 29 host-run steps, the 5 guest-run steps (Nova checked in, START {3, duel, localSide 1}, leads [7,3]), 10 session rows and 31 roster cases (new: Waterium Z on Nova's Samurott-Hisui); `check:live` matches 768/768. Session bytes 16–24 are exhibition, mode, localSide, stagedMask, matchId u32 and opponentCount; 16 and 19 are nonzero while lineups are staged. START leads are relative to localSide; outcomes are absolute. No save reset. The host artifacts stay pinned to `81e17da`.
  - **Round 05 records.** `HOST_CAP_BATTLE` (bit 4, caps 219) gates every rule here; caps-203 hosts keep E04 behavior and the layout is unchanged. Session: a prompt per seat at 28 + 8·seat (requestId u32, kind 1 action or 2 replacement, count, flags bit 0 Mega, bit 1 Z, bit 2 trapped, active), lastAccepted u32 at 44 + 4·seat, and the outcome at 52–63 (outcome, remaining[2], endReason @55 1 knockout or 2 forfeit, turns u16 @56, lastRequestId u32 @60); all zero outside a battle. Request IDs count from 1 per match, seat 0 then seat 1, then replacements. Duel mode prompts both seats; Deploy uses it for every World match, so mode 3's native seat-1 AI goes unused. LEGAL `0x0030` (len 12) replies with up to 16 {type, arg, target, pad} entries sorted by type then arg: 1 move, 2 Mega then move, 3 Z-move, 4 switch, 5 Struggle. ACTION `0x0031` (len 16) also takes 6 forfeit (arg 0), which is never listed and is accepted at any open prompt.
  - **Round 05 rules.** ACTION checks length 2, capability 3, payload 4, state 3, stale 5, then legality 4; LEGAL the same without legality. The first valid ACTION per match, seat and request is accepted once; any later one gives 5, and an illegal choice keeps the prompt open. Seat is the absolute side; battle slots 0–2 follow LINEUP pick order with the lead at 0 and never move; target is 0 in singles. With bit 4, FINISH before an outcome gives 3 and a different outcome gives 4, ABORT in battle stays 3, and ABORT after an outcome ends the match as no contest. Timeouts submit a LEGAL entry. The synthetic examples are `round05/` in the staging (51 files, `round05.json` `762dc5567641c47fda1da2a221c638f309f6e50783a6b3902cfeed70b0487796`). Erratum: `round05.json` says bytes 44–45 differ in `r05_cmd_lineup_nova_z.bin`; only byte 44 does (item 481 to 359). It is not regenerated because the digest is pinned. For Sync 05, E05 runs that LINEUP natively and replaces the synthetic trapped and Struggle rows. Open for the owner: whether a disconnect counts as a forfeit loss, a no contest, or play continues, and how long Deploy waits; every option uses these bytes.

### Round 05 Battle decisions

- [x] **E05 — Implement native battle decisions**
  - Move exhibition rules into the engine’s battle setup, utility, script and controller code. Cover obedience, experience, affection, battle style, trainer identity, co-op opponents, allowed gimmicks and target selection. Scope overrides to exhibition matches.
  - Enumerate legal actions from the actual battle state. Include moves, switches, forced replacements, Struggle, Mega and Z actions. Accept each valid seat and request ID once. Expose public hints separately from hidden battle data. Use this same start path for automated scenarios.
  - **Verify** — Run native battle tests for trapping, fainting, pivots, disabled moves, overlapping inputs, invalid or stale choices and both gimmicks. Confirm ordinary story battles retain their rules. Provide deterministic action and outcome traces for all three formats.
  - **Result.** With `HOST_CAP_BATTLE` the exhibition battle runs natively from the field's start path. The controllers hold each prompted seat's action, move and replacement requests; request IDs are assigned the next frame in seat order; legality comes from the battle state (move limits, the engine's trap rule, Struggle, usable Mega and Z). Exhibition-only overrides cover obedience, affection, experience, set battle style and the opposing trainer. A forfeit ends the battle at once, and survivors are counted when the outcome is decided. Duel and Plaza mode are native; Plaza's own co-op mode keeps E04 behavior. Field duels and two-player co-op against a native CPU pair (six pairs, picked by match ID) start from `FIELD_LEAD` `0x0024` and `FIELD_START` `0x0025` under caps 219 without changing any Plaza byte; the real party, bag, money and options are back before the field returns. Deterministic traces: duel (the frozen path through U-turn, a stale reply and Mega to a turn-10 knockout; forfeit; Waterium Z; trapped, disabled and Struggle) and Plaza mode in `e05-trace-2.txt`, the six field matches in `e05-field-trace-2.txt`. The field tests pin the RNG across VBlank, so their traces match alone and in the full suite; shipped randomness is unchanged. Host ROM `1ca85570239c5b0320c53cbba16d999ee8e33e3e4a3cbaad003867dd33b9ad91` at `74ac980517`, caps 219, mailbox and layout unchanged; standalone ROM `961fbed…8447f` unchanged; full `make check` keeps all 6157 earlier results, and the 9 field tests pass. No save reset.
- [x] **Sync 05 · D05 + E05** — Compare action traces through a forced switch, a gimmick and a stale reply. Agree on speed requests, telemetry fields and fallback behavior.
  - **Agreed pair.** Expansion `74ac980517b7256664329ffb808b2490cce6ca86` and Deploy `4274a1a536499fa37d12e87c5d5975cfefbcb4c0` (98/98 tests). Host ROM `1ca85570239c5b0320c53cbba16d999ee8e33e3e4a3cbaad003867dd33b9ad91`, manifest `b2e6e6feeb4de5c7e71901578fb421ee2033f77962f4d945198a74a88953c1d9`, catalog `899ae0455f620afc1fec4384a4dd6386c96fe4f1396b7bbf01d30b17b97415f8`, staging SHA256SUMS `a816873d3118fb582ab69fb4ca0c67fb5d2c72694ff55e4844ded8f75ee6b5c8` (185 entries). Field trace `d2b1c54586de066527c17a5c2475930d26d64bfb4faa45be5a343c0d2a697723`; the Plaza trace (`61caf03a…`) and Plaza behavior are unchanged. Caps 219, schema 0. The final field wire, the six CPU pairs and the 60 s rule (Deploy's timer sends ACTION 6, then FINISH: a loss) are agreed. Deploy passes four real 60 s waits, the 768/768 boot match, the empty-party `FIELD_LEAD` refusal (status 3) and all 11 replays (114 actions). Live matches compare the request protocol, not fixed outcomes, because live battles keep the per-VBlank RNG. Pre-fix field evidence is ignored. Next pair: D06 runs live duel, co-op and Plaza matches and speed controls against synthetic pacing; E06 implements scheduling and counters per the joint pacing handoff `5fc5f36d855ccb0cb94ac08ed52e97b1a329107c727c48f35ee0c9b713915da7`. No save reset.

### Round 06 Match integration and timing

- [x] **E06 — Own frame scheduling and performance counters**
  - Implement optional speed requests in `src/main.c` and sprite scheduling in `src/sprite.c`. Use the agreed pacing examples. Keep hardware VBlank, fades, input processing, audio timing and callback transitions safe. Report passes, VBlanks and completed updates through the declared interface.
  - Preserve default standalone speed and agreed limits during shared battles. Accept only supported speed values. Keep the host’s requested speed separate from the engine’s actual completed steps.
  - **Verify** — Measure 1×, 2×, 4× and 8× across movement, tile transitions, menus, hardware fades and battle entry. Test counter wraparound, L-button sequences and reset. Assert that timing changes never write to the look, arena or opponent fields.
  - **Result.** With `HOST_CAP_PACING` (bit 2, caps 223) on both sides, each `src/main.c` pass runs up to the applied speed (1, 2, 4 or 8) of complete game updates before one `WaitForVBlank`, then reads control and publishes the pacing snapshot. Passes, VBlanks and completed updates count from boot and wrap modulo 2³². Reasons follow the agreed priority: no request, invalid speed, nonzero padding, flash save, link, and a shared duel or co-op battle from START or FIELD_START to the outcome. Extra updates also wait for the VBlank after a callback change, without a VBlank callback, or once queued DMA passes 32 requests or 16 KiB or sprite copies pass 32; `src/sprite.c` coalesces frame copies to the same destination. P1–P5 match the agreement byte for byte and P6–P9 behave as specified (`e06-pacing-examples.txt`); two readings are open for Sync 06: when preparation starts, and that clearing the bit keeps the last sequence read. Measured natively (Δupdates/ΔVBlanks): steady screens exactly 1/2/4/8×, the Options menu 0.96/1.87/3.69/7.35×, normal fades in 22/19/18/17 VBlanks and hardware fades in 18 at every speed, one L press per press under L=A, and a field duel with 8× requested held at 1× for 486 passes and released at the outcome, ending like the unpaced duel. Overworld movement and tile transitions are not measured natively. Host ROM `25946c06979baf85d5137305d8a529a3999e21d26bda8a3f7489da3671d4d732` at `900fc1905d`, caps 223, layout unchanged; the mailbox moved to `0x02006ca0` (descriptor 6977740), so readers keep taking `mailboxAddress` from the manifest. Standalone ROM `961fbed…8447f` unchanged; full `make check` keeps all 6166 earlier results, and the 20 new tests pass. No save reset.
  - **Gate fix (E06-gate, `03aef37efa`).** D06 found that A pressed repeatedly from LINEUP opened the Plaza gate and checked the player out mid-match. Now a staged lineup or a court or field match holds the gate and the desks until FINISH or ABORT. `PlazaGate` gives 3, the gate script says "A match is in progress.", `ShowPlazaMenu` refuses every service, and a desk left open closes. This applies to host and test builds only; standalone stays `961fbed…8447f`. Three new tests; full `make check` 5769/6189, with every earlier status kept.
- [x] **Sync 06 · D06 + E06** — Accept match completion and disconnect evidence. Agree on platform menu actions, identity, dialog replies and cancellation cases.
  - **Agreed pair.** Expansion `03aef37efaaa4ae4e48d257e39d5599e40f20610` and Deploy `f4b1a0033fee9d6584fe4cdb8b65629ee8009267` (104/104 tests). Host ROM `e834573cf645137a6ea93ba96750e0a68f7c58a74963b495e49bf1038d68dc24`, manifest `5ab7559613b48d0aa70008ac8d29124c619199d3ea055d927aa2be737f89711b`, catalog `808bda9e00b584bd64b0c5ccdbb22ca4e6a1634924ca53487aa28866e7e9c70d`, staging SHA256SUMS `f9c0fd7ac9731c6de5199959ea074046c95b4a3f83d7e9ef8e9aeac8bbc33fd5` (131 entries). TSV `84890fa5…` keeps all 6186 earlier statuses and adds 3 PASS. Caps 223, layout unchanged, mailbox `0x02006ca0` (descriptor 6977844), schema 0. Deploy verified the gate failing on `900fc1905d` and holding on `03aef37efa`. It also ran full Plaza and NPC matches through FINISH and rematch, paced duel and co-op at 8→1→8, reconnect, abort and a real 60 s forfeit. The pacing readings are agreed: the shared limit starts at an accepted START or FIELD_START; disabling pacing discards the request but keeps the last seq; a reset clears both. The platform agreement is draft 2, SHA-256 `f05bd62eb4cc727161b27fd0962ea53a02c831d4bf72815538430bfe6c4b38c0`, accepted byte for byte with examples X1–X9 verified independently. It covers `HOST_CAP_MENU` and the OFFER, PLATFORM_REPLY, TRAINER_ID and IDENTITY commands; exchanges keyed by an OFFER generation (`bootId` stays 1 and is not a reset signal); and steps that advance on every screen and answer. TITLE gets World admission with no offline fallback, and a cartridge is closed and reopened rather than its flash written live. LOG OUT replaces SAVE in the web normal and court menus, with EXIT kept. Timing is a 10 s idle limit and a 120 s host-time cap; Deploy ends WebAuthn early enough to leave room for the 15 s verify call, and player time is not counted. No owner decisions are open. Next pair: D07 and E07 per both READMEs with these inputs. No save reset.

### Round 07 Menus and controls

- [x] **E07 — Provide native menu and presentation hooks**
  - Add optional title, main-menu, start-menu, trainer ID and dialog hooks in the fork. Support bounded text, confirmation, input, cancellation and return to the native save flow. Leave account providers, network calls and credentials outside the ROM.
  - Keep the standalone title, native SAVE and random trainer ID available. Show host-specific actions and the Shared world guide line only when the host offers them. Use the same approved appearance for walking sprites, trainer cards, battle portraits and remote trainer presentation.
  - **Verify** — Test first boot, continue, missing host, rejected and canceled actions, full menus, canceled save and every paired portrait. Verify that a standalone build cannot wait forever for a host reply. Supply E07 with complete dialog transcripts.
  - **Result.** With `HOST_CAP_MENU` (bit 5, caps 255) on both sides, OFFER, PLATFORM_REPLY, TRAINER_ID and IDENTITY follow the signed Sync 06 agreement, and session bytes 68–79 show the open exchange. X1–X9 match byte for byte. Press Start opens the TITLE exchange, and does nothing before an offer. The web main menu shows CONTINUE (with a save), NEW GAME, OPTION, PASSKEY and LINK CODE. LOG OUT replaces SAVE in the normal and court menus; it saves first, and every end of its exchange soft-resets. Host dialogs time out after 600 idle or 7200 total host VBlanks, never while the player is answering. NEW GAME uses the host's trainer ID once. The guide's Shared-world line appears only when offered. START byte 6 is the opponent's look (0–7); a larger value or a nonzero byte 7 gives 4. FIELD_START is unchanged. Round 07 correction: host text accepts `F0–F6`, not `F7`. Without the bit or a host, every menu is native. Native tests cover each state row, cancel, timeout, save error, and ten portrait pairings compared in VRAM. Host ROM `3f2941d928d79f9983d1510ac2e7a101c73a832627366c94a40a51b18fbc53e1` at `fe73162285`, layout and mailbox `0x02006ca0` unchanged (descriptor 6982256); final staging SHA256SUMS `4441ab23319cf4426f89a8861e3216377cf8b4ef0b1451c7757afee4766cd74d` (133 files). Full `make check` 5809/6229: all 6189 earlier statuses kept, 40 new PASS (TSV `e6637452…`). The standalone ROM is now `374ac9dc6f8be6a7d9714d7953b4b45125a87d6a624f175a27d1a7b41bf6ea23`; with only the old guide text restored it is again `961fbed…8447f`. No save reset.
- [x] **Sync 07 · D07 + E07** — Compare pacing results and menu transcripts. Freeze the complete browser build interface and identify the Expansion candidate for integration.
  - **Agreed pair.** Expansion `fe7316228555d8eaa97ff1700a1a09fae83d9dfd` and Deploy `bc5848cbcc3da9dea70c644692ce9ddecf373ea6` (122 local tests). Host ROM `3f2941d928d79f9983d1510ac2e7a101c73a832627366c94a40a51b18fbc53e1`, manifest `c1b6c2f7c72f41ec9b1bde6412438debf642b69b02146d1241b900202285371c`, catalog `ec07cb1fbb1717f3d7e68f01477b53e62945cd22d2591d2e0459dab7a63a40b5`, staging SHA256SUMS `4441ab23319cf4426f89a8861e3216377cf8b4ef0b1451c7757afee4766cd74d` (133 entries). Caps 255, layout unchanged, mailbox `0x02006ca0` (descriptor 6982256), schema 0. This is the Expansion candidate for integration.
  - **Deploy's checks, as reported.** All 133 hashes, 121 fixture samples and the transcripts match; the 6189 earlier test statuses are unchanged, with 40 new passes. Chrome passes the reset block in CLOSING; simulated account refusal, retry, passkey and link; local save and interrupted-upload retry; a soft reset with the same trainer; speeds 1, 2, 4 and 8 through fades and the court prompt; a rematch; a paged CONFIRM after a battle; and both versions of the guide sign at (19,19).
  - **Round 08.** D08 packages this candidate unmodified and retires the old integration after parity. E08 finalizes the native tests and freezes the candidate.

### Round 08 Remove the old integration

- [ ] **E08 — Finish native tests and remove obsolete paths**
  - Move any remaining native scenario setup into the fork’s test targets. Exercise the same exhibition API as normal play with deterministic seeds. Keep test automation out of the shipping ROM. Verify that neither build needs a Deploy checkout.
  - Check references to the old EV editor and new-game Box 1 test team. Remove superseded editor code after replacing its tests. Preserve the existing team unless the owner confirms it is a development fixture. Document the chosen behavior, build flags, interface, catalog and save schema in this repo.
  - **Verify** — Build both variants and run `make -j8 check`. Compare ROM and working-memory budgets with E01. Supply the candidate revision, digests, native test results, reproducible scenarios and any intentional save incompatibility. Freeze this candidate for round 09.
- [ ] **Sync 08 · D08 + E08** — Compare the packaged build with the native candidate. Name the exact Expansion revision, Deploy revision, artifact digests and save namespace for the final rehearsal.

### Round 09 Release rehearsal

- [ ] **E09 — Verify the frozen fork candidate independently**
  - Rebuild the accepted E08 revision from a clean checkout using the recorded configuration. Compare ROM, catalog, interface and native save versions with the handoff. Run the standalone and host-enabled smoke suites without a browser or Deploy checkout.
  - Replay the accepted presentation, battle, pacing and recovery traces. Confirm that a failed match restores the exact prior party, checkout returns the adventure team, ordinary storage stays usable and a new save reloads on the same build.
  - **Verify** — Report the revision, hashes, toolchain, test totals and a known compatible fallback revision. Record any difference as a blocker against the frozen pair. Keep all corrective work in this fork.
- [ ] **Sync 09 · D09 + E09** — Compare results for that exact pair. Record ready or blocked, remaining defects and a tested rollback pair. Any changed candidate needs another joint check.
