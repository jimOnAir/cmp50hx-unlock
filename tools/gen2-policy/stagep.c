/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * stagep — the host face of common/gen2_policy.h (Gen2 policy words).
 *
 *   stagep golden                 self-check the module: invariants as
 *                                 runtime assertions over ANY seed, the
 *                                 run #9/#10 named vectors, and the
 *                                 old-formula counterexample pins.
 *   stagep feat                   common/feat_state.h ontology: exhaustive
 *                                 equivalence vs the historical EFI
 *                                 cold_state_verdict/u40x_final_gate
 *                                 expressions (branch names included) —
 *                                 the proof the refactor is behavior-
 *                                 preserving for the shipped path.
 *   stagep writes                 print the falcgen synth --writes
 *                                 string for the PAYLOAD-view words:
 *                                 prefix + rows (RMW resolved against
 *                                 the built-in named seed, table order)
 *                                 + suffix. Hand arithmetic is hereby
 *                                 retired — run #9's stale-word8 class
 *                                 cannot recur.
 *   stagep dump                   the canonical table as TSV (source
 *                                 projection; make test diffs it
 *                                 against gen2-kick --dump-words, the
 *                                 SHIPPED-binary projection).
 *   stagep check-patch <patch>    lineage tie: every GEN2_CTX_PATCH row
 *                                 must still appear in patch text.
 *                                 Address-level by design (presence,
 *                                 not expression equivalence — the
 *                                 patch is DKMS-side text we never
 *                                 generate; see STAGE-P-NOTES).
 *
 * One semantic source: this binary includes the same header the EFI
 * arm, gen2-kick and native compile — no re-spelling of any value.
 */
#include "../../common/gen2_policy.h"
#include "../../common/feat_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

