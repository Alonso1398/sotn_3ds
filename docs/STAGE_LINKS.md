# Stage links audit (room transitions)

Generated from `RoomTeleport D_800A245C[]` (`src/dra/5087C.c`) against the
stages linked in `port/3ds/CMakeLists.txt`. Each row is a teleport the game
can take; a destination that is not linked fails silently (the module cannot
open, so `g_api.o` keeps the previous stage and the player stays put).

Entries in the table: **136**. Linked stages: **24** 
(ARE, CAT, CEN, CHI, DAI, DRE, LIB, MAD, NO0, NO2, NO3, NO4, NP3, NZ0, RCEN, RCHI, RNO0, RNO2, RNZ0, RTOP, RWRP, SEL, ST0, WRP).
Inbound teleports to **unlinked** stages: **52**.

## Missing destinations, by number of connections into them

| destination | inbound | from | data available |
|---|---|---|---|
| **NO1** | 9 | NO0#2, LIB#6, NZ1#10, WRP#29, NO0#63, RBO4#78, RBO4#79, BO4#107, BO4#108 | NO gen/layers.h, NO tilemaps  (decomp gap) |
| **TOP** | 5 | NZ1#9, WRP#28, DAI#36, ?-1#38, TOP#44 | gen/layers.h + 11 tilemaps + palette_def.h  (complete) |
| **BO2** | 4 | ?37#92, ?37#93, ARE#115, ARE#116 | boss overlay: no PC wrapper yet |
| **BO4** | 4 | NO1#72, ?33#80, ?33#81, NO1#109 | boss overlay: no PC wrapper yet |
| **BO5** | 4 | ?41#76, ?41#77, DAI#105, DAI#106 | boss overlay: no PC wrapper yet |
| **NZ1** | 4 | NO1#43, TOP#45, NZ1#129, ?45#131 | gen/layers.h + 22 tilemaps; NO palette_def.h |
| **BO0** | 3 | ?42#122, ?42#123, NO2#126 | boss overlay: no PC wrapper yet |
| **BO1** | 3 | ?44#97, ?44#98, CAT#119 | boss overlay: no PC wrapper yet |
| **BO3** | 3 | ?38#84, ?38#85, NO4#112 | boss overlay: no PC wrapper yet |
| **BO6** | 3 | ?-1#8, ?40#73, TOP#102 | boss overlay: no PC wrapper yet |
| **BO7** | 3 | ?35#67, CHI#88, CHI#89 | boss overlay: no PC wrapper yet |
| **MOD_GDN** | 3 | NP3#132, WRP#134, NO3#135 | complete in mods/sotn-ultimate/src/garden/gdn (26 .c) |
| **MAR** | 2 | ?36#70, NO0#101 | boss overlay (Maria fight) |
| **?-1** | 1 | TOP#37 | ? |
| **TE1** | 1 | NO0#127 | ? |

## Suggested batches (cheapest + most-hit first)

1. **NZ1 + RNO1 + RNZ1** - 9 connections; layers and tilemaps present, only
   `gen/palette_def.h` is missing (the port derives CLUTs from the mod's
   native tables, so this may not even be needed - try it first).
2. **TOP, RCAT, RLIB** - 8 connections with complete gen data.
3. **MOD_GDN / MOD_RGDN / PRS** - the mod's new areas (26 .c each, own `gen/`
   with layers.h + tilemaps); they need a `src/st/<name>` wrapper and the
   module registry entry.
4. **RNO4 / RNO3** - 62/43 tilemaps; blocked on the `s16**` vs
   `SpriteParts*` sprite/palette type wiring.
5. **Boss overlays BO0-BO7, MAR** - ~22 connections; no PC wrappers yet.
6. **NO1, TEK, RARE, RDAI** - hard blocked: no `gen/layers.h` nor tilemaps
   (decomp gap). NO1 alone has 9 connections, so it is the biggest single
   win once the data exists.

## Notes

- `?NN` sources are teleports whose `unk6` stage field is a raw priority
  rather than a stage id (the boss/dialog warps); harmless, kept as-is.
- The mod's warp rooms use params 0x40/0x41 with `zPriority` as the teleport
  index; `IsWarpRoom()` accepts both the retail (`tilesetId 1`) and mod
  (`0xFF`) markers.

