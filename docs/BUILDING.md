# Building

There are two audiences: **players** who only need to stage an SD card
(official SOTN Ultimate HTML builder for the v1.5 disc, then the optional
Python staging helper), and **developers** who build the application. Neither
path ever uploads or distributes game data.

## A. Player: stage an SD card from your own disc

> The application binary (`SOTN3DS.3dsx`) is produced by the developer build
> below. For the 0.0.1 beta, `.cia` is deferred.

First generate your own SOTN Ultimate v1.5 Track 1 `.bin` with the official
**SOTN Ultimate v1.5** browser builder:

<https://github.com/renanbianchi/sotn-ultimate/releases/download/v1.5/builder.html>

Use the **v1.5** link specifically: v1.6 has been released upstream, but this
port targets the v1.5 disc/LBA layout and does not support v1.6 yet.

Requirements: Python 3.11+, that Ultimate v1.5 Track 1 `.bin`, a mounted SD
card. `builder/sotn3ds_builder` is an optional staging/validation helper; it
does not compile `SOTN3DS.3dsx` (use `./build_3ds.sh` below) and is separate
from the official HTML builder.

```sh
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.5.bin" \
    --sd /media/$USER/3DS
```

The builder:

1. checks the file size and computes its MD5,
2. matches it against `upstream.lock` / `builder/sotn3ds_builder/known.py`
   (v1.5 is the layout this port targets; a v1.4 image is recognised by hash
   but rejected because v1.5 code reads its LBAs wrongly. Retail US is
   recognised but not yet installable),
3. creates `/3ds/SOTN3DS/`, copies the `.bin` as `game.bin`, writes optional
   `game.cue` and `sotn3ds.cfg`, preserving `bu00/`/`bu10/` saves,
4. copies `dist/SOTN3DS.3dsx` (and `.smdh` if present) into `/3ds/SOTN3DS/`,
5. prints how to launch `SOTN3DS.3dsx` from the Homebrew Launcher.

**The `.bin` is the only game-data copy.** The runtime reads ISO9660 files and
CD/XA/FMV sectors from it; `disks/us` is no longer used. If you have an old
`disks/us` tree on the card, delete it to reclaim ~586 MB.

Useful flags:

```sh
python -m builder.sotn3ds_builder --bin game.bin --out ./sd-staging   # no SD, just stage
python -m builder.sotn3ds_builder --bin game.bin --verify            # hash only
python -m builder.sotn3ds_builder --bin game.bin --sd /media/SD --no-copy-bin
python -m builder.sotn3ds_builder --bin game.bin --sd /media/SD --extract  # developer tree
python -m builder.sotn3ds_builder --bin game.bin --sd /media/SD --dry-run
```

`--extract` writes a `disks/us` tree for debugging/overlay inspection; the
current runtime ignores it. The `.bin` is **copied**, not moved or modified.

## B. Developer: PC PsyZ baseline

This is the correctness baseline. If a bug reproduces on the PC PsyZ build, it
is not a 3DS backend bug.

### Requirements

