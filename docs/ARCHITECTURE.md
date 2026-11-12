# Architecture

## 1. Goals and non-goals

**Goals**

- Run SOTN Ultimate's game code natively on a **New 3DS** (ARM11), without an
  emulator and without a PS1 BIOS.
- Take the user's own PS1 Track 1 `.bin` (Ultimate v1.4 first, retail US
  later) and produce a ready-to-run SD card layout and/or `.cia`.
- Read the game image directly from the SD card; no separate asset extraction
  step for the user.
- Add 3DS-specific features: bottom-screen map and stereoscopic layer depth.

**Non-goals (v1)**

- Old 3DS support. The ZL/ZR → L2/R2 mapping and the extra CPU/RAM of the New
  family are part of the design.
- Emulating the PS1 GPU/SPU cycle-exactly.
- Distributing any game data, textures, audio, scripts or disc images.
- A forwarder in v1; the `.cia` is installed directly.

## 2. Layering

```
┌──────────────────────────────────────────────────────────────────────┐
│ SOTN Ultimate game C (sotn-ultimate, MOD_SATURN)                     │
│ game logic, stages, entities, menus, audio sequencer, save manager   │
├──────────────────────────────────────────────────────────────────────┤
│ PsyZ (PSY-Q replacement, MIT)                                        │
│ libgpu / libgs / libgte / libspu / libcd / libcard / libapi / ...    │
│     software rasterizer  ·  SPU mixer  ·  GTE  ·  MDEC  ·  VLC       │
├──────────────────────────────────────────────────────────────────────┤
│ PsyZ 3DS backend (this repository)                                   │
│   platform_3ds.c   init, main loop, timing, New 3DS clocks           │
│   video_3ds.c      present the PS1 VRAM, scale, stereo, bottom map   │
│   audio_3ds.c      NDSP linear PCM output                            │
│   input_3ds.c      hid keys + circle pad → PS1 pad                   │
│   disc_3ds.c       ISO9660 + CD-XA streaming from game.bin           │
│   module_3ds.c     static overlay registry (no dlopen)               │
│   save_3ds.c       PS1 memory-card files under sdmc:/3ds/sotn/       │
│   features/        bottom-screen map, depth assignment, 3D           │
├──────────────────────────────────────────────────────────────────────┤
│ libctru · citro2d · citro3d · ndsp · sdmc · hid · apt · os           │
└──────────────────────────────────────────────────────────────────────┘
```

The key decision is to **reuse PsyZ's portable software rasterizer first**
(`tools/psyz/psyz/src/platform/sdl3_software.c` is MIT and already renders
PS1 GP0 primitives into the 1024×512 PS1 VRAM). This gets the game correct
before optimizing. A citro3d/PICA renderer can replace it later if profiling
shows the software path is the bottleneck.

## 3. Boot flow

1. `main()` initialises libctru, `osSetSpeedupEnable(true)` for New 3DS
   (804 MHz + L2 cache), and requests the application CPU time limit.
2. Read `sdmc:/3ds/sotn/sotn3ds.cfg` (JSON) and open
   `sdmc:/3ds/sotn/game.bin` through the ISO9660 reader.
3. Initialise PsyZ with the 3DS backend, the static overlay registry and the
   PS1 memory-card path.
4. Start the game at the title screen (`ST/SEL`) exactly as the PC PsyZ build
   does.
5. The main loop runs at 60 Hz:
   - pump input,
   - run one game frame / VSync callback,
   - let the software rasterizer produce the display area,
   - present the top screen; update the bottom map,
   - push audio.

## 4. Disc access

**v1 uses an extracted data tree, not a runtime ISO reader.** The `.bin` is
still the only input the user provides; the builder extracts it at install time.
This is the same layout the PC PsyZ build uses, so the 3DS target can reuse the
existing file loader and reach the title screen sooner.

The builder installs:

```
sdmc:/3ds/sotn/
  SOTN3DS.cia          (or .3dsx)
  disks/us/            ISO9660 tree extracted from the user's Track 1
    DRA.BIN
    BIN/...
    ST/NZ0/NZ0.BIN
    SD/XA_STR1
    ...
  saves/card1.sav      created at runtime
  sotn3ds.cfg          version, MD5, data mode
```

