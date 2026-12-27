# SOTN 3DS Agent Notes

Project-specific working agreement for `Alonso1398/sotn_3ds`.

## Branches and releases
- `main` is the stable **v1.5 / v0.0.1-beta** line. Keep `v0.0.1-beta` and its
  release assets untouched.
- `develop` is the active **v1.6 / SOTN Ultimate v1.6** integration branch.
  Promote v1.6 fixes/changes only after hardware confirmation; do not backport
  to `main`/v1.5 unless explicitly asked.
- Merge `develop` into `main` and cut a new release only after the hardware
  checklist in `docs/V1_6_MIGRATION.md` is complete.
- Release policy for the stable v0.0.1-beta line remains `.3dsx` + `.smdh`
  only; the current v1.6 branch now also has a working CIA build
  (`docs/CIA_PACKAGING.md`, hardware test pending). No game data or saves in
  the repo, releases, or CI. User supplies their own disc image.

## Hard constraints
- Target **New 3DS / New 2DS XL** only; Old 3DS is unsupported.
- Never commit game data: `*.bin`, `*.cue`, `*.iso`, `output/`, `build/`, `dist/`,
  `*.dmp`, or generated `gen/` headers. No silent data extraction into tracked
  files.
- Never copy code from `randygil/SymphonyRecomp-3DS` or
  `BlackLabelHQ/SymphonyRecomp`; reference behaviour only.
- Keep `sotn_str` as the compiler launcher for `sotn3ds-game` (missing
  terminator breaks text and performance).
- Foreground tile layers must keep their tile edits across room loads within a
  stage (PS1 mutable-overlay semantics): use the stage-scoped cache in
  `port/3ds/source/fg_layer_ram.c` and reset it only from `Engine_Init`
  (`Sotn3dsFgReset()`, patch `0024`). Do not revert to a per-room copy;
  breakable-floor return transitions depend on it.
- 3DS-local UI/settings live in the bottom-screen tabs and `sotn3ds.cfg`
  (`port/3ds/source/3ds_settings.c`); keep `sotn3ds.cfg` builder metadata intact
  when writing settings, and keep the tab table extensible. See
  `docs/3DS_SETTINGS.md`.
- Renderer/engine work: do not change decode timing; never raise
  `MAX_SPRT_COUNT` (`0x200`); no stage-transition guard; never reintroduce GPU
  offscreen render targets.
- `patches/psyz/*.patch` target the PsyZ pin in `upstream.lock` (applied in
  `/tmp/sotn-clean-v16/tools/psyz`). `patches/sotn-ultimate/*.patch` target
  pristine SOTN Ultimate v1.6 (`ff61d7e`).
- Keep patches isolated and minimal. Before committing, verify new patches
  apply to pristine v1.6 after the previous series, and never use blind text
  replacement without asserting the old block exists.
- Preserve `SMDH` author `Lualcala`, app name `Castlevania: SotN 3DS`,
  description `Symphony of the Night on New 3DS`.
- All locally built outputs go under `dist/`, never as stray files in the repo
  root. Canonical layout:
  ```text
  dist/SOTN3DS.3dsx        current develop build
  dist/SOTN3DS.elf         matching ELF (debug symbols / crash dumps)
  dist/SOTN3DS.smdh        app metadata
  dist/SOTN3DS.cia         current CIA build (optional; hardware test pending)
  dist/sd/3ds/SOTN3DS/     SD staging copy (3dsx + smdh, no data/saves)
  dist/archive/            previous release archives (v0.0.1-beta ZIP)
  dist/diag/               only temporary diagnostic builds; remove after use
  ```

## Build workflow (v1.6 / develop)
- Repo: `/home/luis/Workspace/3ds/sotn_3ds`.
- Prepared v1.6 source tree (v1.6 pin + current patches): `/tmp/sotn-clean-v16`.
- Configured build directory: `/home/luis/Workspace/3ds/sotn-clean-build`.
- After editing `port/3ds/...` in the repo, sync it into the prepared v1.6
  source tree (`cp -a port/3ds/. /tmp/sotn-clean-v16/port/3ds/` and touch
  `/tmp/sotn-clean-v16/port/3ds/CMakeLists.txt`) before building.
- CIA tools (makerom 0.19.0, bannertool 1.2.3) are kept in gitignored
  `build/tools/`; see `docs/CIA_PACKAGING.md`. `build_3ds.sh --cia` and the
  manual makerom command must pass the packed `-ver` value (0.0.2 -> 2).
