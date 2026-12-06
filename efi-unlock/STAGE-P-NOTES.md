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

**Table.** The canonical home is `common/gen2_policy.h`
(`GEN2_POLICY_WORDS`); `u40x_stage_p_writes[]` in the EFI file is one
dialect rendering of it (drift-gated: `tools/gen2-policy/stagep dump`
vs `gen2-kick --dump-words`, CI). The table below is the **lineage
view** — the same 8 words annotated with their patch-04 provenance; the
MISC1 row intentionally shows patch-04's set-first spelling (the module
normalizes every RMW to clear-first — equal for that word because its
masks are disjoint, machine-proved in `stagep golden`).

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
compute the value, patch the V67 payload's RAM copy at the write#2 frame
`{value @ v67Phys+0xF988, addr @ v67Phys+0xF9A4}` — see **CORRECTION
2026-12-05** below: the former `0xf948/0xf960` pair is chain guard +
continuation gadget, not a slot —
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

> **CORRECTION 2026-12-05 (bench runs #5/#6 + upstream audit).** The
> `{value@0xF948, addr@0xF960}` pair above — inherited from the pre-2026-11-14
> upstream notes — is wrong for this blob: `0xF948` is the chain guard
> (`0x00000CBD`) and `0xF960` a continuation gadget; RomanKern's
> `docs/PCIE-GEN3.md` (verified 2026-11-14) calls it out verbatim
> (and independently rjohny55's pinned table — earlier snapshot,
> 2026-11-11, `docs/UPSTREAM_README.md:112-113` — already documents
> `0xF988=0x88888888 / 0xF9A4=0x00409664` with `0x00000CBD` fill, so the
> pair predates the correction citation; both credited)
> ("patching them corrupts the chain instead of writing a register").
> Byte-check of `blobs/v67_payload.bin` agrees (0xF948=0x00000CBD; the
> fill literal itself is documented in RomanKern
> `docs/UPSTREAM-README.md:408`, "the new buffer is first filled with
> 0x00000CBD" — both slots verified byte-wise, 0xF960 included).
> The real frame pairs (0x18-byte frames, cf. `claim-90hx/recipes.c`
> `tu102_slots`): write#1 `0xF95C/0xF974` (FEAT aperture 0x00409650) and
> write#2 `0xF988/0xF9A4` (SS0 0x00409664). Stage-P now retargets the
> **write#2** frame (SS0 re-latch redundant post-unlock; write#1 kept
> firing). Consequence: ticket 13's `xp3g_gen2_booter_phase` used the same
> wrong pair, so its three writes were no-ops too — never field-verified
> with readback. BAR0-style addresses ride the frame fine (upstream Gen3
> probe used `0x88084/0x880A4` with meaningful verdicts).

So Stage-P is added exactly the way ticket 13 added its three writes:
a data-driven C table (new: with RMW seed-read + per-entry check masks
+ fail-closed) driving the same hand-encoded payload's same
parameterized slot. The payload is not regenerated.

## 3. Chain capacity consumption

- **Our chain:** 1 privileged write per booter launch (the slot frame;
  hardcoded SS prefix frames are fixed and re-executed, not extended).
  Stage-P = **8 additional booter transactions**. Per-transaction cost

> **PIVOT DOCTRINE (runs #6-#8, 2026-12-05/06).** The re-fire design above
> is DEAD on real hardware: `falcgen sim`-adjacent field evidence plus our
> own selftest — booter launch #1 lands its frames and leaves the FEAT
> window readable (`RESULT SS0=0x88888888`), launch #2+ writes nothing and
> the aperture reads poison `0xbadf5040` (NVIDIA badf-family; the pivot
> terminal deliberately RELOCKS PLM — physicsdolphin grammar: the golden
> pivot chain carries a RELOCK content write to factory `0xffffff8f` —
> a user-fillable slot in the shipped grammar, not a terminal gadget;
> parameterized payloads (`--writes`, ours) spell no relock unless told,
> which upstream blesses (NOCLOSE: "deliberately NO FEAT relock tail").
> Upstream ran its frame-retarget experiments as **one chain launch per
> boot** (falcgen-manual:13 "one ignition = the whole chain, no
> boot-looping"; B7-noflr-CLOSED.txt:3 "Six boots ... five synthesized
> handoff states" — the earlier 'Five one-shot boots' paraphrase has no
> literal upstream source) —
> same conclusion. Bench fix: `--gate pivot` single-launch payload (below).
> `u40x_stage_p_gen2` verifies (pivot mode) or re-fires (stock, legacy).

**§7 Bench pivot payload regeneration (supply chain).** `efi-unlock/blobs/
v67_payload_stagep.bin` is a GENERATED artifact — gitignored, never
committed (physicsdolphin policy). The `--writes` literals are machine-
resolved by `tools/gen2-policy/stagep writes` from the ONE policy home
(`common/gen2_policy.h`: rows, payload prefix/suffix, and the named cold-
readback seed vector — RMW resolved offline because the payload has no
RMW). Hand arithmetic is retired; run #9's stale-word8 class cannot
recur. Reproduce:
```
cargo build --release   # in work/upstream/physicsdolphin-nv-uefi-unlocker/tools/falcgen (pinned clone)
falcgen synth --family tu102 --gate pivot \
  --writes "$(tools/gen2-policy/stagep writes)" \
  --out efi-unlock/blobs/v67_payload_stagep.bin
# v7 sha dce3a4fa894d8105e614d4ef8f8c2b2e2ab4038d3ca62ef7178f6627cc84ce1b
#   (run #9: 8 writes landed 7/8-correct; WPR2 left UP broke the OS driver
#    probe - "unexpected WPR2 already up"; FLR+rebind recovered; word-8
#    value had the (rd|set)&~clr overlap bug)
# v8 sha b1e2e2a27c74ca65992454e13a8fe032a4d195c3a405d0c0dc90cfe1e9ab0266
#   (word8 -> 0x00140036; WPR2 kill tail 0x1fa828=0,0x1fa824=0x1ffffe00
#    = the NOCLOSE/six slot-native WPR2 pair (ss terminal clears HI only;
#    LO restores the cold default — gen2_policy.h GEN2_WPR2_KILL_LO)
```
NB the proven v8 blob was hand-resolved: its CYA word `0x8c2c0=0x068731b1`
cleared bit1 in addition to policy bit2 (DIS_G2), while every recorded
cold readback (`stagep golden`, llm2 probe 2026-12-06 x2, community GRID
reports) is `0x068731b3` with bit2 ALREADY clear — the machine resolve is
`0x068731b3`. bit1 is volatile status and harmless either way (v8
delivered Gen2), so v8's sha stands as history; any regenerated payload
(v9+) is canonical from the module and will hash differently. build.sh
attests it only in STAGE_P_GEN2 builds; the marker `\50hx_stage_p.txt`
selects it at boot.

  from the loader body: 3 s post-start hold + ~1.1 s sparse polls
  (attempt A), attempt B adds engine-reset + reload — worst case
  roughly 2×4.5 s per write, ≈ 35–75 s added pre-OS in the gate-ON +
  marker boot. Bounded, sequential, each one self-logged with
  `[+NNNNms]` stamps (the file's per-line log choke point).
- **Reference (physicsdolphin, pinned `work/upstream/…` @091975d):**
  their falcgen TU102 grammar packs one write per **0x30-byte pitch**
  into a single signature's chain window (the 0x2C figure was the
  superseded attempt5 research model, `pivot-research.md:105`, where
  capacity was still estimated ~360; shipped `synth.rs` PIVOT_UNIT_
  TEMPLATE + manual:438 spell 0x30), with **depth 328 as the GEOMETRIC
  bound** — upstream: "silicon has no write-count wall" (geometry
  capacity 328 = `0xF910` window lower
  bound; "20 系单包至 328 写"; our 11 writes `≪` 328,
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
  a code question. With the shipped 0x30 pitch, our 11 writes span the
  10 stock slots + 1 extension pitch — trivially inside the 328-write
  bound; the blocker is blob provenance, not capacity. Caveat: crossing
  the >10-write pitch-splice seam is exactly where upstream's own
  replay-interp model is weakest — gate D1 with a `falcgen sim` trace +
  commit the manifest sidecar (pinned v0.3.0 also silently zeroes any
  value wider than u32 — `stagep writes` output is u32 by construction;
  never hand-edit the string).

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
   GA102 (220d) bendy2-lineage payload was found BLOCK-constrained to
   the FEAT_OVR block by WildFlash — `WildFlash1st-cmp90hx-unlock/
   STATUS.md:308-312` (2026-08-15): registers addressed as
   `0x823800 + (low byte of the 0xf960 operand)` (attribution fixed
   2026-12-06: not GA100, not bendy2's own finding — the bendy2 repo
   carries no aperture result; bendy2's documented caution is project
   scope, `UPSTREAM_GEN2.md:7-10`); our blob's hardcoded frames carry full
   BAR0 addresses (`0x00409650`), which argues full addressing, but
   the per-register readback at M1 is the proof.
2. **Bare re-fire through the DIRECT loader** after a successful main
   run (WPR2 up, SEC2 halted): ticket 15 re-fires direct only
   after FLR + FWSEC re-ignite. Precedent, restated against the pinned
   jdowning clone (2026-12-06 — no "26×" exists there): his GA102 flow
   re-fires ONCE per FLR-separated module load (34 driver-reload cycles
   opening 34 mask registers — bench/90HX-GEN2-RESEARCH-NOTES.md:69,116;
   `kflcnReset_HAL(SEC2)` each launch), and his own measurement IS our
   wall: "later re-executions never fire"
   (90hx/0016-6104303-cmp90hx-stockflow-rejoin16-pcie-jtag-plm.patch:
   159-161 — NOT the same-named driver/patches/pcie-gen2.patch). Bare
   in-load re-launch exists only in his GA100-only sec2-postbl PLM loop
   (11 entries, sec2-postbl-plm-ss-cfg.patch:87; the 23+2-entry xp3g
   refill table lives in the generic pcie-gen2.patch) — different
   dialect, different payload. Nobody field-ran direct
   re-fire bare on TU102 until runs #7/#8 did, and the `st=`/`halt=`
   rows + run #8's 4/4 `0xbadf5040` answered it: dead.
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
