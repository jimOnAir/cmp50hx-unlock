# Stage-P Gen2 in the EFI payload — implementation notes

Written 2026-12-05. Implements the Stage-P payload item of
`docs/cmp90hx/uefi-migration-verdict.md` §"Gen2-in-UEFI architecture":
the 8-write CMP 50HX (TU102) Gen2 register policy executed inside the
Booter/V67 privileged transaction, pre-OS, behind a default-OFF gate.
Kick + retrain (Stage K) intentionally STAY IN-OS — the chain never
touches `0x8872c` and never touches config space.

Files touched (working tree, uncommitted): `unlock50x_v1.c`,
`build.sh` (comment only), this file.

## 1. What was implemented

**Table.** `u40x_stage_p_writes[]` (after `xp3g_gen2_booter_phase`,
~line 4290): 8 entries `{addr, name, mode, set, clr, mask, expect}` in
patch-04 order. The set/clr/mask/expect fields encode
`patches/cmp50hx/04-cmp50-pcie-gen2.patch` re-apply expressions and its
`policy_ok` checks 1:1:

| # | BAR0 | Reg | Written value | Readback check (patch-04 line) |
|---|------|-----|---------------|-------------------------------|
| 1 | `0x8e1b0` | XP3G_PLM0 | `0xffffffff` (ABS) | `rb == 0xffffffff` |
| 2 | `0x8841c` | PRIV_MISC_1 | `(rd \| (1<<11\|1<<13)) & ~((1<<12\|1<<14))` | bits 11,13 set; 12,14 clear (:200-203) |
| 3 | `0x8e120` | XP3G_VAL0 | `0` (ABS) | `rb == 0` |
| 4 | `0x8e110` | XP3G_OVR0 | `1` (ABS) | `rb == 1` (:200) |
| 5 | `0x88610` | VSEC_HIERARCHY | `(rd & ~(1<<12)) \| 1` | `(rb & (1\|1<<12)) == 1` (:204) |
| 6 | `0x8c2c0` | CYA_0 | `rd & ~(1<<2)` | `(rb & (1<<2)) == 0` (:205) |
| 7 | `0x8c040` | LINK_CONFIG_0 | `(rd & ~0x000C0000) \| (2<<18)` | `((rb>>18)&3) == 2` (:206) |
| 8 | `0x8c1c0` | PL_LINK_RATE | `(rd & ~0x00060000) \| 0x00040000` | `(rb & 0x00060000) == 0x00040000` (:207) |

Write 8 uses the **Turing encoding** (`0x00040000` set / `0x00060000`
mask) — NOT the GA100 whole-word `0x00240036` (rejoin16 notes), per the
verdict doc. Registers 1,2,3,4,6,7,8 come from `common/cmp50hx_regs.h`
macros; `0x88610` has no macro there yet (header covers only what the OS
binaries share) — literal, cited from patch 04:190-191.

**Executor.** `u40x_stage_p_gen2(wprMetaPhys, ucodePhys, v67Phys, band)`:
per entry — host-read `rd` (seed for RMW; reads are safe pre-OS),
compute the value, patch the V67 payload's RAM copy at the proven
parameter slots `{value @ v67Phys+0xf948, addr @ v67Phys+0xf960}`,
`wbinvd`, re-run the booter through `booter_load_tu102_direct`, then
verify `rb = mmio_read32(addr)` against the table. **Fail-closed:** any
transaction error or readback mismatch stops the chain after naming the
register (`stage-p: FAIL-CLOSED at write N (REG) ... Gen2 deferred to
the OS`) and nothing further is written — no kick, no config space, no
xp3g fallback. Full success logs
`stage-p: POLICY_OK 8/8 readbacks verified (Stage K stays in-OS)`.

**Loader choice.** Re-runs go through `booter_load_tu102_direct` — the
loader proven by the main `[9]` transaction on this silicon (TU102
Booter is BOOT_DIRECT: IMEM/DMEM port-load). Ticket 13's
`xp3g_gen2_booter_phase` calls the legacy `booter_load_v67` DMA loader
instead; that loader is the GA102-lineage path inherited from
wildflash-efi, never separately field-verified on TU102 in this repo's
logs (open risk §5).

**Call site.** `[10b]` in `efi_main` (replaces the bare
`if (is_unlocked()) xp3g_gen2_booter_phase(...);`):

- gate OFF (default compile): the `#else` branch — today's call, and
  the default binary is byte-identical to baseline (§4).
