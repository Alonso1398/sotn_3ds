# Pause menu (Richter / the Marias) and the v1.5 pause regressions

Covers: the native charmenu, the pause/resume failures seen on the v1.5 builds,
the text explosion and the white-squares regression. Written 2026-12-15 after
backing out every unverified change; the baseline is **`v15-Audio`**,
md5 `8bab2deaf2c7` (`dist/SOTN3DSGPU-v15-Audio.3dsx`, 52 patches, parity OK).

## Builds tested and what was observed (hardware)

| build | md5 | what it is | hardware result |
|---|---|---|---|
| **v15-Audio** (baseline, kept) | `8bab2deaf2c7` | tag v1.5 + `lba_us.h` from the v1.5 disc + warp guard removed + `MenuDrawImg` 0x200 sprite bound (`0055`) + native charmenu `0054` (original) + pool census. No magic restore, no 0x800 pool, no text work | music/SFX/game-over sound OK; area transitions OK; saves OK; water room fast. **Alucard & Richter pause/resume OK (fresh + loaded)**. **Saturn Maria after loading a save: pause -> cannot resume**. Alucard pause **inside a save room: cannot resume** (noticed later). Text garbled as always. No white fades/squares. |
| v15-State | `71563836480c` | Audio + `MAX_SPRT_COUNT` 0x800 globally (`0057`) + charmenu magic restore in `ModCharMenuInit` (`0054` updated) + `STATE` trace | reported: Saturn Maria pause "seems to work now?"; garbled text; Alucard equipment screen "super garbled / explosion"; enemy names kanji-ish; money labels wrong; **white squares**; **white fades** on title<->gameplay; later "pause issues again"; texture trace: `novictim` 2600/s, `tex=200`, `evict=fulls=120/s`, `free` 1.5 MB |
| v15-Krom2 | `f2cc3e8767c9` | State + `Krom2RawAdd` from PSP font tables + un-stub `func_800F98AC/99B8` (`0058`) | same as State; text worse (kanji everywhere) - tables at those offsets are kanji, not latin/hiragana |
| v15-Audio-Maria | `682f2530c524` | Audio + magic restore + `STATE` trace (NO 0x800) | **"maria pause and alucard pause in save rooms isn't working, like no changes applied"** |
| v15-Audio-Maria2 | `384b7c578938` | Audio + magic restore + `STATE` + 0x800 struct but cap 0x200 except when `MOD_IN_CHAR_MENU()` | **text explosion + white fade came back; Maria pause still not fixed** |

## What is actually established (not theory)

