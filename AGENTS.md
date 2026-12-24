# Working on the SouthernGentlemen fork

Agent-assisted work belongs in `SouthernGentlemen/pokeemerald-expansion`: `origin` is the fork and `upstream` is RHH. Check `git remote -v` before publishing. RHH requires human-authored contributions and reviewer communications; see its [AI policy](CONTRIBUTING.md#large-language-models-ai-policy).

Browser and server changes live in pokeemerald-deploy. Work here only for engine changes meant as fork commits. See [the host-enabled cartridge](docs/host_interface.md) for the interface between them.

## Save compatibility

Changes may invalidate old saves and checkpoints. Start fresh when useful. Skip migrations, legacy readers and padding kept solely for old saves. Verify that new saves reload on the same build. Flag resets in the handoff so deploy can select a fresh save ID. This does not authorize deleting accounts, running production deletes or deploying.

## Agent play

Use dedicated agent accounts and slots only. Never use Jacob’s trainer Jake, his credentials or his save. Name each trainer after its profile, with a distinct Agent prefix and suffix within seven characters (e.g. AgentA). If a slot holds a personal or unlabeled trainer, leave it untouched and use a fresh slot.

## Where to start

Search for the closest existing feature's symbol with `git grep -n`. Background: [docs index](docs/SUMMARY.md), [style guide](docs/STYLEGUIDE.md).

| Task | Where to start |
| --- | --- |
| Game rule | A switch in `include/config/`; search its name for the implementation and tests. |
| Battle move | ID in `include/constants/moves.h`, data in `src/data/moves_info.h`, tests under `test/battle/`. |
| Species or trainers | `src/data/pokemon/`; trainer parties in `src/data/*.party`. |
| Map or event | The map's directory under `data/maps/`; shared layouts in `data/layouts/`, scripts in `data/scripts/`. |

## Content skills

For new content, read the matching skill below. Start with design for an open-ended brief. For a focused edit, go directly to the relevant builder. Combine only the parts a change needs.

| Task | Skill |
| --- | --- |
| Plan a playable change or review progression and balance | [emerald-design](skills/emerald-design/SKILL.md) |
| Build terrain, place objects, or connect locations | [emerald-maps](skills/emerald-maps/SKILL.md) |
| Write dialogue, quests, triggers, or rewards | [emerald-events](skills/emerald-events/SKILL.md) |
| Tune encounters, parties, or rematches | [emerald-rosters](skills/emerald-rosters/SKILL.md) |
| Add species, forms, evolutions, or learnsets | [emerald-species](skills/emerald-species/SKILL.md) |
| Change moves, abilities, or combat rules | [emerald-battle](skills/emerald-battle/SKILL.md) |

From the repo root, `python3 skills/emerald-design/scripts/inspect_map.py Route102` reports source dependencies and encounter weights without editing files. Substitute a map name or constant.

## Toolchain

See [INSTALL.md](INSTALL.md). Apple Silicon: [Arm GNU Toolchain 13.3.Rel1](https://armkeil.blob.core.windows.net/developer/Files/downloads/gnu/13.3.rel1/binrel/arm-gnu-toolchain-13.3.rel1-darwin-arm64-arm-none-eabi.tar.xz), unpacked under `~/.local/opt/` with its `bin` on `PATH`.

## Verify a change

Send make output to the ignored `build/` folder and read only the tail, for example `make -j8 > build/make.log 2>&1; tail -30 build/make.log`.

| What to verify | Command |
| --- | --- |
| Default ROM (`pokeemerald.gba`) | `make -j8` |
| One test | `make -j8 check TESTS="Spikes fails after 3 layers"` |
| Tests starting with Spikes | `make -j8 check TESTS="Spikes"` |
| Full suite | `make -j8 check` |
| Docs index | `python3 .github/docs_validate/inclusive_summary.py` |

Filter by a test name from the source and report the passed/total counts. An unmatched filter prints `No tests found.` and still exits 0.
