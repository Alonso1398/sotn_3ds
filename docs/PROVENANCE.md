# Provenance and licensing

## This repository

The port code, backend, builder and documentation are licensed under the
**GNU Affero General Public License v3.0 or later** (`AGPL-3.0-or-later`), the
same licence as the decompilation and SOTN Ultimate. See [`LICENSE`](../LICENSE).

## Upstreams

| Project | Revision | Licence | How it is used |
|---|---|---|---|
| [renanbianchi/sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) | `22a9c6d68fd63a5fe938c3704262e012a79e584b` (v1.4) | AGPL-3.0-or-later | Primary game source tree; fetched by `tools/bootstrap.py`, never vendored |
| [Xeeynamo/sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) | `233977669b5e118e8e73d2493a206b0235133858` (reference) | AGPL-3.0-or-later | Upstream decompilation; the base of sotn-ultimate |
| [Xeeynamo/psyz](https://github.com/Xeeynamo/psyz) | `b52003e55c0d1b20719e984dd19bd4d760eeb14a` (pinned by sotn-ultimate) | MIT | PSY-Q replacement runtime |
| PSY-Q 4.7 decompilation (inside PsyZ) | as pinned by PsyZ | see PsyZ's `decomp/` notices | Matching PSY-Q library code |
| devkitPro / libctru / citro2d / citro3d | toolchain | zlib / MIT-style | 3DS platform |

The exact pins live in [`upstream.lock`](../upstream.lock).

## Reference-only prior art

These projects were studied for behaviour and implementation notes. They are
**not vendored** and **no code is copied** from them:

| Project | Licence | Why it is reference-only |
|---|---|---|
| [randygil/SymphonyRecomp-3DS](https://github.com/randygil/SymphonyRecomp-3DS) | **none declared** | All rights reserved by default; the repository has no licence file. We do not copy its host, renderer or build code. |
| [BlackLabelHQ/SymphonyRecomp](https://github.com/BlackLabelHQ/SymphonyRecomp) | **none declared** | Same reason. |
| [aledsrocha/sotn-dsi](https://github.com/aledsrocha/sotn-dsi) | see repo | The repository is only a README/licence placeholder at the time of writing. |
| [davidmonterocrespo24/sotn-decomp (ESP32 fork)](https://github.com/davidmonterocrespo24/sotn-decomp) | AGPL-3.0-or-later | Studied for the static-overlay and software-renderer approach; if we reuse code, we will do so under the AGPL and attribute it. |

If you are the author of one of the unlicensed projects and want to grant a
licence, please open an issue. Until then, the clean-room rule stands: read for
understanding, write our own implementation.

## Build toolchain

The reproducible Ultimate build (`tools/ultimate_pipeline.sh`) uses the
project's own Dockerfile as a base image and adds:

| Component | Licence | Use |
|---|---|---|
| Ubuntu 24.04 base + apt packages | various free licences | MIPS cross toolchain, Go, Rust, Python |
| [emsdk](https://github.com/emscripten-core/emsdk) 4.0.10 | MIT / LLVM | builds the WebAssembly audio core |
| [FFmpeg](https://ffmpeg.org) 7.1.1 | LGPL-2.1-or-later | ATRAC3/PCM decoding in the audio core |
| Node.js 22 | MIT | the mod's TypeScript generators |

The Docker images are development tools and are not part of a game release.
The FFmpeg configuration is in
`mods/sotn-ultimate/tools/builder/native/build.sh` (from the upstream mod).

## Game data policy

**No game data is included in this repository, in releases, or in CI
artifacts.** That includes disc images, extracted files, textures, sprites,
audio, scripts, fonts and saves.

- `.gitignore` excludes `*.bin`, `*.cue`, `*.iso`, `*.chd`, extracted asset
  folders, build outputs, `.cia`/`.3dsx` and saves.
- The `builder/` tool reads the user's own `.bin` locally and writes it to the
  user's own SD card. It does not upload anything and does not embed game data
  in the repository.
- CI builds code and tools only. A release archive may contain our compiled
  application, but never the game's assets.

The builder recognises known disc images by MD5 for safety and UX. A hash is
not game data and does not reconstruct the disc.

## Known disc hashes

| Image | MD5 | Size |
|---|---|---|
| SOTN Ultimate v1.4 PS1 Track 1 | `901d74656aedbd8da3050d6a3716f32f` | 704,762,688 |
| Retail US PS1 Track 1 (SLUS-00067) | `acbb3a2e4a8f865f363dc06df147afa2` | 538,655,040 |
| Saturn JP Track 1 (T-9527G) | `32f037579707e192320db6e8f24ef571` | — |
| PSP Dracula X Chronicles USA ISO | `9734bc89f4956324c28df897e25f1a71` | — |

These hashes come from the SOTN Ultimate release notes and from the user's own
locally dumped files. They are used only to identify an image.

## Local reference artifact

The original `builder.html` (the Ultimate release's in-browser disc builder) is
a 12 MB generated artifact. It is kept locally for reference and is ignored by
git. It is not part of this project's source and is not redistributed here.