- gate ON, marker **absent**: `xp3g_gen2_booter_phase` runs unchanged.
- gate ON, marker **present**: Stage-P runs and **replaces** xp3g
  entirely, success or failure. Rationale: Stage-P's write set ⊃
  xp3g's three registers (PLM0/OVR0/VAL0), and bench matrix M1
  (verdict doc) is measured "EFI payload writes + NO kick/TLS" —
  xp3g's config-space TLS=2 + bridge retrain (issue #25's risk side)
  must not run alongside it.

## 2. Mechanism found: how SS0/SS1 ride the payload today

Explored per the task's method; the precise answer to "array-driven
tuples vs hand-encoded ROP gadgets" is **both, at two layers**:

1. **Inside `blobs/v67_payload.bin` (0xFA00, PINNED-KEEP preservation
   copy from the deleted CMP40HX-Unlock upstream): hand-encoded ROP
   frames.** Hexdump confirms hardcoded write pairs in the chain
   window: `0xffffffff @0xf95c` with `addr 0x00409650 @0xf974`
   (FEAT PLM open), `0x88888888 @0xf988` with `addr 0x00409664
   @0xf9a4` (SS0), and an SS1 pair `0x8 @0xbb20` / `0x0040966c @0xbb38`
   in the blob's second page. One booter run (the `[9]` main
   transaction, `booter_load_tu102_direct`) writes PLM+SS0+SS1 itself
   — gate4's 2026-11-13 field boot proves it (booter mbox0=0, no
   `direct_write_probe` shortcut, OS-side readback later showed
   `SS0=0x88888888 SS1=0x8`). No host write of these exists on the
   booter path (`mmio_write32(REG_FEAT_OVR_SM_SPD...)` appears only in
   the optional `direct_write_probe` shortcut).
