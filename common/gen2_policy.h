/* gen2_policy.h — Gen2 policy words: ONE home for the 8-word Turing set,
 * the write/verify algebra, consumer applicability, and the recorded seed
 * physics. Compiled by: EFI Stage-P (efi-unlock, under -DSTAGE_P_GEN2),
 * gen2-kick (tools/gen2-service), native cmp50hx gen2 (deb), and
 * tools/gen2-policy (host tool: golden vectors + falcgen --writes emit).
 *
 * Macro + struct + static only — freestanding-safe (no libc beyond
 * <stdint.h>), zero codegen: byte-repro of the committed EFI artifacts
 * (gate-off 131b6d3c...) is preserved by construction, not by a gate.
 * Precedent for the shared-header-across-toolchains pattern:
 * common/booter_mailbox.h.
 *
 * Dialects stay: the EFI table keeps its CHAR16-name struct through the
 * X-macro; names, values, order, algebra come from GEN2_POLICY_WORDS
 * below and nowhere else. Field-name contract: every consumer struct
 * uses {addr, mode, set, clr, mask, expect} so GEN2_VALUE/GEN2_OK work
 * on any of them.
 *
 * This file is the machine answer to three live-burn incidents
 * (2026-12-05/06): (rd|set)&~clr vs (rd&~clr)|set (two consumers had it
 * wrong in different places), the hand-resolved falcgen word8 that
 * poisoned run #9's attribution, and the VSEC/native applicability that
 * lived only in git archaeology. Verdict stays readback: this header
 * encodes policy, never hardware truth.
 */
#ifndef GEN2_POLICY_H
#define GEN2_POLICY_H

#include <stdint.h>
#include "cmp50hx_regs.h"

