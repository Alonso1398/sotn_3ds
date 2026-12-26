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

## Display modes (Phase 0)

The `Settings -> Display -> Aspect` row currently offers:

| Mode | Mapping |
|---|---|
| `4:3` (default) | `256x240` stage frame -> `320x240` centered in the `400x240` top screen (40 px black pillars each side). This is the previous `FIT` behavior. |
| `No stretch` | `256x240` stage frame centered 1:1 in the `400x240` top screen (72 px pillars each side). Menus up to 400 px (e.g. 384-wide menus) are centered 1:1 too; 512-wide title screens still fall back to the 4:3 fit for now. |

These two modes are renderer-only scaling changes and apply immediately on
touch. Planned later modes: `Stretch` and the real `Wide (400x240)` native
wide view (extra 72 game pixels each side with camera/culling/HUD support),
which will need a safe room reload or next-room application.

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
- Simulated touch on the `4:3` button switched the running mode and rewrote
  `sotn3ds.cfg` while preserving all builder metadata.
- Host test of `3ds_settings.c`: update-in-place, initial insert, missing file
  and `{}` cases all produced valid JSON.
- Hardware confirmation pending (feature branch; not merged to `develop`).
