# Roadmap

Each milestone has a concrete acceptance test. The order is deliberate: get a
correct PC baseline, then bring up the 3DS backend, then add the mod content,
then the 3DS-only features.

## M0 — Repository scaffold (done)

- [x] Git repository, `.gitignore`, upstream pins, licences, provenance.
- [x] Architecture, build and controls documentation.
- [x] Builder that validates a Track 1 `.bin` and stages an SD card layout.
- [x] Bootstrap script that recreates `build/upstream` from the pins.

**Acceptance:** `python -m builder.sotn3ds_builder --bin <Ultimate.bin> --out <dir>`
detects the image and writes the expected SD layout.

## M1 — PC PsyZ baseline from the Ultimate source (done)

Goal: prove that the Ultimate tree compiles and runs on the existing PC PsyZ
target before touching the 3DS.

- [x] Bootstrap `sotn-ultimate` at the pinned commit.
- [x] Extract the retail/Ultimate disc layout (`disks/us`) and assets.
- [x] Build the PC target (CMake; the pinned tree has no `make pc`) and run
      the title screen and NZ0.
- [x] Record the exact pipeline in `tools/ultimate_pipeline.sh`.
- [x] Run the full mod generator pipeline and reproduce the v1.4 disc
      bit-for-bit.
- [ ] Add the Ultimate-only stages (GDN/PRS/RGDN/RPRS) to the PC CMake target.
      The disc build already produces them; only the PC overlay wrappers are
      missing.

**Acceptance:** the PC build boots to the title screen from the Ultimate
assets and reaches the Castle Entrance without missing-file errors.
**Verified:** yes (NZ0, modded overlays and assets).
## M2 — PsyZ 3DS backend skeleton (in progress)

Goal: a `.3dsx` that initialises libctru, presents a test pattern at 60 Hz,
plays a test tone, reads input, and mounts `sdmc:/3ds/SOTN3DS/game.bin`.

- [x] Add `PLATFORM_3DS`/`SOTN3DS` to PsyZ and a `src/platform/3ds/` backend.
- [x] Vendor PsyZ's software rasterizer and present the PS1 VRAM on the top
      screen.
- [x] Implement `3ds_gpu.c` (VSync, display state, Draw_* wrappers).
- [x] Implement `3ds_input.c` (hid keys, Circle Pad, ZL/ZR).
- [x] Implement `3ds_audio.c` (NDSP linear PCM, ring buffer).
- [x] Implement basic file I/O and a PVD check of `game.bin`.
- [x] Build a `.3dsx` (`sotn3ds-test.3dsx`) with `tools/build_3ds_test.sh`.
- [x] Implement the XA/CD audio path from the single `game.bin`.
- [x] Read ISO9660 files directly from `game.bin` (no extracted tree).
- [ ] Implement `save_3ds.c` (PS1 memory-card files on SD).
- [x] Implement the static overlay registry (`module_3ds.c`).
- [ ] Build a 124 MB New 3DS `.cia`.
- [ ] Run on hardware/emulator and survive suspend/resume.

**Acceptance:** the test application runs on hardware/emulator, reads a file
from the game image, plays audio, and survives a suspend/resume.

## M3 — Game boot on 3DS (in progress)

- [x] Link `DRA`, `RIC`, `SEL` and `NZ0` statically.
- [x] Static overlay registry and per-stage duplicate-symbol renaming.
- [x] Single-copy data: runtime ISO9660 reader over `game.bin`.
- [x] CD/XA/FMV layer fed by `game.cue` from the same `.bin`.
- [x] Builder copies only `game.bin` + `game.cue` by default.
- [x] Fixed the first native/PS1 memory mismatches:
      `MOD_DUB_STATE`, writable `g_RelicDefs`, `MOD_MENU_STR`,
      `MOD_MEMCPY`, RIC2 guard.
- [x] Verify the title screen and first stage on hardware.
- [ ] Audit remaining PS1 fixed addresses / `const` writes as they are reached.
- [ ] Profile: CPU per subsystem, software rasterizer/MDEC cost, audio.
- [ ] Add a frame-skip fallback and a performance overlay.
- [ ] Remove the temporary boot trace `printf`s once stable.

**Acceptance:** playable from the title screen through the Castle Entrance on
a New 3DS, with audio and saves, at 60 Hz logic.

## M4 — Ultimate content on 3DS

- [x] Link all stage, boss, weapon and servant overlays statically (remaining unlinked stages/bosses tracked in CURRENT_STATE).
- [x] Add GDN, RGDN, PRS and RPRS to the build and the overlay registry.
- [ ] Wire the Ultimate-only assets (Saturn stages, enemies, items, music,
      PSP dub/Maria) into the SD layout.
- [ ] Verify save compatibility (retail save → Ultimate save conversion).
- [x] Verify music streaming and the XA table (RNO0/RCEN XA livelock fix 0022).

**Acceptance:** the Underground Garden, Cursed Prison and their inverted
twins are reachable and playable; Maria (Saturn and PSP) works; music streams.

## M5 — Builder and release packaging

- [x] Builder validates Ultimate v1.5 and rejects v1.4/retail US Track 1.
- [x] Builder stages `/3ds/SOTN3DS/` and copies `SOTN3DS.3dsx`/`.smdh`.
- [ ] `.cia` uses New 3DS memory mode (124 MB) and 804 MHz (deferred past 0.0.1 beta).
- [ ] Add `--verify`, `--dry-run`, `--no-copy-bin`, `--app` options.
- [ ] Add a GitHub Actions release job that builds the app and the builder but
      never uploads game data.
- [ ] (Later) retail US input: accept Track 1 + Track 2 + optional Saturn/PSP
      discs and run the Ultimate conversion at install time.

**Acceptance:** a clean SD card + the user's Ultimate `.bin` + the release ZIP
produces a bootable install with one command.

## M6 — 3DS features

- [x] Bottom-screen map: explored map, current room, outlines/marks, player
      marker, inverted-castle display, opened secret passages (stable
      `40e2bfc644f6`; touch pan/zoom and manual castle toggle not planned yet).
- [x] Stereoscopic 3D: per-layer depth, left/right eye parallax, slider
      control, HUD at zero parallax.
- [ ] Quality of life: suspend/resume, configurable scaling, remapping,
      screenshots, optional fast-forward for cutscenes.
- [ ] Forwarder `.cia` (optional).

**Acceptance:** both features can be toggled at runtime; the 3D slider has no
effect at 0; the map remains readable at 320×240.

## Stretch

- Old 3DS support (software rasterizer budget and 64 MB mode).
- Hardware-accelerated PS1 GPU via citro3d/PICA.
- Widescreen / 16:9 presentation.
- Texture filtering options.
- A second screen mode that mirrors the in-game map screen during gameplay.
