Castlevania: Symphony of the Night — native New 3DS port
=======================================================

Version: {{VERSION_DISPLAY}} (Homebrew Launcher .3dsx)

This archive contains only the homebrew application. It does NOT contain any
game data.

Requirements
------------
- New Nintendo 3DS / New 2DS XL with Luma3DS and Homebrew Launcher.
  (Old 3DS is not supported by this beta.)
- Your own legally obtained SOTN Ultimate v1.5 PS1 Track 1 .bin image
  (single-track, raw MODE2/2352). Generate it with the official v1.5
  browser builder:
    https://github.com/renanbianchi/sotn-ultimate/releases/download/v1.5/builder.html
  Use the v1.5 link specifically: v1.6 has been released upstream, but this
  port targets the v1.5 disc layout and does not support v1.6 yet.
  Ultimate v1.4 is not supported.
- DSP firmware at /3ds/dspfirm.cdc for audio. Without it the game runs
  silently. Extract it with GodMode9's "DSP firmware" option if needed.

Install
-------
1. Extract this archive to the root of your SD card. It creates:

     /3ds/SOTN3DS/SOTN3DS.3dsx
     /3ds/SOTN3DS/SOTN3DS.smdh

2. Generate your SOTN Ultimate v1.5 Track 1 .bin with the official builder
   above and copy it to:

     /3ds/SOTN3DS/game.bin

   game.cue is optional; the port reads game.bin directly as a single-track
   disc if no cue is present.

3. Launch "Castlevania: SotN 3DS" from the Homebrew Launcher.

Saves and data
--------------
All game data and saves live in /3ds/SOTN3DS/ beside the .3dsx:
  game.bin        your disc image (required)
  game.cue        optional disc descriptor
  sotn3ds.cfg     optional metadata
  bu00/, bu10/    PS1 memory-card saves (BASLUS-00067DRAX.. files)

Back up bu00/ and bu10/ before deleting or reinstalling the folder.

Optional: the project repository also has a Python staging helper
(builder/sotn3ds_builder). It validates game.bin and stages the app, game.bin,
game.cue, sotn3ds.cfg and existing saves in one step. It is not the .3dsx
compiler (developer build uses build_3ds.sh) and is separate from the official
HTML builder. It is not included in this archive; see the repository README.

Known limitations in 0.0.1
--------------------------
- .cia install is deferred for this beta; use the .3dsx in Homebrew Launcher.
- SOTN Ultimate v1.5 Track 1 only; v1.6 is not supported yet, and retail US
  Track 1 is recognised but not installable.
- Some stages/boss scenes remain unlinked (e.g. RDAI, MAR, RNO4, RLIB and
  remaining ASM bosses).
- Switching between PSP Maria and Saturn Maria can carry over some voice/SFX
  state.
- Minor visual/performance issues remain (Frozen Shade ice is slightly light;
  Cthulhu death runs around ~55 fps on hardware).

License and credits
-------------------
AGPL-3.0-or-later. SOTN Ultimate and sotn-decomp are by their respective
authors; PsyZ is MIT. See LICENSE and NOTICE.md. This is an unofficial,
non-commercial homebrew port; you must own your own copy of the game.
Source code and issue tracker: https://github.com/Alonso1398/sotn_3ds
