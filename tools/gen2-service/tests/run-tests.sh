#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Offline mock harness for gen2-kick — the proof this service is correct
# without hardware. The tool runs UNCHANGED (real sysfs code paths)
# against a fake tree built by mkfake.sh; the only "hardware dynamics"
# (retrain reaching Gen2) come from watch-retrain.sh flipping LNKSTA in
# the fake config space when it sees the bridge's Retrain Link bit.
# No GPU, no root, no network, no config-space ioctls.
#
# Scenarios: absent-device, already-Gen2, probe pass/fail (M1),
# gate-closed-skip, policy-mismatch-fail (fail-closed, zero writes),
# happy-path with and without LTSSM kick, retrain timeout, bad usage
# (the original 10); repair mode re-applies exactly the mismatched
# Stage-P words (per-word md5 proof), including the OVERLAPPING
# set/clr-mask regression (MAX_RATE words, llm2 2026-12-06), gate_locked skip (write-rejecting
# gate watcher), gate re-open success, target clamp 3->2 (fake
# LNKCAP=Gen2), step-down 3->2 retry on no-training, step-down
# exhaustion at the Gen2 floor and the --allow-gen1 Gen1 floor,
# wait-driver late-bind / no-bind, probe-only zero-writes regression,
# state-table golden (ks_rows is the single home of every result token).
set -u

here=$(cd "$(dirname "$0")/.." && pwd)
TOOL=$here/gen2-kick
ROOT=$(mktemp -d)
trap 'rm -rf "$ROOT"' EXIT

GPU_BDF=0000:04:00.0
BRIDGE_BDF=0000:00:1c.0
# fake config layout (mkfake.sh): PCIe cap at 0x40
O_LNKCTL=$((0x40 + 0x10))
O_LNKSTA=$((0x40 + 0x12))
O_LNKCTL2=$((0x40 + 0x30))
O_KICK=$((0x8872c))

pass=0
fail=0

report() { # ok name detail
	if [ "$1" -eq 0 ]; then
		printf '[ OK ] %s\n' "$2"
		pass=$((pass + 1))
	else
		printf '[FAIL] %s — %s\n' "$2" "$3"
		fail=$((fail + 1))
	fi
}

log_has() { grep -q "$2" "$1"; }

count_log() { # log pattern — count of matching lines
	printf '%s' "$(grep -c "$2" "$1")"
}

byte_at() { # file off
	od -An -j "$2" -N1 -tu1 "$1" | tr -d ' \n'
}

md5() { md5sum "$1" | cut -d' ' -f1; }

# 4-byte md5 fingerprint of one BAR0 word — used by the repair-mode
# test to prove EXACTLY the mismatched Stage-P words changed.
word_md5() { # file off
	dd if="$1" bs=1 skip="$(( $2 ))" count=4 status=none |
		md5sum | cut -d' ' -f1
}

# 8 Stage-P word offsets, same order as the tool's table.
STAGEP_OFFS="0x8e1b0 0x8841c 0x8e120 0x8e110 0x88610 0x8c2c0 0x8c040 0x8c1c0"

line_of() { # log pattern -> first matching line number (empty if none)
	grep -n "$2" "$1" | head -1 | cut -d: -f1
}

new_tree() { # name extra mkfake flags... — sets DEV BUS + per-file paths
	local name=$1; shift
	T=$ROOT/$name
	"$here/tests/mkfake.sh" --dir "$T" "$@" > /dev/null
	BUS=$T/bus/pci/devices
	GPU_DIR=$T/devices/pci0000:00/$BRIDGE_BDF/$GPU_BDF
	GPU_CFG=$GPU_DIR/config
	GPU_R0=$GPU_DIR/resource0
	BR_CFG=$T/devices/pci0000:00/$BRIDGE_BDF/config
	LOG=$T/log
}

snap_files() {
	M_GPU_CFG=$(md5 "$GPU_CFG")
	M_GPU_R0=$(md5 "$GPU_R0")
	M_BR_CFG=$(md5 "$BR_CFG")
}

files_unchanged() { # true if all three targets match their snapshot
	[ "$(md5 "$GPU_CFG")" = "$M_GPU_CFG" ] &&
	[ "$(md5 "$GPU_R0")" = "$M_GPU_R0" ] &&
	[ "$(md5 "$BR_CFG")" = "$M_BR_CFG" ]
}

