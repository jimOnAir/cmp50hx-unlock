#!/usr/bin/env bash
# Clone the 90HX campaign source corpus into the (git-ignored) work/upstream/
# folder for repo-local analysis, then regenerate the provenance manifest.
#
# READ-ONLY CORPUS: never build or run code from here as part of an llm2
# window without a separate review; these are third-party trees used for
# grepping and cross-referencing (see docs/cmp90hx/SOURCES.md for rationale
# per repo).
#
# Usage: tools/clone-upstream.sh          # clone missing, verify present
# Re-runs never move a pinned clone: existing trees are verified and
# reported only; drift vs the live remote HEAD is recorded in the manifest
# (ls-remote metadata only — new commits are NOT fetched into pinned trees).
set -uo pipefail
cd "$(dirname "$0")/.."
DEST=work/upstream
MANIFEST=docs/cmp90hx/upstream/CLONES.md
mkdir -p "$DEST"

# Batch 1 — unlock lineage corpus (original 2026-11-11 selection).
REPOS=(
  "Zagitta/gpu-unlock"                 # pre-driver V67 executor, path #5a carrier
  "KohakuBlueleaf/KohakUnlock"         # TU102 initramfs port + Ampere pointer
  "KohakuBlueleaf/mmapeak"             # benchmark fork (methodology ref)
  "lixiangwuxian/cmpunlocker"          # lineage ROOT (2d10f89 plmTable)
  "lixiangwuxian/170hx_tips"           # GA100 Gen3 guide: RM levers, L1b
  "lixiangwuxian/170hx-rir-tool"       # GA100 RIR fuse writer (FORBIDDEN here)
  "iatethelogs/cmp90hx_pwner"          # Habr author tool; P2P recipe @73bc5ea
  "jdowning100/cmpunlocker"            # rejoin16 Gen2 path (tested 0/49)
  "pearlfortune/cmpunlocker"           # production compute unlock (llm2 fleet)
  "Wh1stle05/cmp90hx"                  # published 2x90HX landings
  "WildFlash1st/cmp90hx-unlock"        # Linux research + EFI pre-OS
  "WildFlash1st/cmp90hx-unlock-for-windows"
  "bendy2/cmp90hx"                     # V67 stockflow origin
  "impacifist/Windows-GPU-UNLOCK"      # Zagitta Windows port
  "haohervchb/Turing-unlock"           # Kohak executor upstream
  "nlzy/turing-unlock"                 # TU102 pre-driver kernel module (Zagitta adaptation) — our exact silicon
  "nvdriver/nvdriver"                  # clean-room MIT driver reimplementation (580.178.04 parity; MIT tu10x booter blobs, GSP-620 audit) — renamed from QuixiAI/nvdriver 2026-12-04 (#520)
  "physicsdolphin/nv-uefi-unlocker"    # consumer-line EFI unlocker (credits us; GA100 excl.)
  "MindAllik/GPU-Tensor-Unlock-Universal" # consumer-line GUI suite, RTX 20/30/40 only
)

# Batch 2 (2026-11-24) — everything else this repo's tracked prose references:
# lineage siblings, mechanism/lever precedents, and build/toolchain deps.
# Entries are "owner/repo" (GitHub) or a full URL (Hugging Face etc.).
BATCH2=(
  "skbskhud/p104-unlock-v3"            # GP104 Gen2-no-XP3G lever (ticket 11 §9)
  "amoghmunikote/cmpunlocker"          # cmpunlocker MIT variant; ports CMP 170HX GA100 to 615.71.09 (ee41902, cited by Cyridd)
  "JustAResearcher/gpu-unlock-ada"     # AD10x four-write chain source
  "Consensus-Protocol/cmp170hx"        # PLM semantics + validation methodology
  "Cyridd/cmpunlocker"                 # lineage sibling (notes reference)
  "NatsumeAi/CMP-90HX-Compute-PCIE2.0-unlock" # 90HX Gen2 precedent
  "Rhonstin/cmp90hx-unlock"            # 90HX variant
  "elias-gaeros/gpu-unlock"            # gpu-unlock variant
  "dartraiden/NVIDIA-patcher"          # signed-driver patching mechanics
  "bmgjet/Ampere-Bios-Editor"          # vBIOS editing (reBAR/SS tables)
  "notfromstatefarm/nvflashk"          # nvflash open reimpl (VBIOS ops)
  "ncroxon/gnu-efi"                    # EFI build toolchain for efi-unlock/
  "tianocore/edk2"                     # UEFI reference (BootNext/DMA semantics)
  "envytools/envytools"                # register-semantics oracle
  "DMTF/libspdm"                       # SPDM vendored inside NVIDIA source
  "ilya-zlobintsev/LACT"               # DRM consumer our nvidia-drm fix serves
  "ProjectPhysX/OpenCL-Benchmark"      # benchmark methodology reference
  "https://huggingface.co/TOTORONG/AD103_win_unlocker" # board-specific Ada UEFI research
)

