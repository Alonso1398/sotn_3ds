# SOTN Ultimate v1.6 migration spike

Status: **v1.6 migration complete — promoted to `develop` on 2026-12-26**
(from branch `v1.6`). `main` and tag `v0.0.1-beta` remain on the stable v1.5
pin. Azahar and hardware validation confirmed boot, menus, saves, new
stages/bosses (including native RBO6 Dracula loading), credits, music/SFX,
prologue, stereoscopic 3D, and HOME/sleep behavior. Release promotion to
`main` / `0.0.2-beta` remains pending the remaining hardware gates and
known limitations documented below.

This document records the compatibility findings from the initial spike and
the ordered checklist for a future `0.0.2-beta` (or later) migration. Current
development conventions and Azahar testing rules are in `AGENTS.md` and
`docs/EMULATOR_TESTING.md`.

## Upstream facts

| Item | v1.5 (current pin) | v1.6 (target) |
|---|---|---|
| Commit | `5c5173b03005612b0b0faa242b5074d432d53346` | `ff61d7e216b4f6885200b0c3f425ff3b1355b332` |
| Track 1 MD5 | `bff57a70f92e84b0812b57a85450c35c` | `bb540de60ee3b245ae793847ffef39ab` |
| Track 1 size | 715,485,456 bytes | 677,667,648 bytes |
| PsyZ submodule | `b52003e55c0d1b20719e984dd19bd4d760eeb14a` | `35c673ecf1c4ba799a812d701918c2c52935475b` |
| Diff vs v1.5 | — | 2,198 files, +272,343 / -38,654 lines; 314 files under `mods/sotn-ultimate` |

v1.6 is a full new disc build with changed LBAs and a large mod update:
Ultimate balance, levels for Richter and both Marias, minimap, Bestiary,
Full screen mode, DualShock analog/rumble, seamless Saturn music, redrawn
Saturn areas, expanded Japanese dub/subtitles, and many fixes. It is not a
drop-in pin bump.

The builder now recognises v1.6 (`builder/sotn3ds_builder/known.py`) and
rejects it with an explicit “not installable yet” message instead of calling
it unknown. That change is safe to carry back to `main` independently.

## What v1.6 solves for missing stages/bosses

`INCLUDE_ASM` / missing-source audit of the v1.6 tree:

| Area / boss | v1.5 | v1.6 | Effect |
|---|---|---|---|
| RDAI (Anti-Chapel) | 9 ASM files, no gen data | **0 ASM, all C** | removes previous RDAI crash/port blocker |
| RLIB (Forbidden Library) | 3 ASM files | **0 ASM, all C** | now linkable |
| MAR (Marble Gallery Clock Room) | incomplete data | **`src/boss/mar/`, 32 files, 0 ASM** | now linkable |
| BO3 | 5 ASM files | **0 ASM, all C** | now linkable |
| BO5 | 9 ASM files | **0 ASM, all C** | now linkable |
| RBO7 | 1 ASM file | **0 ASM, all C** | now linkable |
| RNO4 (Reverse Caverns) | 5 ASM files | **still 4 ASM files** | still needs work |

RNO4's remaining ASM files in v1.6:
`e_breakable.c`, `e_ferryman.c`, `first_c_file.c`, `unk_48C84.c`.

Other boss overlays still containing ASM in v1.6 (counts are files with
`INCLUDE_ASM`): BO0 (1), BO2 (4), BO4 (2), BO6 (3), BO7 (6), RBO1 (2),
RBO2 (5), RBO5 (3), RBO6 (2), RBO8 (2). Existing linked bosses must be
re-audited because their sources changed in v1.6.

Upstream v1.6 already has PC stage/boss wrappers for many of these
(`src/pc/stages/stage_rdai.c`, `stage_rlib.c`, `src/pc/bosses/boss_mar.c`,
`boss_bo3.c`, `boss_bo5.c`, `boss_rbo5.c`, `boss_rbo7.c`); the 3DS static
module registries and CMake source lists still need to be generated/wired.

## Patch audit against pristine v1.6

Method: export `v1.6` with `git archive`, then run `git apply --check` on every
`patches/sotn-ultimate/*.patch` independently and sequentially (no fuzz, no
3-way), and the same for `patches/psyz/*.patch` against the v1.6 PsyZ pin.

### SOTN Ultimate patches: 82 total

- **27** apply independently on pristine v1.6.
- **29** apply in the sequential greedy run (all patches attempted in order,
  skipping failures).
- **53** fail in the sequential run.

Applying cleanly does **not** mean “keep unchanged”: each patch still needs a
semantic review, and `0056-lba-us-from-v15-disc.patch` is intentionally stale
for v1.6 and must be replaced with a v1.6-generated `lba_us.h`.

Clean in sequence (29):
`0001-assets-allow-modded-padding`, `0002-build-no-mod-flag`,
`0003-assets-no-mod-stamp`, `0009-pc-io-callback-types`,
`0013-native-ric2-guard`, `0016-native-memcpy`, `0021-3ds-status-log`,
`0023-3ds-weapon-fallback`, `0026-3ds-cleanup`, `0027-popup-text-bounds`,
`0030-disable-3ds-replay-recording`, `0033-no3-native-mod-gfxbanks`,
`0038-load-castle-map-blueprint`, `0039-bottom-screen-map-hook`,
`0042-mod-stage-modules`, `0046-foreground-layer-writable-copy`,
`0047-subweapon-index-clamp`, `0049-red-door-marker-clamp`,
`0056-lba-us-from-v15-disc` *(replace for v1.6)*,
`0057-loadgfx-terminator-guard`, `0061-clock-tower-spawn-points`,
`0063-rno0-rno4-native-room-layers`, `0068-rgdn-rprs-e-cave-troll-animate`,
`0070-rgdn-rprs-wrapper-engine-tables`, `0074-tilemap-stereo-depth-registration`,
`0075-render-entities-anim-frame-flip-geometry`, `0076-ending-files-sim-loader`,
`0086-holder-direct-calls`, `0087-spawn-point-clear-fade-flag`.

Conflicts needing work (53):
`0004` `0005` `0006` `0007` `0008` `0010` `0011` `0012` `0014` `0015`
`0017` `0018` `0019` `0020` `0029` `0031` `0032` `0035` `0036` `0037`
`0040` `0041` `0043` `0045` `0048` `0050` `0051` `0052` `0053` `0054`
`0055` `0058` `0059` `0060` `0062` `0064` `0065` `0066` `0067` `0069`
`0071` `0072` `0073` `0077` `0078` `0079` `0080` `0081` `0082` `0083`
`0084` `0085` `0088`.

Main conflict causes:
- v1.6 moved mod menu/UI sources: `mods/sotn-ultimate/src/menu/` is now
  split across `main_menu/` and `pause_menu/` (e.g. `2C048_mod_player_select.h`,
  `game_handlers_mod_balance.h`, `menu_mod_charmenu.h` moved).
- Upstream PC/engine files changed heavily (`src/pc/*`, `src/dra/*`,
  `src/st/sel/*`, `src/maria/*`, `src/dra/game_handlers.c`, etc.).
- Stage/boss wrappers now exist in v1.6, colliding with our old
  “link-stage-modules” patches.
- v1.6 introduced new UI/audio/balance features that overlap our native
  character/menu/sound hooks.

### PsyZ patches: 22 total

v1.6 changed the PsyZ submodule pin. Only **1** of 22 patches applies cleanly
(`0012-cd-ring-headroom.patch`); **21 fail**:

