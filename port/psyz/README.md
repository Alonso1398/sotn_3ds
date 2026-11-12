# PsyZ 3DS backend patches

PsyZ is the PSY-Q replacement used by the PC target. It already has a portable
software rasterizer and a clean platform split (`src/platform/` with SDL3,
PSP, iOS and web backends). We add a `PLATFORM_3DS` backend rather than forking
the whole SDK.

## Planned patches

| Patch | What it does |
|---|---|
| `0001-platform-3ds.patch` | Adds `src/platform/3ds/` and `PLATFORM_3DS` to CMake |
| `0002-module-static.patch` | Adds a static module registry for `Psyz_ModuleOpen` |
| `0003-video-present.patch` | Exposes the software rasterizer's VRAM and present hook |
| `0004-audio-ndsp.patch` | Routes the SPU mixer to a platform audio callback |
| `0005-disc-iso9660.patch` | Routes CD/file reads to the 3DS ISO9660 reader |
| `0006-input-3ds.patch` | Maps libctru hid input to the PS1 pad |

The patches are applied by `tools/bootstrap.py` after the pinned PsyZ submodule
is checked out. They are ordinary `git apply` patches, reviewed and tested
against the pinned commit. If a change is useful upstream, it should be sent to
PsyZ separately; this directory only carries what the 3DS port needs.

## Why patch instead of fork?

- The pin stays explicit in `upstream.lock`.
- The diff is small and reviewable.
- Updating PsyZ is a matter of rebasing the patches, not merging a long-lived
  fork.

If the 3DS backend grows large enough that patches become unwieldy, we will
switch to a pinned fork and record that decision here.