run_tool() { # [VAR=val...] — rest passed to tool
	env GEN2_SYSFS_ROOT="$BUS" "$@" > "$LOG" 2>&1
	RC=$?
}

start_watcher() {
	bash "$here/tests/watch-retrain.sh" "$BR_CFG" "$GPU_CFG" 15 > /dev/null 2>&1 &
	WPID=$!
}
stop_watcher() {
	kill "$WPID" 2>/dev/null
	wait "$WPID" 2>/dev/null
}

# Write-rejecting XP3G gate mock (see tests/watch-gate-lock.sh).
start_gate_lock() {
	bash "$here/tests/watch-gate-lock.sh" "$GPU_R0" 15 > /dev/null 2>&1 &
	GLPID=$!
}
stop_gate_lock() {
	kill "$GLPID" 2>/dev/null
	wait "$GLPID" 2>/dev/null
}

# --- 1. usage error -------------------------------------------------------
"$TOOL" --bogus > "$ROOT/usage.log" 2>&1; RC=$?
rc=0; [ "$RC" -eq 2 ] || rc=1
report $rc "usage-error (exit 2)" "got $RC"

# --- 2. absent device ------------------------------------------------------
new_tree absent --no-gpu
run_tool "$TOOL"
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=noop_absent" || rc=1
report $rc "absent-device: exit 0 + noop_absent" "rc=$RC log=$LOG"

# --- 3. link already Gen2 (full mode must not touch anything) --------------
new_tree already --gate-open --gpu-lnksta 0x0102
snap_files
run_tool "$TOOL"
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=noop_already_gen2" || rc=1
[ "$(md5 "$GPU_CFG")" = "$M_GPU_CFG" ] &&
	[ "$(md5 "$BR_CFG")" = "$M_BR_CFG" ] || rc=1
report $rc "already-gen2: exit 0 + noop + zero writes" "rc=$RC"

# --- 4. probe pass (M1 happy) ----------------------------------------------
new_tree probe_ok --policy-ok
run_tool "$TOOL" --probe-only
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=pass_stagep" || rc=1
[ "$(count_log "$LOG" 'ok=1$')" -eq 8 ] || rc=1
report $rc "probe-only pass: 8x ok=1 + pass_stagep" "rc=$RC ok1=$(count_log "$LOG" 'ok=1$')"

# --- 5. probe fail (M1: Stage-P lost) ---------------------------------------
new_tree probe_bad
run_tool "$TOOL" --probe-only
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "result=fail_stagep" || rc=1
[ "$(count_log "$LOG" 'ok=0$')" -eq 8 ] || rc=1
report $rc "probe-only fail (Stage-P lost): exit 1, 8x ok=0" "rc=$RC ok0=$(count_log "$LOG" 'ok=0$')"

# --- 6. full mode, gate closed: fail-closed SKIP, zero writes ----------------
# (--no-repair pins the legacy verify-only semantics; the repair-mode
# counterpart, where the single re-open attempt is rejected, is test 12.)
new_tree gate_closed
snap_files
run_tool GEN2_GATE_TIMEOUT_MS=200 "$TOOL" --no-repair
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=skip_gate_closed" || rc=1
files_unchanged || rc=1
report $rc "gate-closed-skip (--no-repair): exit 0 + zero writes" "rc=$RC"

# --- 7. full mode, policy mismatch: fail, zero writes (fail-closed) ----------
# (--no-repair: repair mode is the default and re-applies instead; the
# default repair path is covered by tests 11-13 below.)
new_tree policy_bad --gate-open
snap_files
run_tool GEN2_GATE_TIMEOUT_MS=200 "$TOOL" --no-repair
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "result=fail_policy_mismatch" || rc=1
log_has "$LOG" "event=kick" && rc=1
[ "$(byte_at "$GPU_R0" "$O_KICK")" -eq 0 ] || rc=1
files_unchanged || rc=1
report $rc "policy-mismatch: exit 1 + NO kick/TLS/retrain writes" "rc=$RC"

