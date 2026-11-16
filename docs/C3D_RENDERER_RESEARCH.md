# C3D renderer research: why direct rendering is wrong

No renderer code was changed for this note. Sources are in `build/upstream`.

## What the game actually does

`src/dra/42398.c`:

- `SetStageDisplayBuffer()` sets:
  - buffer 0: draw `(0,0)`, display `(256,0)`
  - buffer 1: draw `(256,0)`, display `(0,0)`
- `MainGame()` alternates `g_CurrentBuffer = g_CurrentBuffer->next` every frame.
- It renders the tilemap, entities and primitives into `g_CurrentBuffer->ot`.
- It then calls:

```c
PutDrawEnv(&g_CurrentBuffer->draw);
PutDispEnv(&g_CurrentBuffer->disp);
DrawOTag(g_CurrentOT);
```

So the image being displayed is **the other framebuffer**, not the framebuffer
currently being drawn. The software backend models that by rasterizing into the
PS1 VRAM and presenting `g_3ds_disp_x/y`.

## Tilemap path

`src/dra/4CE2C.c` `RenderTilemap()`:

- builds `SPRT_16` tile sprites (`0x7C`, 16x16)
- groups them by adding `DR_MODE`/`0xE1` packets that set the texture page
- uses `g_Vram` texture pages and CLUTs
- `func_800E34DC()` sets the visible clip to y=20..226

The primitive trace confirms that C3D receives the same `SPRT_16` packets,
`tpage`, `clut`, UVs and positions as software.

## Loads and VRAM operations

- `src/dra/4AEA4.c` `LoadPendingGfx()` decompresses/updates graphics pages after
  VSync, before the next frame's rendering.
- `src/dra/game_handlers.c` uses `MoveImage` at stage load and game-over.
- `LoadImage`, `StoreImage` and `MoveImage` mutate PS1 VRAM; they do not draw
  primitives.

## Consequence for C3D

The direct C3D path draws the **current frame's primitives directly to the top
screen**. It does not reproduce:

- the draw/display buffer swap
- the other framebuffer's contents
- VRAM-to-VRAM `MoveImage`
- destination VRAM/mask state
- framebuffer persistence between frames

That is enough to produce a patchwork even when every primitive's texture,
UV and position is correct. The trace matching proves the selection/parser is
not the fault.

## Why the off-screen attempts froze

- `C3D_RenderTargetCreateFromTex` requires a **VRAM** texture; a linear
  `C3D_TexInit` texture failed.
- With `C3D_TexInitVRAM`, rendering to that target froze, with or without
  `C3D_FrameSplit`.
- Rendering to `C3D_RenderTargetCreate` and copying via
  `C3D_SyncDisplayTransfer` also froze.

So citro3d render-target textures are not usable here without a different
presentation setup. Do not retry the same API pattern.

## Candidate next tests (data before code)

1. Log `g_3ds_disp_x` alongside the primitive trace. If the current draw buffer
   and displayed buffer differ, the direct path is showing the wrong buffer.
2. Force a single-buffer display/draw setup temporarily (draw and display the
   same area) and see whether the patchwork changes. This isolates the
   double-buffer semantics without an off-screen target.
3. Test whether the game relies on framebuffer persistence: do not clear the
   top target each frame for one build and compare.
4. Only after those results choose between a different presentation design or
   keeping the software renderer for correctness.