- The extraction is done by the dependency-free extractor in
  `tools/extract_disc.py` (the same logic the builder will call).
- The runtime `chdir`s to `sdmc:/3ds/sotn` and opens files with normal stdio, so
  the PC `src/pc/io.c` path handling works unchanged.
- XA music is streamed from the extracted `SD/XA_STR1` (or the optional
  `game.bin`) through a small sector map; the exact mechanism is an M3/M4 item.
- A direct `.bin` mode (read the ISO at runtime, no extraction) is a later
  optimization. It is not required for the first playable build.

Randomizers are easier in this model: the builder extracts the randomized tree
and the runtime reads it; we can compare overlay hashes during install to decide
whether the native build is compatible.

## 5. Video

### 5.1 PS1 state

The PS1 has 1 MB of VRAM (`1024×512` 16-bit), a 256×240-ish display area,
16-bit framebuffers, CLUTs, texture pages, and a GPU command stream. PsyZ's
software rasterizer already implements the PS1 GPU commands, semi-transparency,
mask bits, dithering, texture windows, and the framebuffer/CLUT rules.

### 5.2 Presentation

- Keep the PS1 VRAM in regular RAM (`u16 vram[1024*512]`, 1 MB).
- After each frame, take the active display area (usually 256×240) and present
  it on the **top screen** (400×240). Default: nearest-neighbour horizontal
  scale to 400 px, no vertical scaling, preserving the 4:3 pixel aspect as
  closely as the panel allows. Offer "integer + black bars" as an option.
- Use citro2d for the final blit and for the bottom screen.
- Double-buffer with the 3DS's two framebuffers; avoid tearing.

### 5.3 Stereoscopic 3D (iteration 2)

The art is 2D, so "3D" means **layered depth**, not a new camera:

- Tag draw calls by layer: far background, background, entities, foreground,
  HUD.
- In 3D mode, render the scene twice into the left/right eye buffers with a
  small horizontal parallax per layer. Far layers move less; near layers move
  more. This produces a convincing 2.5D diorama.
- HUD stays at depth 0 (no parallax) so it remains readable.
- The 3D slider controls the parallax strength; at 0 the image is identical to
  the 2D path.
- Performance: if two full software renders are too expensive, render one
  color pass plus a depth/parallax pass, or restrict 3D to the top screen at a
  reduced internal resolution. This will be measured on hardware.

## 6. Bottom-screen map (iteration 2)

The game already keeps the castle map in memory (`g_BmpCastleMap`, a 1-bpp
bitmap, plus the room/visited flags). The bottom screen will:

- render the explored map at 320×240,
- highlight the current room,
- allow panning/zooming with the touch screen or Circle Pad,
- switch between normal and inverted castle,
- optionally show the current objective/room name.

The map is read from the game's own state, so it stays correct for the Ultimate
mod's new stages once their map metadata is wired.

## 7. Overlays without `dlopen`

On PC, PsyZ builds each stage/weapon/servant as a shared object and loads it
with `dlopen`. The 3DS has no general dynamic linker in homebrew.

Plan: **statically link every overlay** into the application and replace
`Psyz_ModuleOpen` with a registry:

1. Build each overlay as a separate object library.
2. Rename symbols that collide between overlays (the ESP32 port documents this
   problem: the linker silently picks one definition). A CMake helper will
   compute duplicates with `nm` and apply `objcopy --redefine-syms`.
3. Register each overlay's `psyz_module_start` under the name the game asks
   for (`gdn`, `prs`, `nz0`, `ric`, …).
4. `Psyz_ModuleOpen` looks up the name and calls the start function with the
   parameter block; `Psyz_ModuleClose` calls the stop function.
5. Page in/out is not needed on the New 3DS; everything stays resident.

This is the same high-level approach used by the ESP32 port, but implemented in
our backend rather than by replacing PsyZ.

## 8. Input (New 3DS)

