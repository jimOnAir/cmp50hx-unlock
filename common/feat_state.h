/* feat_state.h — ONE ontology for "what the FEAT speed-selector page says".
 *
 * Before this header the same physical truth existed in two vocabularies
 * inside unlock50x_v1.c: cold_state_verdict() {CLEAN, ALREADY, PARTIAL}
 * for the injection decision, and prose-branch classifications inside
 * u40x_final_gate() {UNTRUSTED, ok, RELOCKED-GATE, PARTIAL, LOST} for the
 * handoff claim — and "PARTIAL" named different situations in them
 * (one selector unlocked vs. the handoff claim after a crash). One raw
 * classification here, named states at the boundaries, policies at the
 * call sites (cold: inject/refuse; final-gate: claim/no-claim).
 *
 * Compiled by: EFI (freestanding — the two functions above) and host
 * tools (tools/gen2-policy golden: exhaustive equivalence vs the
 * historical call-site logic, so production behavior is machine-proved
 * identical, not eyeballed).
 *
 * Doctrine notes preserved from the call sites they unify:
 *  - SS0/SS1 latch independently: a crash mid-write can leave exactly one
 *    selector at the unlocked value (FEAT_HALF). Refusing on HALF can
 *    only cost the uplift, never the card.
 *  - "Modified" means reads-equal-unlocked; a stock card is STOCK, which
 *    matches the pre-refactor COLD_CLEAN behavior exactly.
 *  - BADF family ((v & 0xffff0000)==0xbadf0000): aperture poisoned, the
 *    silicon state is UNKNOWN — never a verdict about lock, only about
 *    trust in the read (0x89/0x91 lessons, cold-values.md errata).
 *  - B2-P33 taxonomy: a relocked gate with an intact SS pair is NOT a
 *    loss — the selectors are the throughput truth (FEAT_FG_RELOCKED).
 */
#ifndef FEAT_STATE_H
#define FEAT_STATE_H

#include <stdint.h>
#include "cmp50hx_regs.h"

/* predicate home is common/cmp50hx_regs.h (shared with booter_mailbox.h);
 * this alias keeps the FEAT-ontology vocabulary */
#define FEAT_IS_BADF(v) CMP50_IS_BADF(v)

/* Selector truth from the two speed-override registers alone. */
typedef enum {
    FEAT_STOCK = 0, /* neither selector reads unlocked (incl. both BADF) */
    FEAT_HALF,      /* exactly one selector reads unlocked             */
    FEAT_UNLOCKED   /* both read unlocked                               */
} feat_sel_state_t;

static inline feat_sel_state_t feat_sel_state(uint32_t ss0, uint32_t ss1)
{
    unsigned s0 = (ss0 == CMP50_VAL_SS0_UNLOCKED);
    unsigned s1 = (ss1 == CMP50_VAL_SS1_UNLOCKED);

    if (s0 && s1)
        return FEAT_UNLOCKED;
    if (s0 != s1)
        return FEAT_HALF;
    return FEAT_STOCK;
}

/* Handoff-claim classification (the FINAL-GATE machine). UNTRUSTED wins
 * over everything: poisoned reads describe no state. The rest is
 * feat_sel_state plus the gate reading, per B2-P33. */
typedef enum {
    FEAT_FG_UNTRUSTED, /* any of plm/ss0/ss1 in the BADF family      */
    FEAT_FG_OK,        /* SS pair unlocked, PLM open                 */
    FEAT_FG_RELOCKED,  /* SS pair unlocked, gate relocked: NOT a loss */
    FEAT_FG_PARTIAL,   /* one selector — half-written latch state     */
    FEAT_FG_LOST       /* claim of unlock, SS pair not unlocked       */
} feat_final_gate_t;

static inline feat_final_gate_t feat_final_gate(uint32_t plm, uint32_t ss0,
                                                uint32_t ss1)
{
    if (FEAT_IS_BADF(plm) || FEAT_IS_BADF(ss0) || FEAT_IS_BADF(ss1))
        return FEAT_FG_UNTRUSTED;
    switch (feat_sel_state(ss0, ss1)) {
    case FEAT_UNLOCKED:
        return plm == CMP50_VAL_PLM_OPEN ? FEAT_FG_OK : FEAT_FG_RELOCKED;
    case FEAT_HALF:
        return FEAT_FG_PARTIAL;
    default:
        return FEAT_FG_LOST;
    }
}

#endif /* FEAT_STATE_H */
