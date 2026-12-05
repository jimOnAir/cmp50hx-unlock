#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Build a fake sysfs PCI tree for the gen2-kick mock harness. No GPU, no
# root: the tool runs unchanged with GEN2_SYSFS_ROOT pointed at the tree
# (sysfs is plain files; mmap of a regular file behaves like mmap of
# resource0 for our offsets).
#
# Layout (mirrors the kernel's so realpath() parent-walk works):
#   <dir>/devices/pci0000:00/<bridge>/{config,resource0,...}
#   <dir>/devices/pci0000:00/<bridge>/<gpu>/{config,resource0,...}
#   <dir>/bus/pci/devices/<gpu>      -> ../../../devices/pci0000:00/<bridge>/<gpu>
#   <dir>/bus/pci/devices/<bridge>   -> ../../../devices/pci0000:00/<bridge>
#
# Config-space layout: PCIe capability at 0x40 (cap+0x0c LNKCAP,
# cap+0x10 LNKCTL, cap+0x12 LNKSTA, cap+0x30 LNKCTL2 — per linux
# pci_regs.h: LNKCAP2 is 0x2c, LNKCTL2 is 0x30, matching
# verify/retrain_gen2.py CAP_EXP+30, NOT pwner's CAP_EXP+2c which lands
# on LNKCAP2). The harness watcher scripts use the same fixed offsets;
# gen2-kick discovers the capability by walking 0x34 like on real
# hardware.
#
# Usage: mkfake.sh --dir DIR [options]
#   --dir DIR            tree root (created; must not exist)
#   --no-gpu             omit the 10de:1e09 device (absent-device case)
#   --policy-ok          all 8 Stage-P words at the expected (open) values
#   --gate-open          only 0x8e1b0 at 0xffffffff (Stage-P still locked)
#   --stagep OFF VAL     override one BAR0 word (hex)
#   --kick VAL           initial 0x8872c value
#   --gpu-lnkcap VAL --gpu-lnksta VAL --gpu-lnkctl2 VAL
#   --bridge-lnkcap VAL  --bridge-lnksta VAL  (defaults: Gen1 x16, TLS
#   2.5GT, SLS 1)
set -eu

DIR=""
GPU=0000:04:00.0
BRIDGE=0000:00:1c.0
NO_GPU=0

# Stock CMP 50HX cold-boot impression: gate closed, policy locked (every
# Stage-P expectation deliberately violated somewhere).
GATE=0x00000000
P_8841C=0x00003000   # bits 12|14 set, 11|13 clear: wrong side
P_8E120=0x00000005   # != 0
P_8E110=0x00000000   # != 1
P_88610=0x00001000   # bit 12 set, bit 0 clear
P_8C2C0=0x00000004   # DIS_G2 chicken still closed
P_8C040=0x00040000   # MAX_RATE = 1 (Gen1)
P_8C1C0=0x00000000   # PL_LINK_RATE wrong
KICK=0x00000000

GPU_LNKCAP=0x00010001   # SLS = 1 (2.5 GT/s only)
GPU_LNKSTA=0x00000101   # Gen1 x16
GPU_LNKCTL2=0x00000001  # TLS = 2.5 GT/s
BR_LNKCAP=0x00010001
BR_LNKSTA=0x00000101
BR_LNKCTL2=0x00000001

while [ $# -gt 0 ]; do
	case "$1" in
	--dir) DIR=$2; shift 2 ;;
	--no-gpu) NO_GPU=1; shift ;;
	--policy-ok)
		GATE=0xffffffff
		P_8841C=0x00002800   # bits 11|13 set, 12|14 clear
		P_8E120=0x00000000
		P_8E110=0x00000001
		P_88610=0x00000001   # bit 12 clear, bit 0 set
		P_8C2C0=0x00000000
		P_8C040=0x00080000   # MAX_RATE = 2
		P_8C1C0=0x00040000   # PL_LINK_RATE Gen2
		shift ;;
	--gate-open) GATE=0xffffffff; shift ;;
	--stagep)
		off=$(( $2 )); val=$3; shift 3
		if   [ "$off" -eq $((0x8e1b0)) ]; then GATE=$val
		elif [ "$off" -eq $((0x8841c)) ]; then P_8841C=$val
		elif [ "$off" -eq $((0x8e120)) ]; then P_8E120=$val
		elif [ "$off" -eq $((0x8e110)) ]; then P_8E110=$val
		elif [ "$off" -eq $((0x88610)) ]; then P_88610=$val
		elif [ "$off" -eq $((0x8c2c0)) ]; then P_8C2C0=$val
		elif [ "$off" -eq $((0x8c040)) ]; then P_8C040=$val
		elif [ "$off" -eq $((0x8c1c0)) ]; then P_8C1C0=$val
		else echo "mkfake: unknown stagep offset $val" >&2; exit 2
		fi ;;
	--kick) KICK=$2; shift 2 ;;
	--gpu-lnkcap) GPU_LNKCAP=$2; shift 2 ;;
	--gpu-lnksta) GPU_LNKSTA=$2; shift 2 ;;
	--gpu-lnkctl2) GPU_LNKCTL2=$2; shift 2 ;;
	--bridge-lnkcap) BR_LNKCAP=$2; shift 2 ;;
	--bridge-lnksta) BR_LNKSTA=$2; shift 2 ;;
	*) echo "mkfake: unknown flag $1" >&2; exit 2 ;;
	esac
