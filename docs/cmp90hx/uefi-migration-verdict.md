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
| 90HX compute + 34-mask Gen2 ladder | in-OS rejoin16 (~7–8 min/cold boot, 0/49 run-2 refusal on llm2) | **port task, single-execution design** — GA102 base-pivot (`falcgen --gate pivot`) delivers **2..=59 writes in ONE Booter execution, FIELD-PROVEN 59/59** (B6 witness `0x1480=0xc0de2019`); our full set 37–38 writes ≤ 59 with 21 spare. Supersedes this doc's earlier "depth-59 ≥ 34" phrasing AND `efi-gen2-port-plan.md`'s 6–7-execution architecture (which was hostage to the multi-prime laws O-4/O-6 — all collapse to one prime/one execution/one FLR; llm2 run-#2 wall never invoked). Full lane math, per-write list, FLR/restore rules, proven-vs-unproven delta: **`docs/cmp90hx/upstream/ga102-220d-payload-spec.md`** |
| P2P | patches `06`/`07` + libcuda predicate | **NOT a UEFI item** — runtime RM/libcuda policy. Alternative lever: stock-driver registry `RMDynBar1P2PEnable=1`+`RMDisableFeatureDisablement=1` (nvdriver `ga10x_gsp.rs:1578-1594` + their REA of `_nv058012rm` 50-entry table) → bench M3 |
| RT-count / pstate / idle | `02`/`05`/userspace | out of scope for UEFI (VBIOS/policy domains); interim mode lists them as unaffected |

## Gen2-in-UEFI architecture (the honest split)

Three-stage split mirroring patch 04's own structure:

- **Stage P (payload, pre-OS)** — inside the crafted Booter transaction,
  falcgen-`cmp50`-style two-gadget chain (their field-proven capacity:
  per-write unit 0x2C bytes, depth bound 328 = hardware bound):
  1. `0x8e1b0 XP3G_PLM0 ← 0xffffffff` (gate open; host writes to `0x8e110`
     are rejected while closed — README:185-186)
  2. `0x8841c PRIV_MISC_1`: set 11|13, clear 12|14
  3. `0x8e120 XP3G_VAL0 ← 0`; 4. `0x8e110 XP3G_OVR0 ← 1`
  5. `0x88610 VSEC_HIERARCHY`: clear 12, set 0
  6. `0x8c2c0 CYA_0`: clear 2 (DIS_G2 chicken)
  7. `0x8c040 LINK_CONFIG_0 MAX_RATE[19:18] ← 2`
  8. `0x8c1c0 PL_LINK_RATE[19:18] ← 0x40000` (Turing encoding — NOT the
     GA100 whole-word 0x00240036)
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
  — flagged fleet risk).
- **Docs**: `efi-unlock/README.md` §"Cross-upstream operating rules (2026-12)".
- All uncommitted; bench matrix below is now the critical path (M1 first).
  **Bench status 2026-12-05 (evening): PAUSED — all CMP cards physically
  removed from llm2; both bench hosts (.58 llm2, .69) now run 2× RTX 3090 on
  stock Ubuntu 620.73.04 (open), kernel 7.0.0-44. M1–M5 resume when cards are
  reinstalled or moved to a new host; nothing else in this doc changes.**

## Bench matrix (decisive, in order)

| # | Question | Method | Go/stop |
|---|---|---|---|
| M1 | Do Stage P writes survive GSP boot on 50HX? | EFI payload writes + NO kick/TLS; post-boot read all 8 via gpu-peek-class BAR0 read + `lspci -vv` | survives → full-UEFI Gen2 viable; else Stage P shrinks to gate-open only + more moves to service. **Prior updated 2026-12-05:** Zagitta PR #378 (90HX Gen2 pass, live on open 620.73.04): "GSP-RM re-programs the link back to Gen1 during its own init, so the pass is repeated after nvidia has bound the card" — expect M1 = re-apply needed; **DONE 2026-12-05 — gen2-service v2**: repair mode re-writes all 8 policy words post-bind (gate re-open once, fail-closed `skip_gate_locked`), `--target-gen` + capability-min + step-down (LNKSTA-only), Zagitta timing (`--wait-driver`, 30 s apply delay, bounded retries); mock suite 20/20 (verified 3× runs) |
| M2 | Does bridge TLS + RL retrain from in-OS service land Gen2 on 20 GB x16 boards? | service on rjohny55-class board config; LnkSta-only acceptance | their 4-card Gen2 x16 precedent says yes |
| M3 | Stock-driver P2P via registry dwords on 610.57.04 50HX? | `NVreg_RegistryDwords="RMDynBar1P2PEnable=1;RMDisableFeatureDisablement=1"` + p2pBandwidthLatencyTest; NEVER combine with Gen2 keys (GSP-boot poison, findings 2026-08) | passes → patches 06/07 scope shrinks |
| M4 | GA102 `220d` payload on llm2 (six-write grammar + per-card MAGIC_D + 20-series-NO-FLR vs 30-series-FLR semantics) | port `efi-gen2-port-plan.md` ticket 04 window against their canary-pre proof template | kills 7–8 min ladder |
| M5 | Pre-OS full-kick arm per host (marker-gated) | only after M1/M2 | optional tier |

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
  operator memory.
- SBR claim window: XVE-page access pre-OS only inside claim+SBR window
  (no-SBR = hard hang 4 ms after first XVE read); a second in-transaction
  SBR re-latches ReBAR — never double-kick.
- ReBAR: probe per-card ceiling (2 G hang datum); placement demand =
  advertised max aligned window; overflow = Code-12 death class.
- Driver-pin guard: any driver bump still runs the six-step re-derivation
  checklist (`docs/CMP50HX-615-UNLOCK-INVESTIGATION.md`) — the 615-class
  breakage is inside signed firmware, invisible to normal porting.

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
