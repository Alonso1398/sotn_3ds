# Session handoff

Current state for development/release preparation (run `git log -1` for the
exact commit).

## Current state

- **Release candidate:** `dist/SOTN3DS.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`
  (md5 `7d2d86c949925aae6bc1a558dae477e4`), built with the 0.0.1 bundle-folder
  layout, GPU renderer default, optional `game.cue`, RNO0/RCEN fix, Saturn
  Maria Seiryuu sound fix (SOTN patches through `0088`), and psyz patches
  through `0023`. Old `SOTN3DSGPU.3dsx`/stale `dist` outputs removed.
  Hardware-confirmed (prior candidate): bundle-folder layout, optional
  `game.cue` (raw `game.bin` fallback), and Saturn Maria selection all work.
  Pending hardware test: Seiryuu dragon loop stops with the dragon.
- **0.0.1 beta preparation:**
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
- **CIA:** deferred/broken; not part of the 0.0.1 beta.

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