`0001` `0002` `0003` `0004` `0005` `0007` `0008` `0009` `0010` `0011`
`0013` `0014` `0015` `0016` `0017` `0018` `0019` `0020` `0021` `0022`
`0023`.

This is the highest-risk dependency: the 3DS platform/audio/CD/video backend
must be forward-ported onto PsyZ `35c673ec...`, preserving:
- the 3DS platform branch and static module/servant/boss registries;
- `0022-fix-cd-xa-loop-livelock.patch`;
- `0023-sotn3ds-bundle-folder-and-bin-cue.patch` and raw `game.bin` fallback;
- existing audio fixes (SPU lock/voice release, XA batching, vsync clock).

## PsyZ forward-port progress (branch `v1.6`)

- [x] Rebased the PsyZ patch series onto v1.6 PsyZ pin
      `35c673ecf1c4ba799a812d701918c2c52935475b`.
      The series is now **21 patches**; all apply cleanly in sequence on a
      pristine v1.6 PsyZ export.
- [x] Dropped `0021-fix-gte-normalcolor-command.patch`: v1.6 PsyZ already fixes
      `NormalColorCol`/`NormalColorDpq` (`NCCS 0x108041B`, `NCDS 0x0E80413`) and
      implements `CompMatrix`/`gte_stdp`.
- [x] Added `3ds_os.c` implementing the new v1.6 PsyZ kernel OS primitives via
      libctru (`svcGetSystemTick`, `LightLock`, `LightEvent`, detached
      `threadCreate` IRQ thread on the system core).
- [x] Updated the 3DS `DisplayMode` field (`368` -> `384`) and excluded the
      upstream `sdl3_software.c` from the 3DS build to keep the port's
      software rasterizer (with primitive tracing) as the single implementation.
- [x] Adapted the libcd/SPU patches to v1.6 PsyZ while preserving 3DS fixes:
      - 64-sector XA batching, auto-rewind, loop point (`-256` default,
        `sdmc:/3ds/SOTN3DS/loopshift` override), and one-retry XA loop livelock
        guard;
      - SPU register/RAM lock and CD-ring refill outside the per-frame lock;
      - natural VAG voice release (`_spu_keystat`/`volumex`) on the new v1.6
        SPU/reverb core;
      - upstream now posts `CdlDataEnd` through `Psyz_KernelPost(cd_data_end)`,
        so the old `cd_data_end_pending` main-thread shim was not carried over;
      - raw `game.bin` single-track fallback and `SOTN3DS/` bundle paths.
- [x] Verified with devkitARM: the v1.6 PsyZ static library builds and links
      into a whole-archive dummy `.elf`; `3ds_module.c` compiles against the new
      headers.
- [x] Player supplied the official v1.6 image at
      `output/SOTN Ultimate (PS1 Version) v1.6.bin` (verified MD5
      `bb540de60ee3b245ae793847ffef39ab`, 677,667,648 bytes).
- [x] Regenerated `include/lba_us.h` for the v1.6 disc with
      `tools/gen_lba_us.py`; replaced patch `0056` with
      `0056-lba-us-from-v16-disc.patch` (new v1.6 entries include
      `OFF_BIN_ULTIMATE`/`OFF_BIN_FS`, `OFF_SD_XA_STR1=0xEBAC`; old `BIN_RIC`
      entries are gone in v1.6 `lba.go`).
- [x] Audited the v1.5 SOTN patch series against v1.6 via a three-way merge:
      v1.6 is a descendant of the v1.5 tag, so `mig-v15` (v1.5 + 82 patches)
      merges onto `v1.6` with **78 conflicted paths**. Most are old generated
      stage data / PC wrappers that v1.6 now owns (take v1.6), plus a smaller
      set of real 3DS port hooks to merge (SEL text/font, charmenu, saves,
      native PC stubs, map hooks, endings/prologue).
- [x] Resolved the SOTN v1.5->v1.6 merge conflicts in a scratch upstream tree
      and produced the first **working 3DS link** on the migration branch:
      `sotn3ds-game.3dsx` (12,769,504 bytes, MD5
      `8f14d5682cfa2ecd11de09e192d12fc9`) and `SOTN3DS.smdh` build with
      devkitARM + the forward-ported PsyZ backend and the v1.6 LBA header.
      This is a build/link milestone only; runtime (Azahar/hardware) is not
      tested yet.