1. **The text explosion and the white fade / white squares go together and
   come from drawing the 12x16 text sprites untruncated.**
   - The 12x16 glyph page (VRAM page 6/7) is never uploaded on this port:
     `func_800F98AC`/`func_800F99B8` are `VERSION_PC` stubs (they build the
     page from PS1-BIOS `Krom2RawAdd`), so text drawn through `func_800F66BC`
     samples garbage (docs/TEXT_RENDERING_RESEARCH.md).
   - `MenuDrawImg`'s 0x200 bound (`0055`) silently drops those sprites past 512.
     With the pool enlarged (State: globally; Maria2: for the char menu's own
     sprites) more of those garbage sprites are drawn -> "explosion".
   - And the texture trace on State shows the consequence: `keys` grew
     830 -> ~1137, `tex=200`, `evict=fulls=120/s`, `novictim` 2600/s (the
     renderer's all-white "no victim" fallback) -> white squares, white
     transitions, and the lag. **Raising `MAX_SPRT_COUNT` is the trigger, not
     the fix**; the cache must stay within its 200 entries.
2. **The magic restore alone does not fix Saturn Maria's pause.** Audio-Maria
   had it and the user saw no difference. Note `MENU_STEP_EXIT_5` clears the
   blob magic on every menu exit and `ModCharMenuInit` is the only place that
   can put it back on the 3DS (`MOD_CHARMENU_BLOB` is the static
   `g_Sotn3dsCharMenuBlob`); without the restore, the second pause in a session
   has `MOD_CHARMENU_OK() == false` and the charmenu's draw calls are skipped -
   that part is real (from reading the code) but it is not the whole of the
   "Saturn Maria after load" failure.
3. **The only build where Saturn Maria's pause was reported as working is
   v15-State**, which had *both* the magic restore and the 0x800 pool - i.e.
   her menu was being drawn (untruncated) at the price of the explosion/thrash.
   That is one observation on a build with several changes at once; it has
   **not** been reproduced cleanly since (Maria2 had both by construction and
   the user reported it still broken, with the explosion). Treat "Maria pause
   works" as *unconfirmed* until reproduced on a build without the cache-thrash
   side effects.
4. **Alucard's pause failing inside save rooms is a separate bug**, present on
   the Audio baseline. It is not the charmenu (Alucard never uses it) and not
   the magic. The menu exit chain ends on two waits:
   ```
   MENU_STEP_EXIT_12:  if (!CdSoundCommandQueueEmpty()) break;
   MENU_STEP_EXIT_13:  if (!func_80133950()) break;      // !D_8013980C
   ```
   (`D_8013980C` is set by `PlaySfx(0x10/0x11)` and cleared when the XA bgm
   state allows - save rooms play the save-room track, a different path). The
   `STATE eng=.. menu=..` trace (perf.txt) on the Audio baseline will say which
   step stalls.

## What changed in this session, in order, and why each was reverted

- `4f2c790` native charmenu integration (`0053` de-static DRA symbols,
  `0054` point the blob at compiled-in code, `lba_char_sd.c`) - kept, in the
  Audio baseline.
- `2f764a9` blocked-warp guard (`0044` + psyz `0015`): blocked walking between
  areas; removed at the user's request (warehouse: `0015-module-registry`).
- `3c819c3` `lba_us.h` regenerated from the v1.5 disc (`0056`,
  `tools/gen_lba_us.py`): fixed mid-track music + missing SFX + game-over sound.
- `9b13427` pause hang fix (`MenuDrawImg` 0x200 bound, `0055`): fixed the black
  screen / `DispatchPackets` walk past `__bss_end__`.
- `3dde35f` + `5ba8c50` (State): 0x800 pool (`0057`), magic restore, `STATE`
  trace -> text explosion, white squares/fades, pause issues. Reverted.
- `a5d4fa0` Krom2 (`0058`): table offsets read kanji (this disc's PS.ELF does
  not match the decomp's `assets.pspeu.yaml` layout). Reverted.
- `f4aa959` Audio + magic + STATE trace: no effect on Maria pause. (no artifact
  kept)
- `711a7bb` Audio + magic + STATE + 0x800 only inside the char menu: explosion
  and white fade returned, Maria pause still broken. Reverted.
- `413dc43` back to the Audio baseline. NOTE: that revert was incomplete
  (`git checkout <old> -- patches/` does not delete files added after it, so
  `0057` stayed and the tree rebuilt as the bad Pool build `05366ba58ed0`);
  fixed afterwards: `0057` deleted, tree rebuilt, md5 `8bab2deaf2c7` verified.

## State of the tree

- `patches/sotn-ultimate/`: 52 patches, ends at `0056`; `0057`/`0058` removed.
- `build/upstream`: v1.5 + those 52 patches, `MAX_SPRT_COUNT` 0x200,
  `menu_mod_charmenu.h` without the magic restore, no Krom2.
- `dist/SOTN3DSGPU-v15-Audio.3dsx` = md5 `8bab2deaf2c7` (the known-good build).
- `tools/verify_patches.sh`: PARITY OK (52 patches).

## Next steps (in order, one change at a time, each on its own build)

1. **Diagnose Alucard save-room pause** on the Audio baseline + `STATE` trace
   only (no pool/magic change): reproduce with perf.txt, read the last
   `STATE eng=2 menu=..` line (12 vs 13) -> fix that wait.
2. **Saturn Maria pause**: reproduce on the Audio baseline with `STATE` trace
   only and record the trace (does the engine reach `eng=2 menu=16`, does it
   exit through 13->14?), then decide: is it the magic, the sprite count, an
   exit step, or `ModCharSwapLoad`? Only after the trace says so should the
   fix be written - not guessed again.
3. Text: still open (12x16 page never uploaded). Fix that (own bitmap font or
   matching PSP build) *before* any sprite-pool change, since the pool change
   only exposes the broken text further.

## RESOLVED (2026-12-15): save-room / objGfxId-0 pause resume (`0057`)

Hardware `STUCK6` trace on both failures: `pending=1 mask=1 firstkind=255
firstxy=0 cdstep=0` - a queued gfx load with kind 255, which is not a valid
GfxBankKind.

- `MENU_STEP_EXIT_5` calls `LoadGfxAsync(D_80097904)`. In rooms with
  `objGfxId == 0` (save rooms, the room tested for Maria) `D_80097904 == 0`, so
  that is `LoadGfxAsync(0)` -> `g_GfxSharedBank[0]` = `D_800A3848 = {
  GFX_TERMINATE() }`, the empty bank.
- `LoadGfxAsync` skipped it with `if (gfxBank->kind == -1) return;`, but
  `GfxBankKind` is a **one-byte enum on ARM**: the 0xFFFFFFFF terminator word
  reads as 0xFF (255) and `255 == -1` is false. The empty bank was queued with
  kind 255.
- `LoadPendingGfx`'s switch has no case for 255 -> never cleared ->
  `func_800EB720()` stays true -> `MENU_STEP_EXIT_6` waits forever.

Fix (`patches/sotn-ultimate/0057-loadgfx-terminator-guard.patch`):
`if ((u32)gfxBank->kind > (u32)GFX_BANK_COMPRESSED) return;` in `LoadGfxAsync`
(`src/dra/4AEA4.c`). Verified on hardware: Alucard pause in save rooms and
Saturn Maria pause (same room) both resume.

Then the charmenu magic restore (`0054`, `ModCharMenuInit` sets
`MOD_CHARMENU_MAGIC` every time the menu opens) was re-applied on top: her/
Richter's pause menu draws its (still garbled, 12x16 text) content again
instead of blank. It was never the cause of the pause stall.

Promoted as the **v1.5 stable**: `dist/SOTN3DSGPU.3dsx`
md5 `21d6a5ec3619` (Audio baseline + `0057` + magic restore + STATE/STUCK6
traces). Open known issues: garbled text (docs/TEXT_RENDERING_RESEARCH.md),
black title/logo screens, unlinked boss overlays.
