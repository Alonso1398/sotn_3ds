# Session handoff

Current state for development/release preparation (run `git log -1` for the
exact commit).

## Current state

- **`develop` promoted build (wide polish merged, hardware-confirmed):**
  `develop` now contains the hardware-confirmed wide core, horizontal
  room-arrival fix, HUD edge anchoring (`0027`), working CIA packaging and
  the full wide-view polish branch (`0028` + `0029` + `0030` + `0031` +
  `0032` + `0033` + `0034`), the hardware-confirmed native BO7/Cerberus
  boss overlay (`0035`, psyz `0032`), the hardware-tested native
  BO4/Doppelganger boss overlay (`0036`, psyz `0033`; one cosmetic pixel-line
  issue documented for later), the hardware-tested native BO2/Minotaur
  & Werewolf boss overlay (`0037`, psyz `0034`; Maria tested, Alucard
  cutscene test pending), and the hardware-confirmed native BO0/Olrox boss
  overlay (`0038`, psyz `0035`; full fight works, small issues to be
  reported later). The stable 0.0.1 beta on `main` is unchanged.
- **Current build (`develop`):**
  `dist/SOTN3DS.3dsx` (md5 `c2916e6d82102a861358c954cfebb14a`, 16,071,616 bytes), matching
  `dist/SOTN3DS.elf` and `dist/SOTN3DS.smdh`; SD staging copy under
  `dist/sd/3ds/SOTN3DS/`. Includes BO0/Olrox (patch `0038` + psyz
  `0035`; see below), BO2/Minotaur & Werewolf (patch `0037` +
  psyz `0034`; see below), BO4/Doppelganger (patch `0036` + psyz
  `0033`; see below), BO7/Cerberus (patch `0035` + psyz
  `0032`; see below) and wide-view polish (`0028` + `0029` + `0030` + `0031` + `0032` + `0033` + `0034` +
  port helpers): full-screen stage fades/tiles and additive edge gradients
  extend into both margins; narrow-room/camera-lock edges get opaque side fill
  and an 8px dark ramp; DRE wall bounds; hit-test, entity-update/cull,
  layout-slot, subweapon, familiar and enemy-spawn bounds widened by
  `g_WideX`; wide margins for sky-land, background house, purple bricks,
  clock-tower gears, transparent water, room-decor arches, clouds, DRE
  background clouds, bushes/trees, stained glass, NO3 outdoor parallax, Long
  Library strip backgrounds, NO1/RNO1 weather/rain/fog/mountains/clouds,
  Caverns NO4 water/parallax effects, and Maria blueprints culling. `0030` +
  the renderer's `draw_offset_x/y` normalization fix second-page vertex
  handling (pause/resume fade, teleport white fade, map alternation, and
  255px full-screen darkeners such as Byakko) and keeps the SELECT map
  centered 256x240 over the darkened wide stage (sides match the dimming);
  the map stays 1:1 during its opening/closing opacity fade too (`0x1D`/
  `0x3D` tpage detection). Settings also has an independent FPS COUNTER
  toggle (`settings.show_fps`, drawn on the Map tab) separate from `perf.txt`
  logging. Patch `0031` widens the Royal Chapel Winged Guard spawner edge
  offsets by `WIDE_X` (same pattern as Medusa Heads); patch `0033` fixes
  Marble Gallery Stone Rose pre-init wide culling, and patch `0032` ports the
  PC port's Outer Wall background-door/CD-room wide hand-off fix (`g_PlayerX`
  vs `0x98 + 0x64`, skip the 0x98 tilemap lock in wide). Patch `0034` fixes
  wide-room slide/dash edge checks (`src/ric/pl_collision.c`,
  `src/ric/pl_steps.c`, `src/maria/pl_collision.c`,
  `src/maria/pl_steps.c`): `Sotn3dsWideEdgeShift()` in
  `port/3ds/source/wide_3ds.c` mirrors the `5087C.c` camera clamp (0 in
  1-screen/centered rooms, half the room margin for intermediate widths,
  `g_WideX` for wide rooms), so Down+X slides instead of jumping and PSP
  Maria's dash keeps speed through the extended strip while save/1-screen
  rooms keep exact stock edge behavior; all characters confirmed.
  Hardware-confirmed on New 3DS by the user: map side darkening and 1:1
  transitions, Byakko full-width darkening, Royal Chapel Winged Guard edge
  spawn, Outer Wall CD-room/teleport-room transition, Marble Gallery Stone
  Rose spawn, independent FPS counter setting, wide-room slide/dash edge
  checks (`0034`), and overall wide-view look/feel.
  **BO7 / Cerberus linked (`0035`, psyz `0032`):** ported the reference
  native C implementations for the whole overlay (Cerberus AI/manager,
  arena gates, breakable walls, braziers, shared effects) with no ASM stubs;
  added the missing tracked data/wrapper sources, BO7 asset segments (local
  `src/boss/bo7/gen/*` generated from disc, untracked), `SOURCE_FILES_BOSS_BO7`
  + `add_overlay(bo7)`, `BO7` in `SOTN3DS_LINKED_BOSSES`, regenerated
  `game_sources.cmake`, `EntityCerberusGateDebug` in `STAGE_DUP_SYMS`, and
  `{"bo7", ...}` in psyz's static module registry. Hardware-confirmed by the
  user (gates, boss music, attacks, death/reward all working).
  **BO4 / Doppelganger linked (`0036`, psyz `0033`):** BO4's `INCLUDE_ASM`
  lines are PSP-only, so the US branch is native C. Added the reference
  `pcdata` generator `tools/pcdata/pcdata.py` + BO4 template
  `tools/pcdata/src/boss/bo4/d_pc_sprites.c.in`; `tools/v16_3ds_headers.sh`
  generates untracked `src/boss/bo4/d_pc_sprites.c` from `BO4.BIN` (sprite
  frame tables and unarmed animations, replacing the v1.6 wrapper stubs).
  Patch `0036` adds the BO4 CMake source set/overlay, removes the wrapper
  stubs, and ports the `PLATFORM_PSYZ` primIndex guards plus the GCC
  `UNUSED` placement fix. `port/3ds` adds `BO4` to
  `SOTN3DS_LINKED_BOSSES`, regenerates `game_sources.cmake`, and dedupes 32
  shared Alucard/DRA symbols; psyz `0033` registers `bo4`. Hardware test:
  fight works (doors, forms/attacks, death/reward); normal Alucard
  afterimages fine. Known cosmetic issue: black vertical pixel line next to
  the Doppelganger sprite (not on normal Alucard) — deferred. RBO5 remains
  unlinked because the reverse Caverns path is not linked.
  **BO2 / Minotaur & Werewolf linked (`0037`, psyz `0034`):** ported the
  reference native implementations for the 7 unmatched functions
  (`unk_26EF8.c`, `unk_224DC.c` keeping the Ultimate non-Alucard dialogue
  skip, `unk_337D0.c` with the `gte_stszotz(&otz)` crash fix, and native
  `EntityCutsceneDialogue` adapted to v1.6 cutscene helpers), added the
  tracked data/wrapper files, BO2 `pcdata` template
  (`tools/pcdata/src/boss/bo2/d_pc_data.c.in`, generated locally as untracked
  `src/boss/bo2/d_pc_data.c`), BO2 assets config/gen, CMake source
  set/overlay, `BO2` in `SOTN3DS_LINKED_BOSSES`, regenerated
  `game_sources.cmake`, 19 shared Minotaur/Werewolf symbols in
  `STAGE_DUP_SYMS`, and psyz `bo2` registration. Hardware test: fight works
  with Maria; **Alucard intro/outro cutscene path pending** (user has not
  reached the Colosseum with Alucard yet). Observed: boss-spawn flames look
  screen-anchored while moving; spawn-flame code is unchanged stock v1.6,
  believed stock behavior.
  **BO0 / Olrox linked (`0038`, psyz `0035`):** ported the reference native
  `e_true_form.c` implementation for all 36 `INCLUDE_ASM` functions
  (normal/true form, head/tail/hands, lasers, fireballs), added tracked
  `bss.c` and `src/pc/bosses/boss_bo0.c`, named the `ET_OlroxLaser`
  `unkA8`/`unkAC` fields, and ported the signed-literal and `UNUSED`
  placement fixes. No `pcdata` needed. `SOURCE_FILES_BOSS_BO0`/
  `add_overlay(bo0)`, `BO0` in `SOTN3DS_LINKED_BOSSES`, regenerated
  `game_sources.cmake`, 12 shared Olrox/marionette symbols in
  `STAGE_DUP_SYMS`, and psyz `bo0` registration. Hardware-confirmed by the
  user: full fight works start to finish; small issues to be reported
  later. Remaining optional backlog: shop/UI widening, inverted Caverns
  (RNO4) full background effects, room stitch/room-edge fog, minor stage
  effects/audio pan/safe wide toggle, and broader transition/performance
  validation. See `docs/3DS_WIDESCREEN_400.md`.
  **Confessional room / librarian SEQ crash fixed (`0039`):** on 3DS/PSYZ
  `g_SeqPointers` is never populated (the PSX `func_80131EBC` write overflow
  into it does not occur because `D_80138784` is a full `0x700`-entry array
  here), so `PlaySeq` handed `SsSeqOpen` a NULL score pointer and it read the
  SEQ header at address 0 — a data abort on entering the Royal Chapel
  confessional room (the Master Librarian room shares the path). `PlaySeq`
  now returns early when `g_SeqPointers[index] == 0`, degrading gracefully to
  silence. Hardware-confirmed by the user: the confessional room loads without
  crashing; normal music/SFX are unaffected (XA-based, not this SEQ path).
  Patch `0039` (`src/dra/sound.c`).
  **Confessional bells SEQ implemented (`0040`):** libsnd/PSYZ has no SEQ
  sequencer backend on 3DS (`_SsSeqPlay` is `NOT_IMPLEMENTED`), so
  `MU_SEQ_CONFESSIONAL_BELLS` is played by a self-contained native chime player
  ported from the sotn-native reference. `PlaySeq` intercepts the bells id and
  `ChimeStart` reads `ST/DAI/SEQ_DAI.SEQ` from the disc via `FileReadToBuf`
  (376 bytes, `pQES` header validated); a per-frame `ChimeUpdate` ticked from
  `func_801361F8` parses the note events and drives the software SPU with
  `SsUtKeyOn`/`SsUtKeyOffV` on VAB 3 (program 0), and `StopSeq` releases the
  voices. Hardware-confirmed by the user: the bells play in the confessional
  room and stop when leaving. The Master Librarian SEQ stays silent (its music
  is SDL/PC-only, not portable) — pending a later test/fix. Patch `0040`
  (`src/dra/sound.c`); 38 SOTN / 32 psyz parity.
  **Story dialogue hang fixed (`0041`):** every story/history dialogue hung
  after the first voiced line (Alucard, PS1 retail dub; prologue included).
  The XA one-shot (mode-2) teardown detector `func_80133FCC()` has a
  `MOD_ULTIMATE`-only gate `if (g_CdStep != CdStep_None) return;`; on 3DS the
  mod's PS1 CD descriptor chains (dub / voice banks, `ModCdBorrow`) park
  `g_CdStep` at `CdStep_LoadInit` with no `UpdateCd` driver to complete them,
  so the gate blocked the voice's `CdFadeOut2` teardown forever,
  `g_PlayingXaBgmId` was never cleared, and each cutscene `WAIT_FOR_SOUND` /
  `SCRIPT_UNKNOWN_11` op hung. The gate is now scoped to non-3DS
  (`#if defined(MOD_ULTIMATE) && !defined(SOTN3DS)`), mirroring the
  `CharBanks()` guard. Hardware-confirmed by the user: three story dialogues
  including the prologue play end-to-end. Patch `0041` (`src/dra/sound.c`);
  39 SOTN / 32 psyz parity.
  Renderer fix on `develop`: PS1 `DRAWENV` background fill (GP0 `0x02`/`0x60`)
  now records the draw-env RGB as the frame's background quad instead of
  leaving the C3D canvas black, restoring the Royal Chapel high-room sky
  colours behind the clouds (`EntityClouds` sets draw-env `r0/g0/b0`). Azahar
  verified in DAI high rooms; side pillars/letterbox remain black. See
  `docs/CURRENT_STATE.md`.
  **CIA build:** `dist/SOTN3DS.cia` (md5 `180b581c9c50f1aa4b49553e668f817a`,
  9,592,256 bytes, version 0.0.2, rebuilt with patches `0028`..`0041`,
  renderer fixes, the FPS COUNTER setting and the BO7/BO4/BO2/BO0 boss links) uses the same New3DS
  124MB/804MHz exheader, core 2/L2, DirectSdmcWrite, `ptm:sysm`, and DSP/VRAM
  mappings; included in the hardware-confirmed build. See
  `docs/CIA_PACKAGING.md`.
