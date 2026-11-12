# Supported disc inputs

The 3DS port is **not an emulator**. The game code is compiled natively from
the pinned sotn-ultimate source; the user's `.bin` supplies the game's data
files (graphics, audio, scripts, stage data, tables). That makes the input
rules different from an emulator.

## The rule

A `.bin` works if:

1. it is a supported **base** (currently SOTN Ultimate v1.4), and
2. the game **code overlays** and expected data layouts match the native build,
   and
3. the data files the native code reads are in the expected formats.

The first release is explicit about the base:

| Input | Status |
|---|---|
| SOTN Ultimate v1.4 Track 1 (`901d7465…`) | **Validated** |
| Retail US Track 1 (`acbb3a2e…`) | Recognised, but not the same code/data layout as the Ultimate native build |
| Ultimate + **data-only** randomizer | Potentially supported; needs compatibility testing |
| Randomizer that patches **code overlays** | Requires a matching native build compiled from that randomizer; the current Ultimate binary will not run it |
| Other mods | Same rules: data-only may work, code changes need a matching native build |

## Why a randomizer can work

Many randomizers only change data: item/relic locations, enemy stats, drops,
text, prices, or room contents. If they keep the same file formats and the same
overlays as the base disc, the native code will read the randomized data and
behave accordingly. In that case the port can support it without recompiling the
game for each seed.

## Why a randomizer can fail

A randomizer that patches the **overlays** (the stage/boss/weapon code), changes
struct sizes, adds new stages, or relies on new code paths has no corresponding
native implementation. The native build is fixed at compile time, so those code
changes are not executed. We would need either:

- a native build compiled from that randomizer's source, or
- a compatibility layer that implements the changed logic natively, or
- an emulator/recompiler path, which is outside this project's goals.

## How we plan to handle it

The builder extracts the user's `.bin` to the SD data tree and compares the
**code overlay hashes** against the supported native build.

1. Detect the **base** by MD5 (Ultimate v1.4, retail US, …).
2. Extract the ISO9660 tree to `sdmc:/3ds/sotn/disks/us`.
3. Compare the code overlays (DRA, stage/boss/weapon files) against the native
   build's expected hashes.
4. If the code matches and only data differs, allow the disc (data-only mode).
5. If the code differs, warn and refuse, or select a matching native variant
   if we ship one.
6. Keep the builder's known-hash list extendable so new randomizer bases can be
   added without changing the runtime.

## What we need to support a specific randomizer

- Its name/version and a link.
- The base disc it expects (retail US or Ultimate v1.4).
- Whether it patches code overlays or only data.
- A patched `.bin` (or the randomizer's source) to compare overlay hashes.
- Its save-format changes, if any.

Until then, the safe statement is: **Ultimate v1.4 data is supported; arbitrary
code-changing randomizers are not.**
