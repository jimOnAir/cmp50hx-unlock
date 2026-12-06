# RUNBOOK — M1 / M2 bench procedure (gen2-kick)

> **STATUS 2026-12-06: M1 answered YES-PARTIAL (5/8 words survive GSP
> boot; link-speed trio reverted → repair needed), M1-R GREEN live on
> llm2: repair → `still_bad=0` → `pass_retrain verdict=gen2` (LNKSTA
> 5GT/s x16 both ends, 0 Xid). Full per-word evidence + run history:
> `docs/cmp90hx/uefi-migration-verdict.md` §"M1 bench run log". Note the
> repair-RMW overlap fix (`(rd&~clr)|set`) + mock 21/21 — rebuild the
> tool from current source before benching.

Scope: the two first rows of the bench matrix in
`docs/cmp90hx/uefi-migration-verdict.md` §"Bench matrix". Everything here
runs fully offline-buildable; only the M1/M2 windows themselves need the
bench hardware.

| # | Question | Tool mode |
|---|---|---|
| M1 | Do Stage-P writes survive GSP boot on 50HX? | `gen2-kick --probe-only` (READS ONLY) |
| M1-R | Does post-bind **re-apply** fix the post-GSP revert? | `gen2-kick --wait-driver` (repair mode, the service default) — **expected outcome per Zagitta #378**: M1 shows reverted words (`fail_stagep`), and the full-mode repair pass re-applies them and lands Gen2 (`result=pass_retrain`, `verdict=gen2`). If instead the gate is held shut: `skip_gate_locked` (exit 0, nothing else written). |
| M2 | Bridge TLS + retrain from the in-OS service land Gen2 on 20 GB x16 boards? | `gen2-kick` (full) |

**Acceptance is LnkSta-only.** `LnkCap`/`LnkCap2` are fuse-shadowed/
late-adopting on this card family — `docs/cmp90hx/gen-feasibility.md`
records first-party reads where a live x16 link reports `LnkCap2`
2.5 GT/s only, and the QuixiAI clean-room trainer (same doc, Delta
2026-12-04) fails on exactly this because it derives `device_max` from
`LnkCap`. A pass is `LNKSTA.CurrentSpeed == 0b0010` (5 GT/s) on BOTH
the GPU and its upstream bridge, read after retrain. `LnkCap` values in
the tool log are diagnostic only.

## Shared preamble (both items)

1. Cold boot the bench host with the target card. For M1/M2 the boot
   path is: UEFI with the **Stage-P payload build** → stock GSP driver
   (no Gen2 patch) → OS.
2. `sudo` shell (root required: BAR0 mmap while nvidia is bound,
   config-space `O_RDWR`).
3. Locate the card (never hardcode):
   ```
   for d in /sys/bus/pci/devices/*/; do
     [ "$(cat $d/vendor)" = "0x10de" ] && [ "$(cat $d/device)" = "0x1e09" ] && echo "$d"
   done
   sudo lspci -Dnn | grep '1e09'
   ```
4. Record the before-state:
   ```
   sudo lspci -vv -s <gpu-bdf> | grep -E 'LnkCap|LnkCtl|LnkSta'
   ```

Output format: one event per line, `tool=gen2-kick event=<kind> k=v ...`.
Exit codes: `0` = pass / noop / fail-closed **skip**; `1` = **FAIL**; `2`
= environment error. In systemd runs, `journalctl -u gen2-kick -b`
carries the same lines.

## M1 — Stage-P persistence probe (no writes)

This is what runs FIRST on the bench. It must not change anything, so
that a "no" verdict is clean and the box can go straight to
fallback-tier testing without a power cycle.

```
sudo ./gen2-kick --probe-only
```

Expected output (values are the expected ones shown; `val=` must match
`expect=` under `mask=` for every row):

```
tool=gen2-kick event=stagep bdf=... name=XP3G_PLM0      addr=0x0008e1b0 val=0xffffffff mask=0xffffffff expect=0xffffffff ok=1
tool=gen2-kick event=stagep bdf=... name=PRIV_MISC_1    addr=0x0008841c ... mask=0x00007800 expect=0x00002800 ok=1
tool=gen2-kick event=stagep bdf=... name=XP3G_VAL0      addr=0x0008e120 val=0x00000000 mask=0xffffffff expect=0x00000000 ok=1
tool=gen2-kick event=stagep bdf=... name=XP3G_OVR0      addr=0x0008e110 val=0x00000001 mask=0xffffffff expect=0x00000001 ok=1
tool=gen2-kick event=stagep bdf=... name=VSEC_HIERARCHY addr=0x00088610 ... mask=0x00001001 expect=0x00000001 ok=1
tool=gen2-kick event=stagep bdf=... name=CYA_0          addr=0x0008c2c0 ... mask=0x00000004 expect=0x00000000 ok=1
tool=gen2-kick event=stagep bdf=... name=LINK_CONFIG_0  addr=0x0008c040 ... mask=0x000c0000 expect=0x00080000 ok=1
tool=gen2-kick event=stagep bdf=... name=PL_LINK_RATE   addr=0x0008c1c0 ... mask=0x00060000 expect=0x00040000 ok=1
tool=gen2-kick event=result ... mode=probe result=pass_stagep gate=open
```

