# Primitive trace builds

Two debug-only builds log the first 320 PS1 primitives to SD so the software
and C3D paths can be diffed without guessing:

```
dist/SOTN3DSTrace.3dsx      software renderer + trace
dist/SOTN3DSGPUTrace.3dsx   C3D renderer + trace
```

Both boot the same game normally. Run the **same room** with each build, then
copy:

```
sdmc:/3ds/SOTN3DS/prim_soft.log
sdmc:/3ds/SOTN3DS/prim_c3d.log
```

Format:

```
P <index> <code> <kind> tp=<tpage> cl=<clut> n=<vertex count>
  x,y,u,v ... [wh=<w>,<h>]
  area=<x0,y0,x1,y1> off=<x,y> grid=<source,target>
  win=<mask_x,mask_y,off_x,off_y>
```

`kind` is `T` triangle, `Q` quad, or `S` sprite. The trace stops after 320
primitives to keep the log small.

Builds are produced with:

```sh
cmake -B build/upstream/build/3ds-trace -S build/upstream/port/3ds \
  -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake \
  -DSOTN3DS_TRACE_PRIMS=ON
cmake --build build/upstream/build/3ds-trace --parallel 8

cmake -B build/upstream/build/3ds-gpu-trace -S build/upstream/port/3ds \
  -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake \
  -DSOTN3DS_GPU=ON -DSOTN3DS_TRACE_PRIMS=ON
cmake --build build/upstream/build/3ds-gpu-trace --parallel 8
```

The software trace source change lives in
`patches/psyz/0002-3ds-prim-trace.patch`; the header is
`port/3ds/source/prim_trace.h`.

Do not change renderer behavior while comparing these logs. The goal is to
determine whether the mismatch is **tile selection** (`tpage`/`clut`/UV) or
**placement/order** (positions/area/offset).