done

[ -n "$DIR" ] || { echo "mkfake: --dir required" >&2; exit 2; }
[ ! -e "$DIR" ] || { echo "mkfake: $DIR exists" >&2; exit 2; }

put8() { # file off val
	printf '%b' "\\0$(printf '%03o' $(( $3 & 0xff )))" |
		dd of="$1" bs=1 seek="$2" count=1 conv=notrunc status=none
}
put16() {
	put8 "$1" "$2" "$3"
	put8 "$1" $(( $2 + 1 )) $(( $3 >> 8 ))
}
put32() {
	put16 "$1" "$2" $(( $3 & 0xffff ))
	put16 "$1" $(( $2 + 2 )) $(( $3 >> 16 ))
}

mk_config() { # path vendor device lnkcap lnkctl lnksta lnkctl2
	local f=$1 v=$2 d=$3 cap=$4 ctl=$5 sta=$6 ctl2=$7
	dd if=/dev/zero of="$f" bs=256 count=1 status=none
	put16 "$f" 0 "$v"
	put16 "$f" 2 "$d"
	put8 "$f" $((0x34)) 0x40 # capability list head
	put8 "$f" $((0x40)) 0x10 # PCI_CAP_ID_EXP
	put8 "$f" $((0x41)) 0x00 # end of list
	put32 "$f" $((0x40 + 0x0c)) "$cap"
	put16 "$f" $((0x40 + 0x10)) "$ctl"
	put16 "$f" $((0x40 + 0x12)) "$sta"
	put16 "$f" $((0x40 + 0x30)) "$ctl2"
}

mk_resource0() { # path
	local f=$1
	truncate -s $((0x90000)) "$f"
	put32 "$f" $((0x8e1b0)) "$GATE"
	put32 "$f" $((0x8841c)) "$P_8841C"
	put32 "$f" $((0x8e120)) "$P_8E120"
	put32 "$f" $((0x8e110)) "$P_8E110"
	put32 "$f" $((0x88610)) "$P_88610"
	put32 "$f" $((0x8c2c0)) "$P_8C2C0"
	put32 "$f" $((0x8c040)) "$P_8C040"
	put32 "$f" $((0x8c1c0)) "$P_8C1C0"
	put32 "$f" $((0x8872c)) "$KICK"
}

mkdir -p "$DIR/bus/pci/devices" "$DIR/devices/pci0000:00/$BRIDGE"

# upstream bridge (Intel-class, so the ID filter must ignore it)
mk_config "$DIR/devices/pci0000:00/$BRIDGE/config" \
	0x8086 0x1901 "$BR_LNKCAP" 0x0000 "$BR_LNKSTA" "$BR_LNKCTL2"
truncate -s $((0x10000)) "$DIR/devices/pci0000:00/$BRIDGE/resource0"
printf '0x8086\n' > "$DIR/devices/pci0000:00/$BRIDGE/vendor"
printf '0x1901\n' > "$DIR/devices/pci0000:00/$BRIDGE/device"
printf '0x060400\n' > "$DIR/devices/pci0000:00/$BRIDGE/class"
printf '1\n' > "$DIR/devices/pci0000:00/$BRIDGE/enable"
ln -s "../../../devices/pci0000:00/$BRIDGE" "$DIR/bus/pci/devices/$BRIDGE"

# noise device: another NVIDIA function that is NOT 1e09
NOISE=0000:05:00.1
mkdir -p "$DIR/devices/pci0000:00/$BRIDGE/$NOISE"
mk_config "$DIR/devices/pci0000:00/$BRIDGE/$NOISE/config" \
	0x10de 0x10f8 0x00000000 0x0000 0x0000 0x0000
printf '0x10de\n' > "$DIR/devices/pci0000:00/$BRIDGE/$NOISE/vendor"
printf '0x10f8\n' > "$DIR/devices/pci0000:00/$BRIDGE/$NOISE/device"
printf '0x040300\n' > "$DIR/devices/pci0000:00/$BRIDGE/$NOISE/class"
ln -s "../../../devices/pci0000:00/$BRIDGE/$NOISE" "$DIR/bus/pci/devices/$NOISE"

# the CMP 50HX
if [ "$NO_GPU" -eq 0 ]; then
	mkdir -p "$DIR/devices/pci0000:00/$BRIDGE/$GPU"
	mk_config "$DIR/devices/pci0000:00/$BRIDGE/$GPU/config" \
		0x10de 0x1e09 "$GPU_LNKCAP" 0x0000 "$GPU_LNKSTA" "$GPU_LNKCTL2"
	mk_resource0 "$DIR/devices/pci0000:00/$BRIDGE/$GPU/resource0"
	printf '0x10de\n' > "$DIR/devices/pci0000:00/$BRIDGE/$GPU/vendor"
	printf '0x1e09\n' > "$DIR/devices/pci0000:00/$BRIDGE/$GPU/device"
	printf '0x030200\n' > "$DIR/devices/pci0000:00/$BRIDGE/$GPU/class"
	printf '1\n' > "$DIR/devices/pci0000:00/$BRIDGE/$GPU/enable"
	ln -s "../../../devices/pci0000:00/$BRIDGE/$GPU" \
		"$DIR/bus/pci/devices/$GPU"
fi

echo "$DIR"
