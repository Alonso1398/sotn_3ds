# 3DS bottom-screen tabs and settings

This document covers the 3DS-local settings UI added on
`feature/3ds-settings-wide` (Phase 0 of the widescreen work).

## Design

The bottom screen has a tab strip at the top:

```text
+----------------------------------+
| MAP | SETTINGS | ...             | 24 px
+----------------------------------+
| tab content (216 px high)        |
+----------------------------------+
```

- `MAP` is the default tab. The minimap is a 320x216 window into the
  320x320 blueprint below the tab strip; the player marker is drawn at the same
  relative position.
- `SETTINGS` is intentionally a general-purpose page, not just "Display", so
  future 3DS settings can be added without a new screen.
- Tabs are data-driven in `port/3ds/source/c3d_rasterizer.c`:
  `bottom_tab_labels[]`, `enum BottomTab`, `bottom_tab_width()`,
  `bottom_tab_at()`, `draw_bottom_tabs()`, plus per-tab draw/touch handling in
  `draw_bottom_settings()` / `bottom_ui_touch()`. To add a tab, append its
  enum/label entry and add its drawing + touch branch.
- The old debug `FIT / 1:1` bottom-right touch target is gone. The FPS digits
  on the bottom-left of the `MAP` tab are controlled by the `FPS COUNTER`
  setting on the `SETTINGS` tab (`settings.show_fps`), independently of the
  `perf.txt` performance-logging switch. Enabling the counter does not write
  logs or turn on per-frame `PERF*` timing instrumentation.
- No placeholder footer text is drawn on the Settings page. The blank area is
  reserved for future options/tabs.

## Display modes (Phase 0)

The `Settings -> Display -> Aspect` row currently offers:

| Mode | Mapping |
|---|---|
| `4:3` (default) | `256x240` stage frame -> `320x240` centered in the `400x240` top screen (40 px black pillars each side). This is the previous `FIT` behavior. |
| `No stretch` | `256x240` stage frame centered 1:1 in the `400x240` top screen (72 px pillars each side). |
| `Wide` (experimental) | Gameplay stage rendered at native `400x240` with `72` extra game pixels each side (`g_WideX=72`); menus remain native. Initial Phase 1A proof; see `docs/3DS_WIDESCREEN_400.md`. |

The first two modes are renderer-only scaling changes and apply immediately
on touch. `Wide` is the Phase 1A native-wide proof (camera/tile/entity core);
HUD edge anchoring, narrow-room edge fill and safer live toggling are still
being polished. `Stretch` remains a later option.

### FPS counter

Below the aspect controls, the Settings tab has an **FPS COUNTER** row with an
`OFF` / `ON` toggle (default `OFF`, persisted in `settings.show_fps`). When
enabled, the two/three-digit FPS readout is drawn at the bottom-left of the
`MAP` tab. `perf.txt` remains solely the perf-logging/measurement switch;
setting the counter ON does not enable `PERF*` traces, timing brackets or SD
writes, so the displayed rate is not perturbed by diagnostic logging.

Native-fit offsets are always integer pixels. Classic Screen clips gameplay to
207 rows (`y=20..226`); centering an odd height with a 0.5 px offset put
abutting background tiles on half-pixel boundaries, causing tile seams/glitches
under No stretch. Integer centering keeps the tilemap pixel-aligned.

### Menus always render natively

384-wide menu frames (`DISP_MENU_W`: pause menu, file/player select, options,
endings/credits) are **always** rendered centered 1:1 at `384x240` in the
`400x240` top screen (8 px side pillars, full height), independent of the
selected gameplay display mode. The old 4:3 scaling squeezed 384 px menus into
320 px horizontally, which made them look wrong.

The 384x240 menu clip is also always the full 240 rows, independent of the
Ultimate `Screen: Classic/Full` option:
`patches/sotn-ultimate/0025-v16-3ds-menu-full-clip.patch` sets the DRA
`SetMenuDisplayBuffer` clip to `y=0, h=0xF0` (and `y=0x100` for the second
buffer) under `SOTN3DS`. File/player-select already uses a 240-row clip.
512-wide title frames do not fit 1:1 and keep the 4:3 fit fallback for now.

Stereo 3D is not a settings row: it remains controlled by the hardware 3D
slider.

## Persistence (`sotn3ds.cfg`)

3DS-local settings live in the `settings` object of
`sdmc:/3ds/SOTN3DS/sotn3ds.cfg`:

```json
{
  "settings": {
    "display_mode": "4:3",
    "show_fps": false
  }
}
```

The runtime code is `port/3ds/source/3ds_settings.c` / `.h`:

- `Sotn3dsSettingsLoad()` runs once in `Sotn3dsGpuInit()`.
- `Sotn3dsSettingsSetDisplayMode()` / `Sotn3dsSettingsSetShowFps()` update
  only the keys inside the `settings` object and preserve the rest of the
  builder-generated JSON (schema, title, disc hash, features, installed_at)
  and any unknown settings keys byte-for-byte; missing keys are inserted.
- If `sotn3ds.cfg` is missing, a minimal settings-only JSON is created.
- `perf.txt` is independent: it still enables `PERF*` logging and perf timing
  brackets, and never controls the FPS counter visibility.
- Display settings are platform preferences, not game/mod save flags; they do
  not touch `g_CastleFlags` or the PS1 save files.
- The writer uses a temp file and rename with a direct-write fallback for FAT
  filesystems.

## Validation

- Azahar: `Map` tab with 4:3 stage; `Settings` tab with `No stretch` selected
  and the pixel-perfect top-screen mapping; normal boot reaches SEL.
- Azahar pause-menu test with default 4:3 display and default Classic Screen:
  the 384x240 pause menu uses the full top-screen area centered 1:1 with full
  240-row clip.
- Simulated touch on the `4:3` button switched the running mode and rewrote
  `sotn3ds.cfg` while preserving all builder metadata.
- Host test of `3ds_settings.c`: update-in-place, initial insert, missing file,
  missing `settings` object, `{}` and unknown-key preservation all produced
  valid JSON; toggling `show_fps` and `display_mode` together loads back
  correctly.
- Azahar: with `perf.txt` absent and `settings.show_fps = true`, the FPS digits
  render on the bottom-left of the `MAP` tab (verified in WIDE mode); with the
  default/absent setting they stay hidden.
- Hardware: bottom tabs/touch, the `No stretch` + Ultimate `Full` menu
  rendering, always-native 384-wide menus, and the Classic Screen + No stretch
  background-tile fix (integer native-fit centering) were all confirmed by the
  user on 2026-12-26. Promoted and merged into `develop`.
- Wide mode: verified in Azahar on NO3 (Entrance) and TOP (Castle Keep), and
  the full wide-view experience (including the Settings aspect controls, map
  fade/darkening, FPS COUNTER setting and wide polish fixes) was
  hardware-confirmed by the user; merged into `develop`.