- **0.0.1 beta release build (main/v1.5, archived):** the release ZIP is kept
  at `dist/archive/SOTN3DS-v0.0.1-beta.zip` (md5
  `42e64b6e22f7bd3cb5dc964d342a0947`, SHA-256
  `dce55817d1815737aff8e2d19b43b4dd30240cf4323cedfd7e8482805b02be5d`); it
  contains the v1.5 `3ds/SOTN3DS/SOTN3DS.3dsx` (md5
  `7d2d86c949925aae6bc1a558dae477e4`) + `.smdh` + README/LICENSE/NOTICE and no
  game data. Release notes: `docs/RELEASE_NOTES_0.0.1.md`.
  Hardware-confirmed: bundle-folder layout, optional `game.cue` (raw `game.bin`
  fallback), Saturn Maria selection, and Seiryuu dragon loop stopping with the
  dragon. **Tag `v0.0.1-beta` and push after repo transfer to `Alonso1398`.**
- **0.0.1 beta packaging:**
  - Bundle-folder layout: `/3ds/SOTN3DS/SOTN3DS.3dsx` + game data/saves in
    the same folder.
  - C3D GPU renderer is the default build (`SOTN3DS_GPU=ON`).
  - `game.cue` is optional at runtime: missing cue falls back to a synthetic
    single-track `game.bin` layout.
  - No `.cia` in 0.0.1; release is `.3dsx` + `.smdh` (plus ZIP/README).
  - Ultimate **v1.5 only**; v1.4 recognised but rejected by the builder.