- [x] Added the v1.6 port compatibility pieces: merged the moved mod paths
      and new decompiled stages/bosses (RDAI, RLIB, MAR, BO3, BO5, RBO7),
      added `PLATFORM_PSYZ`/`SOTN_DATA_DIR`/`SOTN3DS` definitions, replaced the
      old `gte_compat.c` fallback with v1.6 PsyZ's GTE functions, per-weapon
      symbol renaming for the now-external weapon entry points, static helper
      definitions (`game_helpers.c`), stage duplicate-symbol updates, and
      v1.6 `inv_names.py` fixes (escape newlines in the asm strings and give
      each stage's banner bank a unique global symbol).
- [x] The v1.5 SOTN series was consolidated during the merge, then split into
      eight logical v1.6 patches (97 files vs pristine v1.6):
      `0001-v16-lba-and-build-tooling`, `0002-v16-core-engine-hooks`,
      `0003-v16-dra-gameplay-hooks`, `0004-v16-mod-resident-and-menu-hooks`,
      `0005-v16-stage-common-hooks`, `0006-v16-character-and-servant-hooks`,
      `0007-v16-stage-data-and-layouts`, `0008-v16-pc-stage-wrappers`.
      The split series applies cleanly in order to pristine v1.6 and its
      resulting files are byte-identical to the former consolidated patch;
      `tools/verify_patches.sh` reports PARITY OK: 8 patches reproduce v1.6
      `ff61d7e216b4` (5348 source paths).
- [x] Runtime boot / menu smoke test in Azahar (2026-12-24):
      - boot/title at 60 fps; title -> main menu -> New Game -> name entry ->
        Player Select (Richter/Alucard/Maria) -> Alucard version panel ->
        starts `ST0` (`MODULE open=st0`) at 60 fps;
      - `sotn_str` compiler launcher restored for `sotn3ds-game`. The earlier
        Player Select panel regression (garbled `_S("...")` strings and ~10 fps)
        was the temporary debug build with the launcher disabled: without the
        launcher, raw ASCII has no `0xFF` terminator and the 8x8 renderer walks
        far past the string. With the launcher restored, the panel text is
        correct and the panel runs at 60 fps;
      - direct boot `boot.txt stage=0x41 player=0` loads NO3 and weapon
        `w0_043` (`MODULE open=no3`, `MODULE open=w0_043`);
      - v1.6 resident feature files are linked statically; `ModResHeader` is
        supplied by `port/3ds/source/mod_resident.c`; v1.6 DRA globals read by
        resident code are exported; PS1 SIO pad polling is bypassed on 3DS so
        PsyZ's 3DS pad value is used. `gen_saturn_music.py` emits its config
        table with external linkage so `xa_loop.c` can reference it;
      - temporary test-only injected input (`autopad`) and debug launcher toggle
        were removed from the tree; they are not part of the patch or port.
      - Full-screen PS1 patch tables, JP banner area table and DualShock rumble
        tables are currently compile-time stubs/empty for the 3DS build; these
        features still need proper 3DS handling or pipeline-generated tables.
      - Other PS1-overlay features temporarily guarded/disabled on 3DS: the JP
        area banner loader, subtitle scanning, added staff-roll overlay, the
        Bestiary row, and the JP retranslation text pack. Dub-row string
        updates now use writable native mirrors instead of writing .rodata.
        (The Bestiary and credits remain fallback/disabled until native loaders
        replace their PS1 demo-key-buffer use.)
- [x] Host-only clean-tree header generation: `tools/v16_3ds_headers.sh`
      regenerates the disc-derived v1.6 headers for the 3DS target from a
      freshly bootstrapped tree (retail US + Saturn + PSP disc trees present,
      mod `.venv`, Node, Go). It runs the host generators from
      `mods/sotn-ultimate/tools/build_disc.sh`, the mod-stage asset generators
      (GDN/PRS/RGDN/RPRS/SLB), the PSP Maria and Saturn Maria assets, and
      creates the 3DS stubs for the tables that need the PS1 MIPS build only
      when those are absent.
      Verified 2026-12-24 in an isolated fresh bootstrap:
      `tools/bootstrap.py --clean` -> v1.6 + split patch series -> headers ->
      CMake/devkitARM build -> boot smoke test (title/SEL, 60 fps); after the
      boss-registry fix the clean build's `.3dsx` was
      `67dc3647301337d50748ffb36f48bad5`, and after the hardware PS1-address
      fixes `82571c52bf08be549f42b0770d61a8bb`.
      (A host run that reuses an already-built `build/us` object tree needs
      `mipsel-linux-gnu-objdump` for `gen_prs_links.py`; a fresh clean tree has
      no objects there and does not need it.)
- [x] Hardware crash on the first v1.6 test build (`crash_dump_00000000.dmp`,
      2026-12-24) — data abort read at FAR `0x801E8000`, pc `0x11ABCC`
      (`ModPadRead`/`ModJpBanner`, `jp_banner_load.c:58`):
      `ModJpBanner` dereferenced the PS1 demo-key buffer (`MOD_JPB_HEAD`) on
      every frame. Azahar did not reproduce it (its address-space emulation
      tolerates this read); the dump identified the hardware fault. Fixed by
      returning early from `ModJpBanner` on SOTN3DS and auditing other PS1
      absolute accesses in resident/compiled v1.6 code:
      - `char_banks.h` (`MOD_STAGES_LBA` -> native `g_StagesLba`),
      - `options.h` (`MOD_PS1_WEAPONS`/stage music/OVL/GFX -> native
        `g_CastleFlags`/`g_StagesLba`),
      - `pl_setstep_mod_stairs.h` (`RIC_ENGINE_STEP` -> `g_GameEngineStep`),
      - `dub_text.c` JP text pack (`MOD_LANG_AREA`) skipped on 3DS and
        Dub-row destinations mirrored to writable native buffers,
      - `subtitles_scan.c` disabled (PS1 language area),
      - `credits.c` added-roll overlay returns 0 (PS1 demo-key buffer),
      - `exit.c` Bestiary hidden and Alucard sysopt address guarded; native
        `exit_ask` wired into the 3DS charmenu blob for the exit prompt,
      - `alucard_menu.h` info-bar string native on 3DS,
      - NO1 Ghost `GHOST_GFX_LOAD` -> native `g_GfxLoad`,
      - debug capture/PS1 framebuffer and SIM_1 raw PS1 buffer accesses guarded.
      Clean rebuild after these fixes: `.3dsx` md5
      `82571c52bf08be549f42b0770d61a8bb`; Azahar boot smoke test still reaches
      title/SEL and the new stage/boss module checks still load. Hardware
      retest pending.
- [x] Fixed `port/3ds/ric_maria/*.c` wrappers to include `../../../src/ric/...`
      (the bootstrapped upstream root) instead of `../../../build/upstream/...`
      which only worked when a convenience `build/upstream` symlink existed.
- [x] Registered the newly linked v1.6 boss overlays: BO3, BO5, MAR and RBO7
      were compiled by the 3DS target but dropped by `--gc-sections` because
      `3ds_module.c` had no registry entries for them. PsyZ patch
      `0025-v16-link-new-boss-overlays.patch` adds the weak declarations and
      `bo3`/`bo5`/`mar`/`rbo7` entries; the rebuilt ELF now exports all four
      `*_ModuleStart`/`*_ModuleStop` symbols. PsyZ series is now 23 patches,
      verified to apply cleanly in order to the v1.6 PsyZ pin
      `35c673ecf1c4ba799a812d701918c2c52935475b`. Azahar boot checks of the new
      stages/bosses (5 s each, no crash) loaded the expected modules:
      `rdai` (`stage=0x26`), `rlib` (`0x22`), `mar` (`0x17`), `bo3` (`0x1B`),
      `bo5` (`0x19`), `rbo7` (`0x37`), each followed by `w0_037`.
- [ ] Still to do: hardware runtime boot/tests, review stale 3DS feature
      patches (save/dialog/menu/font hooks not yet semantically retested), and
      verify v1.6 stages/bosses/saves/audio on hardware.

## Migration checklist

### 0. Keep v1.5 stable
- [ ] Keep `main` and tag `v0.0.1-beta` on the v1.5 pin until v1.6 is
      hardware-confirmed.
- [ ] Land only the safe builder v1.6-recognition change on `main` if desired.
- [ ] Keep all v1.6 work on a dedicated branch (`spike/v1.6` now; rename to
      `v1.6` when implementation starts).

### 1. Builder and disc layout
- [x] Builder marks v1.6 `installable=True`; CLI help/unsupported-disc
      message and `builder/README.md` now target v1.6;
      `tools/ultimate_pipeline.sh` `EXPECTED_MD5` was already v1.6.
- [x] v1.5 is recognised but rejected with a clear v1.6-LBA message; v1.4
      remains recognised/rejected; builder tests cover both.
- [ ] Obtain a v1.6 Track 1 `.bin` via the official v1.6 builder and verify
      MD5 `bb540de60ee3b245ae793847ffef39ab` / size 677,667,648.
- [ ] Regenerate `build/upstream/include/lba_us.h` from the v1.6 disc and check
      `tools/gen_lba_us.py` / `tools/sotn-assets/mods/lba.go` still match the
      v1.6 layout. Replace patch `0056` with the regenerated pin.
- [ ] Update builder tests for v1.5/v1.6 installability policy.

### 2. Bootstrap, pin, and PsyZ
- [x] Update `upstream.lock` `[sotn_ultimate]` commit/version to v1.6
      `ff61d7e...` and `[psyz]` to `35c673ec...` on the migration branch.
- [x] Fetch/checkout the v1.6 PsyZ submodule; forward-port the 3DS PsyZ backend
      first (`0001-3ds-platform`, logs, input, file, NJ/GPU, audio hooks).
- [x] Rebase the remaining PsyZ patches onto the new pin, checking upstream
      PsyZ changes for equivalent fixes before carrying each patch.
- [x] Re-apply `0022` (XA loop livelock) and `0023` (bundle folder/bin+cue)
      carefully; runtime re-test (RNO0↔RCEN and raw `game.bin` boot) is still
      pending the full game build/hardware pass.
- [ ] Re-verify `tools/verify_patches.sh` against the new pin (SOTN series still
      v1.5-targeted; full parity waits for the SOTN rebase).

### 3. SOTN patch series and upstream features
- [ ] Start from the 29 clean-applying patches; review each for semantic
      overlap, not just text apply.
- [ ] Regenerate stage/boss/module linking patches for the v1.6 tree:
      new modules include RDAI, RLIB, MAR, BO3, BO5, RBO7 and changed wrappers.
- [ ] Rebase conflicting gameplay/engine patches (native PC stubs, disk/LBA
      names, sound trace/dub state, relic table, menu strings, playable Maria,
      save layout/layer tables, charmenu blob, font, servant statics, ending/
      prologue hooks, weapon2, sim SFX priority).
- [ ] Triage patches made obsolete by v1.6 fixes (e.g. upstream v1.6 fixes
      Frozen Half freeze, Saturn Maria save hang, and several Maria/Richter
      bugs); drop duplicate hacks where upstream now owns the fix.
- [ ] Recheck our unique 3DS-only fixes: Holder direct calls (`0086`), spawn
      point fade flag (`0087`), Toadstool null guard (`0084`), weapon2/charmenu
      work, RNO0/RNO4 native room layers, ending/prologue hooks, frozen shade.
- [ ] Confirm `mods/sotn-ultimate` moved paths (`main_menu/`, `pause_menu/`,
      `characters/`, `hud/`, `screen/`, etc.) in every patch.

### 4. 3DS build, stage/boss linking, and assets
- [ ] Update `port/3ds/CMakeLists.txt` stage/boss/servant/weapon source lists
      and static module registries to v1.6's sources.
- [ ] Link newly available stages/bosses: RDAI, RLIB, MAR, BO3, BO5, RBO7;
      keep RNO4/remaining ASM bosses on the existing dummy/stub fallback until
      ported.
- [ ] Re-run asset generation for v1.6's new/changed disc files (new stages,
      redrawn Saturn areas, Skeleton Leader, Ghost Skull, bestiary/minimap/
      subtitle assets, new music/VAB/voice data). Rebuild generated `gen/`
      headers and generated sound/menu assets.