#define EXPECT(cond, fmt, ...)                                              \
	do {                                                                \
		if (cond) {                                                 \
			printf("[ OK ] " fmt "\n", ##__VA_ARGS__);          \
		} else {                                                    \
			printf("[FAIL] " fmt "\n", ##__VA_ARGS__);          \
			fails++;                                            \
		}                                                           \
	} while (0)

/* historical transposition, spelled only here as the counterexample */
#define OLD_VALUE(w, rd)                                                    \
	((w)->mode == GEN2_ABS ? (w)->set : (((rd) | (w)->set) & ~(w)->clr))

static const struct gen2_word *by_name(const char *name)
{
	size_t i;

	for (i = 0; i < GEN2_POLICY_COUNT; i++)
		if (strcmp(gen2_policy_words[i].name, name) == 0)
			return &gen2_policy_words[i];
	return NULL;
}

static int cmd_golden(void)
{
	size_t i;

	printf("gen2-policy golden (module: common/gen2_policy.h)\n");
	EXPECT(GEN2_POLICY_COUNT == 8, "count == 8");
	EXPECT(gen2_policy_words[0].addr == GEN2_GATE_ADDR &&
	       gen2_policy_words[0].advisory == GEN2_ADVISORY,
	       "row 0 is the advisory gate");

	/* The property the compile-time asserts give us in machine form:
	 * an honest write of the resolved value always satisfies its own
	 * verify — for ANY seed, not just the recorded ones. */
	{
		int all_ok = 1;
		static const uint32_t probes[] = { 0x00000000u, 0xFFFFFFFFu,
		                                   0xA5A5A5A5u };
		for (i = 0; i < GEN2_POLICY_COUNT; i++) {
			const struct gen2_word *w = &gen2_policy_words[i];
			size_t p;
			for (p = 0; p < sizeof(probes) / sizeof(probes[0]); p++) {
				uint32_t v = GEN2_VALUE(w, probes[p]);
				if (!GEN2_OK(w, v)) {
					printf("       row %s self-fails at seed 0x%08x\n",
					       w->name, probes[p]);
					all_ok = 0;
				}
			}
		}
		EXPECT(all_ok, "every row accepts its own honest writeback (any seed)");
	}

	/* named run #9/#10 datums */
	{
		const struct gen2_word *cfg = by_name("LINK_CONFIG_0");
		const struct gen2_word *pl = by_name("PL_LINK_RATE");
		const struct gen2_word *misc = by_name("PRIV_MISC_1");
		EXPECT(cfg && GEN2_VALUE(cfg, 0x800c5800u) == 0x80085800u,
		       "LINK_CONFIG_0: GSP revert 0x800c5800 -> 0x80085800 (run #10 wire)");
		EXPECT(pl && GEN2_VALUE(pl, 0x00120036u) == 0x00140036u,
		       "PL_LINK_RATE: 0x00120036 -> 0x00140036 (v8 payload datum)");
		EXPECT(cfg && OLD_VALUE(cfg, 0x800c5800u) == 0x80005800u &&
		       !GEN2_OK(cfg, OLD_VALUE(cfg, 0x800c5800u)),
		       "old (rd|set)&~clr reproduces the run #9 poison and FAILS verify");
		/* v7 shipped the poison: run #9 rb= line read 0x00100036 at
		 * PL_LINK_RATE (MISMATCH) — exactly old-form(0x00120036). */
		EXPECT(pl && OLD_VALUE(pl, 0x00120036u) == 0x00100036u,
		       "old formula on PL seed reproduces v7's shipped 0x00100036 (run #9 rb= datum)");
		EXPECT(misc && GEN2_VALUE(misc, 0x20342500u) == 0x20342d00u,
		       "PRIV_MISC_1: cold seed -> 0x20342d00 (disjoint masks: old==new)");
		/* patch-04:184-186 spells MISC1 set-first: (rd|set)&~clr. The
		 * module normalizes every RMW to clear-first; the spellings are
		 * identical for ALL rd iff set&clr==0 — this pin makes that
		 * precondition machine-checked, so canonical==patch here. */
		EXPECT(misc && (misc->set & misc->clr) == 0,
		       "PRIV_MISC_1 set&clr==0 — module clear-first == patch set-first for every seed");
		/* CYA_0: observed cold seed is 0x068731b3 (llm2 probe 2026-12-06,
		 * x2; identical in Cyridd GRID/CPU-RM reports) — bit2 (DIS_G2)
		 * ALREADY CLEAR, honest resolve is b3. The shipped v7/v8 payload
		 * string carried 0x068731b1: a hand-arithmetic extra that also
		 * cleared bit1 (volatile status, harmless — Gen2 worked). This
		 * pin records the canonical resolve; regeneration is hereby
		 * immune to that class. */
		{
			const struct gen2_word *cya = by_name("CYA_0");
			EXPECT(cya && GEN2_VALUE(cya, 0x068731b3u) == 0x068731b3u,
			       "CYA_0: cold seed 0x068731b3 -> 0x068731b3 (bit2 already clear; v8's b1 was a hand slip)");
		}
	}

	/* applicability lineage */
	{
		const struct gen2_word *vsec = by_name("VSEC_HIERARCHY");
		const struct gen2_word *gate = &gen2_policy_words[0];
		EXPECT(vsec && !(vsec->contexts & GEN2_CTX_NATIVE),
		       "VSEC_HIERARCHY absent from NATIVE (boot-window lineage)");
		EXPECT(!(gate->contexts & GEN2_CTX_NATIVE),
		       "gate absent from NATIVE write set (read-only precondition there)");
	}
	return fails ? 1 : 0;
}

/* Historical call-site logic from unlock50x_v1.c (pre feat_state.h),
 * re-spelled here ONLY to prove the refactor preserves production
 * behavior exhaustively over the interesting value space. */
static int old_cold_verdict(uint32_t ss0, uint32_t ss1) /* 0 CLEAN 1 ALREADY 2 PARTIAL */
{
	int s0 = (ss0 == 0x88888888u), s1 = (ss1 == 0x00000008u);

	if (s0 && s1) return 1;
	if (s0 != s1) return 2;
	return 0;
}

static int old_final_gate(uint32_t plm, uint32_t ss0, uint32_t ss1,
                          const char **name) /* returns BOOLEAN; names the branch */
{
	if (((plm & 0xffff0000u) == 0xbadf0000u) ||
	    ((ss0 & 0xffff0000u) == 0xbadf0000u) ||
	    ((ss1 & 0xffff0000u) == 0xbadf0000u)) {
		*name = "UNTRUSTED";
		return 0;
	}
	if (ss0 == 0x88888888u && ss1 == 0x00000008u) {
		if (plm == 0xffffffffu) {
			*name = "ok";
			return 1;
		}
		*name = "ok-RELOCKED";
		return 1;
	}
	if ((ss0 == 0x88888888u) != (ss1 == 0x00000008u)) {
		*name = "PARTIAL";
		return 0;
	}
	*name = "LOST";
	return 0;
}

static int cmd_feat(void)
{
	/* The interesting space: exact unlocked values, gate open/locked,
	 * BADF family (0x89/0x91 poison variants), zero/all-ones/garbage. */
	static const uint32_t vals[] = {
		0x88888888u, 0x00000008u, 0xFFFFFFFFu, 0xFFFFFF8Fu,
		0xBADF0000u, 0xBADF5040u, 0x00000000u, 0x12345678u,
	};
	size_t n = sizeof(vals) / sizeof(vals[0]);
	size_t i, j, k;
	int sel_equiv = 1, cold_equiv = 1, fg_equiv = 1;

	printf("gen2-policy feat-ontology (common/feat_state.h)\n");
	for (i = 0; i < n; i++)
		for (j = 0; j < n; j++) {
			feat_sel_state_t fs = feat_sel_state(vals[i], vals[j]);
			int old = old_cold_verdict(vals[i], vals[j]);
			feat_sel_state_t want = old == 1 ? FEAT_UNLOCKED :
			                          old == 2 ? FEAT_HALF : FEAT_STOCK;

			if (fs != want)
				cold_equiv = 0;
			/* selector truth vs the fg classifier: agrees on
			 * STOCK/HALF/UNLOCKED unless the BADF family overrides
			 * (UNTRUSTED-wins is the documented design). */
			{
				feat_final_gate_t f = feat_final_gate(0x12345678u,
				                                      vals[i], vals[j]);
				int poisoned = FEAT_IS_BADF(vals[i]) ||
				               FEAT_IS_BADF(vals[j]);
				int consistent = poisoned ?
					(f == FEAT_FG_UNTRUSTED) :
					((fs == FEAT_HALF) == (f == FEAT_FG_PARTIAL));

				if (!consistent)
					sel_equiv = 0;
			}
			for (k = 0; k < n; k++) {
				const char *oldname;
				int ov = old_final_gate(vals[k], vals[i], vals[j],
				                         &oldname);
				feat_final_gate_t f = feat_final_gate(vals[k],
				                                      vals[i], vals[j]);
				int nv = (f == FEAT_FG_OK || f == FEAT_FG_RELOCKED);
				const char *nn = f == FEAT_FG_UNTRUSTED ? "UNTRUSTED" :
				                 f == FEAT_FG_OK ? "ok" :
				                 f == FEAT_FG_RELOCKED ? "ok-RELOCKED" :
				                 f == FEAT_FG_PARTIAL ? "PARTIAL" : "LOST";

				if (ov != nv || strcmp(oldname, nn) != 0)
					fg_equiv = 0;
			}
		}
	EXPECT(cold_equiv, "cold_state_verdict equivalence, exhaustive over %zu^2", n);
	EXPECT(sel_equiv, "feat_sel_state agrees with feat_final_gate (or BADF overrides — UNTRUSTED-wins)");
	EXPECT(fg_equiv, "u40x_final_gate equivalence, exhaustive over %zu^3 (branch names too)", n);
	/* the two-PARTIALs the ontology separates */
	{
		feat_sel_state_t half = feat_sel_state(0x88888888u, 0xBADF0000u);
		feat_final_gate_t fg = feat_final_gate(0x12345678u, 0x88888888u,
		                                       0xBADF0000u);

		EXPECT(half == FEAT_HALF, "one unlocked + one BADF reads as FEAT_HALF (old cold logic: PARTIAL)");
		EXPECT(fg == FEAT_FG_UNTRUSTED, "same read at handoff is UNTRUSTED, not PARTIAL — the vocabularies are now distinct");
	}
	return fails ? 1 : 0;
}

static void emit_pair(const char *name, uint32_t addr, uint32_t val, int *first)
{
	(void)name;
	printf("%s0x%x=0x%08x", *first ? "" : ",", addr, val);
	*first = 0;
}

static int cmd_writes(void)
{
	int first = 1;
	size_t i;

#define X(nm, addr, val) emit_pair(#nm, (addr), (val), &first);
	GEN2_PAYLOAD_PREFIX(X)
#undef X
	for (i = 0; i < GEN2_POLICY_COUNT; i++) {
		const struct gen2_word *w = &gen2_policy_words[i];
		uint32_t val;

		if (!(w->contexts & GEN2_CTX_PAYLOAD))
			continue;
		if (w->mode == GEN2_ABS) {
			val = w->set;
		} else {
			/* resolution against the recorded seed — the step
			 * that was human arithmetic through run #9 */
			val = GEN2_VALUE(w, gen2_seed_payload_resolve_2026_12[i]);
		}
		emit_pair(w->name, w->addr, val, &first);
	}
#define X(nm, addr, val) emit_pair(#nm, (addr), (val), &first);
	GEN2_PAYLOAD_SUFFIX(X)
#undef X
	printf("\n");
	return 0;
}

static int cmd_dump(void)
{
	size_t i;

	for (i = 0; i < GEN2_POLICY_COUNT; i++) {
		const struct gen2_word *w = &gen2_policy_words[i];
		printf("%zu\t%s\t0x%05x\t%s\t0x%08x\t0x%08x\t0x%08x\t0x%08x\t%u\t0x%02x\n",
		       i, w->name, w->addr,
		       w->mode == GEN2_ABS ? "abs" : "rmw",
		       w->set, w->clr, w->mask, w->expect,
		       w->advisory, w->contexts);
	}
	return 0;
}

static int cmd_check_patch(const char *path)
{
	char *buf;
	size_t n, i;
	FILE *f = fopen(path, "rb");

	if (!f) {
		fprintf(stderr, "stagep: open %s: fail\n", path);
		return 2;
	}
	fseek(f, 0, SEEK_END);
	n = (size_t)ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc(n + 1);
	if (!buf) { fclose(f); return 2; }
	if (n && fread(buf, 1, n, f) != n) { free(buf); fclose(f); return 2; }
	buf[n] = 0;
	fclose(f);

	for (i = 0; i < GEN2_POLICY_COUNT; i++) {
		const struct gen2_word *w = &gen2_policy_words[i];
		size_t hits = 0, k;

		if (!(w->contexts & GEN2_CTX_PATCH))
			continue;
		/* count case-insensitive hex spellings of the address */
		for (k = 0; k + 2 < n; k++) {
			unsigned long v;
			char *end;
			if (buf[k] != '0' || (buf[k + 1] != 'x' && buf[k + 1] != 'X'))
				continue;
			v = strtoul(buf + k, &end, 16);
			if ((size_t)(end - (buf + k)) > 2 && v == w->addr)
				hits++;
			k = (size_t)(end - buf);
		}
		EXPECT(hits > 0, "patch lineage: %s (0x%x) present x%zu in %s",
		       w->name, w->addr, hits, path);
	}

	/* The kick is consumer sequencing (module I5: never a policy row),
	 * but it is still lineage: patch-04 must keep `writel(6, 0x8872c)`
	 * under policy_ok — our GEN2_KICK_VALUE/GATE poll mirror it. */
	{
		int has_kick6 = 0, has_gate_poll = 0;
		size_t m;
		char kick_pat[48], gate_pat[64];

		/* Expected spellings composed from the MODULE values: drift
		 * on either side moves the pattern, not just the printf —
		 * the tie is bidirectional (audit F7). */
		snprintf(kick_pat, sizeof kick_pat, "writel(%uU, bar0 + 0x%x)",
			 (unsigned)GEN2_KICK_VALUE, (unsigned)GEN2_KICK_ADDR);
		snprintf(gate_pat, sizeof gate_pat,
			 "readl(bar0 + 0x%x) == 0x%X",
			 (unsigned)GEN2_GATE_ADDR,
			 (unsigned)gen2_policy_words[0].set);
		for (m = 0; m < n; m++) {
			if (!strncmp(buf + m, kick_pat, strlen(kick_pat)))
				has_kick6 = 1;
			if (!strncmp(buf + m, gate_pat, strlen(gate_pat)))
				has_gate_poll = 1;
		}
		EXPECT(has_kick6, "patch lineage: kick writel(6U, 0x8872c) present "
		       "(mirrors GEN2_KICK_VALUE=%u)", GEN2_KICK_VALUE);
		EXPECT(has_gate_poll, "patch lineage: gate-open poll on 0x8e1b0 present "
		       "(mirrors gate_open_check precondition)");
	}
	free(buf);
	return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "golden"))
		return cmd_golden();
	if (argc == 2 && !strcmp(argv[1], "feat"))
		return cmd_feat();
	if (argc == 2 && !strcmp(argv[1], "writes"))
		return cmd_writes();
	if (argc == 2 && !strcmp(argv[1], "dump"))
		return cmd_dump();
	if (argc == 3 && !strcmp(argv[1], "check-patch"))
		return cmd_check_patch(argv[2]);
	fprintf(stderr,
		"usage: stagep golden | feat | writes | dump | check-patch <patch-file>\n");
	return 2;
}
