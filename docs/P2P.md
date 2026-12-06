# P2P between CMP 50HX cards (and RTX 20 series) — verified recipe

Issue #14 (avb80) proved working peer-to-peer CUDA access between an
RTX 2080 Ti and 3× CMP 50HX on Proxmox 7.0.14, driver 610.43.03 built
from open-gpu-kernel-modules with the cmp50hx-unlock patches plus the
aikitoria P2P patch applied on top.

The local build now applies the same P2P path for 610.43.03. It includes
the TU102 BAR1 sizing patch for an RTX 2080 Ti peer, the aikitoria P2P
patch, and the Turing BAR1 P2P fixes from issue #14. The CMP 50HX BAR1
size stays controlled by cmp50_rebar_size: selector 8 gives 16 GiB and
selector 9 gives 32 GiB when the card supports it. The RTX 2080 Ti
patch sets tu102_bar1_size to 9 by default.

The upstream issue report is hardware-verified. On 2026-10-06, this repo's
build was installed on Ubuntu 24.04.4 with kernel 6.8.0-139-generic and
two 20 GiB CMP 50HX cards. nvidia-smi topo -p2p r and -p2p w reported
OK for both GPU directions.

This checks the driver's P2P capability report; no CUDA transfer benchmark
was run. On this host, booting with intel_iommu=on iommu=pt made GSP startup
fail. The prior mitigations=off boot line was restored. (Note the tension
with the command-line block below, which still carries `iommu=pt` — the
recorded provenance of which boot line was final is ambiguous; the
patch-level audit 2026-12-06 flags this and keeps the sizing gate below as
the load-bearing precaution regardless of iommu choice.)

Kernel command line used:

```
intel_iommu=on iommu=pt video=efifb:off pci=realloc,hpmemsize=8G,hpmmiosize=256M disable_acs_redir=<bdf-of-each-switch-port>
```

Notes:

- `pci=realloc,hpmemsize=8G` makes Linux grow the prefetchable bridge
  windows at boot — the same effect the pre-OS ReBAR activation needs
  when the firmware-assigned window is too small.
- Each GPU needs ReBAR enabled: the kernel-side patch
  `patches/cmp50hx/03-cmp50-rebar.patch` (selector 8 = 16 GiB; #47 also
  proved selector 9 = 32 GiB on 20/22 GB mods) or the pre-OS activation
  in the unlock EFI (v1.1.13+).
- Verification: `p2pBandwidthLatencyTest` (CUDA samples) must print
  `CAN Access Peer Device` for every pair. NOTE: neither this nor
  `nvidia-smi topo -p2p` distinguishes the BAR1 family from the mailbox
  fallback — confirm the BAR1 length itself (`lspci -vvv`, must be >= card
  FB) per the sizing gate below.

## Patch inventory & family hazards (patch-level upstream audit, 2026-12-06)

Hunk-level provenance (vs pinned satspace `e649ba7` / FASTCHIP `9b7da6e`):

- **06-A/B/E/F/G** are blob-identical to satspace
  `0011-p2p-bar1.patch` (e.g. both `nv_gpu_ops.c` hunks
  `2bba5b5347..3de77d045a`). **06-C/D diverge deliberately:** satspace
  gates `p2pOverride=0x11`/`pcieP2PType=BAR1` on dev-ID
  (`bCmp170hx`, 0011:95-101); ours is unconditional — matching FASTCHIP's
  fork style. Consequence: EVERY NVIDIA GPU in the host inherits the
  BAR1 family (RTX co-tenants by design; GA102 90HX too in the `both`
  build profile). Satspace's mailbox-first revert (`0012`,
  `p2p-cmp170-mailbox-fix.patch`) is NOT shipped — we are BAR1-only.
  Their `uvm_gpu.h` hunk is inert pre-GB100 by its own condition —
  correctly omitted.
- **07-A/B/C are genuinely ours**: nvoc PDB-mask widening (decodes to
  Turing+Ampere+Ada), `dmaAllocBar1P2PMapping` default repoint (stock
  gives Turing a NOT_SUPPORTED stub), and the TU102 static-BAR1 AUTO
  rework. **07-D is a dead near-duplicate** — stock 610.43.03 AND
  610.57.04 `p2p_caps.c:917` already upgrade to
  `P2P_CONNECTIVITY_PCIE_BAR1`; kept as harmless, delete candidate.
  Note 07-C's `kbusIsStaticBar1Supported_TU102` is the SOLE
  implementation routed to all `TU102..GR102` chips — the `both` profile
  applies the AUTO rework to GA102 too (intended for mixed fleets, but
  not Turing-only).
- NITs: 06's first line is a stray `+diff --git` (nested-patch artifact;
  survives `patch -p1` and `git apply`); 07-A keeps a stale
  `/* ChipHal: GB202 | GR102 */` comment on the widened line.

**Fleet sizing gate (the real hazard).** The deb default
`cmp50_rebar_size=8` = 16 GiB, which is BELOW a 20 GiB card's FB —
static BAR1 AUTO cannot open, so 06's forced BAR1 family silently falls
back to the mailbox path. That fallback ordering (`pcieP2PType=BAR1` +
static BAR1 off -> mailbox on TU102 with dead-coded pre-registration ->
bogus DMA under `iommu=pt` -> host-RAM corruption) is FASTCHIP's
documented, empirically verified failure (`README.md:53-66`, 610.43.03
fork); on our 610.57.04 build the ordering is reachable by code
inspection, corruption itself untested. Mitigations:
- 20/22 GiB cards: **selector 9** (32 GiB) — the only shipped selector
  that clears sizing for both; there is no deb default or installer
  check enforcing it (owner decision logged in verdict follow-ups).
- Gate-4 stickiness: once ANY mailbox mapping ran
  (`kbusCreateP2PMappingForMailbox_GM200` sets `peerNumberMask`), BAR1
  P2P is refused for the rest of the driver session
  (`kern_bus_gh100.c:1485-1489`) — after fixing BAR1 sizing, **reload
  the driver**; a boot-time sizing is the clean path.
- Latent trap: the 90HX stock-carrier regkey recipe
  (`RMPcieP2PType=0;RMForceStaticBar1=1`, seen in 90HX prose) pasted
  onto a 06/07 build overrides 06-D at runtime while 07-A's property
  keeps the mapping-support gate open and the caps entry-check rejects —
  caps and UVM would disagree on family. The shipped deb sets NO such
  keys (verified by unpacking: only `cmp50_rebar_size=8`).

Full thread with lspci/ReBAR output and numbers:
https://github.com/xrip/cmp50hx-unlock/issues/14