| 3DS | PS1 |
|---|---|
| Circle Pad / D-Pad | D-Pad (Circle Pad is converted to digital with a dead zone) |
| B | Cross — jump |
| A | Circle — confirm / attack |
| Y | Square |
| X | Triangle |
| L / R | L1 / R1 |
| **ZL / ZR** | **L2 / R2** |
| START | START |
| SELECT | SELECT |
| Touch screen | Map controls (iteration 2) |

The Circle Pad is a convenience; SOTN's movement is digital. An option can map
the Circle Pad to the D-Pad or leave it inactive.

## 9. Audio

- PsyZ's SPU mixer produces 44.1 kHz stereo 16-bit PCM (24 voices + XA).
- `audio_3ds.c` feeds NDSP linear PCM buffers, double- or triple-buffered.
- XA music is streamed from `game.bin`; the reader must keep up with the CD
  transfer rate (single-speed ≈ 150 KiB/s, trivial for SD).
- A small FIFO decouples the mixer from NDSP callbacks.
- On New 3DS, the audio thread should run on core 2/3 while the game runs on
  core 1, subject to libctru threading constraints.

## 10. Saves

- PS1 memory-card images are plain 128 KiB files. `save_3ds.c` maps
  `bu00:`/`bu10:` paths to `sdmc:/3ds/sotn/saves/card1.sav` and
  `card2.sav`.
- Writes are flushed after the game's save operation and on suspend/exit.
- A future option can mirror a `.sav` to a user-chosen backup folder.

## 11. Build and packaging

Two build products:

| Product | How |
|---|---|
| Development `.3dsx` | devkitARM Makefile/CMake, launched from the Homebrew Launcher in title mode |
| Release `.cia` | makerom + bannertool, New 3DS memory mode (124 MB), 804 MHz |

The `.cia` is the primary artifact: it gets the full application memory and
does not depend on the Homebrew Launcher. The `.3dsx` remains useful for
development.

The **builder** is a Python CLI (`builder/sotn3ds_builder`) that:

1. validates the input `.bin` (size, sector alignment, MD5 against
   `upstream.lock`),
2. optionally checks the ISO9660 root and the expected file list,
3. creates `sdmc:/3ds/sotn/`, copies `game.bin`, writes `game.cue` and
   `sotn3ds.cfg`,
4. copies the matching prebuilt `SOTN3DS.cia` / `.3dsx` from `dist/`,
5. prints the next step (install the CIA with FBI, or launch the 3DSX).

No compilation is required on the user's machine. Developers build the
binaries once and the builder only stages user-owned data.

## 12. Memory budget (New 3DS)

| Item | Approx. |
|---|---|
| Game code + statically linked overlays | 25–40 MB |
| PS1 VRAM | 1 MB |
| PS1 main RAM emulation / game heap | 2–8 MB |
| PsyZ + SPU + GTE + buffers | 4–8 MB |
| 3DS framebuffers, textures, audio FIFOs | 2–4 MB |
| Stack, libctru, filesystem | 2–4 MB |

This fits comfortably in the New 3DS application memory modes. The exact
numbers will be measured once the static overlay link is in place.

## 13. Main risks

1. **Static overlay linking** — symbol collisions and code size. Mitigation:
   `nm`-based renaming, per-overlay object libraries, `--gc-sections`, measure
   early.
2. **PsyZ 3DS backend breadth** — video, audio, input, CD, timers, threads.
   Mitigation: start from the SDL3 software path and stub only what the game
   actually calls; use the PC baseline for correctness.
3. **Ultimate PC target completeness** — the upstream `pc` CMake target links
   the retail stage list; the Ultimate-only stages (GDN/PRS/RGDN/RPRS) and
   their assets are built by separate scripts. Mitigation: add those overlays
   to the 3DS CMake target as the first integration task.
4. **Performance of the software rasterizer at 400×240×2** — measure on New
   3DS; fall back to 1 eye plus parallax layers, or move the hot paths to
   citro3d.
5. **Legal** — no game data in the repo or releases. The builder only touches
   the user's own file.