- **Saves:** PS1 memory-card files are `/3ds/SOTN3DS/bu00/BASLUS-00067DRAX..`
  and `bu10/...` (8 KB each). There is no `saves/` folder; that old placeholder
  is unused.
- **Runtime data:** single-copy `game.bin`; ISO reader and CD/XA/FMV all read
  directly from it. `game.cue` is optional; `sotn3ds.cfg` is optional metadata.
- **CIA:** 0.0.1 beta remains 3DSX-only; the current v1.6/wide branch has a
  working, hardware-confirmed CIA build (`dist/SOTN3DS.cia`, Azahar-tested and
  user-confirmed on New 3DS hardware 2026-12-26). See
  `docs/CIA_PACKAGING.md`.

## Build and run

```sh
python tools/bootstrap.py          # once, or after changing the pin
./build_3ds.sh                     # GPU 3DSX + SMDH -> dist/SOTN3DS.3dsx/.smdh
./build_3ds.sh --cia               # optional CIA (needs makerom/bannertool)
./build_3ds.sh clean               # remove build/3ds-release and dist/
```

The release build directory is `build/upstream/build/3ds-release`. The
existing `build/upstream/build/3ds-gpu-v15` directory is the maintainer's
current build tree (same options: GPU ON, Release).

Builder:

