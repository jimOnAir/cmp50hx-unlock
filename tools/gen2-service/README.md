# tools/gen2-service — in-OS PCIe Gen2 finisher for CMP 50HX (Stage K)

Self-contained one-shot service implementing Stage K of the UEFI
migration architecture (`docs/cmp90hx/uefi-migration-verdict.md`):
after the UEFI unlocker + GSP boot, finish Gen2 on `10de:1e09` —
verify Stage-P state (and in the default **repair mode**, re-apply the
words GSP-RM reverted), set TLS at a capability-gated target with
**step-down**, kick/retrain, validate **by LNKSTA only**. In service
mode it waits for the nvidia driver bind, sleeps the Zagitta apply
delay, applies, and retries bounded — all inside the `Type=oneshot`
run. No driver patches, nothing under `modprobe`, safe to enable
alongside the patched-driver fallback tier (a driver-adopted card hits
`noop_already_gen2`/`already_adopted` and nothing double-kicks).

## Ported patterns (sources of the v2 semantics)

| pattern | source | what the tool took |
|---|---|---|
| post-GSP re-apply pass | Zagitta/gpu-unlock issue #377 + open PR #378 — <https://github.com/Zagitta/gpu-unlock/pull/378> (third-party head, cloned+pinned `PipelineDude/gpu-unlock@a3777e7` — see docs/cmp90hx/upstream/CLONES.md; GA102-dialect, UNMERGED 2026-12-06; re-verified on our TU102 at run #10): GSP-RM re-programs the PCIe link back to Gen1 during its own init, so the pass is repeated after nvidia has bound the card | repair mode (default in full mode): re-write mismatched Stage-P words via BAR0 RMW after bind; gate re-open attempt on `0x8e1b0` (OURS — upstream never writes the gate); `--wait-driver` + `GEN2_APPLY_DELAY_MS=30000` (their `gen2_delay_ms`) + bounded apply retries (OURS — their retries cover bind-wait only) |
| capability/fuse-gated target with step-down | lesj0610/cmpunlocker PR #6 — <https://github.com/lesj0610/cmpunlocker/pull/6>: read capability, attempt high, step down on no-training, never request above what the link will grant (asking above LINK_CAP is an illegitimate speed change — the card leaves the bus) | `--target-gen N` with effective target = min(requested, GPU LNKCAP.SLS, upstream LNKCAP.SLS); on retrain timeout step 3→2→1 (floor Gen2 unless `--allow-gen1`); each attempt confirmed via LNKSTA CLS only |

The per-word repair masks/set/clr/expect mirror the authoritative 8-entry
Stage-P table `u40x_stage_p_writes[]` in `efi-unlock/unlock50x_v1.c`
(itself a 1:1 encoding of `patches/cmp50hx/04-cmp50-pcie-gen2.patch`'s
re-apply expressions and `policy_ok` checks). `--no-repair` keeps the v1
verify-only fail-closed semantics for the bench fallback tier.
`--probe-only` (M1) performs **no GPU-register writes**. Its one config-space
exception is the PCI command mem-enable bit (write table below — only when a
driver left decoding off; standard PCI bit, logged as `event=mem_enable`).
Former wording here said "strictly read-only" and contradicted the table
three lines down; the implementation always matched the table (2026-12-06
intent check).

## Layout

| file | role |
|---|---|
| `gen2-kick.c` | the whole tool (`make` builds `-Wall -Wextra -Werror` clean) |
| `gen2-kick.service` | systemd oneshot unit (`--wait-driver` = service mode, no network deps, `After=systemd-udev-settle`) |
| `install.sh` | build+install+enable fragment (DESTDIR-aware for later deb packaging) |
| `RUNBOOK-M1.md` | bench procedure for matrix items M1 (probe) / M2 (TLS+retrain) |
| `tests/` | fully offline mock harness — `make test` |

## Why a C binary and no shell wrapper

- The critical sections are *read-verify-write-read* races on register
  state with millisecond budgets (gate poll, adopt poll, LNKSTA poll).
  A shell driving `setpci` re-parses output at every step and every RMW
  (`LNKCTL |= RL`) is a spawn+parse round-trip; C holds fds and does
  `pread`/`pwrite` byte-exactly — same pattern as the kernel path in
  patch 04 it replaces.
- Zero runtime dependencies on the bench box (a minimal initramfs-adjacent
  image has no python guarantees; gpulock.py/retrain_gen2.py precedent is
  kept for *read* tooling, not for the enabled write path).
- The repo's userspace-tool precedent (`verify/a053-probe.c`) and the
  `claim-90hx/` style rules (tabs, warning-free `-Wall`) are followed;
  the unit starts the binary directly — a wrapper would add nothing to
  mode selection (`--probe-only` vs full) since exit codes and log
  format are already machine-readable.
