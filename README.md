# Castlevania: Symphony of the Night — native Nintendo 3DS port

A native, homebrew port of *Castlevania: Symphony of the Night* for the
**New Nintendo 3DS family**, built from the decompilation and the **SOTN
Ultimate** mod. No emulator runs on the console; the game's C is compiled for
the ARM11.

> **Status: 3DS game target builds.** The full Ultimate disc rebuilds
> bit-identically to v1.4, the modded PC target boots NZ0, and the 3DS target
> now links DRA + RIC + SEL + NZ0 with a static overlay registry. Next: verify
> the title screen on hardware. See [`docs/STATUS.md`](docs/STATUS.md) and
> [`docs/ROADMAP.md`](docs/ROADMAP.md).

The repository contains **no game data**. You need your own legally obtained
disc images. The builder reads your `.bin`, compares its MD5 and installs the
data to your SD card; nothing is uploaded.

## Why New 3DS

The port targets the **New 3DS / New 2DS XL**. The extra ZL/ZR buttons map to
the PlayStation's L2/R2, which removes the need for a touch-screen substitute
for those triggers. Old 3DS support may be investigated later, but it is not a
v1 goal.

## What it will do

**Iteration 1 — the builder and a playable port**

- Input: a SOTN Ultimate PS1 Track 1 `.bin` (v1.4), or a retail US Track 1 in a
  later phase.
- Output: a ready-to-run SD card layout with `SOTN3DS.cia` / `SOTN3DS.3dsx`
  and the extracted game data, or a standalone `.cia` built from the repository.
- Game on the top screen, full 3DS controls, audio, memory-card saves.
- The builder extracts the user's `.bin` to `sdmc:/3ds/sotn/disks/us` for the
  game's file loader **and** keeps `game.bin` + `game.cue` for CD/XA music and
  FMV streaming. The `.bin` is needed on the SD for those streams.

## Input compatibility

The port is not an emulator: the game code is native, and the `.bin` supplies
data. **Ultimate v1.4 is validated.** Data-only randomizers/mods based on a
supported base may work; code-changing randomizers need a matching native
build. See [`docs/INPUTS.md`](docs/INPUTS.md).

**Iteration 2 — 3DS-specific features**

- Always-visible castle map on the bottom screen.
- Stereoscopic 3D: the game's 2D layers get depth and are rendered for both
  eyes.
- Quality-of-life work: suspend/resume, configurable scaling, and a forwarder.

## Foundation

| Piece | Role |
|---|---|
| [`renanbianchi/sotn-ultimate`](https://github.com/renanbianchi/sotn-ultimate) | Game source: the Ultimate mod on top of sotn-decomp |
| [`Xeeynamo/psyz`](https://github.com/Xeeynamo/psyz) | Native replacement for the PS1 runtime library |
| devkitPro / libctru / citro3d / citro2d | New 3DS platform layer |
| This repository | 3DS backend, ISO9660-on-SD reader, builder, packaging, mod features |

The upstream trees are **not vendored**. [`upstream.lock`](upstream.lock) pins
the exact revisions and `tools/bootstrap.py` recreates the build tree under
`build/` (ignored by git).

### Prior art

There are existing SOTN ports worth studying:

- **SymphonyRecomp-3DS** — a working New/Old 3DS port based on static
  recompilation. It is **unlicensed**, so it is reference-only; we do not copy
  its code.
- **sotn-decomp `make pc`** — the upstream PsyZ target; our first baseline.
- **sotn-esp32** — a PsyZ-based port with a software renderer and useful
  hardware-abstraction notes.

See [`docs/PROVENANCE.md`](docs/PROVENANCE.md) for licences and attribution.

## Repository layout

```
docs/                 Architecture, roadmap, build instructions, controls, status
tools/bootstrap.py    Fetch the pinned upstream tree and apply our patches
tools/extract_disc.py Dependency-free ISO9660 extractor for Track 1 images
tools/pc_baseline.py  Reproduce the vanilla PC PsyZ baseline
tools/ultimate_pipeline.sh  Full Ultimate disc + modded PC target (Docker)
build_3ds.sh                Build dist/SOTN3DS.3dsx, .smdh, .cia
tools/build_3ds_test.sh     Build only the PsyZ 3DS test .3dsx
patches/              Changes applied to sotn-ultimate and psyz
port/                 3DS host, PsyZ 3DS backend, renderer, audio, map, stereo
builder/              Python installer: validate .bin, stage SD card, package
upstream.lock         Pinned upstream commits and known disc hashes
```

## Quick start

```sh
./build_3ds.sh                     # dist/SOTN3DS.3dsx, .smdh, .cia
python tools/bootstrap.py          # only needed if build/ is missing
python -m builder.sotn3ds_builder \
    --bin "SOTN Ultimate (PS1 Version) v1.4.bin" --sd /media/SDCARD
```

`./build_3ds.sh` builds the current 3DS target, generates the Home Menu
metadata, and (if `makerom`/`bannertool` are available) the `.cia`. The builder
then stages the app and the game data on the SD card. The current target is the
bring-up harness; the game target replaces it in M3.

**Audio setup:** copy your console's DSP firmware to `sdmc:/3ds/dspfirm.cdc`.
Without it the port runs silently (the bring-up target now detects this and
disables NDSP instead of crashing).

## Controls (planned, New 3DS)

| 3DS | PlayStation |
|---|---|
| Circle Pad / D-Pad | D-Pad |
| B | Cross (jump) |
| A | Circle |
| Y | Square |
| X | Triangle |
| L / R | L1 / R1 |
| ZL / ZR | L2 / R2 |
| START / SELECT | START / SELECT |
| Bottom screen | Map (iteration 2) |

## Licence

The port is **AGPL-3.0-or-later**, matching sotn-ultimate. PsyZ is MIT. See
[`LICENSE`](LICENSE), [`NOTICE.md`](NOTICE.md) and
[`docs/PROVENANCE.md`](docs/PROVENANCE.md).