```sh
python -m builder.sotn3ds_builder \
    --bin "SOTN Ultimate (PS1 Version) v1.5.bin" \
    --sd /path/to/sd
```

Release automation (maintainers; requires clean tracked tree and `gh` auth):

```sh
python3 tools/release.py 0.0.2-beta --dry-run   # show steps, change nothing
python3 tools/release.py 0.0.2-beta             # checks, build, ZIP, hashes,
                                                # release commit, tag, push, gh release
```

`tools/release.py` runs `tools/verify_patches.sh` + builder tests, builds with
`./build_3ds.sh`, packages via `tools/make_release_zip.py`, updates the
checksums in `docs/RELEASE_NOTES_<base>.md`, commits the notes update, creates
and pushes `v<version>`, and creates the GitHub release. If the notes file is
missing it generates one from `docs/RELEASE_NOTES_TEMPLATE.md` and exits so you
can edit it before re-running. Flags: `--skip-build`, `--skip-checks`,
`--skip-push`, `--notes PATH`, `--title TEXT`, `--prerelease` (off by
default, because GitHub hides prereleases from the repo's Latest release).

SD layout:

```text
/3ds/SOTN3DS/
  SOTN3DS.3dsx
  SOTN3DS.smdh       (optional external copy; SMDH is embedded)
  game.bin
  game.cue           (optional; builder writes it)
  sotn3ds.cfg
  bu00/ bu10/        (saves, preserved)
/3ds/dspfirm.cdc     (required for NDSP audio)
```

## Dev hooks and diagnostics

- `boot.txt` in `/3ds/SOTN3DS/` (`stage=`/`player=`/`demo=`/`spawn=`) for
  direct stage boot; use only for diagnostics.
- `perf.txt`/`primskip.txt`/`noaudio`/`boot.txt` diagnostic files live in
  `/3ds/SOTN3DS/`.
- Saves are `bu00`/`bu10`; back them up before wiping the app folder.
- Azahar runs for functional checks only; hardware is required for
  performance/timing checks. Close Azahar (`pkill -9 -x azahar`) and restore
  the emulated SD after use.

## Key docs

- [`CURRENT_STATE.md`](CURRENT_STATE.md) — detailed issue/fix register.
- [`BUILDING.md`](BUILDING.md) — prerequisites, disc/mod pipeline, 3DS build.
- [`RNO0_RCEN_FREEZE_RESEARCH.md`](RNO0_RCEN_FREEZE_RESEARCH.md) — latest
  hardware-fixed freeze (XA loop livelock).
- [`ALL_WEAPONS_LINK_RESEARCH.md`](ALL_WEAPONS_LINK_RESEARCH.md) — weapon
  overlay linkage and Saturn weapons.
- [`PROVENANCE.md`](PROVENANCE.md) — licences, assets and upstream pins.


## v1.6 / develop handoff (2026-12-26)

- `main` remains the stable **v1.5 / v0.0.1-beta** release line; keep
  `v0.0.1-beta` untouched.
- The **v1.6 migration is complete** and has been promoted to the
  `develop` branch. Continue integration/polish work on `develop`; merge
  into `main` and tag `0.0.2-beta` only after the remaining hardware
  checklist in `docs/V1_6_MIGRATION.md` is complete. Do not backport v1.6
  changes to `main` unless explicitly requested.
- Current focus includes 3DS-specific bugs/features on top of v1.6; keep
  `docs/EMULATOR_TESTING.md` and `AGENTS.md` in sync with the working rules
  (boot hooks, no synthetic keyboard input, Azahar functional-only tests).
- Current build on `develop`: `dist/SOTN3DS.3dsx` (md5
  `4b78ab7e2e9a17e9781ec60e4f0751a6`, 16,052,980 bytes); matching
  `dist/SOTN3DS.elf` and `dist/SOTN3DS.smdh`; SD copy under
  `dist/sd/3ds/SOTN3DS/`. `feature/wide-polish` has been merged into
  `develop`; the stable release line remains `main`. Canonical
  `dist/` layout: current build at root, previous release archives under
  `dist/archive/`, temporary diagnostics only in `dist/diag/` and removed
  after use.
- SOTN patch series on this branch includes 0016 (native sysopt),
  0017 (character popup guard / CharBanks skip), 0018 (RCEN cutscene
  flag), 0019 (3DS credits glyph mapping), 0020 (link RBO6 Dracula),
  0021 (restore lost v1.5 crash guards), 0022 (Werewolf death-flame
  GTE pointer fix), 0023 (native char-menu portrait reset), 0024 (FG layer
  stage cache), 0025 (menu full clip), 0026 (wide core), 0027 (HUD
  anchoring), 0028 (wide polish), 0029 (wide backgrounds), 0030 (map/fade
  visibility), 0031 (Winged Guard spawn), 0032 (Outer Wall CD door),
  0033 (Stone Rose spawn), 0034 (wide-room slide/dash edge checks),
  0035 (BO7/Cerberus overlay link), 0036 (BO4/Doppelganger overlay link),
  0037 (BO2/Minotaur & Werewolf overlay link), 0038 (BO0/Olrox overlay
  link), 0039 (PlaySeq NULL SEQ guard), 0040 (native confessional bells
  chime player) and 0041 (XA voice-dialogue teardown fix), all verified to
  apply sequentially to pristine v1.6 (`ff61d7e`) — 39 active patches. The
  psyz series has 32 active patches
  (through
  `0035-v16-register-bo0-overlay`), verified sequentially against the PsyZ
  pin. BO4's generated `src/boss/bo4/d_pc_sprites.c` and BO2's generated
  `src/boss/bo2/d_pc_data.c` are produced locally by
  `tools/v16_3ds_headers.sh` via `tools/pcdata/pcdata.py` and are not
  committed.
- Hardware findings / open items are recorded in `docs/V1_6_MIGRATION.md`
  and `docs/CURRENT_STATE.md`.
- 2026-12-26 hardware follow-up: fresh save persisted across boot after the
  one-off empty `bu00`/`bu10` report (no save-code changes; treated as SD or
  transfer corruption). RBO6 loads in Azahar (`MODULE open=rbo6`, Dracula
  rendered) but the 3D chamber background is stubbed; long-play hardware
  test of Shaft → Dracula → ending is still pending. Credits glyph fix and
  restored v1.5 crash guards are compiled into `2176cb3e`, hardware test
  pending. Foreground-layer persistence fix (`0024`) is promoted in this
  build: Alchemy Lab hardware-confirmed; Underground Caverns/Frozen Shade
  assumed working from Azahar validation per user direction (2026-12-26).
  Native char-menu portrait re-upload fix (`0023`) hardware-confirmed on
  Richter, Saturn Maria and PSP Maria across repeated pause opens.


## Working rules summary (2026-12-26)

- Build v1.6 from the prepared tree `/tmp/sotn-clean-v16` with
  `/home/luis/Workspace/3ds/sotn-clean-build`; sync `port/3ds` before builds;
  put the current build at `dist/SOTN3DS.3dsx` + `.elf` + `.smdh` (SD staging
  under `dist/sd/`); keep old archives in `dist/archive/` and temporary
  diagnostics in `dist/diag/`.
- Patch upstream source/config through numbered patches under
  `patches/sotn-ultimate/` (pristine v1.6) or `patches/psyz/` (PsyZ pin);
  port-only code lives in `port/3ds/`.
- Azahar tests use `boot.txt` (`stage=`, `player=`, `demo=`, `spawn=`) and
  `trace.log`; never use Python/Xlib/xdotool keyboard/button injection; close
  with `pkill -9 -x azahar`, clean test files, keep emulated and hardware SDs
  separate. Hardware confirmation is required before documenting a fix as
  hardware-confirmed; decode crash dumps with `tools/parse_crash_dump.sh`
  against the matching ELF.
- See `AGENTS.md` and `docs/EMULATOR_TESTING.md` for the detailed rules.
