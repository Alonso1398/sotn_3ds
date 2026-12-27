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
  are now drawn only when `perf.txt` enables perf tracing.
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
    "display_mode": "4:3"
  }
}
```

The runtime code is `port/3ds/source/3ds_settings.c` / `.h`:

- `Sotn3dsSettingsLoad()` runs once in `Sotn3dsGpuInit()`.
- `Sotn3dsSettingsSetDisplayMode()` updates only the `display_mode` value and
  preserves the rest of the builder-generated JSON (schema, title, disc hash,
  features, installed_at) byte-for-byte.
- If `sotn3ds.cfg` is missing, a minimal settings-only JSON is created.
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
- Host test of `3ds_settings.c`: update-in-place, initial insert, missing file
  and `{}` cases all produced valid JSON.
- Hardware: bottom tabs/touch, the `No stretch` + Ultimate `Full` menu
  rendering, always-native 384-wide menus, and the Classic Screen + No stretch
  background-tile fix (integer native-fit centering) were all confirmed by the
  user on 2026-12-26. Promoted and merged into `develop`.
- Wide mode (Phase 1A): Azahar proof on NO3 (Entrance) and TOP (Castle Keep)
  shows the full 400-wide scene at 1:1; hardware test pending.