**Verdict:** exit 0 + `pass_stagep` = M1 **YES** (full-UEFI Gen2 viable
end-to-end pre-OS). Exit 1 + `fail_stagep bad_words=N` = M1 **NO** for
the words with `ok=0` — record the exact `name=` list and proceed to
**M1-R**: per Zagitta #378 GSP-RM reverts the link programming during
its own init, so a NO here is the *expected* prior, not an architecture
stop — the v2 service already carries those writes (repair mode
re-applies exactly the mismatched words post-bind, masks per the
Stage-P table). M1-NO only removes the *pre-OS* credit; the in-OS
re-apply tier covers it. `--probe-only` never writes, regardless of
repair defaults — a NO verdict stays clean and reversible.

The gate verdict is word `XP3G_PLM0`: `0xFFFFFFFF` = open. Anything else
means the payload did not run (check the EFI artifact) — do **not**
"help" by writing `0x8e110`: host writes to it are rejected while the
gate is closed (README:185-186 in the upstream record) and that write
belongs to the payload chain.

Correlate with (read-only): `sudo lspci -vv -s <gpu> | grep LnkSta` —
at M1 this is still expected to read **2.5 GT/s** (TLS/retrain haven't
run; that is not a failure).

### M1 abort conditions
- `event=bar0_open_failed errno=13` → not root; `errno=16 (EBUSY)` →
  driver refused the map (gpulock precedent hint: bind state),
  `errno=6 (ENXIO)` → card in D3/wedge: power-cycle, stop, do not
  continue to M2.
- `event=bar0_unclaimed` — every Stage-P word reads `0xffff...`: the
  BAR0 itself is dead, not the policy. Same abort.
- Missing `resource0` / `config` → check udev settled
  (`systemctl status systemd-udev-settle`).

## M2 — TLS + kick + retrain on the 20 GB x16 board

GATE: M1 must be YES on this exact boot. Board: rjohny55-class config,
20 GB card, x16 wiring. GPU must be idle (`nvidia-smi` shows no work;
link is power-saved-ish but the speed check still reads).

One-shot full run (preferred for the first bench attempts — you see the
whole log inline):

```
sudo ./gen2-kick
```

Expected sequence (each step is one line; details in
`gen2-kick --help` source header):

1. `event=topology upstream=<bridge-bdf>` — found via the sysfs
   realpath parent walk (pwner `upstream_of` precedent).
2. `event=target requested_gen=2 effective_gen=2 ...` — effective
   target = min(requested, GPU LNKCAP.SLS, bridge LNKCAP.SLS), floored
   at Gen2 (`--allow-gen1` lowers it). Values are informational: the
   verdict stays LNKSTA-only.
3. With `--wait-driver` (service mode): `event=driver_bind polls=N`
   then `event=apply_delay ms=30000` — Zagitta timing; the apply
   starts only after nvidia owns the device and GSP init is over.
4. `event=gate state=open` — the XP3G gate; the service polls up to
   2 s. Repair mode: if still closed, exactly ONE re-open attempt:
   `event=gate_reopen before=0x... wrote=0xffffffff readback=0x...`
   followed by `state=open reopened=1`, or `result=skip_gate_locked`
   (exit 0, nothing else written — record the gate value; that boot
   belongs to the payload/GSP chain).
