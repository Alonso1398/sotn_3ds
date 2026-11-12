# Controls

The port targets the **New 3DS / New 2DS XL**. The New-only ZL/ZR buttons are
what make a faithful PS1 layout possible: they map to L2/R2 without stealing
touch-screen space.

## Gameplay

| 3DS input | PlayStation input | Notes |
|---|---|---|
| D-Pad | D-Pad | Native movement |
| Circle Pad | D-Pad | Converted to digital with a dead zone; can be disabled |
| B | Cross | Jump |
| A | Circle | Confirm / attack |
| Y | Square | Attack / item |
| X | Triangle | Back / map |
| L | L1 | |
| R | R1 | |
| **ZL** | **L2** | New 3DS only |
| **ZR** | **R2** | New 3DS only |
| START | START | Pause |
| SELECT | SELECT | Map / options |
| Touch screen | — | Map interaction (iteration 2) |
| 3D slider | — | Stereoscopic depth (iteration 2) |

The mapping follows the game's own menu conventions, so the confirm/cancel
buttons match what the game shows on screen. A future remap screen will let
players swap A/B and X/Y.

## Bottom screen (iteration 2)

| Gesture | Action |
|---|---|
| Drag | Pan the map |
| Pinch / zoom buttons | Zoom |
| Tap a room | Show its name and completion state |
| Tap the castle icon | Toggle normal / inverted castle |
| Tap the map mode button | Cycle: full map / current area / off |

The bottom screen is optional; if the map is off, it can show a simple status
panel (HP, MP, current relic, FPS).

## Debug / development

| Input | Action |
|---|---|
| SELECT + START | Toggle the performance overlay |
| L + R + START | Open the developer menu (builds with `SOTN3DS_DEBUG`) |

The developer menu is compiled out of release builds.

## Emulator

On Azahar, map the New 3DS ZL/ZR buttons to your keyboard/gamepad L2/R2. The
Circle Pad is optional; the D-Pad is sufficient.
