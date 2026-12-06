# GA102 multi-write payload grammar → CMP 90HX (`10de:220d`) adaptation spec

**Purpose.** Replace the "~6–7 chain executions" estimate and the 34-cycle /
~7–8 min rejoin16 re-apply ladder with the upstream FIELD-PROVEN single-chain
lane: the GA102 base-pivot (`falcgen --gate pivot`) carries **2..=59 privileged
writes per one Booter execution** — proven 59/59 on GA10x silicon 2026-11-30.
The full 34-mask Gen2 set + hygiene + witness + bonus tiers = **38 writes ≤ 59**:
one pre-OS chain execution, one FLR, done.

This spec supersedes parts of `docs/cmp90hx/efi-gen2-port-plan.md` (ticket 04's
decisive window). Supersession/confirmation ledger = Appendix A. It adds no
hardware steps of its own: E1–E3 (§5) slot into tickets 03–04.

**Pinned inputs** (clones under `work/upstream/`, manifest
`docs/cmp90hx/upstream/CLONES.md`):

| Source | Pinned SHA | Date |
|---|---|---|
| `physicsdolphin/nv-uefi-unlocker` | `091975d947f75540827fd37b6b2367fce46a3192` | 2026-12-05 |
| `Zagitta/gpu-unlock` | `7eb51bccae0a0b7e599e084d971170e9a1e82d0c` | 2026-10-28 |
| `jdowning100/cmpunlocker` | `2cdc63cf1ab80d8128cf9e77216e3f3c132b212f` | 2026-08-18 |
| `WildFlash1st/cmp90hx-unlock` (vendored EFI) | `76940ae583281daa2b883518a2e89b56c11d3a46` | 2026-08-22 |

Citation convention below: `PD:` = physicsdolphin clone root, e.g.
`PD:tools/falcgen/src/synth.rs:338` — line refs into the pinned trees. All
numbers are quoted, not re-derived.

---

## 0. What upstream proved (the load-bearing silicon facts)

The GA102 chain grammar was decoded from the bendy2/90HX golden V67 artifact +
exhaustive gadget census + interpreter replay — "isomorphic to TU102, same fuc5
frame machinery, different gadget addresses" (`PD:docs/pivot-research.md:133-147`):

| role | TU102 | GA102 | addr source |
|---|---|---|---|
| token (`mov $r10 $r0` + guard loop) | 0xCBD | **0xd44** | `PD:docs/pivot-research.md:140` |
| form-args (`$r11←$r10; $r10←$r0`) | 0x1F89 | **0x1fce** | `PD:docs/pivot-research.md:141` |
| writer (fuse-window write, canary 0x6140) | 0x10AA | **0x1101** (tail `mpopaddret $r3 0x4` @**0x1156** — multi-write continuation proven) | `PD:docs/pivot-research.md:142` |
| popper | 0x5FF | **0x860** | `PD:docs/pivot-research.md:143` |
| pivot popper (base pivot) | — | **`mpopaddret $r0 -0x1344` @0x699e** (census hit) | `PD:tools/falcgen/src/synth.rs:320-323` |
| fill | 0xCBD (= token, pun) | **0x19c (spin, ≠ any gadget → token pc must be planted explicitly)** | `PD:docs/pivot-research.md:145,154-156` |

GA10x bench season (3060 = GA106, `10de:2504`, 2026-11-30, all six boots in
`PD:docs/evidence/tu106-1f07/ga102-bench/`), corrected matrix per B6:

```
PLM flip + FLR survival + host SS writes   4/4
recipes six-write (in-window)              6/6  (B5: CANARY-PRE a=0xc0de00a5 b=0xc0de00a4)
pivot depth59 (-0x1344 base pivot + EC48/EC74 grid)  59/59  (B6: pre-FLR WITNESS 0x1480=0xc0de2019)
small-WPR and big-WPR metas                both green
no-FLR Windows handoff                     DEAD (legacy driver; B7 verdict)
```

Note the B2/B4→B6 reversal and its methodology (read-window): the walk latches
witness values but the booter's own DMEM sanitize wipes the scratch seconds
later — a canary-pre read ~2.4 s after the fire is too late, ~150 ms is enough
(`PD:docs/evidence/tu106-1f07/ga102-bench/B6-depth59-WITNESS-59of59.txt`).
The WITNESS line in the loader sits pre-FLR for exactly this reason
(`PD:loader/src/tx_booter.rs:1038`).

**The payloads that delivered were GA102-grammar payloads (`v67-ga102-*.bin`)
run on GA106 silicon** — i.e. the GA102 family grammar is cross-die proven
inside GA10x, one step of the transfer we must now make to `220d` (§4).

---

## 1. Lane choice

