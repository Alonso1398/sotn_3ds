# Patches

Changes to the pinned upstream trees live here as ordinary `git apply` patches.
`tools/bootstrap.py` applies them in sorted filename order.

```
patches/
  sotn-ultimate/   applied to the root of the sotn-ultimate checkout
  psyz/            applied to build/upstream/tools/psyz
```

## Conventions

- Filename: `NNNN-short-description.patch` (`0001-...`, `0002-...`).
- Generate with `git diff --no-prefix`? No: use standard `git diff` / `git
  format-patch` output with `a/` and `b/` prefixes; `git apply` expects them.
- Keep each patch to one concern.
- Add a short header to the patch body explaining why the change exists.
- Never put game data in a patch.
- Update `docs/PROVENANCE.md` if a patch changes licensing or attribution.
- Re-run `python tools/bootstrap.py --clean` after changing a patch and verify
  the PC baseline.

The directories are empty in the scaffold: the first real patch will be the
PsyZ `PLATFORM_3DS` backend.
