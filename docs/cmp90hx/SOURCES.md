# SOURCES — canonical link ledger (user-provided + discovered)

Every external link referenced by the 90HX Gen2 campaign, with where its
substance is reflected in this repo. Links are preserved regardless of
outcome. (Bash-greppable: one URL per bullet.)

## Articles

- https://habr.com/ru/articles/1087254/ — iatethelogs **part 4**
  (2026-09-27): **first published CMP 90HX P2P + Gen2 x16 datapoint** — P2P
  at Gen1 (3.08/3.35 GB/s vs 1.60 staged), the IOMMU-`identity` fix (250 MB/s
  trap; ACS exonerated), cross-socket NODE limits, and 6.70 GB/s symmetric
  after his Gen2 ladder. His P2P + Gen2 automation is in pwner (below).
  Full analysis: `docs/cmp90hx/rm-levers-and-p2p.md` §1-2.
- https://habr.com/ru/articles/1082724/ — iatethelogs, "Часть 3. Кремний
  взломал кремний…" (2026-09-15): first-confirmed **PCIe Gen2 x16** claim for
  CMP 90HX. Method = same stock-module-first → patched-handoff → rejoin16
  shape we vendored. **llm2 step-by-step verdict (windows #9–#10 evidence,
  preserved here because the analysis lives nowhere else):** their chain
  fails on llm2 at exactly ONE step — the Gen2 mask writes ride rejoin16
  run #2, refused here 0/49 (per-load-internal, healthy stock FWSEC
  preceding doesn't help); everything else in their sequence works on llm2
  (handoff run #1 2/2 `SS0=0x88888888` `status=0x0`, compute unlock every
  boot, FLR, retrain). Their `relock()` readback check would fail on llm2
  (FEAT-page CPU writes inert, window #9). Their x16 additionally required
  **soldering lane capacitors (220 nF)** — llm2's card trains
  `Width x4 (downgraded)`, so even a landed Gen2 ≈ jdowning's x4. Author's
  own framing ("nothing I found online worked for me either") = existence
  proof on one machine, not a portable recipe; llm2 is now the best-
  documented counter-example (per-step telemetry, ticket 03).
- https://habr.com/ru/articles/1020334/ — same author, part 1 (dual-Xeon
  CMP fleet build context).
- https://habr.com/ru/articles/1076224/ — same author, **part 2** (linked
  from part 4's series index 2026-10-31; content unread — presumed the
  PCIe-lane-soldering/Gen2 hardware story referenced by parts 3-4). TODO:
  read when convenient, reflect here.

## Unlock repos (lineage)

- https://github.com/bendy2/cmp90hx — V67 stockflow origin for CMP 90HX.
- https://github.com/pearlfortune/cmpunlocker — production compute unlock;
  llm2 serving flow. Reflected: `patches/cmp90hx/0014/0015`, findings.md.
  RF-window fetch (2026-10-31): release bundle
  `…/releases/download/v0.1.28/cmpunlocker-v0.1.28-linux-x64-90hx-stockflow.tar.gz`,
  sha256 `19c67cd0cb2df5ee10ea28c97ada756ada309553f2500129f973c3adf84f99c3`
  (against published SHA256SUMS); v0.1.28 tag = commit `f60330c`.
- https://github.com/jdowning100/cmpunlocker — rejoin16 Gen2 path +
  `90HX-GEN2-RESEARCH-NOTES.md` (vendored here as
  `docs/cmp90hx/rejoin16-RESEARCH-NOTES.md`) + `bench/rejoin16-apply-all.sh`.
  Tested 1:1 → 0/49 on llm2; see ticket 03, `upstream-issue-draft.md`
  (b1, ready to post).
  RF-window clone (2026-10-31) at commit `2cdc63cf1ab8`: vendored `0016` patch
  + `build-candidate-with-rejoin16.sh` byte-identical (md5 `3a9fff52`/`625e20a8`);
  patches 0014/0015 absent from git — ship only in the release bundle above.
- https://download.nvidia.com/XFree86/NVIDIA-kernel-module-source/NVIDIA-kernel-module-source-610.43.03.tar.xz
  — RF-window build input, sha256 `7e118923c7a23edc36114d63273a46e3e04e9af98695a42203e7ac2dfe9fc1dc`
  (pinned by the author's build script; verified on llm2 before build).
- https://github.com/Wh1stle05/cmp90hx — published 2×90HX landings (6.8.0-
  139). Vendored: `docs/cmp90hx/upstream/wh1stle05/` (see VENDORED-NOTE.md).
- https://github.com/iatethelogs/cmp90hx_pwner — Habr part-3 tool. Vendored:
  `docs/cmp90hx/upstream/iatethelogs/`.
- https://github.com/WildFlash1st/cmp90hx-unlock — Linux research + EFI
  pre-OS. Vendored: `docs/cmp90hx/upstream/wildflash-linux/`,
  `wildflash-efi/`.
- https://github.com/WildFlash1st/cmp90hx-unlock-for-windows — Windows port.
- https://github.com/xrip/cmp50hx-unlock — this repo's upstream (CMP 50HX
  unlock; `NO_EFI_VERDICT` boot-gate context).

## Found 2026-10-31 (user-provided pointer → material discovery)

