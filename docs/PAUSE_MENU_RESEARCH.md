# Pause menu: black screen + runaway packet walk (solved)

**Symptom** (emulator, any character): pressing START in gameplay turns the
screen black and the game stops updating. Azahar's log floods with
`unmapped Read32 … at PC 0x0051278C` — `DispatchPackets` in psyz `libgpu.c` —
walking past `__bss_end__` (first bad addresses `0x01525FE4` / `0x011B4000`).

Reproduced with **Alucard** (the retail menu, not the mod's new one) and with
the mod's charmenu excluded, so it is a port bug that predates the charmenu
integration - and it makes a shareable build unusable, because the pause menu
is where saves live.

## Root cause

`g_GpuUsage.sp` is the cursor into `g_CurrentBuffer->sprite[]`; the pool is
`MAX_SPRT_COUNT = 0x200` (512) and is reset every frame at the top of DRA's
main loop (`src/dra/42398.c`). SEL's drawers already bound-check it
(`src/st/sel/318CC.c:420`, `src/dra/4DA70.c:585`) - this port added those
guards earlier for the same reason. **`MenuDrawImg()` (`src/dra/menu.c`) does
not.**

A pause-menu frame pushes the cursor past 512. Sprite index 512 is *not* a
sprite: with `GpuBuffer` laid out `{ next; …; sprite[0x200]; … }` it is exactly
the start of the **next** buffer's header. The menu writes a `SPRT` over that
header, then `AddPrim(&ot[otIdx], sp)` puts the header's address into the
ordering table. psyz's enqueue reads what it thinks is a `DR_ENV` there, takes
`len`/`code` from the overwritten `DRAWENV`, and the packet walk runs off into
unmapped memory.

Evidence, from a temporary `AddPrim` hook (weak `Sotn3dsGpuAddPrim()` in psyz
`decomp/src/libgpu/prim.c`, since reverted):

```
GPU BAD ADD #1 ot=0xcd3ab8 (ot 18) p=0xcef068 (header 0) usage dm=29 sp=512 …
GPU BAD ADD #2 ot=0xcd3ab8 (ot 18) p=0xcef080 (header 0) usage … sp=513
… #5            p=0xcef0c8                              sp=516
```

- `p` advances `0x18` per add = the sprite stride;
- `p` classifies as "header 0" = `(p - &g_GpuBuffers[0]) % sizeof(GpuBuffer) == 0`,
  i.e. **exactly one past `sprite[0x1FF]`**;
- `sp = 512 = MAX_SPRT_COUNT`, and it was a single frame's worth (the cursor is
  cleared each loop iteration, so nothing accumulates between frames).

## Fix (patch `0055-pause-menu-sprite-pool-bounds.patch`)

`MenuDrawImg()` drops the sprite when `g_GpuUsage.sp >= MAX_SPRT_COUNT`, the
same shape as the SEL guards, and calls
`Sotn3dsMenuSpriteOverflow(sp)` (a strong reference under `SOTN3DS` — a weak
one lets `--gc-sections` drop the definition, which is how the first attempt
ended up reporting nothing) so
`port/3ds/source/menu_sprite_guard.c` traces once per frame:

```
MENU sprite pool full: sp=… peak=…
```

That line is the measurement we still want from hardware: whether the menu
needs more than 512 sprites (then enlarge the pool) or whether something draws
twice (then fix that).

## Related: the LTO conflict is flaky, not gone

With the charmenu compiled in, the link intermittently fails with

```
g_ModFixedTextBytes causes a section type conflict with SEL_g_ModJpSpill in section .rodata
```

`g_ModJpSpill` is a **non-const** `u8` array put in `__attribute__((section(".rodata")))`
by the generated `src/st/sel/mod_psp_script.h` (in `src/st/sel/cutscene.c`), while
`g_ModFixedTextBytes` (`mod_dub_text.h`, `src/st/sel/2C048.c`) is `static const` in
`.rodata`; the duplicate-symbol renames (`g_ModJpSpill -> SEL_g_ModJpSpill`) keep
both alive. Whether LTO merges their sections depends on the (parallel, random)
partition, so it comes and goes between rebuilds.

The port therefore compiles `mods/sotn-ultimate/src/menu/charmenu.c`,
`src/dra/menu.c`, `source/lba_char_sd.c` and the **SEL** stage module without LTO.
None of them is a gameplay frame. (A cleaner upstream fix would be `const` on
`g_ModJpSpill` in `mods/sotn-ultimate/tools/psp_script.py`'s template.)

## Emulator note

The pause menu could not be opened from the emulator in this environment:
synthetic keyboard input no longer reaches Azahar's window, and a boot hook that
pressed START at frame 400 did not change the engine step. What *was* verified:
the build links and boots to SEL, and the guard produces no `MENU sprite pool
full` line during gameplay. The menu itself needs a hardware test.

## Still open

- Whether the menu demands >512 sprites (the trace line says).
- If it does: enlarge the pool for the 3DS build or find the duplicate draw.
- The mod's two-row charmenu (Commands/System) has not been seen drawn yet.