- [ ] Verify `game.cue`/raw `game.bin` path, save layout compatibility
      (`bu00`/`bu10`), and that v1.5 saves load in v1.6 on 3DS.

### 5. 3DS-specific feature work
- [x] **3DS settings tabs and display modes** (2026-12-26, hardware-
      confirmed): bottom-screen `Map | Settings` tabs, `4:3` / `No stretch`
      display modes, persistent `sotn3ds.cfg` settings, always-native 384-wide
      menus and Classic Screen + No-stretch alignment. Details in
      `docs/3DS_SETTINGS.md`.
- [x] **Native 400x240 wide view** (hardware-confirmed by the user; full
      wide polish branch merged into `develop`; optional follow-up backlog
      remains in `docs/3DS_WIDESCREEN_400.md`): gameplay-only
      wide canvas with `g_WideX=72`, renderer wide clip/mapping, widened camera,
      extra tilemap columns and entity spawn/cull ranges; HUD edge anchoring
      (patch `0027`). Wide polish patch `0028` adds full-screen fade/tile
      margin coverage, narrow-room side fill/edge ramp, DRE wall bounds,
      expanded hit/update/cull/entity/familiar/subweapon bounds, and wide
      background margins for sky land/bushes/clouds/gears/bricks/water/arches/
      stained glass; patch `0029` extends NO3 outdoor parallax, Long Library
      strips, NO1/RNO1 weather/rain/fog/mountains/clouds, Caverns NO4
      water/parallax effects, and Maria blueprints culling; patch `0030` +
      renderer draw-offset normalization fix pause/resume fade, teleport fade
      margins and the map double-buffer alternation; the SELECT map stays
      centered 256x240 over the darkened wide stage (sides dimmed like the
      map) during every opacity phase (`0x1D`/`0x3D` tpage), and 255px
      full-screen darkeners (Byakko) cover the right margin; patch `0031`
      widens Royal Chapel Winged Guard edge spawn offsets by `WIDE_X`;
      patch `0032` ports the PC outer-wall CD background-door wide fix;
      patch `0033` widens Stone Rose pre-init cull bounds by `WIDE_X`;
      hardware-confirmed by the user (map fade/darkening, Byakko, Winged
      Guard, Outer Wall CD transition, Stone Rose, FPS counter setting and
      overall wide view) and merged into `develop`. Optional follow-up
      backlog: shop UI, inverted Caverns (RNO4) full background effects,
      room stitch/fog, minor stage effects/audio pan/safe toggle, broader
      transition/performance validation. Feasibility triage (doable now vs
      reference-portable vs ASM/decomp-blocked) is documented in
      `docs/3DS_WIDESCREEN_400.md`.
- [x] **CIA packaging (current branch; hardware-confirmed 2026-12-26)**:
      makerom 0.19 / bannertool 1.2.3 build, New3DS 124MB/804MHz/L2/core2
      exheader, DSP/VRAM mappings, DirectSdmcWrite and `ptm:sysm`; harness
      boots in Azahar with zero unmapped accesses and the user confirmed the
      CIA works on New 3DS hardware. See `docs/CIA_PACKAGING.md`.
- [ ] **Full screen (240-line) mode**: verify C3D viewport/scissor, HUD/map/
      cutscene layout and 60 fps; v1.6 warns full-screen draws ~16% more per
      frame and can slow busy rooms. Check C3D performance and fallback policy.
- [ ] **Minimap / Bestiary / new menus**: adapt native 3DS menu/font/sprite
      bounds and charmenu hooks; verify button help/Circle/B/Start navigation
      and bottom-screen map coexistence.
- [ ] **Ultimate balance / levels / new moves**: likely mostly C logic; test
      Alucard, Richter, Saturn Maria, PSP Maria, save/load, New Game Select
      defaults, and level-up/stat persistence.
- [ ] **DualShock analog/rumble**: map 3DS Circle Pad appropriately to analog/
      D-pad expectations; decide behavior for rumble (3DS has no rumble motor)
      and ensure it does not break the existing PS1 pad input path.
- [ ] **Japanese dub / subtitles / missing lines**: ensure new string/font/
      audio paths work on 3DS SD; check PSP/Saturn Maria voice slots and sound
      priority with v1.6's new audio code.
- [ ] **Seamless Saturn music loops**: verify against the XA/CD loop fixes and
      XA loop livelock patch.

### 6. Validation and hardware gates
- [ ] Builder unit tests + `tools/verify_patches.sh` parity against v1.6 pin.
- [ ] PC/upstream baseline smoke test if available (no game data committed).
- [ ] 3DS debug build: boot title, new game each character, save/load, pause/
      options, minimap/Bestiary, full-screen on/off, stage transitions.
- [ ] Azahar functional pass (close Azahar and restore emulated SD afterwards).
- [ ] New 3DS hardware pass: 60 fps/performance (busy rooms + full screen),
      audio/music transitions, RNO0→RCEN, RDAI/RLIB/MAR/BO3/BO5/RBO7 access,
      identities/endings, PSP↔Saturn Maria switches, sleep/home close.
- [ ] Update docs, release notes, checksums, and `tools/release.py` flow for
      the next release; keep 0.0.1-beta assets untouched.

## Hardware validation fixes (2026-12-24)

First v1.6 hardware run (`dist/v16-test/SOTN3DS.3dsx` from commit `38280e0`,
md5 `82571c52bf08be549f42b0770d61a8bb`) booted and played SFX, but exposed two
regressions on a real New 3DS:

- **Saved-games list freeze.** Opening the file list with existing
  `bu00`/`bu10` saves stopped at `MemcardReadFile`/`MemcardClose` forever.
  The 3DS file backend lacked the memory-card async hooks (`open_card_fd`,
  `close_card_fd`, `raise_card_io_end`) that the Unix/PSP backends call around
  `open`/`read`/`write`/`close`; with no `SwCARD` completion event,
  `_peek_event()` never returned and `func_801B3164` never advanced past the
  save read. Added `patches/psyz/0026-3ds-card-async-events.patch`.