2. **The extension point: ONE parameterized `{value,addr}` frame** at
   payload offsets `0xf948`/`0xf960`, refilled from the C side and
   re-fired per write (upstream v2.97 mechanism; adopted in this file
   by ticket 13's `xp3g_gen2_booter_phase`). Every launch idempotently
   re-latches the hardcoded SS prefix and performs one extra write from
   the slots. The blob itself stays byte-frozen (attestation manifest,
   PINNED-KEEP provenance).

So Stage-P is added exactly the way ticket 13 added its three writes:
a data-driven C table (new: with RMW seed-read + per-entry check masks
+ fail-closed) driving the same hand-encoded payload's same
parameterized slot. The payload is not regenerated.

## 3. Chain capacity consumption

- **Our chain:** 1 privileged write per booter launch (the slot frame;
  hardcoded SS prefix frames are fixed and re-executed, not extended).
  Stage-P = **8 additional booter transactions**. Per-transaction cost
  from the loader body: 3 s post-start hold + ~1.1 s sparse polls
  (attempt A), attempt B adds engine-reset + reload — worst case
  roughly 2×4.5 s per write, ≈ 35–75 s added pre-OS in the gate-ON +
  marker boot. Bounded, sequential, each one self-logged with
  `[+NNNNms]` stamps (the file's per-line log choke point).
- **Reference (physicsdolphin, pinned `work/upstream/…` @091975d):**
  their falcgen TU102 grammar packs one write per **0x2C-byte unit**
  into a single signature's chain window, with **depth 328 as the
  hardware bound** (geometry capacity 328 = `0xF910` window lower
  bound; "20 系单包至 328 写"; 8-writes-`≪`-328 per the verdict doc,
  FIELD-PROVEN 2..=328 via CMP50 stockflow attempt5/9/10/14 —
  `docs/falcgen-manual.md:13,388,439`). Their GA102/TU102
  six-write frames: 0x18 bytes each (`claim-90hx/recipes.c` — the
  in-repo port of the same grammar, `tu102_slots` at
  0xf940..0xf9bc).
- **Why we don't ride the multi-write grammar today:** the claim
  module's `tu102_v67` recipe (6 writes/launch) byte-differs from our
  committed blob (`blobs/NOTICE-ASSETS.md`: the blob predates the
  recipe tables; `claim-90hx/tools/v67_regen.c` output is NOT the
  fleet-booted image). Swapping in a regenerated/`falcgen synth`
  payload is the path to ONE-launch Stage-P, and is a separate,
  blob-gated decision (attestation manifest re-pin + boot proof), not
  a code question. With 0x2C units, 8 writes would consume 8×0x2C =
  0x160 bytes of the 328-deep window — trivially inside the bound;
  the blocker is blob provenance, not capacity.

## 4. Gate + marker protocol (exact)

- **Compile-time, default OFF:** `STAGE_P_GEN2` (unset → 0; the whole
  block preprocessor-drops). Bench enable:
  `EXTRA_CFLAGS=-DSTAGE_P_GEN2=1 efi-unlock/build.sh`
  (build.sh comment updated; EXTRA_CFLAGS injection already existed
  for the build stamp).
- **Runtime marker (only consulted in gate-ON builds):** file
  **`\50hx_stage_p.txt`** in the root of the ESP that booted the
  unlocker (same volume as `\50hx_log.txt` / `50hx_prom_pin.sha256`,
  read via the production `u40x_esp_read` SFS path). **Presence =
  enable; contents ignored; zero-byte file is the intended artifact**
  — upstream `nv-uefi-unlocker` `tx-*.txt` convention (their
  `docs/tx-ini.md`: "零字节/单行 marker 文件"). Absent (or ESP read
  fails) = logged `stage-p: marker \50hx_stage_p.txt absent`, xp3g
  path taken, behavior today's.
- Log tokens to grep a bench run: `stage-p: marker`, `stage-p: N/8`,
  `stage-p: FAIL-CLOSED`, `stage-p: POLICY_OK`.

## 5. Verified offline vs deferred to bench M1

Verified offline (container `cmp50hx-build:latest`, the repo's pinned
ubuntu-24.04 toolchain):

- Gate-OFF **byte-identity**: `build.sh` on pre-edit HEAD and on the
  edited source both produce sha256
  `8237b24bcf411d0d7be3a3e5bc3af6c53e568348e43a537c19e3b2871eddad58`
  — identical bytes, and `strings` confirms no stage-p symbol in it.
- Gate-ON compiles clean: `EXTRA_CFLAGS=-DSTAGE_P_GEN2=1` → BUILD_OK,
  symbols present; the warning set is the identical single pre-existing
  `gsp_bl_tu102.o: missing .note.GNU-stack` — zero new.
- `tools/check_braces.py` output identical to baseline.
- Mask/expect values transcribed 1:1 from patch 04 (table §1 cites its
  lines); no `0x8872c`, no `LNKCTL2`, no bridge access anywhere in the
  new code (grep-verified).
- Readback logic uses the same host `mmio_read32` the file already
  trusts for these registers (xp3g post-reads, `diag_one`, final gate).

Deferred to bench M1 (decisive per the verdict doc — "readback is the
only verdict"; this build ships no hardware claim):

1. **Slot write lands outside the FEAT block** for `0x8841c`,
   `0x88610`, `0x8c040/1c0/2c0`, `0x8e110/120/1b0`. The upstream
   GA100 bendy2 chain was found FEAT-aperture-constrained
   (`0x823800 + low byte`); our blob's hardcoded frames carry full
   BAR0 addresses (`0x00409650`), which argues full addressing, but
   the per-register readback at M1 is the proof.
2. **Bare re-fire through the DIRECT loader** after a successful main
   run (WPR2 up, SEC2 halted): ticket 15 re-fires direct only
   after FLR + FWSEC re-ignite; the driver precedent (jdowning's
   26× per-boot re-launch, full SEC2 reset per launch, FWSEC kept
   primed) supports it; nobody in this repo has field-run direct
   re-fire bare — the per-write `st=`/`halt=` log rows are the answer.
3. **Survival across the stock GSP boot** — the actual M1 question;
   read all 8 post-boot (gpu-peek-class + `lspci -vv`) per the matrix.
4. **Gate-ON timing** (8 launches' real cost vs the §3 estimate).
5. xp3g-vs-stage-p write divergence check: compare gate-ON `rb=` rows
   against xp3g's existing `rdback=` rows from past boots — if xp3g's
   DMA-loader re-fires never changed anything on TU102 (open risk, §1
   Loader choice), M1's direct-loader rows will say so.

## 6. Facts recorded in passing

- The in-tree `50HXUNLK.EFI` (`dc649e2d…`, built 2026-11-12) matches
  neither its sibling `50HXUNLK.EFI.sha256` (`db5ffdf7…` — the staged
  .28 rollback per ticket-15's commit note) nor a fresh container
  build of HEAD (`8237b24b…`): the committed binaries predate
  post-Nov-12 source commits (t19/t20/t21 landed after). Byte-identity
  claims here are therefore NEW-vs-BASELINE on the pinned container
  toolchain, not against the stale in-tree artifact; no shipped sha
  was touched.
