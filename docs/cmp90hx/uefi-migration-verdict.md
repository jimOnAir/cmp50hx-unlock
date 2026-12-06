# UEFI migration verdict — moving the CMP unlock out of the driver into pre-OS

Written 2026-12-05. Answers owner question "can we move unlock to UEFI?" and
sets the execution plan. Evidence sources: `README.md:125-190`,
`efi-unlock/README.md`, `docs/CMP50HX-615-UNLOCK-INVESTIGATION.md`,
`patches/cmp50hx/04-cmp50-pcie-gen2.patch`, `docs/cmp90hx/gen-feasibility.md`,
`docs/cmp90hx/efi-gen2-port-plan.md`, and pinned upstreams
(`work/upstream/physicsdolphin-nv-uefi-unlocker` @ `091975d`,
`nvdriver/nvdriver` @ `1f97fe0`, batch-3 pins) — ledger in
`docs/cmp90hx/SOURCES.md`.

## Verdict (per feature)

| Feature | Current carrier | UEFI verdict |
|---|---|---|
| Compute rate (SS0/SS1 tensor, `0x409664/6c`) | **already UEFI** — `efi-unlock/` pre-OS, stock GSP boot accepted, FP32 31.7×/DP4A 28.4× A/B (`efi-unlock/runs/20260910-ab-stock-vs-efi.md`); survives GSP-RM init | **DONE**; version-robust (attacks card's own PROM/FWSEC, not driver geometry — survived 615 booter hardening that killed the in-driver chain) |
| FP32/INT8 issue-rate (XP3G/FECS rate regs) | patch `01-stockflow` (driver) | **movable, one decisive unknown**: do pre-GSP writes survive GSP boot (devinit re-apply)? physicsdolphin: capability "can/can't survive GSP boot" is board+bit dependent (PL_LINK_RATE bit20, X79 evidence). → Matrix M1 |
| PCIe Gen2 (register policy + kick + TLS + retrain) | patch `04-pcie-gen2` | **movable for the state writes; retrain stays split** (see §Gen2 architecture — our own record: pre-OS retrain never trained on ANY host: X79 bridge TLS read-only, AGESA relinks serving root port; X99/X299 hang = issue #25) |
| ReBAR | patch `03`/`05` | **movable** — physicsdolphin shipped pre-OS ReBAR (0x88610 advertise + 0x88bc0 select, NV_30_DXE template, claim+SBR window, budget rules, four-boundary safety domain); per-card ceiling probe mandatory (their 2 G instant-hang datum) |
| 90HX compute + 34-mask Gen2 ladder | in-OS rejoin16 (~7–8 min/cold boot — 34 is jdowning's SUPERSET pricing; pwner proves Gen2 with 2 masks, our T09 follows minimal; 0/49 run-2 refusal on llm2) | **port task, single-execution design** — GA102 base-pivot (`falcgen --gate pivot`) delivers **2..=59 writes in ONE Booter execution, FIELD-PROVEN 59/59** (B6 witness `0x1480=0xc0de2019`); our full set 37–38 writes ≤ 59 with 21 spare. Supersedes this doc's earlier "depth-59 ≥ 34" phrasing AND `efi-gen2-port-plan.md`'s 6–7-execution architecture (which was hostage to the multi-prime laws O-4/O-6 — all collapse to one prime/one execution/one FLR; llm2 run-#2 wall never invoked). Full lane math, per-write list, FLR/restore rules, proven-vs-unproven delta: **`docs/cmp90hx/upstream/ga102-220d-payload-spec.md`** |
| P2P | patches `06`/`07` + libcuda predicate | **NOT a UEFI item** — runtime RM/libcuda policy. Alternative lever: stock-driver registry `RMDynBar1P2PEnable=1`+`RMDisableFeatureDisablement=1` (nvdriver `ga10x_gsp.rs:1578-1594` + their REA of `_nv058012rm` 50-entry table) → bench M3 |
| RT-count / pstate / idle | `02`/`05`/userspace | out of scope for UEFI (VBIOS/policy domains); interim mode lists them as unaffected |

## Gen2-in-UEFI architecture (the honest split)

Three-stage split mirroring patch 04's own structure:

- **Stage P (payload, pre-OS)** — inside the crafted Booter transaction,
  falcgen-`cmp50`-style two-gadget chain (their field-proven capacity:
  per-write pitch 0x30 bytes — 0x2C was the older attempt5 research
  model; depth bound 328 = geometric, silicon has no write-count wall):
  1. `0x8e1b0 XP3G_PLM0 ← 0xffffffff` (gate open; host writes to `0x8e110`
     are rejected while closed — README:185-186)
  2. `0x8841c PRIV_MISC_1`: set 11|13, clear 12|14
  3. `0x8e120 XP3G_VAL0 ← 0`; 4. `0x8e110 XP3G_OVR0 ← 1`
  5. `0x88610 VSEC_HIERARCHY`: clear 12, set 0
  6. `0x8c2c0 CYA_0`: clear 2 (DIS_G2 chicken)
  7. `0x8c040 LINK_CONFIG_0 MAX_RATE[19:18] ← 2`
  8. `0x8c1c0 PL_LINK_RATE[18:17] ← 0x40000` (Turing encoding — NOT the
     GA100 whole-word 0x00240036; field positions re-confirmed 4x against
     Cyridd docs/research/615_BOOTER_COMPATIBILITY.md:238-245 + GRID_CPU_RM_REPORT.md:444 + VBIOS devinit strap PCIE_GEN3_CMP40HX_RESEARCH.md:270 (pinned clone a336711), 2026-12-06)
  Read-back discipline after each (patch 04 `policy_ok` seven-point set),
  canary per our existing V67 flow. All 8 writes ≪ depth 328.
  Variant note: physicsdolphin's TU106 **consumer** floor was 3 writes but
  uses `OVR3/VAL3 (0x8e11c/0x8e12c) ← per-die PCIE_MAGIC_D` instead of our
  `OVR0/VAL0`; on 50HX A/B, VAL3/OVR3 proven *unnecessary* (their
  `cmp-gen2-sm-unlock-assessment.md` §1) — keep the 0-series set, read
  `0x21520`/`0x8e130`-class words once as diagnostic, don't write blind.
- **Stage C (config space, pre-OS, cheap+safe)** — `LNKCTL2.TLS=Gen2` on
  GPU + upstream bridge; skip if bridge TLS read-only (X79 datum) → log
  and defer.
- **Stage K (kick+retrain) — SPLIT OUT of UEFI by default**: `0x8872c←6`
  + bridge Retrain + `LNKSTA` poll run from a tiny **in-OS one-shot
  service** (BAR0 mmap resource file + setpci — no driver patch, pwner/
  gpulock precedent). Rationale: pre-OS retrain has a 0/N track record on
  our hosts; `0x8872c←6` is volatile-adjacent and cheap to do post-boot.
  Pre-OS full-kick arm remains available behind a marker file (their
  `\tx-*.txt` pattern) per platform for hosts that proved it.

## Implementation status (2026-12-05)

- **Stage-P payload: implemented** (`efi-unlock/unlock50x_v1.c`,
  `#if STAGE_P_GEN2` default-OFF; gate-OFF build byte-identical to HEAD
  baseline) — one parameterized slot frame × 8 booter re-fires, fail-closed
  readbacks; notes + open risks in `efi-unlock/STAGE-P-NOTES.md`.
  Single-launch multi-write grammar is the documented upgrade path (blocked
  on blob provenance, not capacity).
- **Stage-K service: implemented** (`tools/gen2-service/`, mock-tested 10/10
  incl. `--probe-only` = the M1 probe). Harness found `PCI_EXP_LNKCTL2` is
  `CAP_EXP+0x30` — pwner's `+0x2c` hits read-only `LNKCAP2` (their patched
  driver masks the bug; documented so nobody reintroduces it).
- **220d lane spec: delivered** (`docs/cmp90hx/upstream/ga102-220d-payload-spec.md`)
  — base-pivot 2..=59 writes/one execution chosen, one-prime design, per-card
  `PCIE_MAGIC_D @0x820520` read mandatory (jdowning hardcodes A100 `0x200000`
  — flagged fleet risk; his own validated card reads `0x16e80000` yet still
  trains, i.e. the constant is inert even on his die). Attribution: Cyridd's
  tree names the register `PCIE_OPT_MAGIC` and only dumps it — the
  feeds-VAL3 law is OUR 220d spec chain (physicsdolphin TU106 die-locality
  evidence), not Cyridd's.)
- **Docs**: `efi-unlock/README.md` §"Cross-upstream operating rules (2026-12)".
- All uncommitted; bench matrix below is now the critical path (M1 first).
  **Bench status 2026-12-05 (evening): PAUSED — all CMP cards physically
  removed from llm2; both bench hosts (.58 llm2, .69) now run 2× RTX 3090 on
  stock Ubuntu 620.73.04 (open), kernel 7.0.0-44. M1–M5 resume when cards are
  reinstalled or moved to a new host; nothing else in this doc changes.**

## Bench matrix (decisive, in order)

| # | Question | Method | Go/stop |
|---|---|---|---|
| M1 | Do Stage P writes survive GSP boot on 50HX? | EFI payload writes + NO kick/TLS; post-boot read all 8 via gpu-peek-class BAR0 read + `lspci -vv` | **ANSWERED 2026-12-06 (runs #9/#10): YES-PARTIAL — 5/8 survive GSP boot intact (XP3G_PLM0 gate `0xffffffff`, XP3G_VAL0/OVR0, VSEC_HIERARCHY, CYA_0); the link-speed trio (PRIV_MISC_1/LINK_CONFIG_0/PL_LINK_RATE) is reprogrammed by GSP-RM during its own init → Stage-K post-bind re-apply REQUIRED for those three (as designed). Full chain GREEN same session: UEFI Stage-P (pivot single-launch) → Stage-K repair+mismatch=0 → kick/TLS/RL → `verdict=gen2` LNKSTA 5GT/s x16 both ends, 0 Xid. Blockers killed en route: bridge-BME-off (new-board zero-DMA), payload-slot layout (guard/gadget), `(rd|set)&~clr` RMW overlap (gen2-kick; native/gen2.c always correct), WPR2-up terminal (driver probe refusal).** Earlier priors kept for provenance: Zagitta PR #378 ("pass repeated after bind"); gen2-service v2 mock suite 20/20 → **21/21 now (overlap regression added)** |
| M2 | Does bridge TLS + RL retrain from in-OS service land Gen2 on 20 GB x16 boards? | service on rjohny55-class board config; LnkSta-only acceptance | their 4-card Gen2 x16 precedent says yes |
| M3 | Stock-driver P2P via registry dwords on 610.57.04 50HX? | `NVreg_RegistryDwords="RMDynBar1P2PEnable=1;RMDisableFeatureDisablement=1"` + p2pBandwidthLatencyTest; do NOT combine with Gen2 keys **on the stock carrier** (GSP-boot poison here, findings 2026-08; NOT intrinsic — satspace/FASTCHIP run Gen2 keys + P2P keys side by side on their patched carriers: SAT `STATIC-BAR1-P2P.md:111-115` (RMPcieLinkSpeed=0x5 + RMForceStaticBar1 in one string); FASTCHIP pairs `NVreg_EnablePCIeGen3=1` with the P2P fork config (`config/cmp50-gen2.conf:1`) — exact Gen2 key names differ, the combination-class point stands) | passes → patches 06/07 scope shrinks |
| M4 | GA102 `220d` payload on llm2 (six-write grammar + per-card MAGIC_D + 20-series-NO-FLR vs 30-series-FLR semantics) | port `efi-gen2-port-plan.md` ticket 04 window against their canary-pre proof template | kills 7–8 min ladder |
| M5 | Pre-OS full-kick arm per host (marker-gated) | only after M1/M2 | optional tier |

### M1 bench run log (llm2 .58, 2026-12-05/06)

| Run | Artifact | Verdict | Evidence |
|---|---|---|---|
| #1 | `50HXSTAGEP.EFI` gate-ON v1 (`21fc4565`), marker present, one-shot BootNext=0000 | **WEDGED** — ESP log ends at `PREFLIGHT ok` (`unlock50x_v1.c:1791`), zero `stage-p:` tokens; post-boot probe = clean baseline (`fail_stagep bad_words=5`, gate `0xffffff8f`, `XP3G_OVR0=0`) → no Stage-P word ever committed. M1 undecided-by-wedge, **not** M1-NO-by-revert. | ESP `/boot/efi/50hx_log.txt` (overwritten by run #2) |
| #2 | `50HXG3.EFI` gate-OFF baseline (`8237b24b`, byte-identical to the November chainload-reaching build), one-shot BootNext=0001 | **WEDGED EARLIER** — log ends at `sweep hit enc=2 c4:00.0`, before the first `[40HX bar]` print → wedge window = the two CF8 config reads inside `u40x_enable_bar` (cmd@0x04, bar0@0x10), same CF8 path that read the id ms earlier. Also: preload ladder collected `Boot0000→50HXSTAGEP.EFI` as an "OS loader" and RAM-loaded it (issue-#36 size check missed it: running 50HXG3 = 1622542 B vs loaded STAGEP = 1624597 B) → had the unlock completed, chainload would StartImage the payload again = **boot-loop mechanism found**. | `work/m1-evidence/run02-20261205T2145-gateoff-baseline-wedge.txt` (690 B) + `/root/m1-evidence/` on .58 |

Run #2 open observations (DIAG v2 tokens will answer): preload reported
`BootOrder: 2 entries … 2 loader path(s)` while only one `->` line made it
into the log (count matches a scan over {Boot0000, Boot0003}; the second
line missing = log-writer quirk under stall), and the runtime BootOrder
did not match the configured `0003,0002` — firmware NVRAM reorder
unexplained. A `[+1000ms]` stall sits inside the preload NVRAM loop
(boards with known NVRAM-write hangs; comments at `collect_boot_order_paths`).

**Verdict #1+#2:** the wedge is not gate-ON-arm specific (byte-identical
November baseline wedges, in a *different* window) → platform/card-state
dependent, non-deterministic. Fixes landed (unconditional, both arms):

1. `path_in_our_dir()` — the loader ladder never accepts a path with a
   `50HX` directory segment; chainload refuses StartImage of own territory
   (defense in depth). Kills the loop mechanism regardless of NVRAM order.
2. DIAG v2 tokens (`#if STAGE_P_GEN2` only): preload per-entry
   GetVariable tokens (the +1000 ms NVRAM stall), `enable_bar`
   enter/cmd@0x04/bar0@0x10/wbdf/re-read, `find-gpu done` /
   `enable-bar begin` boundaries, plus the `[2c]` section tokens from
   run #1's wedge window.

**DIAG v2 state:** `efi-unlock/50HXDIAG.EFI` sha256 `3343f0de…`, deployed
to ESP `/boot/efi/EFI/50HX/50HXDIAG.EFI`, marker present, one-shot
`BootNext=0000`, standing `BootOrder=0003,0002`; stale NVRAM entries
`50HXSTAGEP`/`50HXG3BASE` removed (firmware-reorder loop risk). Gate-OFF
rebuild `516815c4…` = November baseline + fixes, zero token leak.

| Run #3 | DIAG v2 (`3343f0de`, gate-ON + all tokens), cold PSU 30 s, one-shot | **NO WEDGE — full 26 s pass, chainload to shim, host booted.** Ladder fix verified live (`0 loader path(s)` from our entries, shim RAM-loaded, `StartImage shimx64.efi`). Cold card state (`CANARY verdict=power-cycle`, gate `0xffffff8f`). But **booter failed**: FWSEC `WPR2 REJECT after 5000ms` + `ZERO-DMA FINGERPRINT` (post-STARTCPU `desc rb: ffffffff`, IMEM all-1s); tu102 both attempts `halt=0x89 staging-undelivered`; BAND-LOW fallback FLR wedged MMIO (`0xffffffff`) until OS re-init — and per standing constraint **20-series must NOT FLR**, that fallback is wrong for 50HX. Not unlocked → `is_unlocked()` gate → **Stage-P skipped by design** (`[gen2] not attempted` = the else-branch print at :6820). | `work/m1-evidence/run03-20261205T2202-diagv2-booter0x89.txt` (18915 B) + `/root/m1-evidence/log-run-20261205T2202.txt` |

**Architecture fact (run #3):** Stage-P call sits inside `if (is_unlocked())`
(~:6730) — M1 is only reachable when the booter transaction SUCCEEDS on the
card first. Bench dependency chain: booter OK → Stage-P 8 writes → chainload
→ in-OS probe.

**Booter regression evidence (Nov 1 `50hx_log_u1/_u4.txt`):** same host, same
GSP reset state (`post-STARTCPU cpuctl=0 hwcfg=0x40420100 hwcfg2=0x7f7`
identical), but November had `desc rb: dead5ec2` + `WPR2 UP after 0ms` +
`*** UNLOCKED (SS0=0x88888888 SS1=0x8) ***` at +6 s. Card-side DMA worked in
November (blob/meta also ≥4G — `0x12082c000`/`0x11f82b000`; the
"≥4G band" theory is dead). Platform facts changed since: BAR0 `f8000000` →
`f9000000`, NVRAM quirks (+1 s GetVariable stall, BootOrder rewrites).
Under Linux now: driver binds, GSP RPCs (DMA-heavy) fine, Xid 0, AER clean —
so the DMA stall is UEFI-phase-specific and possibly stochastic (matches
the non-reproducing wedge of runs #1/#2 — all three wedges/0x89 differ per
boot). Run #4 = same artifact, immediate repeat → separates
stochastic-state from deterministic-regression.

**BREAKTHROUGH (runs #4/#5, 2026-12-05 22:19/22:30).** User disclosed llm2
got a **different motherboard** since November — the booter had NEVER run
on this board (Nov `UNLOCKED` = old board). Run #4 = byte-identical
fingerprint to #3 → deterministic. Run #5 (`DIAG v3`, `695f124d`) added
`u40x_enable_upstream_bridges()`: generic CF8 parent-chain walk (any slot,
direct root port or cascaded bridges, ≤8 hops) setting `MEM|BUS_MASTER` —
found `c0:03.1` (secondary=c4) with **BusMaster OFF** (`cmd=0x001003` →
`0x001007`) → **`WPR2 UP after 0ms`**, `*** UNLOCKED ***` at +9 s: first
unlock on this board. Root cause was neither IOMMU (no IVRS on this board)
nor memory band — **UEFI firmware leaves the switch bridge's BME off**:
MMIO forwards (every earlier probe looked healthy), device-originated DMA
dies. Linux sets BME path-wide, which is why in-OS always worked.
`[iommu]` probe shipped same build: IVRS absent → AMD-Vi auto-disable
(`\50hx_iommu_off.txt` marker) stayed dormant; Intel DMAR detection logs.

**Stage-P first contact (run #5):** marker present → chain ran →
`1/8 XP3G_PLM0 wrote=0xffffffff st=0 halt=0 rb=0xffffff8f MISMATCH` →
fail-closed, no kick, clean chainload. The privileged booter write
EXECUTED (st=0) but bits 4-6 of `0x8e1b0` refuse to take — matching our
OWN prior doctrine: `kernel-hypothesis.md` CORRECTION 2026-11-01 ("XP3G_PLM
never opens on llm2" for the booter-gated site) and `efi-gen2-port-plan.md`
#48 ("Pre-OS Gen2 on TU102 is dead"; upstream Cyridd writes the same
`{0x8e1b0,0xffffffff}` unverified). Word-1 expectation was inherited from
the OS-side probe spec → **M1 never actually asked** (chain died before any
testable word). **Pivot (DIAG v4, `0d009b3a`):** `StagePWrite.advisory`
field — `XP3G_PLM0` becomes advisory (logs `LOCKED-ADVISORY`, chain
continues), words 2-8 stay strict. Run #6 answers M1 per-word: which of
the 7 strict pre-OS writes survive GSP boot (in-OS probe + `LnkSta`).

**Runs #9/#10 — M1 verdict (2026-12-06, pivot payloads).** `--gate pivot`
single-launch bench blob (embedded via build.sh when `STAGE_P_GEN2` +
`\50hx_stage_p.txt`; attest entry 10; regen §7 of STAGE-P-NOTES):

* Run #9 (v7 `dce3a4fa`): 7/8 words OK pre-GSP (word-8 RMW overlap bug
  `(rd|set)&~clr` → value lacked bit18; hardware wrote exactly what we
  asked — probe fidelity 100%). Apparent 7/8 post-boot survival was
  INFLATED: the OS driver failed probe ("`_kgspBootGspRm: unexpected
  WPR2 already up`" — pivot terminal leaves WPR2 latched; recovery proven
  in-OS: sysfs FLR + rebind, card healthy, words back to factory —
  replay doctrine re-confirmed).
* Run #10 (v8 `b1e2e2a2`, word8=`0x00140036`, WPR2-kill tail
  `0x1fa828=0,0x1fa824=0x1ffffe00`): `PIVOT VERIFY OK` 8/8 in UEFI,
  driver bound clean (0 Xid, no WPR2 complaint), chainload +11 s.

**M1 FORMAL ANSWER (valid full-GSP-boot measurement, run #10): 5/8
survive, 3 are reprogrammed by GSP-RM.** Survivors: `XP3G_PLM0` gate
`0xffffffff`, `XP3G_VAL0`, `XP3G_OVR0`, `VSEC_HIERARCHY`, `CYA_0`.
Rewritten by GSP-RM during its own init: `PRIV_MISC_1` (lost bit13),
`LINK_CONFIG_0` (MAX_RATE back to 3), `PL_LINK_RATE` (Gen1) — exactly
Zagitta issue #377 + open PR #378 doctrine (third-party head, cloned+pinned — upstream/CLONES.md), re-measured word-by-word on our silicon at run #10.
Consequence: architecture stands as designed — Stage-P (UEFI) is real
and worth shipping for gate+XP3G+CYA state; the link-speed trio REQUIRES
Stage-K post-bind re-apply (gen2-service v2 repair mode does precisely
that). Next bench step: full `gen2-kick` (Stage-K) on a live run-#10-era
boot → TLS/RL + LTSSM kick → `LnkSta 8GT/s` expected = end-to-end Gen2
on this board.

**Stage-K landed same session (run #10 live, `gen2-kick` full mode).**
First repair attempt exposed the SAME RMW overlap bug in the in-OS tool
(`(rd|set)&~clr` dropped `LINK_CONFIG_0`/`PL_LINK_RATE` set bits;
`PRIV_MISC_1` repaired as its masks are disjoint) → fixed to
`(rd&~clr)|set` in `gen2-kick.c` (+ EFI executor), mock suite 20/20,
deployed. Re-run: `repair_summary mismatched=2 repaired=2 still_bad=0` →
`kick 0x8872c<-6` → TLS both ends (GPU `sls=1` fuse-shadow handled by
adopt+step-down) → bridge RL retrain → **`result=pass_retrain attempts=1
verdict=gen2`; LNKSTA cls=2 (5GT/s) x16 BOTH sides; nvidia-smi
`pcie.link.gen.current=2`; `--probe-only → pass_stagep gate=open`** —
first full-chain green (UEFI Stage-P + GSP boot + Stage-K) on the new
board, zero Xid, workloads undisturbed.

Follow-ups banked (upstream cross-audit 2026-12-06): same-gen RL
re-assert before step-down (rjohny55 observe the first Recovery request
can be refused without dropping DL_Active while a later identical one
succeeds — their root-level `04-cmp50-pcie-gen2.patch:175-180` retries RL
once after a 2-second observation window; Wh1stle05
`patches/0017-…gen2-retrain-retry.patch` goes further (5 rounds of RL
re-toggle); our manual FULL run is single-attempt per gen); D1 productization gate = `falcgen sim`
replay + manifest-sidecar capture of the regenerated 11-write pivot
payload (>10-write pitch-splice seam is upstream's weakest interp
region); physicsdolphin pin freshness re-check before D1 (091975d is
226 behind main as of 2026-12-06).
New (Cyridd/P2P cross-audit): if a Stage-P minimality A/B ever runs,
trim candidates are rows 2-3 (XP3G VAL0/OVR0) first — every verified cold
Turing Gen2 success in Cyridd skipped them entirely (GRID:579-581), while
our pivot opens the gate and writes them; and the untested combination to
close before fleet rollout: OUR UEFI-Gen2 (Stage-P/K) + fork/patch P2P with
a content check, simultaneously (FASTCHIP proves driver-Gen2 x P2P, M1
proves UEFI-Gen2; nobody proved both at once) — with fleet telemetry on
`current_link_speed` AFTER GSP init (Gen2 is not self-persisting; silent
Gen1 fallback shows up as invisible bandwidth loss, FAST hardrules §8).
D3 decisions owed (Zagitta cross-audit 2026-12-06): post-RESUME
re-apply — upstream runs in-kernel with a PM-notifier (resume -> 5 s ->
re-apply); our Type=oneshot fires at boot only, so on any host that ever
suspends the link silently falls back to Gen1 — add a sleep/post-resume
hook or declare resume out-of-scope in RUNBOOK-M1. One bench look worth
it: TU102 counterpart of GA102's `GFX_SPEED_SELECT 0x823830←4` (their
glmark2 15969->51703 — perf lever only, offset needs re-derivation for
the 0x409650-family aperture) and a defensive ~50 ms settle between the
BAR0 policy pass and config TLS (their `gen2.c:137`).
Perf hygiene (ngthaihoc consensus audit): their ~6.4 GB/s Turing
bandwidth ties to MRRS=512 (DEVCTL[14:12]←2) + ASPM-off/Common-Clock
config hygiene — outside the 8-word policy by design; candidate for
the fleet perf checklist, not Stage-K.
90HX lineage audit (2026-12-06): D3 gate item = wedge detection
before packaging (userspace LINK_CONFIG_0 pokes intermittently wedge
XVE per jdowning/NatsumeAi text; repair already bounded but one
field-wedge observation belongs in RUNBOOK); RL multi-attempt precedent
is STRONGER than recorded (NatsumeAi hammers 80x50ms + 20x100ms
in-kernel — informs same-gen re-assert); strict `0xffffffff` readback
policy kept, but NatsumeAi ships Gen2 from PARTIALLY-open ECC_PLM
(`consume.sh:5`, `ecc_more_open`) — record as scored knob for fleet
cards we NO-EFFECT-reject; GLOSSARY naming collision to settle:
0x82381c/20 are 'compute' selectors per Qi but 'graphics' per
WildFlash's analysis (mechanics agree, labels don't), and
0x823830/0x823808 (gfx/RT overrides) are unowned in our 90HX surface;
vendored iatethelogs snapshot is 73bc5ea while the pin is 692dc418
(~428 diff lines) — refresh or annotate line-number pointers.
D1 evidence (slot-lineage audit): rjohny55's TU102 stockflow already
ships a single-launch MULTI-FRAME grammar — gate/OVR0/VAL3/OVR3 chained
+ FECS relock + WPR2-kill words in ONE booter transaction
(UPSTREAM_README.md:110-119 + 01-cmp50-stockflow.patch:340-386), using
the same 0xBBxx frame page our v9 extension pitch occupies. Cite it at
the pivot-blob productization/re-pin decision: capacity and grammar are
field-proven by a third party, our blocker remains blob provenance only.
Calibration gift (claim-90hx audit): Rhonstin's stock 220d readouts
(FEAT `0xffffff8f`, WPR_CFG `0x0004cb8f`, PCIE_FUSE `0x002aaaaa`,
SS0 `0x16122002`, SS1 `0x00000006` — STATUS.md:12,49-63) corroborate
our W0 probe expectations; fold into pre-driver-probe-w0.md baseline
table at next refresh.
Fleet P2P sizing gate (patch-level audit 2026-12-06): deb default
selector 8 (16 GiB) < 20 GiB FB -> silent mailbox fallback = FASTCHIP's
host-RAM-corruption shape; selector 9 is the fix but no deb default,
installer check, or patch gate enforces it (owner decision: bake 9 +
probe, or warn at install). Details + detection method: docs/P2P.md.
Original list: mock regression case for overlapping set/clr words;
deb rev with the RMW fix; Stage-P productization decision (pivot blob
+ bridge-BME fix are real product changes, not just bench); llm2 NVRAM
cleanup (`Boot0000 50HXDIAG`) and marker removal when bench closes.

## Standing constraints (do not re-litigate on the bench)

- **Readback is the only verdict**; changing constants ≠ ported mechanism
  (physicsdolphin discipline, adopted in our fail-closed policy).
- **Fuse-layer rule**: software masks may only ADD disablement, never
  clear fused bits (ffcalc + AD102 L2 negative control + our GA102 reads)
  — caps UEFI ambitions to register-visible state.
- **Volatility**: Gen2 knob is power-cycle-volatile (their S4 round) —
  fine: UEFI replays every boot by design; warm reboot mask-persistence
  claims are board-specific (llm2 counter-example in findings.md).
- **20-series must NOT FLR / 30-series must FLR** (their v2.2.0 per-family
  `tx-no-flr` semantics) — matches our FEAT-PLM-doesn't-survive-FLR and
  rejoin16 one-shot observations; encode in the payload dispatcher, not
  operator memory. Qualified by the upstream cross-audit (2026-12-06): the
  invariant that actually protects us is *FLR never preserves unlock state*.
  Pre-OS/cold-card FLR on 20-series stays forbidden (run #3: MMIO wedged);
  **in-OS FLR with module unloaded + full re-establishment on reload is a
  legitimate recovery path** — rjohny55 ships exactly that (second-pass
  script:43,125,144; 4-card Gen2 x16 PASS @610.43.03), and our run #9
  sysfs-FLR+rebind recovery agrees.
- SBR claim window: XVE-page access pre-OS only inside claim+SBR window
  (no-SBR = hard hang 4 ms after first XVE read); a second in-transaction
  SBR re-latches ReBAR — never double-kick.
- ReBAR: probe per-card ceiling (2 G hang datum); placement demand =
  advertised max aligned window; overflow = Code-12 death class.
- Driver-pin guard: any driver bump still runs the six-step re-derivation
  checklist (`docs/CMP50HX-615-UNLOCK-INVESTIGATION.md`) — the 615-class
  breakage is inside signed firmware, invisible to normal porting.

## Open decisions (owner)

- **D1 — Stage-P pivot payload in production:** today's deb EFI
  (`131b6d3c`) ships the stock 3-frame chain (fleet-proven); the pivot
  single-launch blob is FIELD-PROVEN upstream + 2× green on llm2, but
  physicsdolphin doctrine says payload changes are "a separately gated
  decision" (manifest re-pin + boot-proof campaign). Suggested: keep
  Stage-P marker-gated through the M2-era validation, productize after
  N-hosts × M-reboots evidence.
- **D2 — unconditional product fixes (already in `20261206.efifixes`):**
  bridge-BME walk, loader-ladder \EFI\50HX\ skip + chainload guard,
  xp3g slot offsets, WPR2/attest plumbing — pure bugfixes, run in both
  arms, no decision needed, listed for visibility.
- **D3 — gen2-kick into the deb:** not yet packaged (bench tool today).
  It is the Stage-K delivery vehicle; packaging means a systemd unit
  (ordering vs nvidia bind, `--wait-driver` built in) + postinst enable.
  Needs owner go-ahead + rev.

## Sequencing

1. M1 (1 bench window, no product change) — gates the architecture.
2. Payload assembly offline (extend `efi-unlock/` generator with the 8-w
   Stage-P chain; offline replay/sim per their `falcgen sim` precedent).
3. Product integration: UEFI Gen2 tier + in-OS one-shot service; deb
   packaging reuses existing initramfs/service plumbing.
4. M3 runs in parallel (registry-only, zero code).
5. M4 as the 90HX campaign's next window (ticket 04 of
   `efi-gen2-port-plan.md`, re-scoped: one chain, not 6–7).

## End-state

50HX: stock driver + UEFI (compute + rate + Gen2 + ReBAR) + optional tiny
in-OS service (kick/retrain, P2P-while-pending); patches `01/02/03/04/05`
demote to fallback tier; `06/07` shrink or stay per M3. 90HX: same shape
after M4, replacing the rejoin16 ladder. QuixiAI clean-room driver remains
the strategic monitor, not a dependency.
