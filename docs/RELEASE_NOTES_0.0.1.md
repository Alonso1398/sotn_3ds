# Castlevania: SotN 3DS — v0.0.1-beta

First public beta of the native New 3DS port of *Castlevania: Symphony of the
Night*, built from sotn-decomp + SOTN Ultimate v1.5.

## Requirements

- **New 3DS / New 2DS XL** with Luma3DS + Homebrew Launcher (Old 3DS is not
  supported).
- Your own legally obtained **SOTN Ultimate v1.5** PS1 Track 1 `.bin`
  (single-track, raw MODE2/2352), generated with the official SOTN Ultimate
  **v1.5** browser builder:
  <https://github.com/renanbianchi/sotn-ultimate/releases/download/v1.5/builder.html>

  Use the **v1.5** link specifically: SOTN Ultimate v1.6 has been released
  upstream, but this port targets the v1.5 disc/LBA layout and v1.6 is not
  supported yet. Ultimate v1.4 is rejected; retail US Track 1 is not supported
  yet.
- `dspfirm.cdc` at `/3ds/dspfirm.cdc` for audio (runs silently without it).

## Install

1. Download **`SOTN3DS-v0.0.1-beta.zip`** and extract it to the SD card root.
   It installs:
   - `/3ds/SOTN3DS/SOTN3DS.3dsx`
   - `/3ds/SOTN3DS/SOTN3DS.smdh`
   - `README.txt`, `LICENSE`, `NOTICE.md`
2. Generate your v1.5 Track 1 `.bin` with the official v1.5 builder above and
   copy it to `/3ds/SOTN3DS/game.bin`. `game.cue` is optional; without it the
   port reads `game.bin` as a single-track disc.
3. Launch **Castlevania: SotN 3DS** from the Homebrew Launcher.

Saves live in `/3ds/SOTN3DS/bu00/` and `bu10/` (`BASLUS-00067DRAX..`). The
Python staging helper in the source repository (`builder/sotn3ds_builder`)
can validate/stage the disc and app in one step; it is not the `.3dsx`
compiler and is not included in this release archive.

## Highlights

- Native New 3DS C3D GPU renderer (default), 60 Hz target, stereoscopic 3D.
- Direct ISO9660 + CD/XA streaming from a single `game.bin`; optional cue.
- SOTN Ultimate v1.5 content: Saturn stages/items/music, Saturn weapons
  60–63, all 59 retail Alucard weapon overlays linked for both hands,
  Saturn/PSP Maria, Ultimate settings.
- Bottom-screen castle map, minimap secret reveals, endings/credits, prologue
  scroll.
- Hardware-tested stable fixes: RNO0↔RCEN transition freeze, Saturn Maria
  Seiryuu dragon loop release, bundle-folder layout, optional `game.cue`
  fallback, existing saves preserved.

## Known limitations

- `.cia` install is deferred; use the `.3dsx` via Homebrew Launcher.
- Ultimate v1.5 only; v1.6 is not supported yet, and retail US Track 1 is
  recognised but not installable.
- Old 3DS is not supported.
- Some stages/boss scenes remain unlinked (e.g. RDAI, MAR, RNO4, RLIB and
  remaining ASM bosses).
- Switching between PSP Maria and Saturn Maria can carry over some voice/SFX
  state.
- Minor visual/perf issues remain (Frozen Shade ice slightly light; Cthulhu
  death around ~55 fps on hardware).

## Assets and checksums

| File | Size | MD5 | SHA-256 |
|---|---:|---|---|
| `SOTN3DS-v0.0.1-beta.zip` | 6,427,717 | `42e64b6e22f7bd3cb5dc964d342a0947` | `dce55817d1815737aff8e2d19b43b4dd30240cf4323cedfd7e8482805b02be5d` |
| `SOTN3DS.3dsx` | 13,652,980 | `7d2d86c949925aae6bc1a558dae477e4` | `062ead63f31d384c64096f98c9a353674b221821e240c07d54539f7317669d6a` |
| `SOTN3DS.smdh` | 14,016 | `f69a3a4723f1a08968072dc573fcc745` | `a24a6dcce1da6c65ac778a171fcf95a92904a840967d1583ac12e9b99bb21fe2` |

The standalone `SOTN3DS.3dsx` and `SOTN3DS.smdh` are attached as well; the ZIP
contains both in the SD-root layout plus README/LICENSE/NOTICE. No game data
is included in any asset.

## Credits and license

AGPL-3.0-or-later. Based on sotn-decomp and SOTN Ultimate; PsyZ is MIT. Full
credits in `NOTICE.md` and the repository docs. Unofficial, non-commercial
homebrew port — not affiliated with or endorsed by Konami, Sony, Nintendo, or
the upstream authors.
