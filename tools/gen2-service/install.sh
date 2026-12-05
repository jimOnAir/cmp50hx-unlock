#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
#
# Install fragment for the CMP 50HX Gen2 finisher service (Stage K).
# Designed to be run standalone on a bench box OR folded into the
# tools/build-deb.sh packaging later (it only touches DESTDIR-visible
# files plus the systemctl enable, which packaging would defer to
# postinst anyway). modprobe-independent: no driver patches.
#
# Usage:
#   sudo ./install.sh             # install + daemon-reload + enable
#   DESTDIR=/some/root ./install.sh --no-enable   # packaging style
set -eu

here=$(cd "$(dirname "$0")" && pwd)
DESTDIR=${DESTDIR:-}
ENABLE=1

for arg in "$@"; do
	case "$arg" in
	--no-enable) ENABLE=0 ;;
	*) echo "install.sh: unknown argument $arg" >&2; exit 2 ;;
	esac
done

# Build (-Wall -Wextra -Werror) then install through the Makefile so the
# tested artifact and the installed artifact are the same bytes.
make -C "$here"
make -C "$here" install DESTDIR="$DESTDIR"

if [ -z "$DESTDIR" ] && [ "$ENABLE" -eq 1 ]; then
	[ "$(id -u)" -eq 0 ] || { echo "need root to enable the unit" >&2; exit 1; }
	systemctl daemon-reload
	systemctl enable gen2-kick.service
	echo "gen2-kick.service enabled; inspect one run with:"
	echo "  systemctl start gen2-kick && journalctl -u gen2-kick -b"
fi