# --- 8. happy path with LTSSM kick -------------------------------------------
new_tree happy --policy-ok
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL"
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
log_has "$LOG" "event=kick bdf=$GPU_BDF addr=0x0008872c val=6" || rc=1
[ "$(byte_at "$GPU_R0" "$O_KICK")" -eq 6 ] || rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
[ $(( $(byte_at "$BR_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
[ $(( $(byte_at "$BR_CFG" "$O_LNKCTL") & 0x20 )) -ne 0 ] || rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKSTA") & 0x0f )) -eq 2 ] || rc=1
log_has "$LOG" "side=gpu raw=0x0102 cls=2 lanes=x16" || rc=1
log_has "$LOG" "side=bridge raw=0x0102 cls=2 lanes=x16" || rc=1
report $rc "happy-path: kick + TLS both sides + RL + LNKSTA Gen2 x16" "rc=$RC see $LOG"

# --- 9. happy path, already adopted: no kick ----------------------------------
new_tree adopted --policy-ok --gpu-lnkcap 0x00010002
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL"
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
log_has "$LOG" "skipped=1 reason=already_adopted" || rc=1
[ "$(byte_at "$GPU_R0" "$O_KICK")" -eq 0 ] || rc=1
report $rc "already-adopted: no second kick (one-shot rule)" "rc=$RC kick=$(byte_at "$GPU_R0" "$O_KICK")"

# --- 10. retrain timeout: TLS written, verdict still FAIL ----------------------
new_tree to --policy-ok
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=300 "$TOOL"
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "result=fail_retrain" || rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
log_has "$LOG" "note=retrain did not reach Gen2" || rc=1
report $rc "retrain-timeout: exit 1, LNKSTA-only verdict (LnkCap lied)" "rc=$RC"

# --- 11. repair mode: re-applies exactly the mismatched Stage-P words --------
# Zagitta #378 pattern. Two words are pre-corrupted; after the run those
# two words must carry the expected values and the other six must be
# byte-identical to their pre-run state (per-word md5), then the normal
# kick/TLS/retrain flow proceeds.
new_tree repair --policy-ok --stagep 0x8e110 0x00000000 --stagep 0x8c2c0 0x00000004
before=()
for off in $STAGEP_OFFS; do before+=("$(word_md5 "$GPU_R0" "$off")"); done
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL"
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=repair bdf=$GPU_BDF word=XP3G_OVR0" || rc=1
log_has "$LOG" "event=repair bdf=$GPU_BDF word=CYA_0" || rc=1
[ "$(count_log "$LOG" ' repaired=1')" -eq 2 ] || rc=1
log_has "$LOG" "event=repair_summary bdf=$GPU_BDF mismatched=2 repaired=2 still_bad=0" || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
[ "$(byte_at "$GPU_R0" $((0x8e110)))" -eq 1 ] || rc=1
[ "$(byte_at "$GPU_R0" $((0x8c2c0)))" -eq 0 ] || rc=1
i=0
for off in $STAGEP_OFFS; do
	after=$(word_md5 "$GPU_R0" "$off")
	case "$off" in
	0x8e110|0x8c2c0)
		[ "$after" != "${before[$i]}" ] || rc=1 ;;  # repaired
	*)
		[ "$after" = "${before[$i]}" ] || rc=1 ;;   # untouched
	esac
	i=$((i + 1))
done
report $rc "repair-mode: exactly the mismatched words re-written, then pass" "rc=$RC"

# --- 11b. repair mode, OVERLAPPING set/clr masks: clear-then-set ------------
# llm2 2026-12-06 live datum: with the (rd|set)&~clr order the MAX_RATE
# words self-clobber (bit18 never reaches the wire): LINK_CONFIG_0 came
# back wrote=0x80005800 / PL_LINK_RATE wrote=0x00100036, repaired=0, and
# the whole kick fail-closed on still_bad=2. Correct order is
# (rd & ~clr) | set -> 0x80085800 / 0x00140036. Seeds below are the real
# GSP-RM factory reverts observed post-boot.
new_tree overlap --policy-ok --stagep 0x8c040 0x800c5800 --stagep 0x8c1c0 0x00120036
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL"
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=repair bdf=$GPU_BDF word=LINK_CONFIG_0 addr=0x0008c040" || rc=1
log_has "$LOG" "wrote=0x80085800 readback=0x80085800 repaired=1" || rc=1
log_has "$LOG" "wrote=0x00140036 readback=0x00140036 repaired=1" || rc=1
log_has "$LOG" "event=repair_summary bdf=$GPU_BDF mismatched=2 repaired=2 still_bad=0" || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
# on-wire check (byte_at is 0-based little-endian): LINK_CONFIG_0
# [MAX_RATE]=2 (bit19 set, bit18 clear), PL_LINK_RATE[19:18]=0x40000
# (bit18 set, bit17 clear) — both land in byte index +2 of the word
[ $(( $(byte_at "$GPU_R0" $((0x8c040 + 2))) & 0x0c )) -eq $((0x08)) ] || rc=1
[ $(( $(byte_at "$GPU_R0" $((0x8c1c0 + 2))) & 0x06 )) -eq $((0x04)) ] || rc=1
report $rc "repair-mode: overlapping set/clr masks (MAX_RATE) clear-then-set" "rc=$RC"

# --- 12. repair mode, gate fused shut: gate_locked SKIP, zero writes ---------
# The gate watcher keeps 0x8e1b0 at 0 (hardware rejecting the host
# re-open). Expect exit 0, result=skip_gate_locked, and — the watcher
# having restored the gate word and nothing else being touched — all
# three snapshot files unchanged.
new_tree gate_locked
snap_files
start_gate_lock
run_tool GEN2_GATE_TIMEOUT_MS=100 "$TOOL"
stop_gate_lock
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=gate_reopen bdf=$GPU_BDF before=0x00000000" || rc=1
log_has "$LOG" "result=skip_gate_locked" || rc=1
log_has "$LOG" "event=repair" && rc=1
files_unchanged || rc=1
report $rc "gate_locked: reopen rejected -> exit 0 SKIP, zero other writes" "rc=$RC"

# --- 13. repair mode, closed-but-reopenable gate: proceeds to pass -----------
new_tree gate_reopen --policy-ok --stagep 0x8e1b0 0x00000000
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=100 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL"
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=gate_reopen bdf=$GPU_BDF before=0x00000000" || rc=1
log_has "$LOG" "event=gate bdf=$GPU_BDF state=open reopened=1" || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
log_has "$LOG" "event=repair" && rc=1  # policy intact: no repair writes
[ "$(byte_at "$GPU_R0" $((0x8e1b0)))" -eq 255 ] || rc=1
report $rc "gate re-open success: one write, proceeds, no policy repairs" "rc=$RC"

# --- 14. target clamp: --target-gen 3 with LNKCAP=Gen2 both sides ------------
# lesj0610 #6: never request above what LNKCAP advertises. Effective
# target must be 2; exactly one attempt, no step_down, verdict=gen2.
new_tree sd_clamp --policy-ok --gpu-lnkcap 0x00010002 --bridge-lnkcap 0x00010002
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 "$TOOL" --target-gen 3
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=target bdf=$GPU_BDF requested_gen=3 gpu_lnkcap_sls=2 bridge_lnkcap_sls=2 cap_gen=2 floor_gen=2 effective_gen=2" || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
log_has "$LOG" "verdict=gen2" || rc=1
log_has "$LOG" "event=step_down" && rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
[ $(( $(byte_at "$BR_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
report $rc "step-down-3to2-happy: LNKCAP=Gen2 clamps target, one pass" "rc=$RC"

# --- 15. step-down 3->2 on real no-training: fuse below LNKCAP ---------------
# LNKCAP says Gen3, but the mock PHY only ever trains to Gen2 (the
# watcher flips LNKSTA to 2). Attempt Gen3 must time out, step down,
# and pass at Gen2 — still exit 0, verdict gen2.
new_tree sd_retry --policy-ok --gpu-lnkcap 0x00010003 --bridge-lnkcap 0x00010003
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=400 "$TOOL" --target-gen 3
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
log_has "$LOG" "event=step_down bdf=$GPU_BDF from_gen=3 to_gen=2" || rc=1
[ "$(count_log "$LOG" 'event=retrain ')" -eq 2 ] || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
log_has "$LOG" "verdict=gen2" || rc=1
report $rc "step-down-retry: Gen3 timeout -> Gen2 pass, exit 0" "rc=$RC"

# --- 16. step-down exhausts at the Gen2 floor (default, no --allow-gen1) -----
# Nobody trains at all: attempts must be Gen3 then Gen2 and STOP (never
# below Gen2), final TLS stays 2, exit 1.
new_tree sd_floor --policy-ok --gpu-lnkcap 0x00010003 --bridge-lnkcap 0x00010003
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=250 "$TOOL" --target-gen 3
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "result=fail_retrain" || rc=1
log_has "$LOG" "floor_gen=2" || rc=1
log_has "$LOG" "event=step_down bdf=$GPU_BDF from_gen=3 to_gen=2" || rc=1
log_has "$LOG" "to_gen=1" && rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKCTL2") & 0x0f )) -eq 2 ] || rc=1
report $rc "step-down-exhausts: floor Gen2 without --allow-gen1, exit 1" "rc=$RC"

# --- 17. step-down exhausts down to the Gen1 floor (--allow-gen1) ------------
# With --allow-gen1 the floor moves: attempts Gen3, Gen2, Gen1 then
# FAIL — the card is never left asking more than was tried in order.
new_tree sd_g1 --policy-ok --gpu-lnkcap 0x00010003 --bridge-lnkcap 0x00010003
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=250 "$TOOL" --target-gen 3 --allow-gen1
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "event=step_down bdf=$GPU_BDF from_gen=2 to_gen=1" || rc=1
[ "$(count_log "$LOG" 'event=retrain ')" -eq 3 ] || rc=1
log_has "$LOG" "result=fail_retrain" || rc=1
log_has "$LOG" "floor_gen=1" || rc=1
[ $(( $(byte_at "$GPU_CFG" "$O_LNKCTL2") & 0x0f )) -eq 1 ] || rc=1
report $rc "step-down-exhausts: --allow-gen1 reaches Gen1 floor, exit 1" "rc=$RC"

# --- 18. --wait-driver late-bind: apply starts only after driver appears -----
# Symlink lands at ~350 ms, i.e. after several 100 ms polls; the log
# order proves nothing was applied before the bind (and the short
# GEN2_APPLY_DELAY_MS ran after it).
new_tree late --policy-ok
( sleep 0.35; ln -s nvidia "$GPU_DIR/driver" ) &
start_watcher
run_tool GEN2_GATE_TIMEOUT_MS=200 GEN2_RETRAIN_TIMEOUT_MS=3000 \
	GEN2_WAIT_BIND_TIMEOUT_MS=5000 GEN2_APPLY_DELAY_MS=100 \
	"$TOOL" --wait-driver
stop_watcher
rc=0
[ "$RC" -eq 0 ] || rc=1
p=$(grep -o 'polls=[0-9]*' "$LOG" | head -1 | cut -d= -f2)
[ "${p:-0}" -ge 3 ] || rc=1
d=$(line_of "$LOG" "event=driver_bind")
k=$(line_of "$LOG" "event=kick")
[ -n "$d" ] && [ -n "$k" ] && [ "$d" -lt "$k" ] || rc=1
d=$(line_of "$LOG" "event=apply_delay")
[ -n "$d" ] && [ "$d" -lt "${k:-0}" ] || rc=1
log_has "$LOG" "result=pass_retrain" || rc=1
report $rc "wait-driver late-bind: polls=$p, bind before apply" "rc=$RC"

# --- 19. --wait-driver never binds: bounded FAIL, zero writes -----------------
new_tree nobind --policy-ok
snap_files
run_tool GEN2_WAIT_BIND_TIMEOUT_MS=300 "$TOOL" --wait-driver
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "result=fail_no_driver_bind" || rc=1
files_unchanged || rc=1
report $rc "wait-driver no-bind: exit 1 bounded, zero writes" "rc=$RC"

# --- 20. probe-only is still strictly read-only after all this ----------------
# A tree that WOULD trigger repair writes + service flags on the same
# command line: probe must change nothing at all, resource0 included.
new_tree probe_ro --policy-ok --stagep 0x8e110 0x00000000 --stagep 0x8c2c0 0x00000004
snap_files
run_tool "$TOOL" --probe-only --target-gen 3 --wait-driver
rc=0
[ "$RC" -eq 1 ] || rc=1   # two bad words -> probe fails (unchanged semantics)
log_has "$LOG" "result=fail_stagep bad_words=2" || rc=1
log_has "$LOG" "event=repair" && rc=1
log_has "$LOG" "event=gate_reopen" && rc=1
files_unchanged || rc=1
report $rc "probe-only regression: repair/service flags change no reads-only" "rc=$RC"

# ---------------------------------------------------------------------------
# 22. Explicit state machine (T1): ks_rows[] is the single home of every
# result token. --dump-states renders the table; the harness asserts the
# table agrees with what the tests grep, the exit/retryable columns match
# documented service semantics, and no bare result= literals survived in
# the C source.
# ---------------------------------------------------------------------------
out=$("$TOOL" --dump-states)
rc=$?
[ "$rc" -eq 0 ] || rc=1
echo "$out" | head -1 | grep -q $'^state\tresult_token\texit\tretryable\tmeaning' || rc=1
[ "$(echo "$out" | tail -n +2 | wc -l)" -eq 15 ] || rc=1
for tok in noop_absent fail_no_pcie_cap fail_no_upstream noop_already_gen2 \
           skip_gate_closed skip_gate_locked pass_stagep fail_stagep \
           fail_policy_mismatch pass_retrain fail_retrain fail_no_driver_bind \
           fail_apply_timeout; do
    echo "$out" | grep -q $'\t'"$tok"$'\t' || { echo "  missing token row: $tok"; rc=1; }
done
# retryable column: exactly the ladder-internal failures re-run in the
# service apply-cycle; skips/noops/binds are terminal at their level
echo "$out" | grep -q $'^KS_FAIL_POLICY_MISMATCH\tfail_policy_mismatch\t1\t1' || rc=1
echo "$out" | grep -q $'^KS_FAIL_RETRAIN\tfail_retrain\t1\t1' || rc=1
echo "$out" | grep -q $'^KS_GATE_LOCKED\tskip_gate_locked\t0\t0' || rc=1
echo "$out" | grep -q $'^KS_NO_DRIVER_BIND\tfail_no_driver_bind\t1\t0' || rc=1
# deliberately tokenless rows (historically silent rc=1 paths)
echo "$out" | grep -q $'^KS_BAR0_FAIL\t-' || rc=1
echo "$out" | grep -q $'^KS_CFG_IO_FAIL\t-' || rc=1
# the table must be the ONLY spelling home
grep -n '"result=[a-z]' "$here/gen2-kick.c" && rc=1
# RUNBOOK tokens must exist in the table (docs may quote, never invent)
for tok in $(grep -oE 'result=[a-z_]+' "$here/RUNBOOK-M1.md" | cut -d= -f2 | sort -u); do
    echo "$out" | grep -q $'\t'"$tok"$'\t' || { echo "  RUNBOOK token not in table: $tok"; rc=1; }
done
report $rc "state table golden: 15 rows, 13 tokens + 2 tokenless, literals retired"

# --- 23. wedge detector positive pin (all-ones tree) -------------------------
# Every Stage-P word reading 0xffffffff (card in D3 / BAR unclaimed) must
# classify as bar0_unclaimed (bad_words=8) WITHOUT emitting per-word rows,
# and still fail. Paired with test 5 (all-zeros must NOT be dead), this
# makes MMIO_UNCLAIMED a two-sided invariant — deleting or flipping the
# dead-check no longer survives the suite (audit F6).
new_tree wedge_all_ones \
    --stagep 0x8e1b0 0xffffffff --stagep 0x8841c 0xffffffff \
    --stagep 0x8e120 0xffffffff --stagep 0x8e110 0xffffffff \
    --stagep 0x88610 0xffffffff --stagep 0x8c2c0 0xffffffff \
    --stagep 0x8c040 0xffffffff --stagep 0x8c1c0 0xffffffff
run_tool "$TOOL" --probe-only
rc=0
[ "$RC" -eq 1 ] || rc=1
log_has "$LOG" "event=bar0_unclaimed" || rc=1
log_has "$LOG" "result=fail_stagep bad_words=8" || rc=1
[ "$(count_log "$LOG" "event=stagep ")" -eq 0 ] || rc=1
report $rc "wedge detector: all-ones tree -> bar0_unclaimed, no word rows" "rc=$RC wordlines=$(count_log "$LOG" "event=stagep ")"

echo
echo "gen2-service mock harness: $pass passed, $fail failed"
[ "$fail" -eq 0 ]