| lane | capacity / execution | proof status | per-execution cost | verdict for 220d |
|---|---|---|---|---|
| plain `--writes` (golden put-list) | 1 write | golden `2a0aa1f8…` byte-repro; production loader lane | 1 prime | compute-only precedent; too small |
| in-window 2-write splice (`synth_ga102_writes`) | 2 | interp-replay | 1 prime | historical |
| recipes six-write (`--gate six`) | exactly 6 (frame 7 needs `0x1000c` > DMEM top) | **FIELD-PROVEN 6/6** (B5) + ours on 220d (W3 rows, 5 masks/launch) | 1 prime; ≥2 launches need fresh healthy FWSEC re-prime | fallback only |
| **base-pivot (`--gate pivot`)** | **2..=59** (writes[0] structurally the PLM flip) | **FIELD-PROVEN 59/59** (B6) + interp 59/59 (`PD:docs/falcgen-manual.md:329`) | **1 prime total** | **CHOSEN** |
| FLR-separated multi-launch | unbounded-ish | research; AD102 second-fire timeout counterexample, guard semantics need surgery (`PD:docs/gate-inventory.md:119-126`) | prime+FLR ×N | not needed |

Capacity math vs our set:

- Write set (from rejoin16 + our opener law + witness discipline, §2):
  1 structural FEAT flip + 1 WPR_CFG opener + **34 masks** (XVE6 + XP3G17 +
  OPTB10 + FEAT_OVR_ECC) + 1 witness + 1 optional GFX PLM (+1 optional
  LNK_CAP mirror, WF variant, `WF:src/unlock_v2.c:1044`) =
  **37 mandatory, 38 with GFX, 39 with LNK_CAP**.
- `GA102_PIVOT_MAX_WRITES = 59` — interp capacity bisect: 59 walks fully green;
  60 dies at write[0] because "unit 59's tail word (payload 0xF980) clobbers
  the writer-1 splice route at 0xF978"; 62 panics the image bound. The earlier
  "capacity 75" claim was a unit-count miscalculation and is retracted
  (`PD:tools/falcgen/src/synth.rs:1667-1673`).
- Headroom: 59 − 38 = **21 writes**. No second design step
  (">59 = a second-base-pivot design step, not built",
  `PD:tools/falcgen/src/synth.rs:1768`).
- Six-write lane for the same set: ceil(38/6) = **7 executions** → this is the
  plan's "~6–7 chain executions" (efi-gen2-port-plan.md:12-13) — it collapses
  to **1** on the pivot lane. OS-side rejoin16 = 34 reload cycles ~7–8 min
  (`docs/cmp90hx/rejoin16-RESEARCH-NOTES.md:69-74`) → also 1.