- One exception to "no subprocess" discipline made *in tests only*: the
  fake-hardware watcher is bash+coreutils (`od`/`dd`), because it must
  mutate the tree *out of process*.

## Mock harness = fake sysfs tree, not LD_PRELOAD

`GEN2_SYSFS_ROOT` points the tool's discovery/`realpath` parent-walk at
a tree built by `tests/mkfake.sh` that reproduces the real layout
(`devices/pci0000:00/<bridge>/<gpu>/{config,resource0,...}` + symlinks
under `bus/pci/devices/`). It works because sysfs *is* plain files:
`mmap` of a regular file at BAR0 offsets behaves identically for our
32-bit accesses, and `pread`/`pwrite` on `config` need no ioctl path.
So the tool runs **its real code paths** (discovery, cap walk, bridge
walk, fail-closed gates) unmodified and unlinked-for-tests. No LD_PRELOAD
shim is needed; the only mocked dynamics — "LTSSM trained to Gen2 after
RL" (`tests/watch-retrain.sh`, which flips LNKSTA **only after it
observes the bridge Retrain Link bit**, so a tool that skipped the RL
write cannot pass the happy path) and "the gate word rejects host
writes" (`tests/watch-gate-lock.sh`, which keeps restoring 0 at
0x8e1b0 so the repair-mode re-open settle read sees a rejection) —
come from out-of-process watchers mutating the same bytes, like
hardware does. Scenarios: absent-device,
already-Gen2, probe pass/fail (M1), gate-closed-skip (`--no-repair`)
and gate-**locked** (a second watcher, `tests/watch-gate-lock.sh`,
keeps rewriting the gate word to 0 so the repair re-open attempt is
"rejected" like fused hardware → `skip_gate_locked`, zero writes
elsewhere), gate re-open success, policy-mismatch (`--no-repair`:
exit 1, zero writes asserted via md5 snapshots), repair-mode re-apply
(per-word md5 before/after proves EXACTLY the mismatched Stage-P words
changed, then the normal kick/TLS flow proceeds), happy-path with kick,
happy-path already-adopted (no second kick — one-shot rule), target
clamp 3→2 (fake LNKCAP=Gen2 both sides, no step_down), step-down 3→2
on real no-training (fake PHY caps at Gen2 below its LNKCAP=Gen3),
step-down exhaustion at the Gen2 floor and at the `--allow-gen1` Gen1
floor, `--wait-driver` late-bind (driver symlink appears after several
polls; log order proves the apply waited) and no-bind (bounded FAIL,
zero writes), retrain timeout (TLS written, verdict still FAIL),
probe-only zero-writes regression (repair + service flags on the same
command line change nothing), usage error.

`tests/mkfake.sh` places the PCIe capability at 0x40; note the layout
pitfall it settles: `LNKCTL2` is **cap+0x30** (per `linux/pci_regs.h`
and `verify/retrain_gen2.py` `CAP_EXP+30`), while pwner's
`CAP_EXP+2c` actually addresses `LNKCAP2` (read-only — harmless there
because their patched driver does the real TLS write).

## Safety domain (what may reach the hardware)

| action | when | precedent |
|---|---|---|
| BAR0 reads (8 Stage-P words + gate) | every run | `gpulock.py` RO-mmap of `resource0` with nvidia bound |
| PCI command mem-enable write (`enable` file = `1`) | only if a driver left decoding off | `gpulock.py` (standard PCI bit, not a GPU register) |
| BAR0 write `0x8e1b0 ← 0xffffffff` (gate re-open) | repair mode only, after the gate poll times out, exactly once, settle-readback verified; rejection is legitimate → `gate_locked` SKIP | Zagitta #378 re-apply model; unlike `0x8e110` this word has a history of taking host writes once GSP init is done |
| BAR0 write `0x8872c ← 6` | only gate open AND all 8 Stage-P words end passing AND `LNKCAP.SLS < Gen2` | patch 04 (the same dword; stock driver never touches it) |
| BAR0 policy-word writes (repair mode) | only gate open + only the words that mismatched + only their `set/clr/mask` bits, per-word readback; a word still wrong after the write fails closed before any kick/TLS | patch 04 re-apply block, `u40x_stage_p_writes[]` |
| config writes `LNKCTL2.TLS` (GPU+bridge), `LNKCTL.RL` (bridge) | only after the BAR0 preconditions; once per attempted generation | patch 04, pwner `retrain_gen2`, lesj0610 #6 |
| **never** | host write to `0x8e110` while the gate is closed (rejected — payload owns it; repair writes it only after the gate opened), FLR (20-series must NOT FLR), `0x88610/0x8c*` bits outside their table masks | verdict doc standing constraints |