# Batch 3 (2026-12-04) — GitHub sweep beyond the tracked-prose closure:
# unlock-lineage repos found by search (cmp/gpu/tensor unlock, 50hx, 90hx,
# 170hx, speed select) that are not corpus members and not forks of members.
BATCH3=(
  "lixiangwuxian/cmpunlocker-efi"      # lineage-ROOT's own UEFI pre-boot unlocker (170HX: Gen2-Gen4, 10→40GB, SM/TPC, P2P, config-driven, chainloads via StartImage)
  "applepines/cmp170hx-windows-uefi"   # pre-boot EFI + stock-signed Windows driver on 20C2: 80GiB + Gen3/Gen4, zero driver patches
  "satspace-cpu/cmp170hx-linux-p2p"    # 4× 80GiB 170HX at Gen4 x16 measured (2026-11-26) + P2P guide — strongest link-speed evidence in CMP-land
  "Aubrey3281/90hx-vfi"                # GA102 90HX fuse attack via PWMVID voltage-fault-injection (Manli 220d); honest NOT-unlocked + goldilocks grading — external probe of our Gen3 fuse wall
  "RomanKern89/cmp50hx-unlock"         # independent TU102 50HX line: FFMA+DP4A 1/32 clamp, PRE-BIND userspace unlock carrier, Gen2 behind PLX switches
  "rjohny55/cmp50-unlock"              # independent 50HX 20GB line: own 610.43.03 patches, 4-card Gen2 x16 + 12/12-pair P2P, idle governor
  "FASTCHIP/cmp50hx_20GB_X16_BTC79X5"  # 20GB-variant 50HX on X79 backplane: BIOS ReBAR/MMIOH mods + BAR1 P2P recipe (answers NeithOS 20GB-mod question)
  "sczhengyabin/a100-unlock-lite"      # pre-bind kernel module for flashed-A100 (20b5): FP64/+4SM/P2P/ECC/HBM clocks in one transaction
  "sayhellotojungle/cmp170hx-ffcalc"   # fuse-potential calculator + asserted burn planner (per-UUID); the "ffcalc line" physicsdolphin's reading-notes cite
  "sayhellotojungle/esp32-ga100vfi"    # ESP32-S3 voltage-glitch permanent unlock toolchain (GA100) — permanence route beyond RIR
  "scvxzf1/gpulock"                    # read-only BAR0 SM-speed-select lock inspector (GA10x + CMP 50HX/TU102) — gpu-peek analog by a physicsdolphin contributor
  "ngthaihoc/CMP30HXmodtoGEN2"         # Windows CMP 30HX/40HX Gen2 x16 tool v3.2 (Go) incl. Riot-Vanguard handling — new Turing-SKU Gen2 lever
  "kagenouReal/P2UNLOCK"               # Windows P104-100/101 PCIe x8/x16 + Gen2 requester — skbskhud sibling on Windows
  "6Robert123/cmp100-100-unlock"       # GP100 CMP 100-100 6→12 GiB HBM unlock (Linux); Gen2/x16 explicitly open — Pascal family data
  "Qi-2007/90HXWindowsUnlock"          # 23★ Windows 90HX unlock + status + idle power (.NET) — Windows-side fleet UX reference
  "darkmaniac7/cmp-wiki-data"          # daily JSON snapshots of cmp.wiki (recipes/platforms/confirmations) — machine-readable ecosystem state feed
  "lesj0610/cmpunlocker"               # lixiangwuxian-lineage fork; PR #6 (merged 2026-12-04): fuse-gated Gen2/Gen3 auto-step-down retrain (reads OPT_DISABLE_GEN3_SPEED 0x820250 + LINK_CAP 0x88084, LNKSTA-confirmed) — pattern ported into tools/gen2-service
)

clone_url() { [[ "$1" == http* ]] && printf '%s' "$1" || printf 'https://github.com/%s' "$1"; }
slug_of()    { local s="${1#*://}"; s="${s#*.co/}"; s="${s#*.com/}"; printf '%s' "${s//\//-}"; }

declare -a L1=() L2=() FAILED=()
drift_count=0
scan() { # $1=repo-or-url  $2=name-of-manifest-lines-array
  local -n arr="$2"
  local r="$1" slug d sha date url remote drift=""
  slug=$(slug_of "$r"); url=$(clone_url "$r"); d="$DEST/$slug"
  if [[ ! -d "$d/.git" ]]; then
    GIT_LFS_SKIP_SMUDGE=1 git clone --quiet --depth 1 --single-branch "$url" "$d" \
      || { FAILED+=("$r"); return; }
  fi
  sha=$(git -C "$d" rev-parse HEAD)
  date=$(git -C "$d" log -1 --format=%cs)
  remote=$(GIT_TERMINAL_PROMPT=0 git ls-remote "$url" HEAD 2>/dev/null | cut -c1-10 || true)
  if [[ -n "$remote" && "${remote:0:7}" != "${sha:0:7}" ]]; then
    drift=" **→ REMOTE \`$(printf '%s' "${remote:0:7}")\`**"; drift_count=$((drift_count+1))
  fi
  arr+=("| \`$r\` | \`$sha\` | $date | \`$d\` |$drift")
}

