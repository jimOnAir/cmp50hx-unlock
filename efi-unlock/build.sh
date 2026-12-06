#!/bin/bash
# build.sh — CMP 50HX (TU102) EFI unlock build (Linux host, gnu-efi)
#
# Prerequisites (Ubuntu):
#   sudo apt install build-essential gnu-efi
#
# Output: 50HXUNLK.EFI — deploy to the ESP as \EFI\50HX\50HXUNLK.EFI and put
# a "50HX Unlock" boot entry first in BootOrder (see README.md).
set -euo pipefail
cd "$(dirname "$0")"

EFI_INC="${EFI_INC:-/usr/include/efi}"
EFI_LIB="${EFI_LIB:-/usr/lib}"

if [ ! -d "$EFI_INC" ]; then
    echo "gnu-efi headers not found at $EFI_INC (sudo apt install gnu-efi)" >&2
    exit 1
fi

SRC=unlock50x_v1.c
OBJ=unlock50x_v1.o
OUT=unlock50x_v1.so
EFIOUT=50HXUNLK.EFI

echo "=== 1. compile $SRC ==="
# EXTRA_CFLAGS lets the bench pipeline (tools/50hx-build.sh) inject the
# build stamp -DU40X_BUILD_STAMP="..."; empty by default = stock compile.
# Bench-only feature arm: EXTRA_CFLAGS=-DSTAGE_P_GEN2=1 compiles the
# Stage-P Gen2 8-write booter chain (default OFF; runtime marker
# \50hx_stage_p.txt still required — see STAGE-P-NOTES.md).
gcc -c -O2 -fno-stack-protector -fpic -ffreestanding \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fshort-wchar -mno-red-zone -maccumulate-outgoing-args \
    -fno-builtin -fno-strict-aliasing -Wno-unused-function \
    -I "$EFI_INC" -I "$EFI_INC/x86_64" \
    -DGNU_EFI_USE_MS_ABI -DDIRECT_SEC2 -DRELEASE_BUILD -DVBIOS_DUMP \
    -DEFI_BANNER_STR='"50HX-UNLOCK-TX-1"' \
    ${EXTRA_CFLAGS:-} \
    -o "$OBJ" "$SRC"

echo "=== 1b. compile sha256.c ==="
gcc -c -O2 -fno-stack-protector -fpic -ffreestanding \
    -fno-asynchronous-unwind-tables -fno-unwind-tables \
    -fshort-wchar -mno-red-zone -maccumulate-outgoing-args \
    -fno-builtin -fno-strict-aliasing -Wno-unused-function \
    -I "$EFI_INC" -I "$EFI_INC/x86_64" \
    -DGNU_EFI_USE_MS_ABI \
    -o sha256.o sha256.c

echo "=== 1c. asset manifest (attested by the app at boot; row U6) ==="
# STAGE_P_GEN2 bench builds only: if the falcgen-pivot bench payload is
# present, attest it too (regeneration command: STAGE-P-NOTES.md §7).
BENCH_BLOB=""
if echo "${EXTRA_CFLAGS:-}" | grep -q STAGE_P_GEN2 && [ -f blobs/v67_payload_stagep.bin ]; then
    BENCH_BLOB=v67_payload_stagep.bin
fi
( cd blobs && sha256sum v67_payload.bin booter_ucode_prod.bin booter_ucode_dbg.bin \
    gsp_rm_boot_dbg.bin fwsec_50hx_prod.bin fwsec_50hx_dbg.bin \
    sec2_ucode_vbios_49.bin sec2_ucode_vbios_89.bin bl_gsp_tu102.bin $BENCH_BLOB > assets.sha256 )

echo "=== 2. embed blobs ==="
# Debian/Ubuntu gnu-efi archives hold ELF objects, so the whole link is ELF
# (crt0 + elf_x86_64_efi.lds) and the blob objects must be ELF too.
embed() {
  local f="$1" tgt="$2"
  local base="${f//./_}"
  # objcopy derives the symbol name from the FILENAME AS GIVEN, so run it
  # from blobs/ with a bare name; otherwise the symbols carry a "blobs_"
  # prefix, the redefines below become no-ops, and the C externs resolve
  # to zero at runtime (the live 2026-09-10 failure: all payloads were
  # copied from address 0 and every falcon ran zero-filled code).
  ( cd blobs && objcopy --input-target binary --output-target elf64-x86-64 \
      --binary-architecture i386:x86-64 \
      --redefine-sym "_binary_${base}_start=${tgt}" \
      --redefine-sym "_binary_${base}_end=${tgt}_end" \
      --redefine-sym "_binary_${base}_size=${tgt}_size" \
      "$f" "../${tgt}.o" )
  if ! nm "${tgt}.o" | grep -qE "^[0-9a-f]+ [A-Za-z] ${tgt}$"; then
    echo "  EMBED FAILED for $f (symbol ${tgt} not defined)" >&2
    exit 1
  fi
  echo "  embedded $f -> ${tgt}"
}
embed v67_payload.bin         v67_payload_bin
embed assets.sha256           assets_sha256_bin
embed booter_ucode_dbg.bin    booter_ucode_dbg
embed booter_ucode_prod.bin   booter_ucode_prod
embed gsp_rm_boot_dbg.bin     gsp_rm_boot_dbg
embed fwsec_50hx_prod.bin     fwsec_50hx_prod_bin
embed fwsec_50hx_dbg.bin      fwsec_50hx_dbg_bin
embed sec2_ucode_vbios_49.bin sec2_ucode_vbios_49
embed sec2_ucode_vbios_89.bin sec2_ucode_vbios_89
embed bl_gsp_tu102.bin        gsp_bl_tu102

OBJS="$OBJ sha256.o v67_payload_bin.o assets_sha256_bin.o booter_ucode_dbg.o booter_ucode_prod.o \
gsp_rm_boot_dbg.o fwsec_50hx_prod_bin.o fwsec_50hx_dbg_bin.o \
sec2_ucode_vbios_49.o sec2_ucode_vbios_89.o gsp_bl_tu102.o"
if [ -n "$BENCH_BLOB" ]; then
  embed v67_payload_stagep.bin v67_payload_stagep_bin
  OBJS="$OBJS v67_payload_stagep_bin.o"
fi

echo "=== 3. link ==="
ld -nostdlib -znocombreloc -T "$EFI_LIB/elf_x86_64_efi.lds" -shared -Bsymbolic \
    "$EFI_LIB/crt0-efi-x86_64.o" $OBJS \
    -L"$EFI_LIB" -lgnuefi -lefi -o "$OUT" 2>&1 | tail -12

if [ ! -f "$OUT" ]; then
    echo "link failed" >&2
    exit 1
fi

echo "=== 4. convert ==="
# Upstream spells the output format `--target=efi-app-x86_64`, but in
# binutils >= 2.4x `--target` resolves to the -F long option ("set BOTH
# input and output"), so objcopy tries to READ the ELF as efi-app and
# fails with "file format not recognized". The correct spelling is -O
# with the input format stated explicitly. (This resolves the old
# "objcopy deviation" suspicion from 2026-10-25: it was a necessary
# toolchain fix, not a poisoned build. Verified on the bench,
# binutils 2.46, 2026-10-26.)
objcopy -I elf64-x86-64 \
    -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym \
    -j .reloc -j .rel -j .rela -j .rel.* -j .rela.* \
    -O efi-app-x86_64 "$OUT" "$EFIOUT" 2>&1 | tail -4
ls -la "$EFIOUT" && sha256sum "$EFIOUT" && echo BUILD_OK