5. 8 × `event=stagep ... ok=[01]` — same expectations as M1. Any
   `ok=0` in repair mode: `event=repair word=<NAME> ... repaired=[01]`
   per mismatched word (write via the table's set/clr/mask, readback),
   then `event=repair_summary mismatched=N repaired=M still_bad=K`.
   `still_bad>0` → `result=fail_policy_mismatch`, **exit 1, no
   kick/TLS** (word stays wrong after the write — fused off, record
   it). With `--no-repair` any `ok=0` fails closed with zero writes.
6. `event=kick addr=0x0008872c val=6 readback=0x00000006` — only when
   `LNKCAP.SLS` still says Gen1. On an already-adopted card:
   `event=kick skipped=1 reason=already_adopted` (adoption is one-shot
   per power cycle — never re-kick).
7. `event=tls side=gpu ... stuck=1` and `event=tls side=bridge ...
   stuck=[01]` — `LNKCTL2.TLS = target_gen` (cap+0x30; NOT pwner's
   `CAP_EXP+2c`, which is `LNKCAP2` — see harness note).
8. `event=retrain side=bridge rl=1 target_gen=N` — Retrain Link
   asserted on the bridge LNKCTL (same placement as patch 04).
9. Poll `LNKSTA` up to 3 s (100 ms steps) → `result=pass_retrain
   attempts=N kick=[01] verdict=genX` + `event=lnksta side=gpu ...
   cls=2 lanes=x16` and `side=bridge ... cls=2 lanes=x16`. On timeout
   with a higher-than-floor target: `event=retrain_timeout ...` +
   `event=step_down from_gen=X to_gen=Y`, another attempt at the next
   generation down.

Then the acceptance reads, by hand (LnkSta-only rule):

```
sudo lspci -vv -s <gpu-bdf>     | grep LnkSta
sudo lspci -vv -s <bridge-bdf>  | grep LnkSta
```

**PASS = both lines read `Speed 5.0GT/s`.** Width: x16 on this board —
on a x4-wired SKU read `x4` and that is wiring, not failure
(`gen-feasibility.md`: the 50HX SKU ceiling is board-wired ×4 on some
boards). Do not accept on `nvidia-smi`'s PCIe info or on `LnkCap`.

### M2 failure branches
- `result=skip_gate_locked gate=0x...` (exit 0, repair mode): the gate
  stayed closed even after the single `0x8e1b0` re-open attempt — that
  attempt was rejected (fused or GSP-held). Nothing else was written.
  EFI artifact/boot-order problem upstream — the service deliberately
  refuses the host-side `0x8e110` path (rejected while closed; the
  payload owns it). Check the Stage-P EFI build; cold reboot. With
  `--no-repair` this branch is `result=skip_gate_closed` (no attempt).
- `result=fail_policy_mismatch bad_words=N` (exit 1): the repair pass
  wrote those words and they **still** read wrong (fused chicken bit,
  BAR0 wedged) — or `--no-repair` was used and the words reverted.
  This boot contradicts the repair model; capture the full log
  including the `event=repair ... repaired=0` lines, cold reboot
  before anything else.
- `event=tls side=bridge ... stuck=0` + eventual `result=fail_retrain`:
  bridge TLS is read-only (X79 datum, Stage C "skip and defer" note) →
  record host/BIOS; this host belongs to the fallback tier.
- `result=fail_retrain attempts=N ... floor_gen=F` (exit 1): every
  attempted generation (from the effective target down to the floor,
  each confirmed LNKSTA-only) failed. With TLS stuck=1 on both sides,
  capture the full log + both `LnkSta` lines, **cold** reboot
  (adoption is one-shot; a warm reboot inherits whatever the card
  latched). Do NOT loop the tool manually: a failed run has already
  spent the power-cycle budget for adoption — the bounded service-mode
  retry loop (`event=apply_retry`) is the sanctioned repetition.
- `result=fail_no_driver_bind` (exit 1, `--wait-driver` only): nvidia
  never bound within `GEN2_WAIT_BIND_TIMEOUT_MS` — driver/blacklist
  problem on this box, nothing was written.
- `result=fail_apply_timeout` (exit 1, `--wait-driver` only): the
  apply cycles kept failing inside the bounded `GEN2_APPLY_TIMEOUT_MS`
  window — same evidence as a plain fail_retrain, plus how many
  cycles ran.
- `result=fail_no_upstream` (exit 1): GPU sits on a root-port-less path
  or the parent has no PCIe cap — unexpected on the bench targets;
  record topology (`readlink -f /sys/bus/pci/devices/<bdf>`).

### Timing overrides (no rebuild)
```
GEN2_GATE_TIMEOUT_MS=2000 GEN2_ADOPT_TIMEOUT_MS=1000 GEN2_RETRAIN_TIMEOUT_MS=3000
GEN2_GATE_REOPEN_SETTLE_MS=200 GEN2_WAIT_DRIVER=1 GEN2_WAIT_BIND_TIMEOUT_MS=60000
GEN2_APPLY_DELAY_MS=30000 GEN2_APPLY_RETRY_MS=5000 GEN2_APPLY_TIMEOUT_MS=60000
```
Raise the retrain budget for hosts with slow SIO/ACPI, lower for test
races. The verdict logic does not change with them. For a bench-style
single immediate pass on a service-mode box: `GEN2_WAIT_DRIVER=0`.
Flags: `--target-gen 3` (attempt Gen3 first, step down to Gen2 on
no-training), `--allow-gen1` (let the floor reach Gen1), `--no-repair`
(v1 verify-only fail-closed).

## Explicit terminal states (T1)
Every outcome the tool can end in is one row of `ks_rows[]` in
`gen2-kick.c` — token, exit code, service-retryability, meaning. Render
it with `gen2-kick --dump-states`; the mock harness test 22 pins the
table against the tokens this runbook greps, and there are no bare
`result=` literals left in the source. The `retryable` column is the
pre-decided answer for the D3 systemd unit: retryable failures
(`fail_policy_mismatch`, `fail_retrain`, `bar0/cfg` I/O) are exactly the
in-ladder ones the apply-cycle already re-runs inside its 60 s budget;
everything else is terminal — map `Restart=` accordingly and the service
can never loop on a spent adoption budget.

## Offline proof
All branches above are exercised with no hardware by
`make test` (22 scenarios, incl. the state-table golden; fake sysfs
tree, LNKSTA flipped by a watcher
only after the bridge RL bit appears, gate re-open rejection by a
second watcher restoring 0 at `0x8e1b0` — see `tests/run-tests.sh`
header).
