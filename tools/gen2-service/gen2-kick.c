// SPDX-License-Identifier: GPL-2.0-only
/*
 * gen2-kick — CMP 50HX (10de:1e09) PCIe Gen2 finisher, Stage K of the
 * UEFI migration architecture (docs/cmp90hx/uefi-migration-verdict.md,
 * §"Gen2-in-UEFI architecture"): the EFI payload (Stage P) writes the
 * register policy pre-OS; this service finishes it in-OS: verify
 * Stage-P state, set TLS, kick/retrain, validate by LNKSTA ONLY.
 *
 * The 8 policy words live in ONE home: common/gen2_policy.h (values,
 * order, applicability, the resolve/verify algebra). `gen2-kick
 * --dump-words` renders this binary's compiled table; tools/gen2-policy
 * ties it to the lineage patch (04-cmp50-pcie-gen2.patch, policy_ok
 * seven-point set + the 0x8e1b0 gate). Two behaviors worth stating at
 * the consumer: host writes to 0x8e110 are rejected while the gate is
 * closed (that write path belongs to the payload — we NEVER issue it
 * here), and the PL_LINK_RATE word is Turing-encoded, not the GA100
 * whole-word value (see the row's note in the module).
 *
 * REPAIR MODE (default in full mode; re-apply DOCTRINE from Zagitta/gpu-
 * unlock issue #377 + PR #378 — third-party head PipelineDude/gpu-unlock
 * @a3777e7, cloned+pinned (see docs/cmp90hx/upstream/CLONES.md; GA102-
 * dialect, UNMERGED upstream 2026-12-06; doctrine re-verified word-by-
 * word on our TU102 at llm2 run #10): GSP-RM re-programs the PCIe link
 * back to Gen1 during its own init, so pre-OS Stage-P writes need a
 * post-bind re-apply pass: after driver bind we no longer fail-closed
 * on a policy
 * mismatch — we RE-WRITE the mismatched words via BAR0 using the exact
 * set/clr/mask/expect of the canonical Stage-P table in
 * common/gen2_policy.h (shared with EFI Stage-P and native; tied to
 * patch 04's re-apply expressions by tools/gen2-policy/stagep check-patch),
 * read back each word, and only fail-closed if a word stays wrong
 * (fused/rejected). The gate word is handled first: if closed, one
 * re-open attempt (write 0x8e1b0 = 0xffffffff, settle, read back); if
 * the readback is still closed we fail-closed SKIP with result
 * `gate_locked` and zero writes to any other word. `--probe-only` never
 * touches GPU registers; its one permitted config-space write is the
 * standard memory-enable bit bar0_map needs for BAR0 decode (audited as
 * event=mem_enable; external bug hunt, low). `--no-repair` keeps the original
 * verify-only fail-closed semantics for the bench fallback tier.
 *
 * TARGET + STEP-DOWN (lesj0610/cmpunlocker PR #6 pattern — read
 * capability, attempt high, step down on no-training, confirm via LNKSTA
 * CLS only). Divergences recorded (upstream cross-audit 2026-12-06,
 * pcie-gen2-probe-retrain.patch:58-126): theirs floors at Gen1 (we
 * floor Gen2 — stricter exit posture), rewrites BAR0 0x8c040 per attempt
 * (we are config-only between attempts), kicks UNCONDITIONALLY with
 * value 0xA (we kick 6 conditional on LNKCAP.SLS), clamps start via GPU-
 * side fuse/CAP only (we min() the bridge LNKCAP too), 2 s per-gen
 * timeout (ours 3 s); PR #6's own test plan says "not flashed/loaded on
 * real hardware". Our variant is the hardened one; the PATTERN is theirs.
 * : --target-gen N (default 2, allows 3). The effective start
 * target is min(requested, GPU LNKCAP.SLS, upstream LNKCAP.SLS), floored
 * at Gen2 (the card's fuse story says LNKCAP lies about Gen1 ceilings,
 * verdict doc; --allow-gen1 lowers the floor). On retrain timeout we
 * step down one generation and retrain again; exit 0 on the first
 * attempt confirmed by LNKSTA, never writing anything except LNKCTL2/RL
 * between attempts.
 *
 * POST-BIND TIMING (bind-wait readiness + the 30 s delay ported from
 * Zagitta issue #377/PR #378; the failed-apply retry loop is OURS): --wait-
 * driver polls the sysfs driver symlink on the target device until it
 * names `nvidia`, then sleeps GEN2_APPLY_DELAY_MS (default 30000, the
 * Zagitta gen2_delay_ms) before applying; a failed apply cycle is
 * retried every GEN2_APPLY_RETRY_MS (default 5000) up to
 * GEN2_APPLY_TIMEOUT_MS (default 60000) — retry semantics OURS: their late
 * work (pinned clone kernel/gpu_unlock/gen2.c) requeues only the
 * bind-wait (30 x 2000 ms = 60 s) and a
 * failed apply there is terminal; we retry failed APPLY cycles inside a
 * reused 60 s bound. All bounded, so the unit stays Type=oneshot doing
 * the wait internally. The wait is armed by
 * --wait-driver (carried by the shipped unit = service mode; the unit
 * also sets Environment=GEN2_WAIT_DRIVER=1) and OFF for manual bench
 * runs; GEN2_WAIT_DRIVER=0 turns it off even in service mode.
 *
 * The LTSSM kick 0x8872c <- 6 still happens only when every Stage-P word
 * ends up passing (fail-closed, per the patch's policy_ok gate) and only
 * when the GPU's LNKCAP.SLS has not adopted Gen2 yet — adoption is
 * one-shot per power cycle (patch 04 header comment), so an
 * already-adopted card is never re-kicked.
 *
 * BAR0 access follows the read-only precedent of
 * work/upstream/scvxzf1-gpulock/gpulock.py: map /sys/bus/pci/devices/
 * <bdf>/resource0 (read-only mmap for --probe-only), turning on the
 * standard PCI memory-enable bit first if it is off. That precedent,
 * like verify/retrain_gen2.py, maps BAR0 with the nvidia driver bound;
 * a wedged or powered-off device shows up as all-ones / 0xbadf... reads,
 * which we treat as failure, never as state. Caveat: mmap of a BAR the
 * driver owns is kernel-permitted but unsynchronised against driver
 * access — see README.md.
 *
 * Config space goes through pread/pwrite on <bdf>/config; the upstream
 * bridge is the parent of realpath(<bdf>) — the same walk as
 * cmp90hxpwner.sh upstream_of() and verify/gen2_watch_train.py.
 *
 * Exit codes:
 *   0  done, noop (device absent / link already at target), or fail-
 *      closed SKIP (gate closed and re-open rejected — result
 *      gate_locked — nothing written beyond the gate word itself)
 *   1  FAIL: Stage-P unrecoverable after repair, no upstream bridge,
 *      BAR0 unmappable, retrain did not confirm any generation >= the
 *      floor, nvidia never bound (--wait-driver), or apply cycles ran
 *      past GEN2_APPLY_TIMEOUT_MS
 *   2  usage / environment error (sysfs root unreadable, bad arguments)
 *
 * The canonical state set, its result= tokens, exit codes and service-
 * retryability are DATA: ks_rows[] below; `gen2-kick --dump-states`
 * renders it (runbook + harness golden). The prose above must agree.
 *
 * Test hook: GEN2_SYSFS_ROOT overrides /sys/bus/pci/devices so the mock
 * harness (tests/) runs the real code paths against a fake tree — sysfs
 * is plain files and mmap of a regular file behaves identically, so no
 * LD_PRELOAD is needed. GEN2_GATE_TIMEOUT_MS / GEN2_ADOPT_TIMEOUT_MS /
 * GEN2_RETRAIN_TIMEOUT_MS / GEN2_GATE_REOPEN_SETTLE_MS /
 * GEN2_WAIT_BIND_TIMEOUT_MS / GEN2_APPLY_DELAY_MS / GEN2_APPLY_RETRY_MS
 * / GEN2_APPLY_TIMEOUT_MS tune the polling budgets (bench tuning + fast
 * tests).
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../common/gen2_policy.h"
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <linux/pci_regs.h>

#ifndef PCI_CAP_ID_EXP
#define PCI_CAP_ID_EXP 0x10
#endif

#define TOOL_NAME "gen2-kick"
#define TOOL_VERSION "2"

#define VENDOR_NVIDIA CMP50_PCI_VENDOR_ID   /* alias: home in regs.h */
#define DEVICE_CMP50HX CMP50_PCI_DEVICE_ID

