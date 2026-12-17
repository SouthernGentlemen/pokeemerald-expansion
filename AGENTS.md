# Working on the SouthernGentlemen fork

Agent-assisted work belongs in `SouthernGentlemen/pokeemerald-expansion`: `origin` is the fork and `upstream` is RHH. Check `git remote -v` before publishing. RHH requires human-authored contributions and reviewer communications; see its [AI policy](CONTRIBUTING.md#large-language-models-ai-policy).

Web-build changes live in pokeemerald-deploy (`patch.js`). Work here only for engine changes meant as fork commits.

## Where to start

Search for the closest existing feature's symbol with `git grep -n`. Background: [docs index](docs/SUMMARY.md), [style guide](docs/STYLEGUIDE.md).

| Task | Where to start |
| --- | --- |
| Game rule | A switch in `include/config/`; search its name for the implementation and tests. |
| Battle move | ID in `include/constants/moves.h`, data in `src/data/moves_info.h`, tests under `test/battle/`. |
| Species or trainers | `src/data/pokemon/`; trainer parties in `src/data/*.party`. |
| Map or event | The map's directory under `data/maps/`; shared layouts in `data/layouts/`, scripts in `data/scripts/`. |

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