for r in "${REPOS[@]}";   do scan "$r" L1; done
for r in "${BATCH2[@]}";  do scan "$r" L2; done
declare -a L3=()
for r in "${BATCH3[@]}";  do scan "$r" L3; done

{
  echo "# Upstream clone corpus — provenance manifest"
  echo
  echo "Regenerated by \`tools/clone-upstream.sh\` on $(date -u +%F). Clones"
  echo "live in git-ignored \`work/upstream/\`; this manifest is the pinned record."
  echo
  echo "**Read-only analysis corpus.** Nothing here is executed as part of a"
  echo "live window without separate review. Link-by-link rationale and"
  echo "reflection pointers live in [\`docs/cmp90hx/SOURCES.md\`](../SOURCES.md)."
  echo
  echo "The \`→ REMOTE\` marker means the upstream moved since pinning; pinned"
  echo "trees are NEVER auto-updated (audit stability) — re-pin deliberately,"
  echo "reading new commits as a fresh supply-chain review."
  echo
  echo "## Batch 1 — unlock lineage corpus (2026-11-11)"
  echo
  echo "| Repo | Pinned HEAD | Commit date | Path | Live remote |"
  echo "|---|---|---|---|---|"
  printf '%s\n' "${L1[@]}"
  echo
  echo "## Batch 2 — all remaining repos referenced by tracked prose (2026-11-24)"
  echo
  echo "Lineage siblings, lever precedents, and toolchain deps pulled from"
  echo "SOURCES.md/decompil notes; HF repo cloned with \`GIT_LFS_SKIP_SMUDGE=1\`"
  echo "(metadata only, LFS blobs not fetched); \`tianocore/edk2\` kept depth-1"
  echo "for size. \`user-attachments\`, license-header URLs and doc placeholders"
  echo "(\`spec/v1\`, \`your-repo/...\`) are not repos and were excluded."
  echo
  echo "| Repo | Pinned HEAD | Commit date | Path | Live remote |"
  echo "|---|---|---|---|---|"
  printf '%s\n' "${L2[@]}"
  echo
  echo "## Batch 3 — GitHub sweep additions (2026-12-04)"
  echo
  echo "Unlock-lineage repos found via GitHub search (cmp/gpu/tensor unlock, 50hx,"
  echo "90hx, 170hx, speed select), deduped against batches 1-2 and against forks"
  echo "of corpus members: independent 50HX lines, the lineage root's own EFI"
  echo "unlocker, GA100 Gen4 x16 evidence, GA102 fuse VFI research, fuse-burn"
  echo "planners, read-only lock inspectors, Windows-side levers, and the"
  echo "cmp.wiki data snapshots. Rationale per repo in the REPOS array comment;"
  echo "campaign relevance in docs/cmp90hx/SOURCES.md (Found 2026-12-04 sweep)."
  echo
  echo "| Repo | Pinned HEAD | Commit date | Path | Live remote |"
  echo "|---|---|---|---|---|"
  printf '%s\n' "${L3[@]}"
  if (( ${#FAILED[@]} )); then
    echo
    echo "Failed to clone (verify name/availability):"
    printf -- '- %s\n' "${FAILED[@]}"
  fi
  echo
  echo
  echo "Referenced but unclonable as of 2026-11-24 (deleted/privated GitHub"
  echo "upstreams; prose references in CREDITS/README keep their historical"
  echo "names as provenance): \`minicx/cmpunlocker\` (404),"
  echo "\`studebaker8/cmp170hx-gen2\` (404), \`PZH1gdmu/CMP40HX-Unlock\`"
  echo "(301 → \`PZH1gdmu/GPU-Unlock\` → owner profile and both names now 404:"
  echo "rename then account deletion; ghost redirect persists)."
  echo
  echo "Not cloned (recorded in SOURCES.md only): xrip/cmp50hx-unlock (this"
  echo "repo's origin — cloning our own upstream adds nothing to the corpus),"
  echo "the pinned NVIDIA driver archives (\`cache/\`, sha-verified against"
  echo "driver-pin.env), and the campaign patched tree (\`work/build.1vZgdr/source/\`)."
} > "$MANIFEST"

echo "manifest -> $MANIFEST (drift: ${drift_count} repos have newer upstream HEAD)"
printf '%s\n' "${L1[@]}" "${L2[@]}" "${L3[@]}" | sed 's/|//g'
if (( ${#FAILED[@]} )); then printf 'FAILED: %s\n' "${FAILED[@]}"; exit 1; fi