- Linux, WSL or macOS recommended (Windows is possible but slower to set up).
- A C/C++ toolchain, CMake ≥ 3.21, Ninja.
- **Rust/cargo** (for `tools/sotn_str`).
- **Go** (for `sotn-disk` and `sotn-assets`).
- **Python 3.11+** with `venv` (the Ultimate generators use it).
- **Node 22+** (the Ultimate builder's TypeScript generators use it).
- Git.

PsyZ bundles SDL3, so no system SDL3 package is required for the PC target.
An external `7z` is optional; `tools/extract_disc.py` is dependency-free.

### 1. Recreate the pinned tree

```sh
python tools/bootstrap.py
# -> build/upstream (ignored by git)
```

The script fetches `renanbianchi/sotn-ultimate` at the pinned commit, checks out
the pinned PsyZ submodule, applies `patches/sotn-ultimate/*.patch` and
`patches/psyz/*.patch`, then copies `port/` and `builder/` into the tree.

### 1b. Verify the patch series

The patch series is the source of truth for the mod-tree changes, so it must
reproduce `build/upstream` byte for byte. After editing the tree or a patch:

```sh
tools/verify_patches.sh
# PARITY OK: 82 SOTN / 22 psyz patches reproduce .../build/upstream from v1.5, 5c5173b03005 (4813 source paths)
```

The reference is the commit pinned in `upstream.lock`, not a tag hardcoded in
the script: it exports that commit into a scratch directory, applies the series
in numeric order with `git apply` (the sorted order `tools/bootstrap.py` uses;
no fuzz, no 3-way, so a stale or malformed patch fails), copies `port/` and
`builder/` the way `tools/bootstrap.py` does, and compares every source path of
the tree. Build outputs, `disks/`, `assets/`, generated `gen/` headers and the
submodules are not compared (`tools/psyz` has its own patch set). If
`build/upstream` is not checked out at the pin, it stops instead of comparing:
re-run `python tools/bootstrap.py --clean` and re-freeze the series after a pin
bump. `PIN_REF=<ref>` overrides the export for an ad-hoc comparison.

The series was frozen against the v1.4 tree in one pass: edits that had never
been captured got `0045`-`0052` (asm includes, writable foreground layer,
subweapon clamp, animation NULL guard, red-door bounds, NO3 includes, TOP
cutscene flag, DRA performance counters), and two patches whose code no longer
exists in the tree were dropped (`0024-3ds-load-player-data`,
`0034-cdroom-walkout-native-commit`; see the freeze commit message). It was
re-frozen against v1.5 (`5c5173b`): `0011`, `0017`, `0018` and `0037` were
re-authored because v1.5 moved the blocks they anchor on, the other 45 applied
unchanged, and nothing had to be dropped. See the sync notes in
`docs/STAGE_LINKS.md`.

### 2. Extract the discs

There are two different extraction jobs:

| Job | Input | Tool | Output |
|---|---|---|---|
| Game files for the build | **Retail US** Track 1 | `sotn-disk` (the decomp's tool) | `disks/us` |
| Reference tree for the Ultimate mod | **Ultimate v1.5** Track 1 | `tools/extract_disc.py` | any folder you like |

The asset extractor is written against **retail** data. Running it against the
Ultimate disc fails its sanity checks on purpose: Ultimate rewrites equipment,
accessories and enemy definitions. Extract retail assets for the build, then
let the Ultimate mod generators produce the modded assets.

```sh
cd build/upstream
mkdir -p disks

# Retail US Track 1: the decomp's sotn-disk works on this disc.
ln -sf "/absolute/path/to/Castlevania - Symphony of the Night (USA) (Track 1).bin" disks/sotn.us.bin
cat > disks/sotn.us.cue <<'EOF'
FILE "sotn.us.bin" BINARY
  TRACK 01 MODE2/2352
    INDEX 01 00:00:00
EOF
make extract_disk          # -> disks/us

# Optional: inspect/extract the Ultimate disc with our dependency-free tool.
python3 ../../tools/extract_disc.py \
    --bin "/absolute/path/to/SOTN Ultimate (PS1 Version) v1.5.bin" \
    --out disks/us-ultimate
```

> **Known upstream bug:** `sotn-disk` panics on the Ultimate disc's larger
directory (an invalid filename in the ISO tree). `tools/extract_disc.py` was
written to handle it and is byte-identical to `7z` on a plain ISO conversion.
> For retail, prefer `sotn-disk`: a retail Track 1 also lists `SD/CD1.DA`,
> whose extent is in Track 2; our tool warns and skips it.

### 3. Extract and build the retail assets

```sh
make extract_assets
make build_assets
```

`extract_assets` reads the config-driven asset files; `build_assets`
regenerates the C tables under `src/**/gen/us/`. Both succeed on the retail
Track 1 dump.

### 4. Build and run the vanilla PC target

The pinned Ultimate tree predates the upstream `make pc` Makefile target, so
use CMake directly. `tools/pc_baseline.py` does the whole baseline for you:

```sh
python tools/pc_baseline.py         # configures + builds build/upstream/build/pc-baseline
cd build/upstream
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
  ./build/pc-baseline/sotn --stage nz0 --player alu
```

The helper runs `psp_script.py --off` and creates empty stubs for the few
mod-generated headers that are included unconditionally, then configures with
`-DNO_MOD_ULTIMATE`. This is a **validation baseline**, not the Ultimate build.

Manual equivalent:

```sh
cd build/upstream
cmake -B build/pc-vanilla -GNinja \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_ASAN=OFF \
      -DCMAKE_C_FLAGS=-DNO_MOD_ULTIMATE
cmake --build build/pc-vanilla --parallel 8
```

**Verified:** the vanilla build boots `nz0` (Alchemy Laboratory) with Alucard,
loads the `nz0`, `w0_037` and `w1_008` overlays, reads the stage VAB banks, and
runs until stopped.

### 5. Ultimate PC build (validated)

The full Ultimate build needs Docker (for the MIPS toolchain) and the mod's
Python/Node/emsdk toolchain. The host needs Docker, Python, CMake, Ninja and a
C compiler. Put the three discs somewhere and either use the defaults in the
script or pass them explicitly:

```
Castlevania - Symphony of the Night (USA) (Track 1).bin
Akumajou Dracula X - Gekka no Yasoukyoku (Japan) (2M) (Track 1).bin
psy-cvdp.iso
```

Then:

```sh
python tools/bootstrap.py
bash tools/ultimate_pipeline.sh
```

The script:

1. extracts retail PS1, Saturn and PSP trees under `build/upstream/disks/`
   (`tools/extract_disc.py` for the raw images, the mod's `extract_psp.sh` for
   the UMD);
2. builds the base `sotn-build` image and the `sotn-build-tools` image (Node 22
   + numpy) if they are missing;
3. runs the vanilla PS1 build (`NO_MOD_ULTIMATE`) to produce the retail maps;
4. extracts/builds the Saturn assets (`src/saturn/zero/gen/stgspr*.h`);
5. builds the Wasm audio core on first run (emsdk 4.0.10 + FFmpeg 7.1.1) and
   `bin/satxa`;
6. runs `mods/sotn-ultimate/tools/build_disc.sh`;
7. verifies the disc MD5 and extracts it to `disks/us-ultimate`;
8. builds the modded PC target at `build/upstream/build/pc-ultimate/sotn`.

**Verified result (v1.4 era):** the disc was bit-identical to the v1.4 release
(`901d74656aedbd8da3050d6a3716f32f`, 704,762,688 bytes), and the PC target booted
NZ0 with the Ultimate assets. The pin has since moved to v1.5:
`tools/ultimate_pipeline.sh` verifies `EXPECTED_MD5=bff57a70f92e84b0812b57a85450c35c`
(715,485,456 bytes, the image `upstream.lock`'s `[discs]` section records), and
that is the disc the 3DS tree and builder target.

Useful flags:

```sh
bash tools/ultimate_pipeline.sh --run          # build, then run the PC target
bash tools/ultimate_pipeline.sh --no-pc        # disc only
bash tools/ultimate_pipeline.sh --force        # re-extract / rebuild from scratch
bash tools/ultimate_pipeline.sh --ps1 <bin> --saturn <bin> --psp <iso>
```

The script switches `build/upstream/disks/us` to a symlink: `us-retail` while
generating, `us-ultimate` for the PC runtime. The 3DS build uses the same
`us-ultimate` tree (or reads the `.bin` directly, as designed).

> First run cost: Docker base image ~15 minutes, emsdk download ~1 GB, FFmpeg
> Wasm build ~10–20 minutes. Later runs reuse `build/mod-work` and the images.

## C. Developer: 3DS build and outputs

`./build_3ds.sh` is the one-command entry point (the same pattern as the other
3DS ports):

```sh
./build_3ds.sh                 # GPU game 3DSX + SMDH (no CIA)
./build_3ds.sh --test          # bring-up test harness instead
./build_3ds.sh --cia           # also build optional CIA (needs tools)
./build_3ds.sh clean           # remove build/upstream/build/3ds-test and dist/
./build_3ds.sh -j8             # parallel jobs
```

Outputs are collected in `dist/`:

```
dist/SOTN3DS.3dsx
dist/SOTN3DS.smdh
dist/SOTN3DS.cia        (only with --cia; current branch works, hardware test pending)
```

### Requirements

- **devkitPro** with `devkitARM`, `libctru`, `citro2d`, `citro3d` and
  `3dstools` (`3dsxtool`, `smdhtool`).
- Optional, only for `--cia`: `makerom` and `bannertool`. Put them in `PATH`,
  `build/tools/`, or set `MAKEROM=` / `BANNERTOOL=`. `build_3ds.sh` searches
  the common Linux/macOS/Windows subdirectories of `build/tools/`.
- A bootstrapped tree (`python tools/bootstrap.py`) and the PsyZ 3DS patch;
  the script applies the patch if the tree predates it.

### Prerequisite: the mod's disc-derived headers

The 3DS build compiles `mods/sotn-ultimate/**`, and that tree does not even
preprocess without headers **generated from the player's own discs**. They are
gitignored in the pin and are not fetched by `tools/bootstrap.py`:
`src/st/st0/mod_prologue_scroll.h`, `src/st/sel/mod_charmenu_portraits.h`,
`src/st/sel/mod_dub_text.h`, `src/dra/mod_xa_music.h`, `src/dra/mod_psp_xa.h`,
`src/st/sel/mod_{psp,jp}_xa.h`, the seventeen `src/**/mod_psp_script.h`, the
`mod_bal*` balance tables, `src/**/mod_rooms.h`, `src/**/mod_layout*.h`, the
`mod_*_sfx.h` banks and the `mar_*` assets. The mod's own generators produce
them (`mods/sotn-ultimate/tools/*`; normally via `tools/ultimate_pipeline.sh`
-> `mods/sotn-ultimate/tools/build_disc.sh`, which needs Docker, the mod's
Python venv and Node 22).

So the build order is: **extract the discs -> generate the mod headers ->
configure/build the 3DS target**. `python tools/bootstrap.py --clean` (and a
`--clean` re-run after a pin bump) runs `git clean -fdx` inside
`build/upstream`, which deletes every one of those headers: a freshly cleaned
tree is not buildable until they are regenerated. Two gotchas found during the
v1.5 sync:

- `NODE` must be an **absolute path** - `psp_dub.py` does
  `os.path.exists(NODE)`;
- `disks/us` must be the **retail** extraction, not the Ultimate one
  (`gdn_assets.py` reads PS1 palettes from `disks/us/ST/<X>/<X>.BIN`); the
  Ultimate extraction belongs beside it (e.g. `disks/us-v15`).

Only the PT-BR headers are stubbed, exactly as `build_disc.sh` leaves them when
`MOD_PTBR` is off. Everything else has to be real disc-derived data: there is
no `NO_MOD_ULTIMATE` variant of the 3DS target.

### DSP firmware (audio)

NDSP needs the console's DSP firmware at:

```
sdmc:/3ds/dspfirm.cdc
```

The bring-up target checks for this file before calling `ndspInit`; without it
audio is disabled and the app still boots. (libctru's `ndspInit` can data-abort
if the firmware is absent, which is what the first crash dump showed.)
To dump it, use `DSP1` / GodMode9's "DSP firmware" extraction and copy the
resulting `dspfirm.cdc` to `sdmc:/3ds/`.

### Home Menu metadata and artwork

- `port/3ds/assets/icon.png` (source: `icon.svg`) is an original pixel-art
  castle/moon/lightning icon with a purple palette; `banner.png` is an
  original text-only purple title banner (Pirata One / C059 lettering); both
  contain no game sprites or official logos. `banner.wav` is generated by
  `tools/gen_3ds_assets.py`, which no longer overwrites the authored icon and
  banner.
- `port/3ds/cia/app.rsf` is the makerom spec. Its structure is based on the
  MIT-licensed Emerald 3Ds Dual Screen forwarder RSF; the title, IDs and
  New3DS configuration are this project's own. It targets New 3DS/New 2DS XL
  with 124MB extended memory, 804MHz CPU, L2 cache, core 2 access, the
  DSP/VRAM I/O mappings required by NDSP/citro3d, DirectSdmcWrite and
  `ptm:sysm`. See `docs/CIA_PACKAGING.md`.

### What the current target does

`build_3ds.sh` defaults to the **GPU game target** (`SOTN3DS_GPU=ON`,
`sotn3ds-game`): DRA + RIC + SEL + all linked stages statically linked, with
the static overlay registry. It builds in `build/upstream/build/3ds-release`
and does not build a CIA unless `--cia` is passed. The SD
holds one `game.bin`; the runtime reads ISO9660 files and CD/XA/FMV sectors
from it. Use `--test` for the M2 bring-up harness.

## D. Emulator notes

- **Azahar** is convenient for early bring-up and screenshots. It does not
  model New 3DS CPU speed exactly, so always confirm performance on hardware.
- For deterministic debugging, use the PC PsyZ build first; it is faster to
  iterate and has the replay/spawn-point tools.
- A CIA built from the current v1.6/wide branch boots in Azahar (title and
  NO3 stage, zero unmapped accesses) with the corrected New3DS/DSP/VRAM RSF;
  hardware testing with Luma3DS (title, gameplay, audio, saves/settings,
  suspend/resume) is still pending. See `docs/CIA_PACKAGING.md`.

## E. Troubleshooting

| Symptom | Likely cause |
|---|---|
| Builder says "unknown disc" | Wrong file, a `.cue` instead of `.bin`, or a different Ultimate version |
| Game starts but music is silent | `game.bin` missing/renamed; XA reader or audio FIFO underrun |
| Save menu fails | `bu00/`/`bu10/` in `/3ds/SOTN3DS/` not writable or SD full |
| Crash when entering a stage | Overlay not linked/registered, or duplicate-symbol renaming missed |
| 3DSX out of memory | Close background apps; 0.0.1 beta is 3DSX-only (current branch has a CIA build) |

### Disc/version verification that is not just a hash

The disc carries **no version string**; the builder identifies it by MD5 only. That
is why a wrong-version disc fails silently (the port would read plausible-looking
bytes from the wrong sectors). One structural check does not need a hash table:
the pinned tree's constants must match the disc's own ISO9660 directory.

Verified for v1.5 (`bff57a70f92e84b0812b57a85450c35c`) on 2026-12-13:

| constant (pinned source) | disc directory entry | agrees |
|---|---|---|
| `g_LbaBinDemokey = {0x7415, ...}` (`src/dra/cd.c`) | `BIN/DEMOKEY.BIN` at LBA `0x7415` | yes |
| `OFF_BIN_CHARMENU = OFF_BIN_ARC_F2 + MOD_ARC_F_LEN/0x800` (`mods/sotn-ultimate/src/disc/cd_mod_files.h`) | `BIN/ARC_F2.BIN` at `0xCC6D` + 104 = **`0xCCD5`**, which is exactly where the pause-menu blob's `MOD_CHARMENU_MAGIC` ("CMNU") sits | yes |

So the release `builder.html` output and the pinned tag describe the same layout.
A future builder improvement could read these two LBAs from the disc and compare
them with the compiled constants, turning "unknown disc" into "disc is v1.4, this
build wants v1.5" before anything is installed.

### The boot hook (development aid)

`port/3ds/source/game_main.c` reads an optional `sdmc:/3ds/SOTN3DS/boot.txt`
before starting the game. Each line is one `key=value`:

```
stage=0x41      # stage id to start in (default: the normal title path)
player=0        # 0 Alucard, 1 Richter, 2 Maria
demo=-1
spawn=top-big   # optional dev spawn point (src/pc/spawn_point.c)
```

Absent or empty file = the normal boot. It exists so the emulator can be
dropped straight into a room without synthetic input, and it is inert in
normal play. See `docs/EMULATOR_TESTING.md` for the complete Azahar workflow and
the no-keyboard-injection policy.

### include/lba_us.h must match the disc image

`include/lba_us.h` holds the sector/size table the game compiles in. The tracked
copy is the retail/decomp one, which does **not** match a v1.5 image: v1.5
re-laid-out `SD/XA_STR1` and added files, so with the retail table every XA
track started mid-song and several sound banks read the wrong sectors (missing
SFX). Regenerate it from the image that will ship:

```sh
tools/gen_lba_us.py "output/SOTN Ultimate (PS1 Version) v1.5.bin"   # writes build/upstream/include/lba_us.h
tools/gen_lba_us.py --check                                          # verify it matches
```

The script reads the entry table from `tools/sotn-assets/mods/lba.go` (the same
one the mod's `make disk --lba-dry-run` uses) and queries the image's ISO9660
directory, so the values are the disc's real file locations. Patch `0056` pins
the v1.5 result in the tree.

## Boot flow (title vs boot.txt)

Normal boot goes through `Game_Title` (SEL title screen, `HandleTitleScreen`)
and from there (START) to the main menu/file select — no magic files needed.
The old `InitSel` "direct NZ0 unless `sdmc:/3ds/SOTN3DS/title`" dev hook was
removed (it landed on the debug stage-select black screen instead); its doc
above is obsolete. The `boot.txt` `stage=`/`player=`/`demo=` hook in
`game_main.c` is the only dev boot override. The Konami logo FMV is still the
`func_801B9C80` stub in `src/pc/stages/stage_sel.c`.

### Stage palettes generated from the retail disc

`tools/gen_stage_palettes.py` regenerates the palette headers for the four
stages upstream never extracted (`NO1`, `NZ1`, `RNO1`, `RNZ1`):

```sh
python3 tools/gen_stage_palettes.py
```

It reads `build/upstream/disks/us/ST/<ST>/<ST>.BIN` (or `disks/us-retail` if
`disks/us` points to the Ultimate tree) and writes the gitignored
`src/st/<st>/gen/palette_def.h`, `palette_data.h` and `<st>_pal_*.h`. Run it
after a `tools/bootstrap.py --clean`, alongside the other generated asset
headers.

## Generated headers for 3DS source builds

Besides the mod headers (`mod_*.h`), `src/maria/gen/*` and
`mods/sotn-ultimate/src/maria_psp/mar2_items.h` come from the SOTN Ultimate
pipeline output (`gen_mar2_items.py` reads the PSP `dra.bin`). `maria_psp_glue.c`
includes `mar2_items.h`, matching `build_mar2.sh`'s prerequisite; the shipped
`.3dsx`/`.cia` release does not need these on SD.

### PsyZ submodule patches

`build/upstream/tools/psyz` is not part of `verify_patches.sh`'s source-path
comparison. Make sure all `patches/psyz/*.patch` are applied there; in
particular `0015-module-registry.patch` adds the static stage module entries
to `3ds_module.c` (without it only sel/nz0/weapons are loadable and a new
game crashes in `func_800F14CC` with `g_api.o.rooms == NULL`).
