# C3D milestone 1 findings

Test: `dist/SOTN3DSC3DCompare.3dsx`

- Left/reference: a 128x128 checker packed by `tex3ds` (known-good).
- Comparison: the same pixels tiled by `ps1_tile_rgba8`.

Result: the static `tex3ds` texture and the dynamic texture are
**identical**. Therefore the dynamic tiler is correct.

However, both show the same wrong corner colors:

- expected blue top-left appears olive/yellow
- expected yellow bottom-right appears blue
- expected magenta/cyan corners are close but not exact

This rules out our tiler and points at the **C3D texture format /
sampling / texenv state**, not the PS1 page conversion.

Host-side check already confirmed that our forward Morton swizzle matches
`tex3ds` raw bytes after its 4-byte header.

## Next isolation

Draw the *same* static texture with:

1. C2D (`C2D_DrawImage`) — known-good path
2. C3D shader/texenv — current path

If C2D is correct and C3D is wrong, the issue is C3D texture format/UV/
texenv setup. If both are wrong, the texture data itself is wrong.