/* Same map window the driver patch ioremaps — shared home
 * (common/cmp50hx_regs.h); local spelling kept for the file's vocabulary. */
#define BAR0_MAP_SIZE CMP50_BAR0_PRIV_WINDOW

/* BAR0 offsets (canonical: common/gen2_policy.h) */
#define REG_XP3G_GATE    GEN2_GATE_ADDR
#define REG_LTSSM_KICK   GEN2_KICK_ADDR

/* all-ones upper half = unclaimed BAR0 (D3/wedge detector) */
#define MMIO_UNCLAIMED(v) (((v) & 0xffff0000U) == 0xffff0000U)
/* the XP3G gate open value IS policy row 0 (ABS `set`) — no second home */
#define GATE_OPEN_VAL (gen2_policy_words[0].set)
/* LNKSTA init sentinel: all-ones = not read/unavailable */
#define LNKSTA_UNREAD 0xffffU

/* All-ones LNKSTA is a NON-VERDICT: sysfs config reads succeed and return
 * 0xffff when the device is not answering (D3hot, absent, wedged) — the
 * raw CLS nibble then reads 0xf and certifies a phantom Gen3. Every
 * verdict site must use lnk_cls(); 0xffff maps to 0 (fail-closed).
 * (2026-12-06 external bug hunt: false exit-0 Gen2 certification.) */
static unsigned lnk_cls(uint16_t sta)
{
	return sta == LNKSTA_UNREAD ? 0U : (unsigned)(sta & PCI_EXP_LNKSTA_CLS);
}
/* config-space capability walk bounds (single-TU dialect: the kernel
 * headers that define these are unavailable here) */
#define PCI_CAP_FIRST    0x40  /* first capability offset */
#define PCI_CAP_MAX_HOPS 48

#define POLL_STEP_MS 100
#define GATE_TIMEOUT_MS 2000 /* payload/exploit opens the gate late in boot */
#define GATE_REOPEN_SETTLE_MS 200 /* settle before trusting the reopen read */
#define ADOPT_TIMEOUT_MS 1000
#define RETRAIN_TIMEOUT_MS 3000
/* Post-bind timing (service mode): 30000 is Zagitta gen2_delay_ms
 * (their number); the 5 s failed-APPLY retry is OURS — their 2 s x 30
 * window covers only the bind-wait requeue. Bind wait also bounded. */
#define WAIT_BIND_TIMEOUT_MS 60000
#define APPLY_DELAY_MS 30000
#define APPLY_RETRY_MS 5000
#define APPLY_TIMEOUT_MS 60000

/*
 * The 8 Stage-P words live in ONE home: common/gen2_policy.h (values,
 * order, applicability, and the resolve/verify algebra — single source
 * for EFI/kick/native/tools; the 2026-12-06 overlap bug existed in three
 * parallel spellings of what is now one GEN2_VALUE macro). The
 * hand-mirror comment ("u40x_stage_p_writes[] is authoritative") died
 * with this include; tools/gen2-policy/stagep check-patch keeps the
 * lineage tie to patch 04 machine-checked instead.
 * Dialect aliases keep this file's vocabulary below.
 */
#define stagep_words   gen2_policy_words
#define STAGEP_COUNT   GEN2_POLICY_COUNT

/*
 * Explicit Stage-K state machine (T1). Every terminal outcome this binary
 * can reach has exactly ONE row here; the result= tokens the RUNBOOK
 * greps and the mock harness pins are generated from this table instead
 * of being spelled at fifteen call sites. The columns are the three
 * questions every outcome must answer: what does the process return
 * (exit), does the service-mode apply cycle re-run the ladder after this
 * (retryable — INPUT to the open D3 packaging decision; the shipped unit
 * carries no Restart= and all retry lives in-binary here), and what
 * does the state mean (renders via --dump-states into
 * the runbook, so the ladder in the header comment can never rot away
 * from the code). Non-terminal progress stays event= lines; every path
 * ends in exactly one result= from this table.
 */
typedef enum {
	KS_NOOP_ABSENT,          /* no 50HX device under the sysfs root */
	KS_FAIL_NO_PCIE_CAP,     /* GPU function present, PCIe cap missing */
	KS_FAIL_NO_UPSTREAM,     /* upstream bridge absent — cannot retrain */
	KS_NOOP_ALREADY,         /* LNKSTA already >= effective target */
	KS_GATE_CLOSED,          /* --no-repair: fail-closed SKIP, zero writes */
	KS_GATE_LOCKED,          /* repair-mode reopen attempt rejected */
	KS_PASS_STAGEP,          /* probe: Stage-P survived (M1 YES) */
	KS_FAIL_STAGEP,          /* probe: Stage-P lost across GSP boot (M1 NO) */
	KS_FAIL_POLICY_MISMATCH, /* full: words still wrong after repair write */
	KS_BAR0_FAIL,            /* resource0 map failed (historically tokenless) */
	KS_CFG_IO_FAIL,          /* config-space I/O error mid-ladder (tokenless) */
	KS_PASS_RETRAIN,         /* LNKSTA CLS >= max(Gen2, attempt gen) */
	KS_FAIL_RETRAIN,         /* stepped down to floor, Gen2 not reached */
	KS_NO_DRIVER_BIND,       /* service: nvidia never bound in budget */
	KS_APPLY_TIMEOUT,        /* service: apply-cycle budget exhausted */
	KS_STATE_COUNT
} ks_state_t;

static const struct ks_row {
	const char *name;    /* enum spelling, for --dump-states */
	const char *token;   /* exact result= string logged (NULL = no result=) */
	int exit;            /* process exit code for this terminal outcome */
	int retryable;       /* service apply-cycle re-runs the ladder */
	const char *meaning;
} ks_rows[KS_STATE_COUNT] = {
	[KS_NOOP_ABSENT]   = { "KS_NOOP_ABSENT", "noop_absent", 0, 0,
		"no 10de:50hx target found; nothing done" },
	[KS_FAIL_NO_PCIE_CAP] = { "KS_FAIL_NO_PCIE_CAP", "fail_no_pcie_cap", 1, 0,
		"GPU function lacks the PCIe capability" },
	[KS_FAIL_NO_UPSTREAM] = { "KS_FAIL_NO_UPSTREAM", "fail_no_upstream", 1, 0,
		"upstream bridge missing — retrain impossible" },
	[KS_NOOP_ALREADY] = { "KS_NOOP_ALREADY", "noop_already_gen2", 0, 0,
		"link already at/above effective target (post-bind check)" },
	[KS_GATE_CLOSED] = { "KS_GATE_CLOSED", "skip_gate_closed", 0, 0,
		"gate closed with --no-repair: fail-closed SKIP, nothing written" },
	[KS_GATE_LOCKED] = { "KS_GATE_LOCKED", "skip_gate_locked", 0, 0,
		"gate reopen rejected (fused/GSP): SKIP, zero writes beyond gate" },
	[KS_PASS_STAGEP] = { "KS_PASS_STAGEP", "pass_stagep", 0, 0,
		"probe verdict: all Stage-P words intact (M1 YES)" },
	[KS_FAIL_STAGEP] = { "KS_FAIL_STAGEP", "fail_stagep", 1, 0,
		"probe verdict: Stage-P lost across GSP boot (M1 NO)" },
	[KS_FAIL_POLICY_MISMATCH] = { "KS_FAIL_POLICY_MISMATCH",
		"fail_policy_mismatch", 1, 1,
		"policy words still wrong after repair write; no kick/TLS issued" },
	[KS_BAR0_FAIL] = { "KS_BAR0_FAIL", NULL, 1, 1,
		"resource0 could not be mapped (D3/power state?)" },
	[KS_CFG_IO_FAIL] = { "KS_CFG_IO_FAIL", NULL, 1, 1,
		"config-space read/write failed mid-ladder" },
	[KS_PASS_RETRAIN] = { "KS_PASS_RETRAIN", "pass_retrain", 0, 0,
		"LNKSTA confirms >= Gen2 — verdict is LNKSTA ONLY" },
	[KS_FAIL_RETRAIN] = { "KS_FAIL_RETRAIN", "fail_retrain", 1, 1,
		"retrain did not reach Gen2 at the step-down floor" },
	[KS_NO_DRIVER_BIND] = { "KS_NO_DRIVER_BIND", "fail_no_driver_bind", 1, 0,
		"nvidia driver never bound (service budget); nothing written" },
	[KS_APPLY_TIMEOUT] = { "KS_APPLY_TIMEOUT", "fail_apply_timeout", 1, 0,
		"bounded service apply budget exhausted" },
};