Why one execution matters beyond wall time: our llm2 campaign's wall is that a
**second** chain execution never fires (run-#2 refusal, 0/49: findings.md
§"90HX llm2 final localization" + §"run #2 wall, modeled" — re-execution
requires a fresh healthy FWSEC run; llm2's in-OS re-prime errors FRTS 0xbe).
Every design that needs N>1 executions depends on the EFI re-prime being
healthy per-launch (port-plan O-1/O-6, with three mutually contradictory bench
laws). The pivot lane removes the dependency: **one prime, one execution, one
FLR, per boot**. WildFlash's "exactly 2 Booter executions per FLR-separated
mini-cycle, never a third" bench law (`WF:src/unlock_v2.c:5020-5027`) is
dissolved — we never ask for a third.

### Write-tuple encoding (both grammars, for the frame-builder unit test)

Six-write (`synth_six_ga102`, fill `0x19c`; == Zagitta `recipes.c` frame,
port-plan §1c/§W-6): entry `r3` canary-ptr `0x6140` @payload `0xF93C`, `V1`
@`0xF944`, `A1` @`0xF948`, entry pc `0x1110` @`0xF950`; frames k=0..4 at
`0xF954+0x18k`: r3=`0x6140`@+0, V@+8, A@+0xC, ret=`0x1110`@+0x14; frame 6:
`0xF9CC` r3, `0xF9D8` r0=3, `0xF9E0` ret→`0x576B` (SE/CSB handshake) →
`0xF9E4` `0x84C8` → `0xF9F0` `0x0D52` → `0xF9F4` `0x81EE` (HS clean exit).
(`PD:tools/falcgen/src/synth.rs:1150-1188`; entry = the `$r3` epilogue 0x1156
at sp=0xff3c — "the published 0x686 does not decode in this build".)

Pivot (`synth_ga102_pivot`, 21-word units @ 0x54 pitch): starts from the
single-write golden words (`(0xFF48,V1) (0xFF60,A1)` payload `0xF948`/`0xF960`
value/address slots, put-map `dmem-0x600`,
`PD:tools/falcgen/src/synth.rs:232-256`); then writer-1 tail splice:
payload `0xF980` route → `0x699E`, pivot-pop `r0=V2` @`0xF984`; landing sp =
DMEM `0xEC48` = payload `0xE648` (free-fill region, **above** the 0xC000-class
stack-underflow prior); token `pc=0xD44` @`0xE644`, `A2` @`0xE654`, form
`0x1FCE` @`0xE65C`, writer-2 `0x1101` @`0xE670`; grid units from route slot
`0xE674` (writer-k entry sp = EC74 = payload `0xE074`): each unit = route word
(`0x860` mid-chain / `0xD52` for the last writer), popper frame (zeros,
`r0=V_{k+1}` @+0x1C, pc=`0xD44` @+0x24), token frame (zeros, `r0=A_{k+1}`
@+0x34, pc=`0x1FCE` @+0x3C), form frame (zeros, pc=`0x1101` @+0x50).
(`PD:tools/falcgen/src/synth.rs:338-403`.)

Dispatch contract note: the "FF38-$r3" dispatch is the **TU102** six-write
entry contract (silicon pop at `sp=0xFF38`, r3@+0, V@+8, A@+0xC, pc@+0x14;
falsification history FF40-$r2 → mbox0=0x47 canary-fail spin,
`PD:tools/falcgen/src/synth.rs:726-745`; `PD:tools/falcgen/src/sim.rs:45-46`).
The GA102 analogue is fixed by payload self-detection: `[0xF950]=0x1110` → six
lane (pc `0x1156`, sp `0xFF3C`); otherwise token/pivot (pc `0xD44`, sp
`0xFF3C`) (`PD:docs/falcgen-manual.md:311`).

---

## 2. Per-group write list for the 220d payload (single chain)

Order = execution order (falcgen `--writes` semantic,
`PD:docs/falcgen-manual.md:365-366`). Values `0xffffffff` unless noted.
Status column key: **[L220d]** = landed on OUR `10de:220d` via a 610 chain
(success-recipe.md §2 rows / findings.md); **[J16]** = jdowning bench-proven
GA102 (one write per FLR-separated module load, `work/upstream/jdowning100-cmpunlocker/bench/rejoin16-apply-all.sh:62-99`); **[NAT]** = NatsumeAi `.07` second GA102 record — walks the identical 34 addresses one-per-load on 220d VBIOS 94.02.74.00.07 with published Gen2-x4 results (`NatsumeAi.../scripts/cmp90hx-gen2-consume.sh:18-27`; self-reported, no raw logs — grades one notch below [J16], closes the former 'only silicon record' gap);
**[UP]** = upstream GA106/GA102-silicon proven; **[PC]** = needs per-card read/verify.

| # | addr | value | group | status / note |
|---|---|---|---|---|
| 0 | `0x823804` | `0xffffffff` | FEAT door | **[L220d][UP]** — pivot writes[0], **structurally fixed** ("the window words carry it", `PD:tools/falcgen/src/synth.rs:344-346`); lands every boot run #1 on llm2 |
| 1 | `0x001fa7cc` | `0xfffff0ff` | WPR_CFG opener | **[L220d]** — executor law + enables the host WPR2/FRTS restore path; readback expects `0xfffff0ff`, not FF (port-plan W-7). Pivot moves it from frame-1 to writes[1]: fuse-window writes are PLM-immune with arbitrary-address landing (8 address classes proven, GA106 bench: `PD:release/RELEASE-NOTES-2.2.0.en.md:61`), so no hardware order dependency is lost |
| 2 | `0x0088fe8` | `0xffffffff` | XVE | **[L220d]** W0 baseline `0xffffffcf` makes any change unambiguous; the decisive target (ticket 04 f4); also half of the Wh1stle05 minimal-2 |
| 3–5 | `0x0088fec/8ff0/8ff4` | `0xffffffff` | XVE | **[L220d]** — landed W3b–W3h, eight identical reproductions |
| 6–7 | `0x0088ff8`, `0x0088ab4` | `0xffffffff` | XVE | **[J16]** only (bench-proven; not landed on llm2 yet) |
| 8–24 | `0x008e1b0..0x008e1f0` ×17 | `0xffffffff` | XP3G PLM plane | **[J16]**; never landed on 220d by any payload we control — E3 territory. Upstream has **zero** GA10x-silicon data for the XP3G plane (see §4). W0: `0x8e1b0=0xffffff8f` (armed) |
| 25 | `0x00823800` | `0xffffffff` | FEAT_OVR_ECC | **[L220d]** — after `0x823804` naturally (PLM law satisfied structurally by pivot order) |
| 26–35 | `0x008200d0..0x008200f4` ×10 | `0xffffffff` | OPTB (fuse-ctrl PLM block) | **[J16]**; re-locks after warm reboot; "Gen2 provably works with OPTB locked" (rejoin16-RESEARCH-NOTES.md:189-190) → optional tier; capacity math includes them anyway — no tier-skip decision needed pre-flight |
| 36 | `0x00823b04` | `0xffffffff` | GFX PLM (bonus tier) | **[J16]**; not Gen2; free under budget, keep in v1 |
| 37 | `0x00001480` | `0xc0de00xx` | **witness** | **[UP]** methodology — 0x1480/0x1484 are the loader CANARY-PRE/WITNESS scratch (`PD:docs/falcgen-manual.md:418-420`); read **pre-FLR**; on 220d our EFI itself does the read (no 2.4 s race) |
| 38* | `0x00088084` | `0x00453d02` | LNK_CAP mirror (WF variant, optional) | `WF:src/unlock_v2.c:1043-1044` v2.100 note (silicon clamps max_speed to 5 GT/s); our validated lineage regenerates the capability via policy reflection (upstream layer-map: `PD:docs/cmp-gen2-sm-unlock-assessment.md:68`) — include only if E3 wants the "card advertises Gen2" datum pre-boot |

\* optional; 39 total ≤ 59.

**Not in the payload (host-side after the doors open — upstream budget rule
"主机侧补写不占预算", `PD:docs/gate-inventory.md:106-107`):** the Gen2 speed
path (`PRIV_MISC_1 0x8841c`, `CYA_0 0x8c2c0`, XP3G OVR/VAL, `LINK_CONFIG_0
0x8c040` MAX_RATE, `PL_LINK_RATE 0x8c1c0`, LTSSM kick, `OPT_MAGIC 0x820520`,
VSEC) and SS0/SS1 — kernel 0016/0017 or EFI-host, unchanged from the plan.

**MAGIC_D / VAL per-card handling [PC].** The XP3G VAL descriptor value is
**die-local**: `VAL3 ← the card's own PCIE_MAGIC_D (0x820520)` works; a
borrowed A100 value (`0x200000`) is **inert** on TU106
(`PD:docs/evidence/tu106-gen2-policy-probe/README.md:238-244`, "VAL3=本卡
MAGIC_D 才有效" die-locality nailed; `0x16480000` TU106 read: same file :68,78-79).
`PCIE_MAGIC_D` is dictionary'd at `0x00820520` with the bit21/bit25 face decode
(`PD:tools/ssdiag/main.rs:5031,5882-5900`); consumer GA10x reads are PL0-visible:
GA102 (2204) = `0x10a80000`, bit21=1 consumer factory state, GA106 consistent
(`PD:docs/reading-notes.md:972-1000`); `XP3G_STATUS3` mirrors MAGIC_D across
families. **Conflict to settle at E3:** jdowning's rejoin16 speed path
hardcodes `0x8e12c←0x00200000` (the A100-line bit21-shaped value)
(`work/upstream/jdowning100-cmpunlocker/90hx/0016-...patch:69-70,322-323`) —
bench-validated on his GA102 card(s) only. Per upstream's die-locality law,
fleet rollout must replace the constant with a per-card `0x820520` read
(strongest corroboration, jdowning cross-audit 2026-12-06: his validated
220d card reads `0x00820520 = 0x16e80000` — `bench/bar0-baseline.txt:9`,
mirrored by `XP3G_STATUS3 :11` — yet his flow hardcodes the A100
`0x00200000` into VAL3 and still trained Gen2: the constant was inert on
his own die too. E3 bisection candidate: OVR3/VAL3 may drop entirely on
220d. Related dialect note: the WHOLE-WORD `0x8c1c0←0x00240036` is
written by jdowning's GENERIC block (`driver/patches/pcie-gen2.patch:230`
+ constant :25 — value = seed|0x40000 under field [18:17], cf. ngthaihoc
link_test arithmetic), and by every GA100 cmpunlocker tree (lixiang
:230, constants.yaml:77); his GA102-validated 90hx/0016 path omits PL,
and our shipped 0016 follows it — 220d Gen2 demonstrably trains with
LINK_CONFIG_0 alone. PL stays in the payload word list as belt-and-braces
unless E3 trims it. E3 checklist adds: `0x8200fc` OPT_PLM (opened by
every GA100 privilege set — amogh/lixiang patch:84-91 — absent from our
90HX table/38-word list; jdowning GA102 runs without it, so likely fine,
verify at bench) and post-chain WPR-permission audit `0x1fa814/0x1fa818`
bits 0xf00 (lixiang EFI booter.c:284-301,371: "each SEC2 invocation can
recreate WPR2 permissions" — check/restore alongside restore_frts))
(A/B per card; the mask table itself is unaffected because VAL writes are
host-side).

---

## 3. FLR / restore sequencing rules for 220d

Per-family semantics settled upstream (`PD:release/RELEASE-NOTES-2.2.0.en.md:19`
rc4; `PD:loader/src/tx.rs:1743-1778`; B7 `PD:docs/evidence/tu106-1f07/ga102-bench/B7-noflr-CLOSED.txt`):

1. **30-series MUST FLR.** A fired heavy-secure SEC2 can only be stopped by
   the FLR (PCIe-level reset, below every PLM) or power loss. Every payload-side
   and host-side cleanup alternative was falsified: payload can't reach its own
   engine block through the fuse window; host ENG_RESET is PLM-locked with
   reset-never-ready (HW bug 3419321); CPUCTL START-clear writes latch but the
   core keeps re-writing MBOX0=0x15. No-FLR handoff = Code 43 / kernel deadlock
   on legacy (6 boots, 5 synthesized states). `\tx-no-flr.txt` = forensic only.
2. **FLR placement:** exactly our W-10 tail, now with an upstream-verified
   readback contract: run the chain → read back all expected values + witness
   **pre-FLR** (the ~150 ms window; the erase race §0) → FLR → the loader's
   `flr_phase(..., expect_unlock)` + `POST-FLR: verified (selectors survive
   AON)` pattern (`PD:loader/src/tx.rs:1824-1834`).
3. **What survives the FLR:** FEAT PLM + SS selectors are AON-island and hold
   across FLR (`PD:AGENTS.md` §3.2 row "FEAT_OVR_PLM"; `PD:docs/falcgen-manual.md:424-428`).
   XVE-plane FLR survival is **first-party 220d-proven** (landed frame
   `0x823804` + XVE ×4 survived FLR + production bind, success-recipe.md:369).
   XP3G/OPTB planes post-FLR on 220d = grade at E3 (OPTB re-locks even on warm;
   Gen2 works without it).
4. **Turing's law does NOT port:** 20-series must NOT FLR (Turing FEAT PLM
   relocks post-FLR); 40-series both. Do not transplant any
   `tu10x-no-flr`-shaped branch onto the GA10x lane.
5. **Restore chains (the `restore-ga102` preset) — lessons even though no-FLR
   is closed for us.** The 46-write maximal-restore chain
   (`PD:tools/falcgen/src/synth.rs:1814-1898`, ≤ 59 budget, delivered on GA106
   silicon with FLR enabled as B8 negative control) codifies three ordering
   laws we should reuse if our payload ever grows cleanup writes:
   - **WPR2 teardown goes FIRST while the fuse-window path is pristine** —
     in the 46-chain with restores before the teardown, the WPR2 pair was the
     only miss; "the MMU_LOCK / fuse-space restores in between are the
     suspected interferers" (`PD:tools/falcgen/src/synth.rs:1832-1838`).
   - **The SEC2 ENG_RESET pulse must be the absolute last write** — the SEC2
     is the executor and the pulse kills the walk (ENG_RESET bit self-clears)
     (`PD:tools/falcgen/src/synth.rs:1882-1896`).
   - B8 isolation result: `44 door relocks + FLR = normal in-system SS unlock`;
     "the GA10x unlock face = one gate + two selector writes, nothing else"
     (`PD:docs/evidence/tu106-1f07/ga102-bench/B8-restore-FLR-NEGATIVE-CONTROL.txt`).
6. **Signature restore contract stands** (both lineages): the stock
   `.fwsignature` pointer must be restored before the OS's own booter load —
   production canary re-opens FEAT every boot from the stock path
   (port-plan W-6; `Z:unlock_610.c:1156-1166`).

---

## 4. Proven-vs-unproven delta (what upstream did NOT prove for `220d`)

PROVEN by upstream silicon (GA106 `2504` unless noted):

- six-write 6/6 and **pivot 59/59 delivered, in order, with exact readback**
  (B5/B6 files) — using **GA102-grammar payloads on GA106 hardware**, so the
  grammar transfers across GA10x dies (same family booter; grammar is pinned to
  the **booter build**, not the die: pearlfortune's 580→610 gadget-shift table =
  "every per-die grammar must pin the booter version",
  `PD:docs/pivot-research.md:301-303` — our pin is the same 610.43.03 as theirs).
- Fuse-window writes: PLM-immune, arbitrary-address landing (8 address classes).
- FLR necessity + AON survival + post-FLR driver acceptance (B1–B4 4/4 green).
- Witness/canary methodology incl. the erase-race window.
- Single-write GA102 lane on **consumer** GA102 devices: 2203/2204/2206/220a/
  2208/2216/2205 green in the loader compat matrix, whole span `0x2200..=0x223f`
  routed (`PD:docs/compatibility.en.md:57`). **`220d` appears only as routed,
  not as a field-verified device row.**

UNPROVEN for CMP 90HX `220d` (our delta — do not paraphrase away):

1. **Depth > 6 on the GA102 die** (grid walk EC48/EC74 landing heights) —
   never run on a GA102 silicon; closed only on GA106.
2. **XP3G×17 + OPTB×10 payload landing on 220d.** Upstream GA106 never walked
   those planes; upstream's TU106 payload lane wrote XP3G×4 on a die where
   XP3G PLM0 was found **natively open** (gen2-policy-probe round 5). The only
   silicon record for GA102 XP3G/OPTB payload opens is jdowning's bench (one
   card class, different host/VBIOS). OQ#12 also flags GA102-vs-TU102 XP3G
   relock-value variance (`PD:docs/open-questions.md:18`, "cmp90hx 实证 GA102
   拒写" = host writes refused, consistent with masks needing chain opens).
3. **The 21xx/22xx gating note:** upstream's own Gen2 feature verdict says
   "gate discipline: mining-card device IDs only (30/40/50HX = 1exx/21xx,
   90HX = 22xx) … 90HX (GA102) **needs separate proof**" — OPT_GEN23 eFuse
   bit0 burned, same-fuse-burned 170HX was still cracked via XP3G, "GA102
   untested" (`PD:docs/cmp-gen2-sm-unlock-assessment.md:23`). Our first-party
   work (Wh1stle05 minimal-2 `{0x823800, 0x88fe8}` + jdowning superset + our
   own `0x88fe8` landing on llm2) is exactly that separate proof; upstream
   supplies the **capacity**, not the **policy-set** validation.
4. **220d CMP `MAGIC_D` value** — consumer GA102 reads `0x10a80000`; CMP SKU
   may differ (die-local law, §2) → per-card read at E3.
5. **OPTB behavior on llm2-class hosts** — jdowning notes OPTB re-lock after
   apply "on some boots"; llm2 already diverged once (v2's landed `0x88fe8`
   re-locked by the next window, findings.md:238). Mask accumulation
   assumptions must be re-measured, not inherited.
6. **Our run-#2 wall is NOT upstream's wall** — theirs died only to a
   second execution; the pivot asks for one. But conversely, upstream never
   had to run **two chain executions in one EFI process**, so if we ever fall
   back to lane six×7, llm2's hostility (FRTS 0xbe re-prime) remains unproven
   ground.

---

## 5. Open risks + the 3 cheapest decisive experiments

Risks (ranked):

- **R1 (was O-6/O-1):** pre-OS single-prime chain on llm2 — E2/E3 answer it;
  no multi-prime dependency remains (that is the point of the lane choice).
- **R2:** pivot grid landing (EC48/EC74) interacts with 220d SKU state
  (mixed-fleet interference / VBIOS drift) — mitigated by the depth instrument:
  a mid-chain death leaves the last-write residue, re-run at half phase to
  CRT-localize (`PD:tools/falcgen/src/main.rs:483`).
- **R3:** grammar/asset pinning — payload words valid only for booter build
  610.43.03; we and upstream pin the same; never mix with 580-era tables
  (shift table, `PD:docs/pivot-research.md:301-303`).
- **R4:** host pre-OS readback validity of landed masks (O-3 unchanged).
- **R5:** wedge hazard on XP3G/link writes — rejoin16 hazard rules and the
  wedge guard (exact-FF needs vendor/device + BOOT0 guard) carry over verbatim
  (port-plan W-8).
- **R6:** VAL3/MAGIC_D hardcode (jdowning 0x200000) vs die-locality law (§2).
- **R7:** writing `0x823804` as writes[0] before WPR_CFG — analysis says order
  is free for fuse-window writes (§2 row 1); E3's exact readbacks settle it.

Experiments, cheapest first (offline-before-bench is upstream's own discipline —
constitution #8 "先 mock 后真机", `PD:AGENTS.md:27`; replay/sim tooling `falcgen sim`,
`PD:docs/falcgen-manual.md:273-350`):

- **E1 — offline sim (zero hardware; ticket 03 gate).** Regenerate the GA102
  SEC plaintext from our pinned 610.43.03 bindata + the public debug key
  (their pipeline: "明文再生 … 由 pinned 610.43.03 bindata + 公开 debug key
  离线再生，全流程零实机接触", `PD:docs/gate-inventory.md:102-104`),
  then:
  `falcgen synth --family ga102 --gate pivot --writes <§2 table> --out p38.bin`
  (+ manifest sidecar) and `falcgen sim --family 30 --payload p38.bin` —
  expect the chain-replay lane (pc 0xD44/sp 0xFF3C auto-detected) to decode all
  38 writes in order through the fuse-window triplets + teardown, exactly as
  their 59/59 walk replays (`PD:docs/falcgen-manual.md:329`). Wire
  `synth_six_ga102`/`synth_ga102_pivot` outputs into our frame-builder unit
  test as byte pins (replaces port-plan W-11's six-frame-only test).
  Also synthesize the depth validator for E2:
  `falcgen synth --family ga102 --gate pivot-cycle --cycle-count N` (3..=59).
- **E2 — bench discriminator, one boot, zero-gate writes (ticket 04 window,
  upgraded).** Their first-shot convention (AD107 precedent): incrementing
  witness writes to a scratch register, "zero-gate", before any real door —
  `--gate pivot-cycle` payload: writes[0] = the real PLM flip (doubles as
  unlock) + N−1 cycle writes to `0x1480` (base `0xC0DE2000`, mod-P period so a
  full traversal has an **exact** expected value:
  `expected = base + (count-2+phase) mod period`, `PD:tools/falcgen/src/synth.rs:1675-1707`).
  Read pre-FLR inside our EFI (and again via post-boot mmap). Exact value =
  grid alive on 220d silicon. Failure = grid dead on this SKU → fall back to
  lane six×7 (no regression vs old plan) and re-run at `--cycle-phase` half for
  localization.
- **E3 — bench full ladder-in-one (ticket 05, first LANDED-class boot).**
  The real 38-write pivot payload + per-frame expected values + full-table
  sweep pre-FLR + FLR (rules §3) + post-boot mmap grading with the wedge
  guard; simultaneously read `0x820520` per card (MAGIC_D datum for the fleet
  question) and grade XP3G/OPTB plane survival + Gen2 retrain via the existing
  kernel path. OPTB/GFX tiers stay in (capacity permits) — the tier-skip
  bisect loses its time-pressure justification.

Cost order: E1 = compute only; E2 = one boot, zero risk beyond the plan's
existing ticket-04 exposure (same window, strictly more information); E3 = the
window ticket 05 already budgeted, minus 6 launches of it.

---

## 6. Source citations (pinned)

Upstream `physicsdolphin/nv-uefi-unlocker @ 091975d947f75540827fd37b6b2367fce46a3192`
(`work/upstream/physicsdolphin-nv-uefi-unlocker`):

- `tools/falcgen/src/synth.rs` — `synth_ga102` (single write + put-map) :223-262;
  in-window 2 :264-318; `synth_ga102_pivot` :320-403 (grid :354-401,
  field-proven doc :331-337); `synth_six_ga102` :1150-1188; recipes6 grammar
  header + 6-cap :471-495; FF38-$r3 TU102 contract :726-745;
  `GA102_PIVOT_MAX_WRITES=59` + bisect + "75 retracted" :1667-1673;
  depth validator :1675-1707; `write_budget`/`budget_table` (ga102 lanes)
  :1740-1773; `preset_restore_ga102` :1814-1898.
- `tools/falcgen/src/sim.rs` — lane detection FF38-$r3 :40-60.
- `tools/falcgen/src/main.rs` — pivot-cycle ga102 3..=59 FIELD-PROVEN wording
  :471,483,508.
- `docs/falcgen-manual.md` — four-family × three-mode matrix :384-391 (30-series
  row :390); sim two lanes + ga102 detection :299-313; pivot capacity
  verification table (silicon 59/59 vs interp 59/59) :325-336; six-write
  witness registers + read-pre-FLR + erase-race :418-423; GA10x lane note
  (AON, host SS writes, no-FLR=B7) :424-428.
- `docs/pivot-research.md` — GA102 grammar decode + gadget role table :133-175;
  90HX ecosystem inventory (bendy2 V67 = golden; pearlfortune stockflow = same
  single-write table ×20 fires; "no multi-write payload type exists" in the
  90HX ecosystem) :283-306; GA10x no-FLR season :308-329.
- `docs/gate-inventory.md` — budget physics TU2/GA1/AD4 + composite census :97-104;
  host-side writes cost no budget :106-107; breakthrough paths (pivot reversal;
  FLR-separated multi-launch with AD102 counterexample) :108-126.
- `docs/cmp-gen2-sm-unlock-assessment.md` — Gen2 mechanism (Turing-proven
  register set), XP3G gate must open in-payload, **21xx/22xx gating discipline +
  "90HX needs separate proof"** :12-25; Gen2/Gen3 layer map :64-74.
- `docs/evidence/tu106-1f07/ga102-bench/` — `B5-six-witness-CANARY-PROOF.txt`,
  `B6-depth59-WITNESS-59of59.txt`, `B7-noflr-CLOSED.txt`,
  `B8-restore-FLR-NEGATIVE-CONTROL.txt` (+ B1–B4 logs).
- `docs/evidence/tu106-gen2-policy-probe/README.md` — VAL3←own-MAGIC_D
  :63-84; final 3-write clamp recipe :193-222; A100-value inertness (die-local)
  :238-244; XP3G block map/PLM sub-domains :257-277.
- `loader/src/tx.rs` :125 (CANARY-PRE), :1743-1778 (per-family FLR semantics),
  :1824-1834 (FLR + AON verification); `loader/src/tx_booter.rs` :1038
  (pre-FLR WITNESS). `assets/src/manifest.rs` :88-89 (GA102 golden
  `2a0aa1f86d0b6afff5214d641d87d46dc98ef06ed908ff05d0ddbad5ffb7e197`).
- `tools/ssdiag/main.rs` :5031, 5882-5900 (PCIE_MAGIC_D dict + bit faces);
  `docs/reading-notes.md` :972-1000 (GA102 `0x10a80000`, consumer bit21,
  XP3G_STATUS3 mirror); `docs/open-questions.md` :18 (OQ#12 XP3G relock
  variance, GA102 write refusal); `docs/compatibility.en.md` :57 (GA102 device
  rows, `0x2200..=0x223f` routed, `220d` routed-only).
- `release/RELEASE-NOTES-2.2.0.en.md` — rc4 per-family FLR semantics :19;
  falcgen 0.3.0 feature list (ga102 base-pivot 59, restore gate 46-write) :67;
  matrix 30-series row :75; eight-address proof :61.

Others:

- `Zagitta/gpu-unlock @ 7eb51bcc` — `kernel/gpu_unlock/recipes.c:5-53`
  (six-frame + `ga102_words/slots`), `:200-228` (opener table), `:246-259`
  (booter expectations); `payload.h:24-28` / `payload.c:41-65` (slot geometry);
  `unlock_610.c:1209-1330` (6-launch batching + fill rule), `:1168-1206`
  (`restore_frts`), `:1156-1166` (stock signature restore).
- `jdowning100/cmpunlocker @ 2cdc63cf` — `bench/rejoin16-apply-all.sh:62-99`
  (36-entry PAYLOAD_WRITES), `:101-117` (warm fast-path, OPTB exclusion);
  `90hx/0016-6104303-cmp90hx-stockflow-rejoin16-pcie-jtag-plm.patch:69-70,
  322-323` (VAL3←0x200000 / OVR3←4 hardcode).
- `WildFlash1st/cmp90hx-unlock @ 76940ae5` (vendored `docs/cmp90hx/upstream/wildflash-efi/`)
  — `src/unlock_v2.c:992-1047` (g_rj16 37-entry table incl. `0x88084` LNK_CAP
  variant), `:5014-5116` (FLR-separated mini-cycle fire walk, ~15 s each),
  `:5020-5030` (2-executions-per-prime bench law; masks survive FLR, die at
  reset).
- Internal: `docs/cmp90hx/efi-gen2-port-plan.md` (superseded assumptions, see
  Appendix A); `docs/cmp90hx/rejoin16-RESEARCH-NOTES.md:69-74,104-118,129-139`;
  `docs/cmp90hx/gen-feasibility.md:40-66,146-156`; `docs/cmp90hx/success-recipe.md:112-136,170-200,327,369`;
  `docs/cmp90hx/pre-driver-probe-w0.md` §2-§3; `findings.md:223-320,380-412,638-650`.

---

## Appendix A — efi-gen2-port-plan assumption reconciliation

| plan assumption (locus) | upstream status | consequence |
|---|---|---|
| "6 privileged writes per chain execution → ~6–7 chain executions" (plan:12-13) | **SUPERSEDED** — 59/execution FIELD-PROVEN (B6) | ladder = 1 execution; tickets 04/05 reshape per §1/§5 |
| per-launch re-prime independence, O-6, three contradictory bench laws (:557-565) | **DISSOLVED** — one prime, one execution | O-6 no longer gates the design |
| 2-booters-per-prime (WildFlash) vs many-per-prime (Zagitta) vs 1/boot (llm2 ko) | **EXPLAINED** — llm2's wall = second-execution; FLR+re-prime per prime is upstream's normal shape but GA10x *must* end in FLR (B7) | keep "one execution per prime" as policy |
| payload substrate = Zagitta 6-write two-gadget frames (W-6) | **CONFIRMED byte-level** — `synth_six_ga102` == recipes frame (V/A slots, 0x1110 body, 0x576B/0x84C8/0xD52/0x81EE tail) ; pivot lane is a third substrate, also pinned | frame-builder test gains pivot-pins (W-11) |
| executor law "WPR_CFG first" (:490, success-recipe §3.1) | **RELAXED with evidence** — fuse-window = PLM-immune arbitrary landing (B-bench 8 classes); pivot enforces writes[0]=FEAT flip structurally | WPR_CFG → writes[1]; E3 verifies readback |
| "PLM law" FEAT→0x823800 ordering | **CONFIRMED** and automatic (writes[0] = FEAT flip) | none |
| masks survive FLR (W-10 rationale, WF :5028-5030) | **CONFIRMED** for FEAT/SS (AON) + first-party XVE (success-recipe:369); XP3G/OPTB post-FLR on 220d = E3 grade item | §3 rule 3 |
| final FLR + no-MMIO-after + no NVRAM after unlock (W-9/W-10) | **CONFIRMED** (B7: FLR is the only cleanup; upstream flow does exactly FLR→verify→handoff) | none |
| no-FLR handoff variants (any "skip FLR" idea) | **CLOSED NEGATIVE on GA10x** (B7; #242 ablation) — `\tx-no-flr` forensic only | drop from design space |
| O-4 wall time (~15 s/mini-cycle, 6 launches ≈ 1.5–2.5 min; 37-walk ≈ 10 min rebooted two boards) | **SUPERSEDED** — one walk in-window + grid, single fire; WildFlash's mid-walk reboot hazard class vanishes | O-4 retires |
| 7-8 min OS rejoin16 ladder as fallback per-boot cost | CONFIRMED as fallback-lane cost only | §1 |
| ticket-04 grading = kernel-side mmap readback, wedge guard mandatory (:499-500) | CONFIRMED (identical philosophy upstream: readback is the only verdict; erase-race adds the *pre-FLR* timing rule) | §0/§3 rule 2 |
| Gen2 for GA102 as a feature needing its own proof | CONFIRMED still open — upstream's 22xx note "needs separate proof" | §4 item 3 |
| jdowning speed-path constants (VAL3=0x200000 etc.) portable | **CHALLENGED** — die-local VAL3 law (TU106 round-8b) | per-card MAGIC_D read + A/B (§2) |

*End of spec.*