/* --- word classes ------------------------------------------------------- */
#define GEN2_ABS  0u   /* value = set                                      */
#define GEN2_RMW  1u   /* value = (rd & ~clr) | set — CLEAR BEFORE SET.
                        * set/clr masks DO overlap on the MAX_RATE fields
                        * (7/8); the transposed (rd|set)&~clr drops the set
                        * bits — shipped live twice (EFI payload word8 run
                        * #9, gen2-kick repair run #10), pinned by mock
                        * test #11b and tools/gen2-policy golden vectors.  */
#define GEN2_STRICT   0u  /* rb mismatch => fail-closed (chain halts)      */
#define GEN2_ADVISORY 1u  /* rb mismatch => log LOCKED-ADVISORY, continue;
                           * today only the gate: never opens in stock
                           * pre-OS context on TU102 (kernel-hypothesis.md
                           * CORRECTION 2026-11-01; opens via the pivot
                           * chain — run #9 rb=0xffffffff).                 */

/* --- consumer applicability (contexts) ----------------------------------
 * A word missing a context MUST have its reason on the row. This is where
 * lineage facts live as data — notably: VSEC_HIERARCHY is absent from the
 * native boot-window pass BY LINEAGE (its script ancestor never wrote it;
 * patch 04, which runs at driver init right after, does — verified via
 * git log -S 88610, empty on native/). */
#define GEN2_CTX_EFI     (1u << 0)  /* u40x_stage_p_writes chain          */
#define GEN2_CTX_KICK    (1u << 1)  /* gen2-kick verify/repair            */
#define GEN2_CTX_NATIVE  (1u << 2)  /* native apply_policy (pre-driver)   */
#define GEN2_CTX_PAYLOAD (1u << 3)  /* falcgen synth --writes statics     */
#define GEN2_CTX_PATCH   (1u << 4)  /* patches/.../04-cmp50-pcie-gen2     */

/* --- structural constants ----------------------------------------------- */
#define GEN2_GATE_ADDR  CMP50_REG_PCIE_XP3G_PLM0 /* 0x8e1b0, row 0        */
#define GEN2_KICK_ADDR  CMP50_REG_PCIE_LTSSM     /* 0x8872c — NEVER a
                              * policy row (I5): Stage K stays in-OS by
                              * architecture (STAGE-P-NOTES), the kick is
                              * consumer sequencing, not word semantics.
                              * Recorded divergence: rjohny55/jdowning
                              * treat LTSSM=6 as a verified policy row
                              * each apply does readback +
                              * rollback, rjohny55 passes it twice per boot
                              * (01-cmp50-stockflow.patch:2035,2048),
                              * jdowning once; we kick once, gated on
                              * LNKCAP.SLS.   */
#define GEN2_KICK_VALUE 6u

/* --- the semantic knob ---------------------------------------------------
 * GEN2_TARGET_GEN is the experiment surface for the MAX_RATE words: one
 * token retargets rows 7/8. An encoding nobody has recorded expands to
 * GEN2_UNRESOLVED and the row asserts below FAIL THE BUILD by name —
 * refusing the build beats burning a one-shot bench boot measuring
 * nonsense (run #9 lesson, generalized). Raw columns stay explicit for
 * every other experiment (chicken bits, mask narrowing). */
#define GEN2_UNRESOLVED 0xDEAD0000u
#ifndef GEN2_TARGET_GEN
#define GEN2_TARGET_GEN 2
#endif
#define GEN2_MAX_RATE(g) (((g) & 3u) << 18)   /* LINK_CONFIG_0 [19:18] */
/* The per-register generation FIELDS are the policy rows' clr/mask truth.
 * Note the asymmetry: MAX_RATE is [19:18] on LINK_CONFIG_0, while Turing
 * PL_LINK_RATE is [18:17] (0x00060000) — different offsets, same intent
 * (community 615_BOOTER_COMPATIBILITY prints it as bits[18:17]=2). */
#define GEN2_MAX_RATE_FIELD ((3u) << 18)      /* 0x000C0000 */
#define GEN2_PL_RATE_FIELD  ((3u) << 17)      /* 0x00060000 */
#if GEN2_TARGET_GEN == 2
/* Turing PL_LINK_RATE [18:17] Gen2 datum — NOT the GA100 whole-word
 * 0x00240036: ngthaihoc's own test arithmetic demystifies that constant
 * as seed|0x40000 (0x00200036 -> 0x00240036 under mask 0x00060000,
 * link_test.go:521,539-543) — same field, different seed. Consensus
 * check 2026-12-06: three independent dialects agree [18:17]. */
#define GEN2_PL_RATE_VAL 0x00040000u
#else
#define GEN2_PL_RATE_VAL GEN2_UNRESOLVED
#endif

/* --- the canonical row set (order IS execution order — patch-04 order:
 *     gate first; no consumer re-sorts; filtering for a view removes rows
 *     but never reorders) ----------------------------------------------- */
struct gen2_word {
    uint32_t addr, set, clr, mask, expect;
    uint32_t mode, advisory, contexts;
    const char *name;            /* ASCII; EFI dialect renders wide from
                                  * the same X-macro token              */
};

#define GEN2_POLICY_WORDS(X)                                                    \
 X(0, XP3G_PLM0, CMP50_REG_PCIE_XP3G_PLM0, GEN2_ABS,                           \
   0xFFFFFFFFu, 0u, 0xFFFFFFFFu, 0xFFFFFFFFu, GEN2_ADVISORY,                   \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)           \
 /* no NATIVE: the boot-window pass reads the gate but never writes it —      \
  * gpu_max_speed() precondition instead (native/gen2.c POLICY_GATE_CLOSED).  \
  * Payload row despite advisory: the pivot chain opens it (run #9). */        \
 X(1, PRIV_MISC_1, CMP50_REG_PCIE_MISC1, GEN2_RMW,                             \
   (1u << 11) | (1u << 13), (1u << 12) | (1u << 14),                           \
   (1u << 11) | (1u << 12) | (1u << 13) | (1u << 14), (1u << 11) | (1u << 13),\
   GEN2_STRICT, GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |               \
               GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)                              \
 X(2, XP3G_VAL0, CMP50_REG_PCIE_XP3G_VAL0, GEN2_ABS,                           \
   0u, 0u, 0xFFFFFFFFu, 0u, GEN2_STRICT,                                       \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |                            \
   GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)                                          \
 X(3, XP3G_OVR0, CMP50_REG_PCIE_XP3G_OVR0, GEN2_ABS,                           \
   1u, 0u, 0xFFFFFFFFu, 1u, GEN2_STRICT,                                       \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |                            \
   GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)                                          \
 X(4, VSEC_HIERARCHY, CMP50_REG_PCIE_VSEC_HIER, GEN2_RMW,                      \
   1u, 1u << 12, (1u << 12) | 1u, 1u, GEN2_STRICT,                             \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)           \
 /* no NATIVE — lineage, see the header comment above GEN2_CTX_* */            \
 X(5, CYA_0, CMP50_REG_PCIE_CYA0, GEN2_RMW,                                    \
   0u, 1u << 2, 1u << 2, 0u, GEN2_STRICT,                                      \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |                            \
   GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)                                          \
 X(6, LINK_CONFIG_0, CMP50_REG_PCIE_CFG0, GEN2_RMW,                            \
   GEN2_MAX_RATE(GEN2_TARGET_GEN), GEN2_MAX_RATE_FIELD, GEN2_MAX_RATE_FIELD,  \
   GEN2_MAX_RATE(GEN2_TARGET_GEN), GEN2_STRICT,                                \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |                            \
   GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)                                          \
 X(7, PL_LINK_RATE, CMP50_REG_PCIE_PL_RATE, GEN2_RMW,                          \
   GEN2_PL_RATE_VAL, GEN2_PL_RATE_FIELD, GEN2_PL_RATE_FIELD,                   \
   GEN2_PL_RATE_VAL, GEN2_STRICT,                                              \
   GEN2_CTX_EFI | GEN2_CTX_KICK | GEN2_CTX_NATIVE |                            \
   GEN2_CTX_PAYLOAD | GEN2_CTX_PATCH)

/* --- canonical table ---------------------------------------------------- */
#define GEN2_X_STD(idx, nm, addr, mode, set, clr, mask, expect, adv, ctx)      \
	{ addr, set, clr, mask, expect, mode, adv, ctx, #nm },

static const struct gen2_word gen2_policy_words[] = {
	GEN2_POLICY_WORDS(GEN2_X_STD)
};
#define GEN2_POLICY_COUNT (sizeof(gen2_policy_words) / sizeof(gen2_policy_words[0]))

/* --- the two derivations, each defined exactly once ----------------------
 * Macros on purpose: they run over any struct honoring the field-name
 * contract (canonical gen2_word, EFI's wide-named StagePWrite).          */
#define GEN2_VALUE(w, rd)                                                     \
	((w)->mode == GEN2_ABS ? (w)->set : (((rd) & ~((w)->clr)) | (w)->set))
/* Readback is the only verdict. Expect is re-masked on BOTH sides so the
 * pre-masked spelling (EFI historically stored (rb&mask)==expect) cannot
 * drift into divergence: for canonical data the two agree by invariant,
 * for wrong data the build dies below rather than at the bench. */
#define GEN2_OK(w, rb) (((rb) & (w)->mask) == ((w)->expect & (w)->mask))

/* --- compile-time invariants (fail the build, name the row) -------------
 * I-A: every bit touched by set/clr is visible in mask.
 * I-B: ABS rows: clr==0, mask==~0, expect==set.
 * I-C: RMW rows: expect == (set & mask) — the clear-then-set resolved
 *      value always satisfies its own verify (no honest write "fails").
 * I-D: GEN2_UNRESOLVED never silently reaches a row (target 3 without a
 *      recorded encoding = build failure, I-C fires with the row name).
 * I-E: contexts non-empty. */
#define GEN2_X_ASSERT(idx, nm, addr, mode, set, clr, mask, expect, adv, ctx)   \
	_Static_assert((((set) | (clr)) & ~(mask)) == 0, #nm ": bits outside mask"); \
	_Static_assert(((mode) != GEN2_ABS) ||                                        \
	               ((clr) == 0 && (mask) == 0xFFFFFFFFu && (expect) == (set)),    \
	               #nm ": ABS row shape");                                        \
	_Static_assert(((mode) != GEN2_RMW) || ((expect) == ((set) & (mask))),        \
	               #nm ": RMW expect != set&mask (stale arithmetic?)");            \
	_Static_assert((ctx) != 0, #nm ": no consumers");                             \
	_Static_assert(((idx) != 0) ||                                                \
	               ((addr) == GEN2_GATE_ADDR && (adv) == GEN2_ADVISORY),           \
	               "row 0 must be the advisory gate");

GEN2_POLICY_WORDS(GEN2_X_ASSERT)

_Static_assert(GEN2_POLICY_COUNT == 8, "Turing Gen2 set is 8 words");

/* --- recorded seed physics (table order, named, dated) -------------------
 * Seed vectors are provenance data, not policy: falcgen payload resolution
 * and golden vectors reference THESE; the #11b on-wire literals stay
 * hand-pinned in the harness so the physics pin cannot move with code.
 * "Payload-resolve" vector = the last recorded read of each word before
 * the pivot payload's statics were resolved (v7/v8). Per-row provenance:
 * rows 0-1 from the stage-p chain's own rd= log lines (runs #6-#8); rows
 * 4-7 from the OS-context BAR0 probe 2026-12-06
 * (work/m1-evidence/probe-20261206-casual-boot-bar0.txt);
 * CFG0 0x800c5800 additionally matches the community before_policy reads
 * (Cyridd CPU_RM_PCIE_GEN2.md:268) — stable across contexts. */
#define GEN2_SEED_PAYLOAD_RESOLVE_NAME "payload-resolve-2026-12-05/06"
static const uint32_t
    __attribute__((unused))
    gen2_seed_payload_resolve_2026_12[GEN2_POLICY_COUNT] = {
	0xFFFFFF8Fu,  /* PLM0        stage-p rd= (locked bits 0-3+7; also
	             * kernel-hypothesis.md CORRECTION 2026-11-01)      */
	0x20342500u,  /* PRIV_MISC_1 stage-p rd= lines, runs #6-#8 logs   */
	0x00000000u,  /* XP3G_VAL0   (ABS — seed unused)                */
	0x00000000u,  /* XP3G_OVR0   (ABS — seed unused)                */
	0x00000001u,  /* VSEC_HIER   probe-20261206 val=0x00000001        */
	0x068731B3u,  /* CYA_0       probe-20261206 x2 + community data;
	             * bit2 DIS_G2 already 0, bit1 volatile status.
	             * NB the hand-resolved v7/v8 payload used seed->0x...b1,
	             * an extra bit1 clear beyond policy (see stagep golden). */
	0x800C5800u,  /* LINK_CONFIG MAX_RATE=3 — probe-20261206 (GSP
	             * revert / native cap), matches community
	             * before_policy reads                              */
	0x00120036u,  /* PL_LINK_RATE Gen1 revert baseline — probe        */
};

/* payload-chain grammar facts (NOT policy): the pivot prefix SS1 latch and
 * the WPR2-kill tail live here so falcgen args are 100% machine-generated;
 * their lane is the payload view only. The WPR2 values are the empty
 * window cold default (physicsdolphin cold-values.md:23: lo=0x1ffffe00,
 * hi=0 — "hi=0 guard passes"); naming them keeps §7's string honest. */
#define GEN2_WPR2_KILL_LO 0x1FFFFE00u
#define GEN2_PAYLOAD_PREFIX(X)  X(SS1, CMP50_REG_FEAT_SS1, CMP50_VAL_SS1_UNLOCKED)
#define GEN2_PAYLOAD_SUFFIX(X)  X(WPR2_HI, CMP50_REG_PFB_MMU_WPR2_HI, 0x00000000u) \
                                X(WPR2_LO, CMP50_REG_PFB_MMU_WPR2_LO, GEN2_WPR2_KILL_LO)

#endif /* GEN2_POLICY_H */