- **Silent CD/XA music.** The emulated SD and hardware setup had a `game.cue`
  that still named the original `.bin` next to `game.bin`. `game_main.c` tried
  the cue first, and `Psyz_CdSetDiskPath` accepted it even though its referenced
  file did not exist, so CD setup succeeded but every XA file open failed
  (SFX still played). `game_main.c` now uses the already-mounted single-track
  `game.bin` first and keeps `game.cue` only as a fallback. Also fixed the
  v1.6 mod-track range check on 3DS: `ExecSoundCommands` took the
  `PLATFORM_PSYZ` retail limit (`< 0x535`) before the `MOD_ULTIMATE` table, so
  new Saturn/mod tracks past the retail table were ignored
  (`patches/sotn-ultimate/0009-v16-3ds-mod-xa-music-ids.patch`).
- Removed the temporary `SoundInit` printf traces that had been left in
  `0003-v16-dra-gameplay-hooks.patch`.

- **Blank/white maps.** All three map views (in-game map, Ultimate minimap,
  bottom-screen map) read `g_BmpCastleMap`, which was never filled because the
  old v1.5 `F_MAP.BIN` loader patch was lost in the v1.6 split. `InitGame` now
  reads `disks/us/F_MAP.BIN` (0x8000 bytes) into `g_BmpCastleMap`
  (`patches/sotn-ultimate/0010-v16-load-castle-map-blueprint.patch`).
- **Inverted castle music (not a port bug).** SOTN Ultimate v1.6's **Reverse
  OST** option defaults to **Reordered**: the seven inverted areas (RNO0,
  RNO1, RLIB, RNO2, RNO4, RNZ0, RNZ1) play their normal-castle counterparts.
  Switch pause menu → System → Music → **Reverse OST** to **Original** to use
  the retail inverted tracks.

- **Static weapon overlays missing in the clean build.** v1.6 moved the
  weapon `Weapon` table / `Psyz_ModuleStart` into `src/weapon/w_init.c` and
  `g_HandId` into `src/weapon/hand.h`, while the per-hand wrappers still only
  included `w_XXX.c`. Every `W0_*/W1_*_Psyz_ModuleStart` was therefore an
  undefined weak symbol, so a fresh build could not load any weapon overlay
  (and direct stage boots looped at `Play_Unk11`). The wrappers now include a
  small `weapon_module_start.h` table, define `g_HandId` per hand (renamed in
  `CMakeLists.txt`), and point at the upstream tree instead of a
  `build/upstream/` convenience link. All 126 hand wrappers now link.

- **PSP Maria save-load crash (`crash_dump_00000001.dmp`).** `AnimateNowLoading`
  faulted writing to `g_PrimBuf[huge]`; the cause was the 110000-byte
  `D_80280000` sim buffer overflowing into BSS. v1.6 stage VAB bodies grew
  past it (NO3/NP3/CEN VB is 0x1F5B0, six stages > 110000), so loading a save
  copied the stage VB past the buffer and overwrote `D_801374...`,
  `g_NowLoadingModel`, etc. Enlarged `D_80280000` to 0x40000
  (`patches/sotn-ultimate/0011-v16-enlarge-sim-audio-buffer.patch`).
- **NO3/RNO3 stage-load crash (dumps `crash_dump_00000002.dmp`).** Loading a
  save in NO3 (or RNO3) after exiting Saturn Maria crashed at
  `LoadGfxAsync(ANIMSET_OVL(0))` (`src/dra/4AEA4.c:77`) dereferencing a NULL
  `g_api.o.gfxBanks[0]`. v1.6 renamed the castle mod macro from
  `MOD_SATURN_CASTLE` to `MOD_ULTIMATE_CASTLE`; the 3DS guard in
  `src/st/no3/header.c`, `src/st/rno3/header.c`, and
  `src/pc/stages/stage_no3.c` was left on the old name, so
  `ModGfxBanksNativeInit()` was never compiled/called and the native
  `g_ModGfxBanksNative[]` stayed BSS-zero. Updated the guards and added the
  missing init call to `stage_rno3.c`
  (`patches/sotn-ultimate/0015-v16-fix-3ds-castle-native-gfx-init.patch`).
  Verified in Azahar: direct boot `stage=0x41` (NO3) and `stage=0x27` (RNO3)
  load their modules and weapon overlays without crashing.
- **Skeleton Leader boss crash (Underground Garden room 2).** The Saturn
  port's Skeleton Leader stage lives in the TE5 slot (`STAGE_TE5`, overlay
  name `TE5`), but `SLB` was not in `SOTN3DS_LINKED_STAGES` or the PsyZ
  module registry. Entering the boss stage requested `te5`, `Psyz_ModuleOpen`
  returned 0, and `Play_LoadStagePrg` retried forever. Added a
  `src/pc/stages/stage_slb.c` wrapper and its source list
  (`0014-v16-stage-slb-wrapper.patch`, `tools/gen_3ds_sources.py`,
  `game_sources.cmake`, `CMakeLists.txt`), and registered `mods/sotn-ultimate/
  src/garden/slb` as `SLB`/`slb`/`te5` in PsyZ
  (`patches/psyz/0027-v16-register-slb-overlay.patch`). Verified in Azahar:
  direct boot `stage=0x4A` loads `MODULE open=te5` and weapons.
- **Performance regression (fixed, hardware-confirmed 2026-12-25).** A first pass tested restoring the
  v1.5 `MAX_POLY_GT4_COUNT=0x300` cap and de-duplicating `ModPadRead2` per
  frame, but the user still reported lag on hardware; those two changes were
  reverted so the baseline stays close to upstream. Deep audit found the
  clearest v1.5→v1.6 regression: `0016-draw-push-perf-timing.patch` was
  inert in v1.5 (the PsyZ target did not define `SOTN3DS`), but v1.6 defines
  it, so every `Draw_PushPrim` (~430/frame) called `osGetTime()` twice
  (seqlock + CP15 cache maintenance + 64-bit divide). Removed that patch and
  added `0028-v16-3ds-gate-present-timing.patch` to skip the unused
  `osGetTime()` on the GPU present path. Also gated `c3d_rasterizer.c`'s
  always-on per-push/per-LoadImage/per-present timing and once-per-second
  calibration loop behind `perf.txt` (`g_perf_trace`); `perf.txt` still
  enables the full PERF trace as before.
  Hardware test of that build: smoother, and with
  `sdmc:/3ds/SOTN3DS/noaudio` it was **super smooth** — the remaining lag is
  in the audio thread/SPU path. Added
  `0029-v16-3ds-spu-audio-perf.patch`: skip the entire v1.6 44.1 kHz reverb
  network when the SPU reverb master is disabled (Ultimate's `ModXaReverb`
  turns it off in cached stages, but v1.6 still ran the full FIR/reverb math);
  batch the per-sample SPU LightLock into 16-frame chunks; avoid rewriting
  inactive voices' `volumex`/`_spu_keystat` every sample; and stop holding the
  audio/card recursive lock while the mixer pulls 1024 frames (CD I/O still
  takes it internally, NDSP calls stay under it). Hardware test: no
  improvement, but lag was consistently tied to SFX playback. Root cause of
  that pattern: SOTN polls `SpuGetAllKeysStatus()` (24 voice registers) every
  frame via `func_80136010()`, and an SFX trigger writes ~16 voice attribute
  registers via `_SpuRSetVoiceAttr`; every one of those `Psyz_SpuRead/Write`
  calls took `spu_lock`, so each SFX made the main thread wait behind the
  audio thread's mix chunks (v1.6's heavier per-tick work amplifies it).
  Added `0030-v16-3ds-spu-lockless-regs.patch`: single aligned 16-bit SPU
  register reads/writes are now lock-free (atomic on 3DS); only operations
  touching mixer-owned `VoiceState`/RAM (`key_on`/`key_off` with non-zero
  bits, `rev_work_addr`, `trans_fifo`, MemRead/Write, Reset) take `spu_lock`.
  Chunk size reduced to 8 frames (~0.18 ms) for rare key-on/key-off waits.
  Hardware-confirmed after 0030: gameplay with audio/SFX is smooth again,
  comparable to the v1.5 release. No further performance work needed for
  this regression; the earlier suspects (enabled-reverb cost, IRQ thread,
  minimap, `MAX_POLY_GT4_COUNT`) were not the cause of the user-visible lag.