Fail-closed order (repair mode, the default): gate poll → one re-open
attempt → still closed → `skip_gate_locked` SKIP (exit 0, nothing else
written). Policy words re-applied; any word still wrong after its write
→ `fail_policy_mismatch` exit 1, no kick/TLS/retrain. With
`--no-repair` the v1 order stands: gate closed → SKIP; any mismatch →
exit 1, nothing written. `0xffffffff`/`0xbadf…` signatures are treated
as unread/D3, never as state.

**BAR0-with-driver-bound caveat (mirroring gpulock.py):** the kernel
permits `mmap` of `resource0` while `nvidia` owns the device, but the
mapping is not synchronised against driver traffic. Reads are the
established-quiet pattern (gpulock.py ships it; retrain_gen2.py used it
on the bench); the one write (0x8872c) is identical to what the patched
driver performed on every device open, and the service is a boot-time
one-shot run while the GPU is idle. Keep the bench GPU idle during M2
(`nvidia-smi` with no compute) per the runbook.

## Exit codes

`0` done / noop (absent, already at target) / fail-closed skip (gate
closed and re-open rejected → `skip_gate_locked`) ·
`1` FAIL (Stage-P unrecoverable after repair, no upstream bridge, BAR0
unmappable, retrain failed at every attempted generation, `nvidia`
never bound under `--wait-driver`, or the bounded apply window expired)
· `2` environment/usage error.

## Knobs (env, no rebuild)

| env | default | meaning |
|---|---|---|
| `GEN2_SYSFS_ROOT` | `/sys/bus/pci/devices` | mock-harness / odd-sysfs override |
| `GEN2_GATE_TIMEOUT_MS` | 2000 | poll for the payload-opened gate before the repair re-open attempt |
| `GEN2_GATE_REOPEN_SETTLE_MS` | 200 | settle before the post-reopen gate readback is trusted |
| `GEN2_ADOPT_TIMEOUT_MS` | 1000 | post-kick LNKCAP adoption poll (diagnostic only) |
| `GEN2_RETRAIN_TIMEOUT_MS` | 3000 | per-attempt LNKSTA verdict budget (each step-down attempt gets its own) |
| `GEN2_WAIT_DRIVER` | off (unit sets `=1`) | `0` forces post-bind wait off, non-`0` on |
| `GEN2_WAIT_BIND_TIMEOUT_MS` | 60000 | bound on the nvidia-bind wait (`--wait-driver`) |
| `GEN2_APPLY_DELAY_MS` | 30000 | post-bind delay before applying (Zagitta `gen2_delay_ms`) |
| `GEN2_APPLY_RETRY_MS` | 5000 | gap between retry apply cycles |
| `GEN2_APPLY_TIMEOUT_MS` | 60000 | bounded window for the retry loop after the first apply |

Flags: `--target-gen N` (1..3, default 2), `--allow-gen1` (lower the
step-down floor), `--wait-driver` (service timing), `--no-repair`
(v1 verify-only semantics), `--bdf`, `--probe-only`.

## Not yet verified offline (needs a bench window)

- `resource0` `EBUSY` behaviour with the exact 610.57.04 stock build bound
  (gpulock.py documents the class of failure, not this driver/this BAR).
- Whether a host write to `0x8e1b0` is actually ACCEPTED post-bind on
  live silicon (Zagitta #378 motivates the attempt; the mock can only
  emulate the rejection via the gate-lock watcher — real fused behaviour
  decides between `gate_reopen ... reopened=1` and `gate_locked`).
- The repair-mode `repaired=0` branch (a policy word that stays wrong
  after its write, e.g. a fused chicken bit) is not exercised by the
  mock — a regular-file write always sticks — only by reading the code;
  bench M1/M2 with a partially-reverted card is the real test.
- Whether the Gen1-clamped `--allow-gen1` step actually rescues a card
  that left the bus at Gen2 (lesj0610 observed illegitimate speed
  changes dropping the card; our floor logic only ever steps DOWN).
- Whether the EFI Stage-P payload makes `LNKCAP.SLS` adopt Gen2 before
  this service runs (decides whether the `--probe-only`-pass boot needs
  the kick at all — both paths are implemented and mocked; with
  `--target-gen 3` the same reads also set the effective target cap).
- Bridge TLS stickiness and retrain latency on the 20 GB x16 board
  classes (X79 read-only-bridge and X99/X299 hang data are the prior;
  the 3 s budget is a starting point, tunable via env without rebuild).
- Warm-reboot policy persistence per board (verdict doc: board-specific;
  M1 on the actual hosts answers it).
