/* cmp50hx_regs.h — TU102 (CMP 50HX / TU104-106 family) BAR0 register map,
 * the single source of truth shared by:
 *   - the pre-OS EFI unlocker        (efi-unlock/unlock50x_v1.c)
 *   - the merged OS-side binary      (native/: gen2 policy, osunlock)
 *   - the in-kernel policy           (patches/ — kept in sync deliberately:
 *     the patch set ships inside the DKMS tree and cannot include headers
 *     from here, so patch 01/04 duplicate these values on purpose)
 *
 * Values verified on live silicon 2026-08..2026-10 (see README + docs/).
 * Macro-only header: safe for -ffreestanding EFI builds and glibc userland
 * alike. Unsigned-long literals: 0xFFFFFFFF would be int on some compilers.
 */
#ifndef CMP50HX_REGS_H
#define CMP50HX_REGS_H

/* --- compute unlock feature overrides (patch 01 / EFI / osunlock) -------- */
#define CMP50_REG_FEAT_OVR_PLM      0x00409650UL  /* PLM: 0xffffffff = open  */
#define CMP50_REG_FEAT_SS0          0x00409664UL  /* SS0: 0x88888888 = full  */
#define CMP50_REG_FEAT_SS1          0x0040966CUL  /* SS1: 0x00000008 = full  */
#define CMP50_VAL_PLM_OPEN          0xFFFFFFFFUL
#define CMP50_VAL_SS0_UNLOCKED      0x88888888UL
#define CMP50_VAL_SS1_UNLOCKED      0x00000008UL

/* --- PCIe Gen2 unlock policy (patch 04 / EFI skip / cmp50hx gen2) --------
 * GSP reverts the target-speed set ~100 ms after the driver's boot-window
 * policy; re-applying after that one-shot revert is stable. Adoption is
 * one-shot per power cycle (LTSSM kick), so this must run before anything
 * else adopts the locked set. XP3G_VAL3/OVR3 are deliberately omitted: an
 * A/B on 2026-09-13 proved the unlock works without them — on OUR tested
 * Turing set only. Cross-upstream record (2026-12-06): rjohny55's policyOk
 * REQUIRES OVR3←4 / VAL3←0x200000 with full rollback, and every validated
 * jdowning path writes them — load-bearing upstream. GA102/220d spec plans
 * the per-card MAGIC_D variant + E3 bisection. */
#define CMP50_REG_PCIE_MISC1        0x0008841CUL
#define CMP50_REG_PCIE_LTSSM        0x0008872CUL
#define CMP50_REG_PCIE_CFG0         0x0008C040UL
#define CMP50_REG_PCIE_PL_RATE      0x0008C1C0UL
#define CMP50_REG_PCIE_CYA0         0x0008C2C0UL
#define CMP50_REG_PCIE_XP3G_OVR0    0x0008E110UL
#define CMP50_REG_PCIE_XP3G_VAL0    0x0008E120UL
/* 50HX PCI identity — the one home; numeric + sysfs-file spelling of the
 * same two numbers (consumers: EFI find-gpu numeric match, gen2-kick
 * numeric scan, native sysfs-string compare — no raw 10de/1e09 left). */
#define CMP50_PCI_VENDOR_ID       0x10deU
#define CMP50_PCI_DEVICE_ID       0x1e09U
#define CMP50_PCI_VENDOR_STR      "0x10de"

/* MMIO read-trust predicates — bottom-layer home (pure macros, kernel-safe;
 * B2's inaccessible() doctrine, tx.rs:80-82): all-ones = no decode,
 * 0xBADF**** = gated/poisoned domain. Both mean "this read says nothing",
 * never a verdict about the state. Consumed by feat_state.h (aliases),
 * booter_mailbox.h (mailbox registers) and the EFI canary classifier. */
#define CMP50_IS_BADF(v)          (((v) & 0xFFFF0000u) == 0xBADF0000u)
#define CMP50_READ_INACCESSIBLE(v) \
	((v) == 0xFFFFFFFFu || CMP50_IS_BADF(v))
/* vocabulary alias (EFI canary / booter_mailbox spelling) */
#define MMIO_INACCESSIBLE(v) CMP50_READ_INACCESSIBLE(v)
#define CMP50_PCI_DEVICE_STR      "0x1e09"

#define CMP50_REG_PCIE_XP3G_PLM0    0x0008E1B0UL  /* gate: 0xffffffff = open */
/* Privileged PCIe-block window: one mmap length that covers every policy
 * register (highest touched 0x8E1B0). Shared home — gen2-kick and native
 * map exactly this (the driver's ioremap precedent). */
#define CMP50_BAR0_PRIV_WINDOW      0x00090000UL
#define CMP50_REG_PCIE_VSEC_HIER    0x00088610UL  /* VSEC_HIERARCHY: clr 12 set 0 (patch 04:190) */

/* --- WPR2 / GSP bring-up (ticket 10/12; EFI + osunlock) ------------------ */
#define CMP50_REG_PFB_MMU_WPR2_LO   0x001FA824UL
#define CMP50_REG_PFB_MMU_WPR2_HI   0x001FA828UL
#define CMP50_REG_GSP_BASE          0x00110000UL

#endif /* CMP50HX_REGS_H */