Clean-tree test build: `dist/v16-test/SOTN3DS.3dsx` (md5
`dbe0d54b0ba97c331da52c3d951f674d`, 14,719,028 bytes).

**Open issue — boss-room freeze:** v1.6's `LoadStagePrg` returns false and
`Play_LoadStagePrg` retries forever when a requested overlay is not statically
linked; v1.5 ignored the failure (warping into a wrong room). Most boss
overlays are still unlinked (BO6, RBO1/RBO2/RBO5/RBO8; linked:
BO0/BO1/BO2/BO3/BO4/BO5/BO7/MAR/RBO0/RBO3/RBO4/RBO6/RBO7). Waiting for the specific room to
decide between linking more bosses and a graceful non-freeze fallback. Azahar checks confirmed music
plays at the main menu, existing-save file loading advances through all cards
and slots, and the patch series still applies cleanly to pristine v1.6.

## Explicit non-goals for the first v1.6 migration
- Do not port RNO4's remaining 4 ASM files or remaining ASM bosses in the same
  pass; get v1.6 booting and the newly decompiled stages/bosses linked first.
- Do not revive `.cia` or retail US support during this migration unless they
  block v1.6 testing.
- Do not chase Cthulhu ~55 fps or the PSP↔Saturn Maria voice carryover until
  the v1.6 baseline is hardware-stable (v1.6 changes character/audio code).

## Reproduce the audit

```sh
ROOT=/home/luis/Workspace/3ds/sotn_3ds
git -C "$ROOT/build/upstream" fetch origin tag v1.6
rm -rf /tmp/sotn3ds-v16-audit && mkdir -p /tmp/sotn3ds-v16-audit/tree
git -C "$ROOT/build/upstream" archive v1.6 | tar -x -C /tmp/sotn3ds-v16-audit/tree
git -C /tmp/sotn3ds-v16-audit/tree init -q
git -C /tmp/sotn3ds-v16-audit/tree add -A
git -C /tmp/sotn3ds-v16-audit/tree -c user.name=audit -c user.email=audit@local \
    commit -q -m 'v1.6 pristine'
for p in "$ROOT"/patches/sotn-ultimate/*.patch; do
    printf '%s: ' "$(basename "$p")"
    git -C /tmp/sotn3ds-v16-audit/tree apply --check --whitespace=nowarn "$p" \
        && echo OK || echo FAIL
done
```


## 2026-12-25 hardware findings and fixes (v1.6 branch)