- Upstream source/config edits are made in `/tmp/sotn-clean-v16`, then captured
  as isolated `patches/sotn-ultimate/002N-...patch` files (diff against the
  current pre-change file when earlier patches already touch it). Update
  `port/3ds/game_sources.cmake` with
  `python3 tools/gen_3ds_sources.py --upstream /tmp/sotn-clean-v16 --out /tmp/sotn-clean-v16/port/3ds/game_sources.cmake`
  when source lists change, then copy repo port files back.
- Build command:
  ```sh
  cd /home/luis/Workspace/3ds/sotn-clean-build
  PATH=/tmp/v16-tools-bin:$PATH NODE=$(command -v node) \
      make -j$(nproc) sotn3ds-game_3dsx
  ```
  Outputs: `sotn3ds-game.3dsx` and `sotn3ds-game.elf`. Copy the build to the
  canonical `dist/SOTN3DS.3dsx` + `dist/SOTN3DS.elf` (and
  `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx` for SD layout; copy the SMDH too).
- Temporary test hooks/traces must be removed from tracked sources and the
  clean tree before final builds. Rebuild from restored sources (do not leave
  a trace/test build as the normal test artifact).
- Disc-derived `gen/` headers are generated locally from the user's v1.6 disc
  (`tools/v16_3ds_headers.sh` and related scripts); do not commit them.

## Patching audit
- `tools/audit_v15_patches.py --base-ref main --upstream /tmp/sotn-clean-v16`
  triages old v1.5 fixes for lost hunks during v1.6 migration.
- New upstream source changes belong in numbered patch files; port-only
  changes live in `port/3ds/` (and are committed directly).
- Update docs (`docs/V1_6_MIGRATION.md`, `docs/HANDOFF.md`) before/with commits;
  mark fixes as `Azahar`, `hardware-confirmed`, or `pending` accurately.

## Azahar testing rules
- Azahar is for **functional/correctness checks only** — never for
  framerate/frame-time conclusions. Hardware is authoritative.
- Emulated SD path used for tests:
  `$HOME/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/3ds/SOTN3DS/`.
  Keep hardware SD and emulated SD separate. Back up `bu00/`/`bu10/` and never
  risk real saves during destructive tests.
- `boot.txt` in the emulated `/3ds/SOTN3DS/` directory is the supported way to
  reach gameplay. Supported keys (inert without the file):
  - `stage=0xNN` — direct stage boot (e.g. `0x28` RCEN, `0x41` NO3, `0x38` RBO6)
  - `player=0|1|2` — Alucard, Richter, Maria
  - `demo=0xNN` — attract/demo boot
  - `spawn=<name>` — dev spawn point from `src/pc/spawn_point.c` (e.g.
    `top-big`, `rtop-big`, `nz1-big`, `rnz1-big`)
  - Absent `boot.txt` = normal SEL/title boot.
- **Do not drive Azahar gameplay with synthetic keyboard/button input**
  (no `xdotool`, `xte`, or Python Xlib key/button injection). Use boot hooks,
  temporary injected pad hooks, or let the user play the Azahar/hardware
  session. Python Xlib may be used only to find a window for an ImageMagick
  `import` screenshot, not to send input.
- Read `trace.log` in the emulated SD; `Sotn3dsTrace` writes boot/module/state
  info. `perf.txt` turns on extra PERF tracing (normal builds must not write
  per-frame timing without it); `primskip.txt`/`noaudio`/`boot.txt` are
  diagnostic files.
- Run Azahar with:
  ```sh
  flatpak run --socket=x11 --env=DISPLAY=:0 --env=QT_QPA_PLATFORM=xcb \
      org.azahar_emu.Azahar --windowed \
      "$SM/SOTN3DS.3dsx" >/tmp/azahar.log 2>&1 &
  ```
  where `SM=.../sdmc/3ds/SOTN3DS`. Stop it with `pkill -9 -x azahar` (not
  `pkill -f azahar`). Close Azahar after use, remove
  `boot.txt`/`perf.txt`/`primskip.txt`/`noaudio`/`autopad.txt`, and restore
  the emulated SD state.
- Hardware-only crash dumps (`dumps/crash_dump_*.dmp`) must be decoded with
  `tools/parse_crash_dump.sh` against the **exact matching ELF** for the
  build that produced the dump (check md5 of `.3dsx` and matching `.elf`).
  Never claim a hardware fault is fixed from Azahar alone.
- Existing save-persistence tests showed no save-code regression; the one-off
  empty `bu00`/`bu10` report was likely SD/transfer corruption. Keep save
  tests non-destructive and document any anomaly.