- https://github.com/KohakuBlueleaf/KohakUnlock — HEAD `584ca0e4`,
  GPL-2.0. TU102 initramfs one-shot executor + docs; Ampere = Zagitta
  (external); AD102 Windows/UEFI source. No Gen2/90HX content. Key extracts:
  `docs/AMPERE.md` (4×3090 on kernel 6.8.0-147, driver 595.99.02; failure
  lessons incl. wedge recovery), `docs/AGENT-GUIDE.md` (fail-closed rules,
  ROM-export caveat "PCI ROM export may stop at the standard image chain;
  private NVIDIA extension images can be beyond it"). Reflected:
  `docs/cmp90hx/upstream/zagitta-gpu-unlock/README.md`, findings.md,
  alt-paths-scope.md #5.
- https://github.com/PipelineDude/gpu-unlock @ `a3777e7` (branch cmp90hx-gen2, head of Zagitta PR #378; third-party, open 2026-12-06) — the gen2.c/recipes we cross-read (in-kernel delayed_work, NOT a systemd service; no `0x8e1b0` writes; `gen2_delay_ms=30000`; PM-notifier resume re-apply). Cloned: `work/upstream/PipelineDude-gpu-unlock` @ `a3777e7` (branch cmp90hx-gen2, depth 2) — verified in-tree: `kernel/gpu_unlock/gen2.c` (delayed_work ×6, `gen2_delay_ms=30000`), zero `0x8e1b0` writes, PM-notifier path in main.c. Pinned Zagitta clone `7eb51bc` is depth-1 with zero gen2 code.
- https://github.com/Zagitta/gpu-unlock — HEAD `7eb51bccae0a0b7e599e084d971170e9a1e82d0c`,
  GPL-2.0, 13.6k★. Pre-driver initramfs V67 executor; **new primary path #5**
  (port to 90HX Gen2 write table). 6-write GA102 frames (`recipes.c:5-53`),
  multi-launch-after-one-FWSEC (`unlock_610.c:1211-1310`), `GA102(0x220d)`
  already listed (`recipes.c:419`), runtime FWSEC from ROM BAR
  (`unlock_610.c:792-833`). Full file-referenced note:
  `docs/cmp90hx/upstream/zagitta-gpu-unlock/README.md`.
- https://github.com/Zagitta/gpu-unlock/issues/17 — dual-3090 success on
  pinned `a9b0c75` (multi-GPU pre-driver corroboration).
- https://github.com/Zagitta/gpu-unlock/issues/23 — non-cold failure report
  on revision `fc833215` (pre-launch HALTED-clear timeout at `0x110100`,
  DMA retained, recovery = full power-off — their wedge mode ≈ ours).
- https://github.com/Zagitta/gpu-unlock/issues/11 — Ubuntu pre-udev
  initramfs ordering (matters for our initramfs-tools hook plan).
- https://github.com/Zagitta/gpu-unlock/pull/24 — Ada port ("not a
  device-ID-only extension" — caution precedent for our 220d recipe work).
- Tracker recon 2026-10-31 (full analysis in
  `docs/cmp90hx/upstream/zagitta-gpu-unlock/README.md`):
  - https://github.com/Zagitta/gpu-unlock/issues/280 — 3070 Ti FE unlock
    SUCCESS on kernel **7.2.6** (breaks kernel-era corpus correlation; ROM
    export shown to carry FWSEC on consumer GA102).
  - https://github.com/Zagitta/gpu-unlock/issues/236 — 2×3090 on **kernel
    7.0.0-38 (= llm2)**; failure root-caused to Xen hiding FLReset+ →
    module's hard FLR-capability precondition documented
    (`unlock_transaction_claim:611`).
  - https://github.com/Zagitta/gpu-unlock/issues/260 — 5×3090 behind
    PEX880xx: post-unlock DPC/Xid-79 whole-switch loss (retrain/FLR caution
    precedent).
  - https://github.com/Zagitta/gpu-unlock/pull/251 — D3cold clears volatile
    selectors, re-apply on resume (llm2 rtkit/cooldown interaction).
  - https://github.com/Zagitta/gpu-unlock/issues/21 — GA106 SEC2
    `0xbadf5620` (intra-GA10x family variance; GA102 = our silicon).
  - https://github.com/Zagitta/gpu-unlock/issues/28 — OEM GA102-250:
    selectors held at runtime, fused-no-uplift negative control.
  - https://github.com/Zagitta/gpu-unlock/issues/168 — payload rebuild
    method; booter/V67 byte-identical 610.43.03 vs 615.71.10.
  - https://github.com/Zagitta/gpu-unlock/discussions/238 — XCP-ng FLR
    workaround thread (referenced from #236).
- https://github.com/impacifist/Windows-GPU-UNLOCK — Windows port of
  Zagitta (per their FAQ; adjacent to WildFlash's EFI approach).
- https://github.com/haohervchb/Turing-unlock — upstream of KohakUnlock's
  TU102 executor (attribution chain).
- https://github.com/KohakuBlueleaf/mmapeak — randomized-input benchmark fork
  (fixes all-zero-fragment overcounting; benchmark-methodology caution).
- https://huggingface.co/TOTORONG/AD103_win_unlocker — board-specific Ada
  UEFI research (adjacent; recorded for completeness).
- https://github.com/physicsdolphin/nv-uefi-unlocker — HEAD `16e9dc5`
  (2026-10-31, repo created 2026-10-26), GPL-2.0-only, 436★, Rust. UEFI
  pre-driver unlock executor (USB-stick `BOOTX64.EFI`, Windows/Linux/
  Hackintosh): SEC2 scrubber → FWSEC/WPR2 → signed Booter → V67 four-write
  payload, read-back verified — the EFI pre-OS analogue of our `efi-unlock/`
  and WildFlash's EFI work, transplanted from the Zagitta transaction chain.
  **Not applicable to 90HX/50HX: compatibility matrix explicitly excludes
  GA100** (supports GTX 16/RTX 20/30/40 only). Value to the campaign =
  mechanism precedent (WPR2-up triage anchored on GFW-completed + GSP-not-
  started, RTD3 power-loss caveat, re-apply every cold boot, no-retry-after-
  STOP discipline) + lineage anchors below. Reflected: not yet analyzed in
  depth — recorded 2026-10-31, user-provided pointer. Delta 2026-11-11:
  cloned at HEAD `36b4089` (was `16e9dc5`; 2.3k★ now, v2.1.11 +
  v2.1.12-rc2 — still GTX 16/RTX 20/30/40 only, GA100 excluded); pinned
  record in `work/upstream/` CLONES.md.
- https://github.com/JustAResearcher/gpu-unlock-ada — GPL-2.0; AD10x
  four-write chain source, per nv-uefi-unlocker credits (new via the entry
  above).
- https://github.com/Consensus-Protocol/cmp170hx — PLM semantics +
  validation methodology, per nv-uefi-unlocker credits (distinct from the
  cmp170hx-gen2 forks already cited in vendored upstream notes).

## Found 2026-11-01 (user-provided pointer → material discovery)

- https://github.com/skbskhud/p104-unlock-v3 — HEAD tool v1.2 (2026-10-31),
  "full open source". **GP104 P104-100 (`10DE:1B87`) PCIe Gen2 x4 LIVE unlock**
  — the first lever in our corpus that reaches Gen2 **without writing XP3G**
  (no compute exploit, no `0x8E1B0` gate). Adds `0x2241C` **NV_PTOP_FS4**
  ("live declaration switch", bits[0],[7]=1) which appears nowhere else in our
  docs; reuses the XVE/XP_PL set we already hold (`0x8841C/0x8C040/0x8C1C0/
  0x8C2C0/0x8872C`) plus `0x8C300` CYA1 + `0x88610` VSEC_HIER, then TLS=2 both
  ends + root-port retrain. Measured GP104: Gen1 0.78 → Gen2 1.55/1.69 GB/s,
  volatile (20 ms watchdog). Full register cross-map + TU102 port notes + risk
  analysis + read-only probe: **`docs/cmp90hx/upstream/p104-unlock-v3/README.md`**.
  **Candidate lever for the CMP 50HX 615-EFI-only Gen2 gap** (ticket 11 §9):
  untested on Turing; GA102 (`0x88fe8=0xffffffcf`, `VSEC_DEVICE` fuse-shadow) is
  the negative control — probe `0x88fe8`/`0x2241C` on TU102 before any write.

## Found 2026-11-11 (user-provided pointers)

- https://github.com/MindAllik/GPU-Tensor-Unlock-Universal — HEAD `ab7bfc0`
  (2026-11-11, v1.3.0, repo created 2026-10-30), GPL-2.0-only, C, ~20★.
  Guided GUI aggregator of the consumer RTX 20/30/40 tensor-unlock line
  (Windows 10/11 UEFI-USB `BOOTX64.EFI` + Linux `gpu_unlock.ko` via
  DKMS/initramfs), self-described as combining Zagitta / JustAResearcher /
  KohakuBlueleaf / impacifist / TOTORONG et al. Sibling downstream of the
  nv-uefi-unlocker entry above, same V67/SS-selector mechanism; its Turing
  `SS0/SS1` addressing (`0x00409664`/`0x0040966c`) is the FEAT-block family
  our repo pinned (`0x409650/64/6c`, cited in nv-uefi-unlocker's credits).
  **No CMP support → zero applicability to 50HX/90HX.** Recorded for corpus
  completeness + three transferable bits: 7-kernel randomized-input PTX
  benchmark methodology (mmapeak zero-fragment overcounting caution
  precedent), in-OS divider readback via `/dev/nvidiactl` ioctl
  `0x20801230` without a CUDA context, and pre-flight `NV_PROM_DATA`
  (BAR0+0x300000) ROM dry-run gating. Cloned 2026-11-11; pinned record in
  `work/upstream/` CLONES.md.

## 2026-12-04 GitHub sweep — batch 3 corpus expansion (16 repos)

Search-based expansion beyond the tracked-prose closure (queries: cmp/gpu/
tensor unlock, 50hx, 90hx, 170hx, speed select; deduped vs batches 1-2 and
vs forks of members). Headline findings, then the per-repo pins:

- **Gen3/Gen4-for-CMP is bigger than yesterday's answer** (see Found
  2026-12-04 Gen3 section): `satspace-cpu/cmp170hx-linux-p2p` measures **4×
  80 GiB 170HX at Gen4 x16, 24 GiB/s pinned H2D** (2026-11-26), and
  `applepines/cmp170hx-windows-uefi` claims **Gen3/Gen4 via pre-boot EFI on
  stock signed Windows drivers** (zero driver patches) — GA100-CMP link
  speed ceiling is now Gen4-class evidence, two independent shops.
- `lixiangwuxian/cmpunlocker-efi` — **the lineage ROOT author's own UEFI
  pre-boot unlocker** (170HX 10GB: SM/TPC mask config, NAFLL, Gen2–Gen4,
  10→40 GB, PCI-ID rewrite, MIG prep, P2P; config-file driven, chainloads
  via LoadImage/StartImage, requires the rir-tool DSOV burn first). Our
  `efi-unlock/` design gets an independent converged reference.
- Two **independent CMP 50HX lines** now exist outside us (non-forks,
  same 610.43.03 pin): `RomanKern89/cmp50hx-unlock` (FFMA+DP4A 1/32 clamp
  model matching ours; **userspace pre-bind unlock carrier** for hosts
  where a driver patch can't load; Gen2 behind PLX switches) and
  `rjohny55/cmp50-unlock` (**20 GB-variant** boards; own 610.43.03 patches;
  **4-card Gen2 x16 + 12/12 directed-pair CUDA P2P** — contrast with our
  llm2 x4-wired 10 GB unit). `FASTCHIP/cmp50hx_20GB_X16_BTC79X5` documents
  the 20 GB mods + board BIOS ReBAR/MMIOH + BAR1 P2P on X79 backplanes —
  third-party data for our NeithOS 20 GB TODO.
- `Aubrey3281/90hx-vfi` — first external **attack on the 90HX fuse wall**
  we concluded is Gen3-impassable: PWMVID voltage-fault-injection on a
  Manli `220d` to reach the FF-burn path; honest grading **NOT unlocked**
  (goldilocks window never hit, card still stock) — monitor + methodology
  cross-check for our DISABLE_SW_OVERRIDE conclusion.

Pins (per-repo one-liners):

- https://github.com/lixiangwuxian/cmpunlocker-efi — `623a49e` — lineage-root EFI unlocker (above).
- https://github.com/applepines/cmp170hx-windows-uefi — `861a80e` — Windows/Linux EFI pre-boot toolkit, OTP-unlocked `20C2` → 80 GiB + full SM + Gen3/Gen4, stock signed drivers.
- https://github.com/satspace-cpu/cmp170hx-linux-p2p — `e649ba7` — 64 GB unlock → 170tune → x16 → P2P guide; **Gen4 x16 measured on 4 cards** (`docs/PCIE-GEN4-2026-11-22.md`).
- https://github.com/Aubrey3281/90hx-vfi — `98b5a20` — 90HX GA102 VFI/glitch fuse research (Manli only; explicit non-transfer warning).
- https://github.com/RomanKern89/cmp50hx-unlock — `99f0d7d` — independent 50HX unlock; userspace pre-bind carrier; Gen2 behind PLX.
- https://github.com/rjohny55/cmp50-unlock — `0582d2e` — independent 50HX **20 GB** line; 4×Gen2 x16; own idle governor (compare `idle-governor/`).
- https://github.com/FASTCHIP/cmp50hx_20GB_X16_BTC79X5 — `9b7da6e` — BTC79X5/X79 BIOS ReBAR/MMIOH mods + BAR1 P2P for 20 GB 50HX fleet.
- https://github.com/sczhengyabin/a100-unlock-lite — `956e249` — pre-bind kernel module for **flashed-A100** `20b5`: FP64/+4SM-reconfig/P2P/ECC/HBM clocks, one transaction, untouched driver.
- https://github.com/sayhellotojungle/cmp170hx-ffcalc — `06d1431` — fuse-potential analysis + asserted per-UUID burn planner (kate-land VFI research offline companion; the "ffcalc line" physicsdolphin's reading-notes cite). Discipline doc: software `*_disable` bits may only ADD to fused-defective, never clear — mirrors our fuse-layer model.
- https://github.com/sayhellotojungle/esp32-ga100vfi — `4a1ed48` — ESP32-S3 voltage-glitch permanent-unlock firmware + toolchain (permanence beyond RIR).
- https://github.com/scvxzf1/gpulock — `5a5254a` — read-only BAR0 SS-lock TUI (GA102/GA104 + CMP 50HX): FUSE_SS_FMLA32/IMLA4 table + FEATURE_READOUT_1 cross-check — direct `gpu-peek` comparator (author contributes to nv-uefi-unlocker).
- https://github.com/ngthaihoc/CMP30HXmodtoGEN2 — `50bbcf6` — Windows CMP 30HX/40HX **Gen2 x16** tool v3.2 (Go), Riot-Vanguard-aware; credits PZH1gdmu lineage.
- https://github.com/kagenouReal/P2UNLOCK — `53ade4f` — Windows P104-100/101 x8/x16 + Gen2 requester service (skbskhud sibling).
- https://github.com/6Robert123/cmp100-100-unlock — `53c9b96` — GP100 CMP 100-100 6→12 GiB HBM unlock, Linux; Gen2/x16 openly unsolved — Pascal data point.
- https://github.com/Qi-2007/90HXWindowsUnlock — `1840e0a` — Windows .NET 90HX unlock/status/idle-power GUI (GPL-v3), 23★ — fleet-UX reference.
- https://github.com/darkmaniac7/cmp-wiki-data — `2e21a41` — daily JSON snapshots of cmp.wiki tables (recipes/platforms/confirmations/unlocks) — machine-readable ecosystem feed worth scripting against.

Deferred (seen, not pinned — consumer-line wrappers/recipes with no new
mechanism): BrightRaider/universal-gpu-unlock, Zihao-Wu06/gpu-unlock-for-
windows, miounet11/gpuunlock, vorken/unlatched-gpu-unlock, Twilight0/nouveau-
dkms, donutello/nixos-cmp-tools, WifiLast/torch-cmp-patch, PixelML/club-170hx
(+ recipe repos), gfarhad93 field reports, 1922708082/90HX-Studio (closed
binary), dartraiden (already pinned). Revisit if they acquire mechanism.

## Found 2026-12-04 (Gen3-for-CMP investigation)

- https://github.com/Cyridd/cmpunlocker/blob/main/docs/research/PCIE_GEN3_CMP40HX_RESEARCH.md —
  dedicated **CMP 40HX (TU106) Gen3 study: investigated, NOT achieved**
  (validated production path = Gen2 **x16**). Gen3 veto read-side trio
  `0x21250[0]` + `0x2157c[0]/0x21580[0]`, all `0x00000001` at four live
  bootstrap points (SHA-pinned logs); GA100 Gen3 pair shares the read role
  but write portability explicitly disclaimed; recovered filter is
  `bIsFmodel`, gate writability unverified — softest non-GA100 blocker in
  the corpus. Reflected: `docs/cmp90hx/gen-feasibility.md` Delta 2026-12-04.
- QuixiAI/nvdriver `src/nvidia/src/gpu/pcie_bif.rs` (see 2026-12-03 entry) —
  clean-room **forced link-speed + retrain** path (`#168`: "mining card
  Gen1→Gen2 / legacy host Gen3"): XVE `LNKCTL2` TLS clamped to
  `min(device_max, upstream_max)` + retrain + rollback + upstream-bridge
  save/restore; `device_max` from live `LnkCap` ⇒ cannot bypass
  fuse-shadowed capability (our 90HX/50HX reads). Convergent proof the
  trainer half is commodity; the capability gate is the whole problem.
  Reflected: `docs/cmp90hx/gen-feasibility.md` Delta 2026-12-04.
- Precision re-discovered at re-read of the 170HX guide (URL in
  lixiangwuxian cluster below): the Gen3 enable is a **volatile software
  fuse override** (`cmp_fuse_gen3=0`, no burn, no VBIOS flash; RIR writer =
  separate optional permanence path); `RMPcieLinkSpeed=5` = Gen2+Gen3
  fields (`4` was Gen3-only). Reflected: `docs/cmp90hx/gen-feasibility.md`
  Delta 2026-12-04 + §"Why the 170HX guide does not port".

## Found 2026-12-03 (user-provided pointer → material discovery)

- https://github.com/QuixiAI/nvdriver — HEAD `97a67dfcc6546e33324b568733b5cafe4b7db4b0`
  (2026-12-03, v0.2.0, created 2026-11-27, 6.0k★/790 forks, MIT, Rust `#![no_std]`
  + thin C `kernel-open/` shims). A different class of upstream for this corpus:
  not an unlock utility but a **clean-room drop-in replacement for the closed
  kernel driver** (`nvidia_rs.ko` + `nvidia_rs_modeset/drm/peermem.ko` +
  `CONFIG_MODVERSIONS` bridges for stock `nvidia-uvm.ko`/`nvidia-modeset.ko`),
  Maxwell→Rubin, pre-GSP + GSP-RM, verified 0-diff on 8× physical V100 vs
  580.178.04 (77/77 CUDA Parity Suite, NCCL, `llama.cpp`, S3/S4/RTD3, Xid-31
  recovery; Turing/Ampere paths **offline-verified only** — their own support
  matrix dials say untested on silicon, `CMP 50HX` row = 25%). Claims pinned
  to 580.178.04 (closed binary sha256 `5269a23f…`) / 620.70.06–620.73.04.
  **Direct overlap with us:** `src/nvidia/src/hardware.rs:35` `CMP_UNLOCK_PRODUCTS`
  lists **`0x1e09` = "NVIDIA CMP 50HX" (`Route::BothGsp`)** among
  170HX/90HX/70HX/40HX/30HX/CMP 100-210/P102-100 — third-party admission of
  our exact device in an independent driver; `src/nvidia/src/gpu/ada_tensor_unlock.rs`
  implements `unlock_tensor_fp32_acc=1` with the same FEAT block we pin
  (`TU10x: PLM 0x409650 / SS0 0x409664 / SS1 0x40966c`; `SS0=0x88888888
  SS1=0x8`; GA10x/AD10x: `0x823804/1c/20` + effective readout `0x823818`
  nine 3-bit fields under `0x07ffffff`) — convergent with Zagitta/nlzy/ours.
  **What can be ported here (ranked):**
  1. **MIT-provenance booter extraction** (`tools/extract_gsp_bindata.py`,
     `licenses/gsp-booter-tu10x-mit.txt`, `gsp-rm-boot-tu10x-mit.txt`,
     `gsp-rm-boot-ga102-mit.txt`): `booter_load/unload_tu102.bin`,
     `booter_*_tu116.bin`, 768-byte `falcon_bl_tu102.bin`, 4096-byte
     `gsp_rm_boot_tu10x.bin` rebuilt from **MIT-licensed open-gpu-kernel-modules
     at tag 580.178.04** (`src/nvidia/generated/g_bindata_*.c`, raw-deflate
     `zlib.decompress(raw, -15)` → `nvfw_bin_hdr + nvfw_hs_header_v2 +
     nvfw_hs_load_header_v2` with production signatures, "nouveau/linux-firmware
     layout"; GA102 images reproduce byte-for-byte; `--check` mode + per-tag
     `580.196.07/` dedup proves load/unload stability across tags). Our
     `firmware/extract_boot_assets.py` extracts the same artifact families from
     the **proprietary .run** — an MIT-sourced path would strengthen our deb
     firmware-package redistribution story and shrink the download pin; action:
     byte-compare their TU102 booters against our 610.43.03/610.57.04 extracts
     before adopting.
  2. **620 wire-framing audit** (`analysis/gsp-620-framing.md`,
     `analysis/gsp-620-claim-audit.md`, `tools/oracle_gsp_620.py` 106-field
     C-header oracle vs 620.73.04, `captures/golden/stock-620.73.04.json`):
     620 **replaces the 580 GSP boot sequence** (`GSP_SET_SYSTEM_INFO` →
     `INIT_DONE` → `GET_GSP_STATIC_INFO` → `GSP_INIT_POST_OBJGPU`, all
     `// deprecated` in `rpc_global_enums.h`) with one **GMCAPI `GSP_INIT`**
     command over NVDM type `0x26`, payload = `_kgspEncodeSystemInfo` key/value
     `NvU64` array (not the 580 `0x3a8` struct); MCTP constants machine-checked
     (`MCTP_MAGIC 0x4D435450`, elem header 0x18 plain/0x28 CC, encryption at
     0x20, `GMCAPI_CMD_GSP_INIT 0x00010001`). Feeds our "620 move" assessment
     (`5af42e6`): the 5 context-conflicting patches touching the GSP-boot path
     meet this refactor, and their oracle harness is a model for our own 620
     verification.
  3. **Stock-driver P2P registry levers** (`src/nvidia/src/gpu/ga10x_gsp.rs:1578-1594`
     GSP-RM registry entries `RMDynBar1P2PEnable=1` + `RMDisableFeatureDisablement=1`
     (+ `RMForceP2PType`), backed by REA of `_nv058012rm` (`0x20800ab8`)
     50-entry allowlist table at `0x05d59820` zeroing Ampere+ GeForce/Titan
     P2P caps before the `bBehindBridge` entry): bench-test on stock 610.57.04
     for 50HX `NVreg_RegistryDwords` — may shrink the footprint of patches
     `06-aikitoria-p2p`/`07-turing-p2p` or corroborate `docs/P2P.md` with
     exact closed-driver mechanism.
  4. **MMIO bus-loss guards** (commit `4e60a36c` pattern + `is_bad_read`/
     `is_pri_fault ((v & 0xfff0_0000) == 0xbad0_0000)`): every BAR0 poll loop
     rejects `0xffffffff` dead-card reads; our `claim-90hx/` `poll()` loops
     (falcon/booter waits) have **no such guard** and would spin on a vanished
     card — small direct C port.
  5. **Unlock idempotence ordering** (`ada_tensor_unlock.rs:259-263`): checks
     full-rate **before** PLM so cards unlocked pre-boot by an external
     initramfs/UEFI tool and re-locked later return `AlreadyUnlocked` with
     **zero writes** — exactly our EFI-unlock → driver-handoff interaction;
     adopt in our verify/`gpu-peek` readout (`TensorFp32Rate` Unknown/Half/Full
     enum + before/after snapshot status is a good output schema for us).
  6. **Kernel-module ABI hygiene gate** (`tools/check_kernel_module.py` +
     `tests/kernel-module-gate/`: 0 GOT relocations, no `memcpy`/`memset`/
     `memmove`/`strlen` leaks, stack frames ≤1024 B, no SIMD/x87, zero unwind
     sections, `RETHUNK`/`SLS`/`IBT`/`CALL_PADDING` compat 5.15–7.0, IBT
     relocation-target attribution rules) — port as a CI lane for
     `claim-90hx/` + our `native/` modules.
  7. **Process/methodology** — evidence-class taxonomy (`[T]/[O]` observed,
     `[A]/[D]/[E]` static/emulated, guest vs bare-metal), `PARITY_LEDGER.md` +
     `captures/golden/` golden-capture regression, 7-step REA-first loop and
     machine-safety rules in their `AGENTS.md`, and their
     `docs/blog-nvidia-artificial-restrictions.md` /
     `reports/nvidia-580-artificial-restrictions-rea.md` (`arch <= 0x15`
     open-driver cutoff, GRID 20-min/24-h throttling, 347-entry GeForce ID
     table) — citable third-party REA evidence for our README narrative and
     a mirror of our own findings.md discipline. They explicitly credit
     `cmpunlocker`/`170tune`/`CMP100-210` = our lineage.
  **Caveats:** 6-day-old repo at pin with rapid churn (421 PRs, daily commits,
  `HANDOFF.md` workflow); Turing silicon untested by maintainers; their
  baseline (580/620) differs from our 610 product line — every borrowed
  constant needs per-tag byte re-verification, treated as fresh supply-chain
  review on any re-pin. Cloned 2026-12-03; pinned record in `work/upstream/`
  CLONES.md.

## Found 2026-11-25 (user-provided pointer → material discovery)

- https://github.com/nlzy/turing-unlock — HEAD `417f333263ff169e8f449c931b70db9dfd7b8ef4`
  (2026-10-26, v2.0.0, created 2026-10-24, 375★, 4 commits, no tags/releases),
  module+packaging GPL-2.0-only, generated firmware NVIDIA-MIT (`licenses/`;
  no root LICENSE, per-file SPDX headers — GitHub license field null). Self-
  described **Turing adaptation of Zagitta/gpu-unlock**, but an **independent
  reimplementation** (not a GitHub fork): ~2.2k-line standalone pre-driver
  kernel module `turing_unlock.ko` for TU102 (tested: 2080 Ti `1e07`/`1e04`)
  with TU104/TU106 IDs listed "not tested". Flow read in `kernel/turing_unlock/`:
  skip-if-driven or powered-down → dirty WPR2/boot-state (`0x1fa824/28`,
  `0x1180f8`) → PCIe FLR → layout from live `0x100ce0`/`0x625f04` (poll ~3 s,
  devinit-after-FLR race documented) → wait GFW → **FWSEC extracted from ROM
  BAR by independent byte parser** (`vbios.c`, image sigs 0xAA55/0x4E56/0xBB77,
  data sigs PCIR/NPDS/RGIS; "no firmware-owned pointer trusted as host
  pointer") → FWSEC fire for FRTS/WPR2 (`0x11821c` bit17 readiness,
  `scratch0e`+WPR2 check) → signed Booter + V67 payload (`0xfa00`) writing
  `SS0=0x88888888`/`SS1=0x8` at the same FEAT block we pin
  (`0x409664/0x40966c`, PLM `0x409650`, readout `0x409668`) with **complete ACR
  mutex-3 release** and normal Booter finalize return. Initramfs early-load via
  mkinitcpio/initramfs-tools/dracut drop-ins; activation only via
  `turing_unlock.targets=all|<PCI addrs>`; TU102 serialized one-at-a-time
  under a module mutex. Firmware assets generated at build time from **two
  pinned sha256-checked NVIDIA 610.43.03 inputs** — note the *second* differs
  from the Zagitta line above: Arch `nvidia-utils-610.43.03-1-x86_64_v3.pkg.tar.zst`
  (not the .run) feeds `generate_v67.py`. `docs/Difference between Ampere and
  Turing.md` is a dense TU102-vs-GA100-vs-GA102 payload table (WprMeta,
  canary `0x6140`, SP/return slots, `dma_copy_block`/`booterVerifyLsSignatures`/
  `main`/`csb_*` code addresses, FRTS-availability, finalize-state `0x1180f8`
  second-fire `0x29` trap) — directly cross-checkable against our claim-90hx
  GA100 port.
  **Why it matters here:** (1) only standalone in-OS pre-driver `.ko` for our
  exact family — our 50HX line ships pre-OS EFI unlock + patched stockflow
  driver, and `claim-90hx/` is GA100; file-for-file the module descends the
  same Zagitta chain as claim-90hx (shared `gfw_eval`/`diagnostic`/booter/
  layout structure) = best cross-review sibling for our TU102 V67 work.
  (2) **CMP 50HX `10de:1e09` is NOT in `supported_ids`** (`main.c:16-24`:
  1e03/1e04/1e07/1e2d/1e2e + TU104/106; no CMP/Quadro at all — open issue
  #16 requests Quadro series). Adding the ID is trivial; unproven part is
  whether CMP FWSEC/ACR state behaves like consumer TU102 — our stockflow
  canary work (`0x1E0910DE`, patches 01/02/05) already answers the payload-
  side questions for 50HX, so this module is the candidate in-OS carrier.
  (3) Tracker intel, unread in depth (TODO): **#13 Tesla T10 (`1e37`, datacenter
  TU102) = +0%, "Vendor Unlocked"** — vendor-lock control datapoint adjacent
  to CMP; #22 dual 2080 Ti NVLink report naming a **4th FWSEC descriptor
  offset**; **#28 Turing `0x91` on Windows/UEFI: two root causes (sub-4GB
  staging lock, WPR2-vs-GSP-halt race)** — feeds our EFI path; #19 unlock OK
  but `RmInitAdapter` `NV_ERR_INVALID_DATA` on 580.178.04/595.99.02 (driver-
  version failure mode); #14 eGPU impossible (early-load requirement); #3/#4/
  #5/#6/#20/#23/#24/#25/#31 success matrix across TU102/104/106 drivers
  580–615. (4) **#21/#30: deb ships only an initramfs-tools drop-in, so on
  dracut backends the module silently never reaches the initramfs** — same
  packaging trap our deb/initramfs work navigated; their fix shape worth
  comparing. Cloned 2026-11-25; pinned record in `work/upstream/` CLONES.md.

## NVIDIA firmware inputs (Zagitta build deps, pinned)

- https://download.nvidia.com/XFree86/NVIDIA-kernel-module-source/NVIDIA-kernel-module-source-610.43.03.tar.xz
- https://download.nvidia.com/XFree86/Linux-x86_64/610.43.03/NVIDIA-Linux-x86_64-610.43.03-no-compat32.run
  Local cache: `cache/610.43.03.tar.gz` sha256 `9df87d75…` (verified);
  extraction tooling: `firmware/fetch_artifacts.py`,
  `extract_boot_assets.py`, `extract_gsp.py` (in Zagitta repo).

## lixiangwuxian cluster (2026-10-31 — the lineage ROOT + new levers)

- https://github.com/lixiangwuxian/cmpunlocker — HEAD **`2d10f89` = the
  "cmpunlocker 2d10f891" cited by Zagitta AND jdowning's research notes**:
  the root CMP unlocker (170HX/GA100, Tom's Hardware/wccftech/LTT-featured),
  contains `driver/patches/sec2-postbl-plm-ss-cfg.patch` with the original
  `plmTable` from which our whole 90HX lineage descends. **Dialect
  discipline (claim-90hx cross-audit 2026-12-06):** descends in MASK
  ADDRESSES only — this cluster's executable grammar is GA100-only
  (single-write put-lists, fill `0x4a7`, slots `0xf754/0xf76c`), and
  Rhonstin ran exactly that payload on GA102 with result
  `status=0xffff — ROP shellcode offsets are GA100-specific`
  (`Rhonstin…/STATUS.md:69-70,83-92`). Cite these trees for addresses and
  the 170HX Gen2 datum; NEVER for GA102 word/frame choices — M4 word
  provenance is Zagitta/physicsdolphin/jdowning/ours only.
- https://github.com/lixiangwuxian/170hx_tips — HEAD `0d30567` (2026-10-20).
  `Gen3_unlock_en.md` = complete CMP **Gen3 x16** enablement guide (GA100,
  driver 615.71.09): probe-stage software-fuse-override code
  (`EN_SW_OVERRIDE 0x820040`, Gen3-disable bits `0x820250/0x820580`,
  FEATURE_OVERRIDE `0x82380C/10/2C` CPU-writable on GA100), standalone
  **RM-client staged link trainer** (`NV2080_CTRL_CMD_BUS_SET_PCIE_SPEED`
  0x20801805, `set_pcie_speed.c`), registry combo
  `RmForceEnableGen2=1;RMPcieLinkSpeed=0x5;CmpGen3=1`, RM error map
  (0x1b=instance mixup, 0x0f=power-cycle), LnkSta-only acceptance +
  single-pass discipline. Reflected: `docs/cmp90hx/rm-levers-and-p2p.md`.
  Precision 2026-12-04: the Gen3 enable itself is **volatile SW** (no burn,
  no flash; RIR = separate optional permanence/repair path);
  `RMPcieLinkSpeed=5` opens Gen2+Gen3 (`4` was Gen3-only); validation =
  2 cards 8GT/s x16, 1 lost in transition. Reflected:
  `docs/cmp90hx/gen-feasibility.md` Delta 2026-12-04.
- https://github.com/lixiangwuxian/170hx-rir-tool — HEAD `03a612a`. GA100
  **RIR fuse writer** (irreversible burns; unlocked `disable_sw_override` on
  170HX). **GA100-only, NOT applicable to the 90HX, never run at llm2.**
  Recorded for the mechanism chain (why 170HX needed a burn: burned
  `0x820084` bit0; our L1b probe answers whether 90HX fuses are burned).

- https://github.com/iatethelogs/cmp90hx_pwner — **updated HEAD `73bc5ea`
  (2026-09-27 "Document manual P2P mode")** vs our older vendored snapshot:
  now ships the full P2P recipe (exact `NVreg_RegistryDwords` string +
  IOMMU-identity switching + srcversion-verified insmod of the rejoin16-
  patched stockflow module). Key-by-key audit vs our tree in
  `docs/cmp90hx/rm-levers-and-p2p.md` §2.
- https://github.com/xrip/cmp50hx-unlock/issues/14 — 50HX P2P proof +
  `iommu=pt`/GSP counter-case; basis of patches `05-rtx2080ti-rebar`,
  `06-aikitoria-p2p`, `07-turing-p2p` and `docs/P2P.md`.
- https://github.com/iatethelogs/cmp90hx_pwner/issues (2, 5, 7) — apply
  automation reports.
- https://github.com/iatethelogs/cmp90hx_pwner — resolved target of the
  opaque `google.com/goto?url=CAESZAHrOzAV…` redirect in the user's
  2026-10-31 (late) message (user clarified 2026-10-31); same repo as the
  HEAD-`73bc5ea` entry above — no new content beyond what is already
  analyzed in `docs/cmp90hx/rm-levers-and-p2p.md` §2.

## Where the campaign record lives

- Ticket journal + windows v1–v10: `.scratch/90hx-gen2-p2p/issues/03-…md`
  (git-excluded; mirrored to llm2 `/tmp/90hx-gen2-p2p-scratch/`).
- Mechanism findings: `findings.md` (committed).
- Path scoping (#1–#5): `docs/cmp90hx/alt-paths-scope.md`.
- Kernel hypothesis verdict: `docs/cmp90hx/kernel-hypothesis.md`.
- Upstream drafts for posting (jdowning b1 + WildFlash):
  `.scratch/90hx-gen2-p2p/upstream-issue-draft*.md` — user posts; never
  published from this side.

## Batch 2 corpus additions (2026-11-24)

User: "add all mentioned repos to analysis" — every repo this repo's tracked
prose references is now cloned and pinned in CLONES.md batch 2 (corpus 17 →
34). One-liners:

- https://github.com/NatsumeAi/CMP-90HX-Compute-PCIE2.0-unlock — 90HX Gen2
  precedent; https://github.com/Rhonstin/cmp90hx-unlock ·
  https://github.com/Cyridd/cmpunlocker ·
  https://github.com/elias-gaeros/gpu-unlock — lineage siblings.
- Dead references, documented not cloned (2026-11-24 checks):
  `minicx/cmpunlocker` 404, `studebaker8/cmp170hx-gen2` 404,
  `PZH1gdmu/CMP40HX-Unlock` → ghost 301 to `PZH1gdmu/GPU-Unlock`, both names
  and the owner profile now 404 (rename, then account deletion). Prose refs
  in CREDITS/README kept as historical provenance.
- https://github.com/dartraiden/NVIDIA-patcher — signed-driver patching
  mechanics; https://github.com/bmgjet/Ampere-Bios-Editor — vBIOS table
  editor (2021-era, archival); https://github.com/notfromstatefarm/nvflashk —
  open nvflash reimpl (VBIOS ops reference).
- Toolchain/semantics deps: https://github.com/ncroxon/gnu-efi (EFI build
  toolchain behind `efi-unlock/`), https://github.com/tianocore/edk2
  (BootNext/DMA/memory-map semantics of our gate5 EFI, depth-1 pin),
  https://github.com/envytools/envytools (XP3G/FECS register oracle),
  https://github.com/DMTF/libspdm (vendored in open-gpu-kernel-modules —
  SPDM/HSPROM semantics source).
- Integration/bench: https://github.com/ilya-zlobintsev/LACT (the DRM
  consumer our nvidia-drm late-load fix serves),
  https://github.com/ProjectPhysX/OpenCL-Benchmark (A/B methodology ref).
- https://huggingface.co/TOTORONG/AD103_win_unlocker — cloned from HF with
  `GIT_LFS_SKIP_SMUDGE=1` (metadata only, LFS blobs deliberately not fetched).

Pinned HEADs + live-remote drift now recorded on every regeneration:
`tools/clone-upstream.sh` gained batch 2, HF/URL entries, and ls-remote
drift markers (metadata only — pinned trees are never auto-updated; drift
means "read the delta as fresh supply-chain review", as done for the batch-1
five moved repos on 2026-11-23).