**Fixed / hardware-verified**
- **Dub mirror copy UB (`ebcf8a9`)** — `ModDubTextCopy`'s `dst[k] =
  orig[k++]` was undefined behavior; under LTO it shifted strings and could
  corrupt the mirror. The log showed `N Demon Card`, `N Demon` and the
  relic descriptions starting with a NUL. Replaced with a defined copy loop
  and skip recopying once the slot already points at its mirror. Hardware:
  Alucard `Unarmed`, `Faerie`/`Fairy`, `N Demon Card`, `N Demon`, relic
  descriptions and the Relics menu all work.
- **Alucard System menu options (`4c19734`)** — the 3DS build was still using
  the `src/pc/stubs.c` placeholders for `ModSysOptBox/Input/Sound`, so the
  cursor used `y=46` instead of `MOD_SYS_Y-2=30` (one row low) and the
  Extra settings / Voices / Minimap / Music rows were never drawn. Linked
  the real `mods/sotn-ultimate/src/pause_menu/sysopt.c` natively, gave the
  info bar a writable raw-ASCII buffer (`g_Sotn3dsSysOptBar`), exposed
  `D_801375C8`, and skipped the PS1-only CD bank-reload chain in `sysopt.c`.
  Hardware: Alucard's options now show and align correctly.
- **Richter / Maria settings popups (`15d57a9`)** — after the native sysopt
  link, `ModSysOptSound` could intercept their wider Minimap/Music popups
  and draw Alucard's row state; guarded it to `MenuSoundConfigDraw` when
  `MOD_IN_CHAR_MENU()`. Their `CharBanks()` CD descriptor reload is also
  skipped on 3DS (there is no `UpdateCd` driver there), so changing Dub
  cannot leave `g_CdStep` set while leaving the popup.
- **RCEN cutscene flag write (`15d57a9`)** — `cutscene_script[-4]` wrote
  one byte before the array, which on 3DS hit `RCEN_g_EInitInteractable`'s
  enemy-id field (changed interactables from `ENEMY_INTERACTABLE` to
  `ENEMY_BREAKABLE`/`ENEMY_OBTAINABLE`). `stage_rcen.c` now exposes
  `D_us_801817A8` and `cutscene.c` writes that directly on native targets.
  Hardware: the Shaft fight now starts and can be completed.
- **3DS credits `?` glyphs (`0019`)** — v1.6 moved credits into
  `src/st/sel/credits.c`, where `func_801B78BC()` reverted to
  `jCh = 'A'` under `PLATFORM_PSYZ`; `text12` then rendered every glyph as
  `?`. Patch `0019-v16-fix-3ds-credits-glyphs.patch` restores the old
  private-ASCII mapping (`0x8700 | ch`, space returns NULL). Hardware test
  pending.
- **RBO6 / Dracula linked (`0020`, psyz `0031`)** — the Ultimate-balance
  Shaft path auto-warps into the unlinked RBO6 final boss, causing the
  `Play_LoadStagePrg` retry freeze (black screen). RBO6 C sources, wrapper,
  rooms/cutscene script extraction and module registration are now linked.
  The two remaining GTE background routines (`EntityBackgroundVortex`,
  `func_us_801B1738`) are stubbed on 3DS, so the fight is reachable but the
  3D chamber background is currently black. Azahar direct boot confirms
  `MODULE open=rbo6` and Dracula/Maria rendered; the Shaft → Dracula →
  ending hardware path is still pending (would take hours of gameplay).
- **BO7 / Cerberus linked (`0035`, psyz `0032`)** — the normal-castle
  Abandoned Mine boss overlay. Ported the reference `VERSION_PC` native C
  implementations into the v1.6 tree under `SOTN3DS`: `unk_14CE0.c`
  (`func_us_80194338_from_rbo0`, Cerberus manager/heads/fire attacks),
  `e_breakable_wall.c`, `e_demon_switch_wall.c`,
  `e_debug_cerberus_gate.c`, `unk_13258.c` (braziers via
  `e_breakable_with_lighting.h`) and `e_misc.c` (shared `e_misc.h`; the
  PC-only stereo-pan include is skipped). Added the tracked data/wrapper
  files (`background_block_init.c`, `graphics_banks.c`, `layers.c`,
  `palette_def.c`, `sprite_banks.c`, `stage_data.c`,
  `src/pc/bosses/boss_bo7.c`), BO7 asset segments in
  `config/assets.us.yaml` (local `src/boss/bo7/gen/*` are disc-derived and
  stay untracked), `SOURCE_FILES_BOSS_BO7`/`add_overlay(bo7)` in
  `CMakeLists.txt`, `BO7` in `SOTN3DS_LINKED_BOSSES`, regenerated
  `port/3ds/game_sources.cmake`, `EntityCerberusGateDebug` in
  `STAGE_DUP_SYMS`, and `{"bo7", ...}` in psyz's static module registry
  (`patches/psyz/0032`). No ASM stubs: all BO7 functions are native C on
  3DS. Hardware-confirmed by the user (gates, boss music, heads, fire
  attacks, death/reward all working).
- **BO4 / Doppelganger linked (`0036`, psyz `0033`)** — the normal-castle
  Doppelganger boss overlay. Its `INCLUDE_ASM` lines are PSP-only, so the
  non-PSP branch is already native C. Added the reference `pcdata`
  generator (`tools/pcdata/pcdata.py`) and BO4 template
  (`tools/pcdata/src/boss/bo4/d_pc_sprites.c.in`, AGPL, from sotn-vita via
  the rashevskyv/sotn-native reference); `tools/v16_3ds_headers.sh` now
  expands it from the user's `BO4.BIN` into untracked
  `src/boss/bo4/d_pc_sprites.c` (sprite frame tables and unarmed attack
  animations, replacing the six placeholder stubs in the v1.6 wrapper).
  Patch `0036` adds `SOURCE_FILES_BOSS_BO4`/`add_overlay(bo4)` in
  `CMakeLists.txt`, drops the wrapper stubs, adds the `PLATFORM_PSYZ`
  primIndex guards in `dop_anim.c`/`doppleganger.c`, and fixes the GCC
  `UNUSED` placement in `dop_anim.c`. `port/3ds` adds `BO4` to
  `SOTN3DS_LINKED_BOSSES`, regenerates `game_sources.cmake`, and dedupes 32
  shared Alucard/DRA symbols in `STAGE_DUP_SYMS`; psyz `0033` registers the
  static `bo4` module. RBO5 (inverted Doppelganger) is intentionally left
  unlinked for now because the reverse Caverns path is not linked. Hardware
  test by the user: fight works (doors, forms/attacks, death/reward) and
  normal Alucard afterimages are unaffected; **known cosmetic issue:** a
  black vertical pixel line appears next to the Doppelganger sprite (not
  present on normal Alucard; transformations were not yet tested) — deferred
  for later investigation.
- **BO2 / Minotaur & Werewolf linked (`0037`, psyz `0034`)** — the
  normal-castle Colosseum boss overlay. Ported the reference native
  implementations for the 7 unmatched functions (`unk_26EF8.c` intro
  cutscene controller, `unk_224DC.c` fight controller keeping the Ultimate
  non-Alucard dialogue-skip block, `unk_337D0.c` energy wave/fire pillars/
  `EntityWerewolfDeathFlames` with the `gte_stszotz(&otz)` crash fix, and
  native `EntityCutsceneDialogue` adapted to v1.6's cutscene helpers)
  plus the tracked data/wrapper files (`background_block_init.c`,
  `graphics_banks.c`, `layers.c`, `palette_def.c`, `sprite_banks.c`,
  `stage_data.c`, `src/pc/bosses/boss_bo2.c` with cutscene symbol ranges).
  Added the BO2 `pcdata` template
  (`tools/pcdata/src/boss/bo2/d_pc_data.c.in`), expanded by
  `tools/v16_3ds_headers.sh` from the user's `BO2.BIN` into untracked
  `src/boss/bo2/d_pc_data.c` (animations, hitboxes, cutscene script,
  dialogue strings, `actor_names`); BO2 asset segments in
  `config/assets.us.yaml` and generated `src/boss/bo2/gen/*`;
  `SOURCE_FILES_BOSS_BO2`/`add_overlay(bo2)` in `CMakeLists.txt`; `BO2` in
  `SOTN3DS_LINKED_BOSSES`; regenerated `game_sources.cmake`; 19 shared
  Minotaur/Werewolf symbols in `STAGE_DUP_SYMS`; psyz `0034` registers the
  static `bo2` module. Hardware test: fight works with **Maria** (doors,
  attacks, death/reward). **Pending test:** Alucard intro/outro cutscene
  path (user has not reached the Colosseum with Alucard yet). Observation:
  the boss-spawn flames appear anchored to the screen while moving; the
  spawn-flame entity/draw-env code is unchanged stock v1.6 code, so this
  is believed stock behavior — left as-is.
- **BO0 / Olrox linked (`0038`, psyz `0035`)** — the normal-castle Olrox
  boss overlay. Ported the reference native `e_true_form.c` implementation
  for all 36 `INCLUDE_ASM` functions (normal/true form, head/tail/hands,
  lasers, fireballs, etc.), added the tracked `bss.c` and
  `src/pc/bosses/boss_bo0.c` wrapper, named the `ET_OlroxLaser`
  `unkA8`/`unkAC` fields in `include/entity.h`, and ported the
  `e_normal_form.c` signed-literal and `e_olrox_drool.c` `UNUSED` placement
  fixes. No `pcdata` needed (BO0 assets/gen were already configured).
  Added `SOURCE_FILES_BOSS_BO0`/`add_overlay(bo0)` in `CMakeLists.txt`,
  `BO0` in `SOTN3DS_LINKED_BOSSES`, regenerated `game_sources.cmake`, 12
  shared Olrox/marionette symbols in `STAGE_DUP_SYMS`, and psyz `0035`
  registering the static `bo0` module. Hardware-confirmed by the user: the
  full fight works start to finish; small issues are to be reported later.
- **Hardware save disappearance (unreproduced)** — after the first boot of
  `dd764b3272cb49f2979f8012d18ed860`, `bu00/` and `bu10/` appeared empty.
  No save/card/file-backend code differs from the previous build; Azahar
  boot with dummy files preserves them, and the user's follow-up test with
  a fresh save persisted across boot. Treated as SD/transfer corruption, not
  a code regression. Temporary diagnostic trace builds belong in `dist/diag/`
  and are removed after use (the old `v16-savetrace` artifact was removed in the
  dist cleanup).

- **Non-Alucard pause-menu portrait corruption (`0023`)** — on 3DS the
  native Richter/Maria charmenu is never reloaded, so its static `g_PorUp`
  stayed set after `ModPortraitVram()` restored stage texture rows over the
  portrait VRAM area when the menu closed; the next pause open skipped
  `PorUpload()` and drew stage graphics as the portrait. `ModCharMenuInit()`
  now calls `CmPortraitReset()` under `SOTN3DS`, re-uploading the portrait on
  every menu open (also fixes returning to the title / changing characters).
  Hardware-confirmed on Richter, Saturn Maria and PSP Maria: portrait
  re-uploads cleanly on repeated opens.
- **Werewolf death flames crash (`0022`, crash_dump_00000004)** — killing
  Werewolves in RARE (Inverted Colosseum) spawned `EntityWerewolfDeathFlames`,
  whose `gte_stszotz(otz)` under `VERSION == VER_US` passed the `long` value
  instead of `&otz`; PsyZ inlined `Psyz_GteStszotz` and wrote to address 0
  (data abort, FAR 0). Fixed to `gte_stszotz(&otz)` on all targets.
  Hardware test pending.
- **v1.5 fixes lost in the v1.6 merge (`0021`)** — audited with
  `tools/audit_v15_patches.py` (searches v1.5 patch added lines in the v1.6
  tree/patches/port). Restored the crash guards that had been left on the
  v1.5 branch: `0072` LIB Lesser Demon projectile and `0073` RNZ0 Lesser Demon
  fireball (`uninitializedPrim` -> `prim->x0`), `0084` Toadstool NULL attacker
  guard, `0060` RNZ1 thrown-bomb NULL `other` write, `0023` missing-weapon
  fallback instead of `abort()`, and `0009` `fclose(f->file)`. The audit also
  confirmed the other old fixes are present (e.g. `0047`/`0048`/`0049`/
  `0057`/`0064`/`0071`/`0075`/`0085`/`0086`/`0087`/`0088`) or obsolete
  upstream/rewritten (`0010`/`0021`/`0052` diagnostics, `0032` replaced by the
  native dub-text mirror, `0045`/`0059` upstream fixes).

- **Broken secret-floor return transitions (`0024`)** — the PS1 keeps the
  stage overlay's tile layers in mutable RAM, so a broken floor/ceiling stays
  open across room loads. The 3DS port was copying the room layer into one RAM
  buffer on every room load (`Sotn3dsFgWritable`), losing all tile edits; when
  returning from the room below a broken floor (Underground Caverns/Frozen
  Shade, Alchemy Lab), the load-time collision/transition checks saw the floor
  solid again before the secret-flag entity restored it, pushed the player down
  and bounced them back to the lower room. Replaced the single-buffer copy
  with a stage-scoped cache of mutable layer copies, cleared by
  `Sotn3dsFgReset()` in `Engine_Init` (`0024`). Azahar trace confirmed the hole
  is open in `pre-init` and the player stays in the upper room with upward
  motion. **Promoted 2026-12-26:** Alchemy Lab confirmed on hardware; the
  Underground Caverns/Frozen Shade path is assumed working from the Azahar
  validation per user direction.

**Hardware-confirmed working**
- Broken secret-floor return transitions (`0024`): Alchemy Lab hardware-
  confirmed; Underground Caverns/Frozen Shade assumed working from Azahar
  validation per user direction (2026-12-26).
- v1.5 saves load correctly for all tested characters.
- New v1.6 areas/bosses reachable/tested: Scylla (BO3), Hippogryph (BO5),
  Cerberus (BO7, hardware-confirmed), Doppelganger (BO4, hardware-confirmed;
  known cosmetic pixel-line glitch), Minotaur & Werewolf (BO2, hardware-
  confirmed with Maria; Alucard cutscene path pending), Olrox (BO0, hardware-
  confirmed full fight; small issues to be reported later), Anti-Chapel/Medusa
  (RDAI/BO3 path) and Forbidden Library (RLIB).
- On-screen minimap works; Music/Minimap options worked (Maria).
- HOME close and sleep/resume audio work.
- Prologue works; stereoscopic 3D works; no new crash dumps after the
  earlier ones.
- No new crash dumps in this test cycle.

**Still open / known limitations on the v1.6 branch**
- **Voice dub selection on 3DS (old limitation)**: the Dub option changes
  `MOD_STATUS_FLAGS` (menu text, cutscene scripts, subtitles), but the 3DS
  `sim_pc.c` VAB loader still loads the retail PS1 voice banks
  (`VAB/SD_ALK`, `VAB/SD_RIH`, etc.); the PS1 CD-chain reloads
  (`SysOptBanks` / `CharBanks`) are skipped on 3DS. Result: voice audio
  remains English PS1 regardless of the Dub setting. Needs native sim VAB
  selection/reload for Alucard/Richter and their stage banks.
- **RBO6 / Dracula visual gap**: combat/cutscene/ending C logic is native,
  but the two handwritten GTE background routines are stubbed, so the 3D
  chamber background is missing (black) until ported/decompiled.
  Hardware Shaft → RBO6 → ending path needs a long-play test; Classic
  ending path already verified in Azahar.
- **PSP Maria <-> Saturn Maria voice/SFX carryover** remains open.
- **Unlinked decompilation gaps**: RNO4 (4 ASM files / 22 unmatched
  functions) and boss overlays BO6, RBO1/RBO2/RBO5/RBO8.
  BO6/RBO6 affect the Castle Keep/Reverse Keep boss/final paths; RBO6 is
  now linked with visual stubs, BO7 (Cerberus) is linked natively (`0035`),
  BO4 (Doppelganger) is linked natively (`0036`, with generated BO4
  `pcdata` sprite tables), BO2 (Minotaur & Werewolf) is linked natively
  (`0037`, with generated BO2 `pcdata` tables), and BO0 (Olrox) is linked
  natively (`0038`); RBO5 remains unlinked with the reverse Caverns path,
  and BO6 (Richter) remains unlinked. Unlike RBO6 (only 2 visual ASM
  functions), the other bosses still have gameplay ASM (e.g. BO6 73,
  RBO1 19, RBO2 25, RBO5 12, RBO8 9 `INCLUDE_ASM` functions in v1.6; BO4's
  8 are PSP-only branches).
  Known cosmetic follow-up on BO4: black vertical pixel line beside the
  Doppelganger sprite (fight otherwise functional).
  Pending hardware test: BO2/Colosseum intro and outro cutscenes with
  Alucard (Maria tested); the boss-spawn flames appearing screen-anchored
  are believed stock behavior (unchanged v1.6 entity/draw-env code).
  Olrox (BO0) full fight hardware-confirmed; small issues to be reported
  later.
  (`t`/`r` paths may hit the existing missing-overlay retry freeze.)
- `.cia`: 0.0.1 beta remains 3DSX-only; the current branch has a working,
  hardware-confirmed CIA packaging path (New3DS 124MB/804MHz exheader,
  DSP/VRAM mappings, DirectSdmcWrite, `ptm:sysm`); see
  `docs/CIA_PACKAGING.md`. Retail US Track 1 not installable; Old 3DS
  unsupported.
- Cthulhu death residual ~55 fps, rare XA micro-stutters, Frozen Shade ice
  slightly light and Hell Garden parallax quirks remain accepted/known.

Latest develop build: `dist/SOTN3DS.3dsx` (md5
`c2916e6d82102a861358c954cfebb14a`, 16,071,616 bytes) with matching
`dist/SOTN3DS.elf`; `dist/SOTN3DS.cia` md5
`180b581c9c50f1aa4b49553e668f817a` (9,592,256 bytes, version 0.0.2). It
includes the linked BO7/Cerberus (`0035`), BO4/Doppelganger (`0036`, known
cosmetic pixel-line issue), BO2/Minotaur & Werewolf (`0037`, Alucard
cutscene test pending) and BO0/Olrox (`0038`, small issues to be reported
later) overlays, the wide-view work and movement-edge refinement
(`0026`..`0034`), the confessional-room SEQ crash guard (`0039`), the
native confessional bells chime player (`0040`, hardware-confirmed) and the
XA voice-dialogue teardown fix (`0041`, hardware-confirmed), native
RBO6 Dracula with visual stubs, and the renderer/gameplay/credits/save
fixes listed above.
`dist/sd/3ds/SOTN3DS/` holds the SD staging copy;
`dist/archive/SOTN3DS-v0.0.1-beta.zip` preserves the v1.5 release.
Suggestion: keep `main` as the stable v1.5/0.0.1 release line; merge to
`main`/tag `0.0.2-beta` only after the remaining hardware checks.