static const char *ks_token(ks_state_t s)
{
	return ks_rows[s].token;
}

static int ks_exit(ks_state_t s)
{
	return ks_rows[s].exit;
}

static int ks_retryable(ks_state_t s)
{
	return ks_rows[s].retryable;
}

/* Run mode: explicit replacement for the probe_only/repair/wait_driver
 * boolean product. DUMP short-circuits in main before anything else;
 * PROBE touches no GPU registers (memory-enable config bit aside, see
 * bar0_map) and wins over the service flags (documented
 * precedence — historically encoded in if-order, with a loud note now);
 * FULL consults repair/wait_driver. --no-repair stays a FULL sub-option
 * (verify-only ladder that still kicks when the policy reads clean). */
enum run_mode { RM_FULL, RM_PROBE };

struct opts {
	int repair;     /* default 1: re-apply mismatched Stage-P words */
	int target;     /* requested target generation (default 2, allows 3) */
	int allow_gen1; /* step-down floor: Gen2 default, Gen1 with flag */
};

struct pci_device {
	char bdf[64];
	char dir[PATH_MAX]; /* sysfs device directory */
	int cfgfd;
	uint32_t exp;       /* PCIe capability offset */
};

static int verbose;

static void log_line(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static void log_dbg(const char *fmt, ...)
{
	va_list ap;

	if (!verbose)
		return;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int64_t now_ms(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static int timeout_ms(const char *env, int dflt)
{
	const char *s = getenv(env);
	char *end;
	long v;

	if (!s || !*s)
		return dflt;
	v = strtol(s, &end, 10);
	if (*end != '\0' || v < 0)
		return dflt;
	return (int)v;
}

/* Chunked sleep: the apply delay is tens of seconds; verbose shows life. */
static void sleep_ms(int ms)
{
	while (ms > 0) {
		int chunk = ms > 500 ? 500 : ms;

		usleep(chunk * 1000);
		ms -= chunk;
	}
}

static int bdf_like(const char *name)
{
	unsigned int dom, bus, dev, func;

	if (sscanf(name, "%4x:%2x:%2x.%1u", &dom, &bus, &dev, &func) != 4)
		return 0;
	return func < 8;
}

/* sysfs attribute as a hex number (the files print 0x....). */
static int sysfs_hex(const char *dir, const char *file, unsigned long *out)
{
	char path[PATH_MAX + 32];
	char buf[64];
	FILE *f;
	size_t n;
	unsigned long v;
	char *end;

	snprintf(path, sizeof(path), "%s/%s", dir, file);
	f = fopen(path, "r");
	if (!f)
		return -1;
	n = fread(buf, 1, sizeof(buf) - 1, f);
	fclose(f);
	if (n == 0)
		return -1;
	buf[n] = '\0';
	errno = 0;
	v = strtoul(buf, &end, 0);
	if (end == buf || (errno && v == ULONG_MAX))
		return -1;
	*out = v;
	return 0;
}

static int config_rw(const struct pci_device *pd, uint32_t off, void *buf,
		     size_t len, int write)
{
	ssize_t got;

	if (write)
		got = pwrite(pd->cfgfd, buf, len, off);
	else
		got = pread(pd->cfgfd, buf, len, off);
	if (got != (ssize_t)len) {
		log_line("tool=%s event=cfg_io_error bdf=%s off=0x%x len=%zu "
		     "write=%d errno=%d(%s)", TOOL_NAME, pd->bdf, off, len,
		     write, errno, strerror(errno));
		return -1;
	}
	return 0;
}

static int cfg_r16(const struct pci_device *pd, uint32_t off, uint16_t *v)
{
	return config_rw(pd, off, v, sizeof(*v), 0);
}

static int cfg_r32(const struct pci_device *pd, uint32_t off, uint32_t *v)
{
	return config_rw(pd, off, v, sizeof(*v), 0);
}

static int cfg_w16(const struct pci_device *pd, uint32_t off, uint16_t v)
{
	return config_rw(pd, off, &v, sizeof(v), 1);
}

/* Walk the capability list looking for the PCI Express capability. */
static int find_exp_cap(struct pci_device *pd)
{
	uint8_t ptr = 0;
	uint8_t id;
	int hops;

	if (pread(pd->cfgfd, &ptr, 1, PCI_CAPABILITY_LIST) != 1)
		return -1;
	for (hops = 0; hops < PCI_CAP_MAX_HOPS && ptr >= PCI_CAP_FIRST &&
	     (ptr & 3U) == 0; hops++) {
		if (pread(pd->cfgfd, &id, 1, ptr) != 1)
			return -1;
		if (id == PCI_CAP_ID_EXP) {
			pd->exp = ptr;
			return 0;
		}
		if (pread(pd->cfgfd, &ptr, 1, ptr + PCI_CAP_LIST_NEXT) != 1)
			return -1;
	}
	return -1;
}

/*
 * Upstream bridge = parent of realpath(<bdf>) in the sysfs topology, the
 * cmp90hxpwner.sh upstream_of() / gen2_watch_train.py walk. The parent
 * directory is the bridge's own device directory (same inode the
 * devices/<bridge> symlink points at), so we use its path directly.
 */
static int find_upstream(const struct pci_device *pd, struct pci_device *up)
{
	char link[PATH_MAX];
	char *slash;

	if (!realpath(pd->dir, link))
		return -1;
	slash = strrchr(link, '/');
	if (!slash || slash == link)
		return -1;
	*slash = '\0';
	slash = strrchr(link, '/');
	if (!slash || !bdf_like(slash + 1))
		return -1; /* parent is a pci* root bus, not a bridge */

	snprintf(up->bdf, sizeof(up->bdf), "%s", slash + 1);
	snprintf(up->dir, sizeof(up->dir), "%s", link);
	up->cfgfd = -1;
	up->exp = 0;
	return 0;
}

static int dev_open_cfg(struct pci_device *pd)
{
	char path[PATH_MAX + 32];

	snprintf(path, sizeof(path), "%s/config", pd->dir);
	pd->cfgfd = open(path, O_RDWR);
	if (pd->cfgfd < 0)
		pd->cfgfd = open(path, O_RDONLY); /* probe can still read */
	return pd->cfgfd < 0 ? -1 : 0;
}

/*
 * Map BAR0. rw==1 opens read-write (kick + repair-mode policy writes);
 * rw==0 mirrors gpulock.py's ACCESS_READ (--probe-only stays strictly
 * read-only). Memory-enable bit on if off — that is the standard PCI
 * command bit, not a GPU register (gpulock.py precedent).
 */
static void *bar0_map(const struct pci_device *pd, int rw)
{
	char path[PATH_MAX + 32];
	struct stat st;
	void *map;
	int fd;

	/* gpulock.py: turn on memory decoding if a driver left it off. */
	snprintf(path, sizeof(path), "%s/enable", pd->dir);
	fd = open(path, O_RDWR);
	if (fd >= 0) {
		char c = '0';

		if (read(fd, &c, 1) == 1 && c == '0') {
			if (lseek(fd, 0, SEEK_SET) == 0 &&
			    write(fd, "1\n", 2) != 2) {
				log_dbg("tool=%s event=enable_write_failed "
				     "bdf=%s errno=%d", TOOL_NAME, pd->bdf,
				     errno);
			} else {
				/* The write was previously silent; make it an
				 * audit-visible exception to probe read-only
				 * (external bug hunt, low). */
				log_line("tool=%s event=mem_enable bdf=%s "
				     "note=standard PCI command bit, BAR0 "
				     "decode required; GPU registers untouched",
				     TOOL_NAME, pd->bdf);
			}
		}
		close(fd);
	}

	snprintf(path, sizeof(path), "%s/resource0", pd->dir);
	fd = open(path, rw ? O_RDWR : O_RDONLY);
	if (fd < 0) {
		log_line("tool=%s event=bar0_open_failed bdf=%s errno=%d(%s) "
		     "hint=root needed with nvidia bound; EBUSY means the "
		     "driver refused the map (gpulock precedent)",
		     TOOL_NAME, pd->bdf, errno, strerror(errno));
		return NULL;
	}
	if (fstat(fd, &st) != 0 || (size_t)st.st_size < BAR0_MAP_SIZE) {
		log_line("tool=%s event=bar0_too_small bdf=%s size=%lld need=%d",
		     TOOL_NAME, pd->bdf, (long long)st.st_size, BAR0_MAP_SIZE);
		close(fd);
		return NULL;
	}
	map = mmap(NULL, BAR0_MAP_SIZE, rw ? PROT_READ | PROT_WRITE : PROT_READ,
		   MAP_SHARED, fd, 0);
	close(fd);
	if (map == MAP_FAILED) {
		log_line("tool=%s event=bar0_mmap_failed bdf=%s errno=%d(%s)",
		     TOOL_NAME, pd->bdf, errno, strerror(errno));
		return NULL;
	}
	return map;
}

static uint32_t bar0_r32(const void *bar0, uint32_t off)
{
	return *(volatile uint32_t *)((char *)bar0 + off);
}

static void bar0_w32(void *bar0, uint32_t off, uint32_t val)
{
	*(volatile uint32_t *)((char *)bar0 + off) = val;
}

/* Two-sided liveness test: every Stage-P word reads all-ones (D3 or a
 * wedged BAR). Shared by the verify classifier and the repair gate —
 * continuing into repair on a dead BAR0 wrote 7 words into nothing
 * (2026-12-06 external bug hunt). */
static int bar0_dead_word(uint32_t v)
{
	/* Both documented unread classes (common/cmp50hx_regs.h via
	 * gen2_policy.h): all-ones/no-decode AND 0xBADF**** poison. The
	 * verify header always said so; the check now does too (external
	 * bug hunt, low: CMP50_IS_BADF previously unused here). */
	return MMIO_UNCLAIMED(v) || CMP50_IS_BADF(v);
}

static int bar0_dead(const void *bar0)
{
	size_t i;

	for (i = 0; i < STAGEP_COUNT; i++)
		if (!bar0_dead_word(bar0_r32(bar0, stagep_words[i].addr)))
			return 0;
	return 1;
}

/*
 * Read the 8 Stage-P words and diff against expectations. Reads ONLY.
 * Returns the number of mismatched words (0 = Stage-P intact); the all
 * ones/0xbadf signature of a wedged or D3 BAR0 counts as all-mismatch.
 */
static int stagep_verify(const struct pci_device *pd, const void *bar0,
			 const char *action)
{
	size_t i;
	int bad = 0;

	if (bar0_dead(bar0)) {
		log_line("tool=%s event=bar0_unclaimed bdf=%s action=%s "
		     "verdict=all Stage-P words read 0xffff... (D3/wedge?)",
		     TOOL_NAME, pd->bdf, action);
		return (int)STAGEP_COUNT;
	}
	for (i = 0; i < STAGEP_COUNT; i++) {
		const struct gen2_word *w = &stagep_words[i];
		uint32_t val = bar0_r32(bar0, w->addr);
		int ok = GEN2_OK(w, val);

		if (!ok)
			bad++;
		log_line("tool=%s event=stagep bdf=%s action=%s name=%s "
		     "addr=0x%08x val=0x%08x mask=0x%08x expect=0x%08x ok=%d",
		     TOOL_NAME, pd->bdf, action, w->name, w->addr, val, w->mask,
		     w->expect, ok);
	}
	return bad;
}

/*
 * Repair pass (Zagitta #378: GSP-RM reverts the link programming during
 * its own init, so the in-OS finisher re-applies instead of only
 * verifying). HAZARD ON RECORD (90HX cross-audit 2026-12-06): jdowning's
 * GA102 baseline text (preserved in NatsumeAi patch 0017:70-75) warns
 * that userspace pokes of LINK_CONFIG_0 outside the driver's window
 * INTERMITTENTLY WEDGE THE XVE block — this function does exactly such
 * pokes, from userspace, post-bind. Mitigations already in place: one
 * bounded apply window (no unbounded loop), gate-verified writes, wedge
 * detector on every pass (MMIO_UNCLAIMED -> bar0_unclaimed). Run #10 was
 * green with 0 Xid on one board; wedge-detection hardening is a D3 gate
 * item (verdict follow-ups). Upstream's own answer is in-kernel once at
 * nv_start_device, no lifetime rewrite loop - a documented divergence.
 *
 * For every Stage-P word that mismatched (gate excluded —
 * gate_open_check owns that one) write it back through BAR0 with the
 * canonical derivation GEN2_VALUE (common/gen2_policy.h: ABS `set`,
 * RMW clear-then-set — the overlap rule that ran #9/#10 as live bugs
 * when each consumer spelled it by hand). Per-word write -> readback ->
 * log word=... repaired=1/0. Returns the number of words still wrong
 * (only then do we fail-closed; a fused-off chicken bit cannot be
 * forced).
 */
static int stagep_repair(const struct pci_device *pd, void *bar0)
{
	size_t i;
	int mismatched = 0, repaired = 0, still_bad = 0;

	for (i = 0; i < STAGEP_COUNT; i++) {
		const struct gen2_word *w = &stagep_words[i];
		uint32_t val, wrote, rb;
		int ok;

		if (w->addr == REG_XP3G_GATE)
			continue;
		val = bar0_r32(bar0, w->addr);
		if (GEN2_OK(w, val))
			continue;
		mismatched++;
		wrote = GEN2_VALUE(w, val);
		bar0_w32(bar0, w->addr, wrote);
		rb = bar0_r32(bar0, w->addr);
		ok = GEN2_OK(w, rb);
		if (ok)
			repaired++;
		else
			still_bad++;
		log_line("tool=%s event=repair bdf=%s word=%s addr=0x%08x "
		     "val=0x%08x set=0x%08x clr=0x%08x mask=0x%08x "
		     "expect=0x%08x wrote=0x%08x readback=0x%08x repaired=%d",
		     TOOL_NAME, pd->bdf, w->name, w->addr, val, w->set, w->clr,
		     w->mask, w->expect, wrote, rb, ok);
	}
	log_line("tool=%s event=repair_summary bdf=%s mismatched=%d "
	     "repaired=%d still_bad=%d", TOOL_NAME, pd->bdf, mismatched,
	     repaired, still_bad);
	return still_bad;
}

/*
 * XP3G gate. Returns 1 = open (proceed), 0 = fail-closed SKIP (legacy
 * verify-only path, --no-repair), -1 = fail-closed SKIP after a rejected
 * re-open attempt (repair mode, result gate_locked). Both SKIP flavours
 * exit 0 with nothing else written.
 */
static int gate_open_check(const struct pci_device *gpu, void *bar0,
			   const struct opts *o)
{
	uint32_t g;
	int64_t deadline;

	/* Poll briefly — the payload opens the gate during the boot chain;
	 * patch 04 waits the same way. */
	deadline = now_ms() +
		   timeout_ms("GEN2_GATE_TIMEOUT_MS", GATE_TIMEOUT_MS);
	for (;;) {
		g = bar0_r32(bar0, REG_XP3G_GATE);
		if (g == GATE_OPEN_VAL) {
			log_line("tool=%s event=gate bdf=%s state=open",
			     TOOL_NAME, gpu->bdf);
			return 1;
		}
		if (now_ms() >= deadline)
			break;
		usleep(POLL_STEP_MS * 1000);
	}

	if (!o->repair) {
		log_line("tool=%s event=result bdf=%s mode=full "
		     "result=%s gate=0x%08x "
		     "note=fail-closed SKIP; host write to 0x8e110 "
		     "would be rejected, payload owns it; nothing "
		     "written", TOOL_NAME, gpu->bdf, ks_token(KS_GATE_CLOSED),
		     bar0_r32(bar0, REG_XP3G_GATE));
		return 0;
	}

	/*
	 * Repair mode: reading a closed gate after bind as SOFT state
	 * (GSP re-programs during init) is motivated by Zagitta #378's
	 * re-apply model, but the single host-write RE-OPEN is OUR design:
	 * upstream never writes 0x8e1b0 and treats a late-work skip/fail as
	 * terminal. Silicon-verified on llm2 run #10 (gate_reopen ->
	 * state=open reopened=1). Attempt ONE re-open: a direct host write of
	 * 0xffffffff to the gate word
	 * itself (NOT 0x8e110 — that host-write path belongs to the
	 * payload and is rejected while closed). Rejection is legitimate
	 * (fused, or GSP holds it); settle and read back rather than
	 * trusting an immediate same-page read.
	 */
	{
		uint32_t before = bar0_r32(bar0, REG_XP3G_GATE);

		bar0_w32(bar0, REG_XP3G_GATE, GATE_OPEN_VAL);
		log_line("tool=%s event=gate_reopen bdf=%s before=0x%08x "
		     "wrote=0xffffffff readback=0x%08x", TOOL_NAME, gpu->bdf,
		     before, bar0_r32(bar0, REG_XP3G_GATE));
		sleep_ms(timeout_ms("GEN2_GATE_REOPEN_SETTLE_MS",
				    GATE_REOPEN_SETTLE_MS));
		if (bar0_r32(bar0, REG_XP3G_GATE) == GATE_OPEN_VAL) {
			log_line("tool=%s event=gate bdf=%s state=open "
			     "reopened=1", TOOL_NAME, gpu->bdf);
			return 1;
		}
		log_line("tool=%s event=result bdf=%s mode=full "
		     "result=%s gate=0x%08x note=reopen "
		     "attempt rejected; fail-closed SKIP, zero writes to "
		     "policy words/kick/config", TOOL_NAME, gpu->bdf,
		     ks_token(KS_GATE_LOCKED),
		     bar0_r32(bar0, REG_XP3G_GATE));
		return -1;
	}
}

/* Log current LNKSTA speed/width for one function. */
static void log_lnksta(const struct pci_device *pd, const char *tag)
{
	uint16_t sta = LNKSTA_UNREAD;

	if (cfg_r16(pd, pd->exp + PCI_EXP_LNKSTA, &sta))
		return;
	log_line("tool=%s event=lnksta bdf=%s side=%s raw=0x%04x cls=%u lanes=x%u",
	     TOOL_NAME, pd->bdf, tag, sta,
	     (unsigned)(sta & PCI_EXP_LNKSTA_CLS),
	     (unsigned)((sta & PCI_EXP_LNKSTA_NLW) >> 4));
}

static int probe_mode(const struct pci_device *devs, size_t n)
{
	size_t i;
	int fail = 0;

	for (i = 0; i < n; i++) {
		void *bar0 = bar0_map(&devs[i], 0);
		int bad;

		if (!bar0) {
			fail = 1;
			continue;
		}
		bad = stagep_verify(&devs[i], bar0, "probe_only");
		munmap(bar0, BAR0_MAP_SIZE);
		if (bad) {
			log_line("tool=%s event=result bdf=%s mode=probe "
			     "result=%s bad_words=%d "
			     "note=Stage-P lost across GSP boot (M1 NO)",
			     TOOL_NAME, devs[i].bdf, ks_token(KS_FAIL_STAGEP),
			     bad);
			fail = 1;
		} else {
			log_line("tool=%s event=result bdf=%s mode=probe "
			     "result=%s gate=open",
			     TOOL_NAME, devs[i].bdf, ks_token(KS_PASS_STAGEP));
		}
	}
	return fail;
}

/* Write TLS=gen on one side, read back, log stickiness. */
static int set_tls(struct pci_device *pd, const char *side, int gen)
{
	uint16_t before, after;

	if (cfg_r16(pd, pd->exp + PCI_EXP_LNKCTL2, &before))
		return -1;
	if (cfg_w16(pd, pd->exp + PCI_EXP_LNKCTL2,
		    (uint16_t)((before & ~PCI_EXP_LNKCTL2_TLS) |
			       (gen & PCI_EXP_LNKCTL2_TLS))))
		return -1;
	if (cfg_r16(pd, pd->exp + PCI_EXP_LNKCTL2, &after))
		return -1;
	/* Bridge TLS can be read-only on some hosts (X79 datum, verdict
	 * doc Stage C): log it, keep going — LNKSTA gives the verdict. */
	log_line("tool=%s event=tls bdf=%s side=%s target_gen=%d before=0x%04x "
	     "after=0x%04x stuck=%d", TOOL_NAME, pd->bdf, side, gen, before,
	     after, (after & PCI_EXP_LNKCTL2_TLS) == (gen & PCI_EXP_LNKCTL2_TLS));
	return 0;
}

/*
 * Full Stage K: gate (with repair-mode re-open) -> policy verify (+repair
 * pass) -> conditional kick -> per-generation attempt loop: TLS, RL,
 * LNKSTA poll, step down on timeout (lesj0610 #6). Verdict is LNKSTA
 * ONLY. BAR0 writes: policy words (repair only, gate-verified first),
 * 0x8872c (conditional kick). Config writes: LNKCTL2 (GPU+bridge) and
 * LNKCTL.RL (bridge) per attempt.
 */
static ks_state_t full_mode(struct pci_device *gpu, struct pci_device *up,
			    const struct opts *o, int target)
{
	void *bar0;
	uint32_t lnkcap = 0;
	int64_t deadline;
	int gate;
	int bad;
	int kick_written = 0;

	bar0 = bar0_map(gpu, 1);
	if (!bar0)
		return KS_BAR0_FAIL;

	/* Precondition 1: XP3G gate. */
	gate = gate_open_check(gpu, bar0, o);
	if (gate <= 0) { /* fail-closed SKIP (both flavours): exit 0 */
		munmap(bar0, BAR0_MAP_SIZE);
		return gate == 0 ? KS_GATE_CLOSED : KS_GATE_LOCKED;
	}

	int dead_skip = 0;

	/* Precondition 2: Stage-P state. Repair mode (default) re-applies
	 * mismatched words; only words still wrong after the write fail
	 * closed. --no-repair keeps the original verify-only gate. */

	bad = stagep_verify(gpu, bar0, "full");
	if (bad && o->repair) {
		if (bar0_dead(bar0))
			dead_skip = 1; /* bar0_unclaimed log already emitted */
		else
			bad = stagep_repair(gpu, bar0);
	}
	if (bad) {
		log_line("tool=%s event=result bdf=%s mode=full "
		     "result=%s bad_words=%d note=%s",
		     TOOL_NAME, gpu->bdf, ks_token(KS_FAIL_POLICY_MISMATCH),
		     bad,
		     dead_skip ? "BAR0 dead (all-ones) - repair skipped, no "
			         "writes issued"
			       : o->repair ? "policy words still wrong after "
			         "repair write; no kick/TLS issued"
			         : "no writes issued");
		munmap(bar0, BAR0_MAP_SIZE);
		return KS_FAIL_POLICY_MISMATCH;
	}

	/*
	 * Capability adoption is one-shot per power cycle (patch 04):
	 * only kick while LNKCAP.SLS < Gen2; an adopted card is left
	 * alone. The kick is not the verdict — LNKCAP lies (gen-
	 * feasibility.md), LNKSTA is (M2 acceptance rule).
	 */
	if (cfg_r32(gpu, gpu->exp + PCI_EXP_LNKCAP, &lnkcap))
		goto bar0_out;
	if ((lnkcap & PCI_EXP_LNKCAP_SLS) < PCI_EXP_LNKCAP_SLS_5_0GB) {
		bar0_w32(bar0, REG_LTSSM_KICK, GEN2_KICK_VALUE);
		kick_written = 1;
		log_line("tool=%s event=kick bdf=%s addr=0x%08x val=6 "
		     "readback=0x%08x lnkcap=0x%08x sls=%u",
		     TOOL_NAME, gpu->bdf, REG_LTSSM_KICK,
		     bar0_r32(bar0, REG_LTSSM_KICK), lnkcap,
		     (unsigned)(lnkcap & PCI_EXP_LNKCAP_SLS));
		deadline = now_ms() +
			   timeout_ms("GEN2_ADOPT_TIMEOUT_MS",
				      ADOPT_TIMEOUT_MS);
		while (now_ms() < deadline) {
			if (cfg_r32(gpu, gpu->exp + PCI_EXP_LNKCAP, &lnkcap))
				break;
			if ((lnkcap & PCI_EXP_LNKCAP_SLS) >=
			    PCI_EXP_LNKCAP_SLS_5_0GB)
				break;
			usleep(POLL_STEP_MS * 1000);
		}
		log_line("tool=%s event=adopt bdf=%s lnkcap=0x%08x sls=%u "
		     "adopted=%d note=diagnostic only; verdict is LNKSTA",
		     TOOL_NAME, gpu->bdf, lnkcap,
		     (unsigned)(lnkcap & PCI_EXP_LNKCAP_SLS),
		     (lnkcap & PCI_EXP_LNKCAP_SLS) >=
			     PCI_EXP_LNKCAP_SLS_5_0GB);
	} else {
		log_line("tool=%s event=kick bdf=%s skipped=1 reason="
		     "already_adopted lnkcap=0x%08x sls=%u",
		     TOOL_NAME, gpu->bdf, lnkcap,
		     (unsigned)(lnkcap & PCI_EXP_LNKCAP_SLS));
	}

	/*
	 * Target + step-down (lesj0610 #6): start at the effective
	 * target (min against both LNKCAPs, computed by the caller,
	 * floored at Gen2 unless --allow-gen1), set TLS on both sides,
	 * retrain, confirm by LNKSTA CLS only. On no-training, step
	 * down one generation and retry.
	 */
	{
		int gen = target;
		int floor = o->allow_gen1 ? 1 : 2;
		int rtimeout = timeout_ms("GEN2_RETRAIN_TIMEOUT_MS",
					  RETRAIN_TIMEOUT_MS);
		int polls = 0;
		uint16_t sta = LNKSTA_UNREAD;

		for (;;) {
			int polls_here = 0;
			uint16_t ctl = 0;

			if (set_tls(gpu, "gpu", gen) || set_tls(up, "bridge", gen))
				goto bar0_out;

			/* Retrain Link on the upstream bridge. Patch-04 (and
			 * rjohny55's code — their README prose is stale)
			 * write RL on GPU first, then bridge, endpoint-first
			 * rationale; we drive the BRIDGE only and have
			 * live-passed (X79/lesj0610 lineage). ASPM: preserved
			 * by RMW, per patch-04's L1 lesson. */
			if (cfg_r16(up, up->exp + PCI_EXP_LNKCTL, &ctl))
				goto bar0_out;
			if (cfg_w16(up, up->exp + PCI_EXP_LNKCTL,
				    (uint16_t)(ctl | PCI_EXP_LNKCTL_RL)))
				goto bar0_out;
			log_line("tool=%s event=retrain bdf=%s side=bridge "
			     "lnkctl_before=0x%04x rl=1 target_gen=%d",
			     TOOL_NAME, up->bdf, ctl, gen);

			/* Verdict poll: LNKSTA current speed >= gen. */
			deadline = now_ms() + rtimeout;
			while (now_ms() < deadline) {
				usleep(POLL_STEP_MS * 1000);
				polls_here++;
				if (cfg_r16(gpu, gpu->exp + PCI_EXP_LNKSTA,
					    &sta))
					goto bar0_out;
				if (sta == LNKSTA_UNREAD)
					continue; /* not answering: keep polling */
				if ((sta & PCI_EXP_LNKSTA_CLS) >= gen)
					break;
			}
			polls += polls_here;
			/*
			 * Exit 0 requires the confirmed speed to be >=
			 * Gen2 AND >= the attempt target: a Gen1 attempt
			 * that "confirms" on a stuck Gen1 link is a
			 * diagnostic, not a pass (--allow-gen1 exists to
			 * document the floor, not to bless Gen1).
			 */
			if (lnk_cls(sta) >= (unsigned)gen &&
			    lnk_cls(sta) >= PCI_EXP_LNKSTA_CLS_5_0GB) {
				log_line("tool=%s event=result bdf=%s "
				     "mode=full result=%s "
				     "attempts=%d kick=%d verdict=gen%u",
				     TOOL_NAME, gpu->bdf,
				     ks_token(KS_PASS_RETRAIN), polls,
				     kick_written,
				     lnk_cls(sta));
				log_lnksta(gpu, "gpu");
				log_lnksta(up, "bridge");
				munmap(bar0, BAR0_MAP_SIZE);
				return KS_PASS_RETRAIN;
			}
			log_line("tool=%s event=retrain_timeout bdf=%s "
			     "target_gen=%d polls=%d cls=%u%s", TOOL_NAME,
			     gpu->bdf, gen, polls_here, lnk_cls(sta),
			     sta == LNKSTA_UNREAD ? " note=lnksta_all_ones" : "");
			if (gen <= floor)
				break;
			log_line("tool=%s event=step_down bdf=%s from_gen=%d "
			     "to_gen=%d note=link did not train at Gen%d; "
			     "stepping down (capability/fuse-gated, "
			     "lesj0610 #6)", TOOL_NAME, gpu->bdf, gen, gen - 1,
			     gen);
			gen--;
		}
		log_line("tool=%s event=result bdf=%s mode=full "
		     "result=%s attempts=%d timeout_ms=%d "
		     "floor_gen=%d verdict=gen%u note=retrain did not reach "
		     "Gen2 (floor Gen%d)", TOOL_NAME, gpu->bdf,
		     ks_token(KS_FAIL_RETRAIN), polls, rtimeout,
		     floor, (unsigned)(sta & PCI_EXP_LNKSTA_CLS), floor);
		log_lnksta(gpu, "gpu");
		log_lnksta(up, "bridge");
		munmap(bar0, BAR0_MAP_SIZE);
		return KS_FAIL_RETRAIN;
	}
bar0_out:
	munmap(bar0, BAR0_MAP_SIZE);
	return KS_CFG_IO_FAIL;
}

/*
 * Post-bind gate (Zagitta #377/#378): GSP-RM re-programs the link during
 * its own init, so applying earlier is wasted work — wait for sysfs to
 * show the nvidia driver bound on the target device. Bounded; returns 0
 * once bound, -1 on timeout (nothing written yet at that point).
 */
static int wait_for_bind(const struct pci_device *gpu)
{
	char path[PATH_MAX + 32];
	int64_t deadline;
	int polls = 0;

	deadline = now_ms() +
		   timeout_ms("GEN2_WAIT_BIND_TIMEOUT_MS",
			      WAIT_BIND_TIMEOUT_MS);
	for (;;) {
		char tgt[PATH_MAX];
		ssize_t len;
		const char *base;

		snprintf(path, sizeof(path), "%s/driver", gpu->dir);
		len = readlink(path, tgt, sizeof(tgt) - 1);
		polls++;
		if (len > 0) {
			tgt[len] = '\0';
			base = strrchr(tgt, '/');
			base = base ? base + 1 : tgt;
			if (strcmp(base, "nvidia") == 0) {
				log_line("tool=%s event=driver_bind bdf=%s "
				     "driver=%s polls=%d", TOOL_NAME, gpu->bdf,
				     base, polls);
				return 0;
			}
			log_dbg("tool=%s event=driver_wait bdf=%s other=%s "
			     "polls=%d", TOOL_NAME, gpu->bdf, base, polls);
		}
		if (now_ms() >= deadline) {
			log_line("tool=%s event=result bdf=%s "
			     "result=%s polls=%d "
			     "timeout_ms=%d note=nvidia driver did not bind; "
			     "nothing written", TOOL_NAME, gpu->bdf,
			     ks_token(KS_NO_DRIVER_BIND), polls,
			     timeout_ms("GEN2_WAIT_BIND_TIMEOUT_MS",
					WAIT_BIND_TIMEOUT_MS));
			return -1;
		}
		usleep(POLL_STEP_MS * 1000);
	}
}

static void usage(const char *argv0)
{
	fprintf(stderr,
		"usage: %s [--probe-only] [--bdf <bdf>] [-v]\n"
		"       [--target-gen N] [--allow-gen1] [--wait-driver] [--no-repair]\n"
		"  --probe-only    M1 bench probe: read the 8 Stage-P words +\n"
		"                  gate via BAR0, diff, exit nonzero if Stage-P\n"
		"                  was lost. READS ONLY.\n"
		"  --dump-words    print the compiled policy table (TSV) and\n"
		"                  exit — lets drift checks verify the SHIPPED\n"
		"                  binary, not just the source.\n"
		"  --dump-states   print the terminal-state table (token,\n"
		"                  exit code, service-retryability) and exit.\n"
		"  default         Stage K finish: gate (+repair re-open),\n"
		"                  policy verify + repair re-apply (default),\n"
		"                  optional 0x8872c<-6 kick, TLS per target\n"
		"                  gen with step-down, bridge retrain, LNKSTA\n"
		"                  poll (verdict is LNKSTA only).\n"
		"  --target-gen N  requested speed change generation (1..3,\n"
		"                  default 2). Effective start = min(requested,\n"
		"                  GPU LNKCAP.SLS, upstream LNKCAP.SLS), never\n"
		"                  below Gen2 unless --allow-gen1.\n"
		"  --allow-gen1    lower the step-down floor to Gen1.\n"
		"  --wait-driver   service-mode timing: wait for sysfs driver\n"
		"                  bind to nvidia, then GEN2_APPLY_DELAY_MS\n"
		"                  (30000) before applying, retry the apply\n"
		"                  cycle every GEN2_APPLY_RETRY_MS (5000) up\n"
		"                  to GEN2_APPLY_TIMEOUT_MS (60000). Carried\n"
		"                  by the service unit (= on in service\n"
		"                  mode); off for manual runs unless given.\n"
		"                  GEN2_WAIT_DRIVER=0 forces it off, =1 on.\n"
		"  --no-repair     legacy verify-only semantics: any policy\n"
		"                  mismatch or closed gate fails closed with\n"
		"                  zero writes.\n",
		argv0);
}

int main(int argc, char **argv)
{
	char root[1024]; /* env-bounded; keeps %s/%s joins warning-free */
	enum run_mode mode = RM_FULL;
	int dump_words = 0;
	int dump_states = 0;
	const char *want_bdf = NULL;
	struct opts o = { .repair = 1, .target = 2, .allow_gen1 = 0 };
	int wait_driver_set = 0;
	int wait_driver;
	struct pci_device devs[8];
	size_t n = 0;
	int exit_code = 0;
	int i;
	struct dirent *ent;
	DIR *d;
	const char *env;

	env = getenv("GEN2_SYSFS_ROOT");
	snprintf(root, sizeof(root), "%s",
		   env && *env ? env : "/sys/bus/pci/devices");

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--probe-only"))
			mode = RM_PROBE;
		else if (!strcmp(argv[i], "--dump-words"))
			dump_words = 1;
		else if (!strcmp(argv[i], "--dump-states"))
			dump_states = 1;
		else if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--verbose"))
			verbose = 1;
		else if (!strcmp(argv[i], "--bdf") && i + 1 < argc)
			want_bdf = argv[++i];
		else if (!strcmp(argv[i], "--target-gen") && i + 1 < argc)
			o.target = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--allow-gen1"))
			o.allow_gen1 = 1;
		else if (!strcmp(argv[i], "--wait-driver"))
			wait_driver_set = 1;
		else if (!strcmp(argv[i], "--no-repair"))
			o.repair = 0;
		else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
			usage(argv[0]);
			return 0;
		} else {
			usage(argv[0]);
			return 2;
		}
	}
	if (dump_words) {
		size_t k;
		for (k = 0; k < GEN2_POLICY_COUNT; k++) {
			const struct gen2_word *w = &gen2_policy_words[k];
			printf("%zu\t%s\t0x%05x\t%s\t0x%08x\t0x%08x\t0x%08x\t0x%08x\t%u\t0x%02x\n",
			       k, w->name, w->addr,
			       w->mode == GEN2_ABS ? "abs" : "rmw",
			       w->set, w->clr, w->mask, w->expect,
			       w->advisory, w->contexts);
		}
		return 0;
	}
	if (dump_states) {
		int s;
		printf("state\tresult_token\texit\tretryable\tmeaning\n");
		for (s = 0; s < KS_STATE_COUNT; s++)
			printf("%s\t%s\t%d\t%d\t%s\n", ks_rows[s].name,
			       ks_rows[s].token ? ks_rows[s].token : "-",
			       ks_rows[s].exit, ks_rows[s].retryable,
			       ks_rows[s].meaning);
		return 0;
	}
	if (o.target < 1 || o.target > 3) {
		fprintf(stderr, "%s: --target-gen must be 1..3\n", TOOL_NAME);
		return 2;
	}

	/*
	 * --wait-driver default ON in service mode: the shipped unit
	 * carries the flag (plus Environment=GEN2_WAIT_DRIVER=1); manual
	 * bench runs default OFF. INVOCATION_ID auto-detection was tried
	 * and dropped — systemd exports it into every process of a user
	 * session, so it silently arms the wait in interactive shells.
	 * GEN2_WAIT_DRIVER=0 turns it off unconditionally (wins over the
	 * flag), =1 turns it on without the flag.
	 */
	env = getenv("GEN2_WAIT_DRIVER");
	if (env && !strcmp(env, "0"))
		wait_driver = 0;
	else if (env && *env)
		wait_driver = 1;
	else
		wait_driver = wait_driver_set;

	/* Run-mode precedence made explicit (historically it lived only in
	 * if-order): PROBE is strictly read-only and wins over the service
	 * flags; the ignored flags get a loud note instead of silence. */
	if (mode == RM_PROBE && (wait_driver || !o.repair))
		fprintf(stderr,
			"%s: note: --probe-only wins over --wait-driver/--no-repair (reads only)\n",
			TOOL_NAME);

	log_line("tool=%s version=%s action=%s root=%s repair=%d target=%d "
	     "allow_gen1=%d wait_driver=%d", TOOL_NAME, TOOL_VERSION,
	     mode == RM_PROBE ? "probe" : "kick", root, o.repair, o.target,
	     o.allow_gen1, wait_driver);

	d = opendir(root);
	if (!d) {
		fprintf(stderr, "%s: cannot open %s: %s\n", TOOL_NAME, root,
			strerror(errno));
		return 2;
	}
	while ((ent = readdir(d)) != NULL) {
		unsigned long vendor = 0, device = 0;
		char dir[PATH_MAX];

		if (!bdf_like(ent->d_name))
			continue;
		if (want_bdf && strcasecmp(ent->d_name, want_bdf))
			continue;
		snprintf(dir, sizeof(dir), "%s/%s", root, ent->d_name);
		if (sysfs_hex(dir, "vendor", &vendor) ||
		    sysfs_hex(dir, "device", &device))
			continue;
		if (vendor != VENDOR_NVIDIA || device != DEVICE_CMP50HX)
			continue;
		if (n == sizeof(devs) / sizeof(devs[0])) {
			log_line("tool=%s event=note text=too many targets",
			     TOOL_NAME);
			break;
		}
		snprintf(devs[n].bdf, sizeof(devs[n].bdf), "%.63s", ent->d_name);
		snprintf(devs[n].dir, sizeof(devs[n].dir), "%s", dir);
		devs[n].cfgfd = -1;
		devs[n].exp = 0;
		n++;
	}
	closedir(d);

	if (n == 0) {
		log_line("tool=%s event=result result=%s note=no "
		     "10de:%04x found under %s", TOOL_NAME,
		     ks_token(KS_NOOP_ABSENT), DEVICE_CMP50HX,
		     root);
		return 0;
	}

	if (mode == RM_PROBE) {
		exit_code = probe_mode(devs, n);
		goto out;
	}

	for (i = 0; (size_t)i < n; i++) {
		struct pci_device gpu = devs[i];
		struct pci_device up;
		uint16_t sta = LNKSTA_UNREAD;
		uint32_t gcap = 0, bcap = 0;
		int floor, cap, target_eff, cycles = 0;
		ks_state_t st;
		int64_t deadline;

		if (dev_open_cfg(&gpu) || find_exp_cap(&gpu)) {
			log_line("tool=%s event=result bdf=%s "
			     "result=%s", TOOL_NAME, gpu.bdf,
			     ks_token(KS_FAIL_NO_PCIE_CAP));
			exit_code = 1;
			continue;
		}
		if (find_upstream(&gpu, &up) || dev_open_cfg(&up) ||
		    find_exp_cap(&up)) {
			log_line("tool=%s event=result bdf=%s "
			     "result=%s note=bridge missing or "
			     "has no PCIe capability; nothing written",
			     TOOL_NAME, gpu.bdf, ks_token(KS_FAIL_NO_UPSTREAM));
			exit_code = 1;
			continue;
		}
		log_line("tool=%s event=topology bdf=%s upstream=%s", TOOL_NAME,
		     gpu.bdf, up.bdf);

		/*
		 * Effective target (lesj0610 #6): min(requested, GPU
		 * LNKCAP.SLS, upstream LNKCAP.SLS), floored at Gen2 —
		 * LNKCAP lies about Gen1 ceilings on this card family
		 * (verdict doc), so a cap of 1 must not talk us out of
		 * trying Gen2; --allow-gen1 lowers the floor.
		 */
		if (cfg_r32(&gpu, gpu.exp + PCI_EXP_LNKCAP, &gcap) ||
		    cfg_r32(&up, up.exp + PCI_EXP_LNKCAP, &bcap)) {
			exit_code = 1;
			continue;
		}
		floor = o.allow_gen1 ? 1 : 2;
		cap = (int)(gcap & PCI_EXP_LNKCAP_SLS);
		if ((int)(bcap & PCI_EXP_LNKCAP_SLS) < cap)
			cap = (int)(bcap & PCI_EXP_LNKCAP_SLS);
		if (cap < 1)
			cap = 1;
		if (cap < floor)
			cap = floor;
		target_eff = o.target < cap ? o.target : cap;
		/* Floor the EFFECTIVE target (external bug hunt #13): the floor
		 * previously only lifted `cap`, so `--target-gen 1` without
		 * --allow-gen1 produced target_eff=1 and the post-bind check
		 * certified a Gen1 link as noop_already_gen2, exit 0. */
		if (target_eff < floor)
			target_eff = floor;
		log_line("tool=%s event=target bdf=%s requested_gen=%d "
		     "gpu_lnkcap_sls=%u bridge_lnkcap_sls=%u cap_gen=%d "
		     "floor_gen=%d effective_gen=%d", TOOL_NAME, gpu.bdf,
		     o.target, (unsigned)(gcap & PCI_EXP_LNKCAP_SLS),
		     (unsigned)(bcap & PCI_EXP_LNKCAP_SLS), cap, floor,
		     target_eff);

		/* Post-bind timing: bind poll, then Zagitta apply delay. */
		if (wait_driver) {
			if (wait_for_bind(&gpu)) {
				exit_code = 1;
				continue;
			}
			log_line("tool=%s event=apply_delay bdf=%s ms=%d "
			     "note=post-bind settle (Zagitta gen2_delay_ms)",
			     TOOL_NAME, gpu.bdf,
			     timeout_ms("GEN2_APPLY_DELAY_MS", APPLY_DELAY_MS));
			sleep_ms(timeout_ms("GEN2_APPLY_DELAY_MS",
					    APPLY_DELAY_MS));
		}

		/*
		 * Already-at-target check runs AFTER the bind wait in
		 * service mode: pre-GSP the link can read Gen2 (Stage-P
		 * trained it pre-OS) while GSP later reverts it to Gen1
		 * (#378) — checking early would no-op the whole point.
		 */
		if (cfg_r16(&gpu, gpu.exp + PCI_EXP_LNKSTA, &sta)) {
			exit_code = 1;
			continue;
		}
		if (sta == LNKSTA_UNREAD) {
			log_line("tool=%s event=cfg_io bdf=%s "
			     "note=LNKSTA reads all-ones (card not answering: "
			     "D3/absent/wedged); fail-closed, not a noop",
			     TOOL_NAME, gpu.bdf);
			exit_code = 1;
			continue;
		}
		if ((sta & PCI_EXP_LNKSTA_CLS) >= target_eff) {
			log_line("tool=%s event=result bdf=%s "
			     "result=%s target=%d", TOOL_NAME,
			     gpu.bdf, ks_token(KS_NOOP_ALREADY), target_eff);
			log_lnksta(&gpu, "gpu");
			continue;
		}

		/*
		 * Apply cycle; in service mode (wait_driver) a failed
		 * cycle retries every GEN2_APPLY_RETRY_MS inside the
		 * bounded GEN2_APPLY_TIMEOUT_MS window (the cycle itself
		 * re-checks gate/policy, so a GSP revert between
		 * attempts is re-repaired). Manual runs stay single-
		 * attempt like the bench docs (one-shot rule: a failed
		 * run has spent the adoption budget, don't loop).
		 */
		deadline = now_ms() +
			   timeout_ms("GEN2_APPLY_TIMEOUT_MS", APPLY_TIMEOUT_MS);
		for (;;) {
			int retry_ms;

			cycles++;
			st = full_mode(&gpu, &up, &o, target_eff);
			if (ks_exit(st) == 0) /* pass or benign skip */
				break;
			if (!wait_driver || !ks_retryable(st)) {
				exit_code = ks_exit(st);
				break;
			}
			retry_ms = timeout_ms("GEN2_APPLY_RETRY_MS",
					      APPLY_RETRY_MS);
			if (now_ms() + retry_ms >= deadline) {
				log_line("tool=%s event=result bdf=%s "
				     "result=%s cycles=%d "
				     "timeout_ms=%d note=bounded service "
				     "budget exhausted", TOOL_NAME, gpu.bdf,
				     ks_token(KS_APPLY_TIMEOUT),
				     cycles,
				     timeout_ms("GEN2_APPLY_TIMEOUT_MS",
						APPLY_TIMEOUT_MS));
				exit_code = 1;
				break;
			}
			log_line("tool=%s event=apply_retry bdf=%s cycle=%d "
			     "sleep_ms=%d note=re-verifying gate/policy next "
			     "cycle", TOOL_NAME, gpu.bdf, cycles, retry_ms);
			sleep_ms(retry_ms);
		}
		if (up.cfgfd >= 0)
			close(up.cfgfd);
	}

out:
	for (i = 0; (size_t)i < n; i++)
		if (devs[i].cfgfd >= 0)
			close(devs[i].cfgfd);
	log_line("tool=%s event=exit code=%d", TOOL_NAME, exit_code);
	return exit_code;
}
