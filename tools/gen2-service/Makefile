# SPDX-License-Identifier: GPL-2.0-only
# userspace companion of claim-90hx/ (same style discipline: tabs, build
# clean under -Wall -Wextra -Werror). Not a kernel module — Stage K runs
# from systemd, no DKMS.
CC ?= cc
CFLAGS ?= -O2 -g
WARN := -Wall -Wextra -Werror -std=gnu11

all: gen2-kick

gen2-kick: gen2-kick.c ../../common/gen2_policy.h ../../common/cmp50hx_regs.h
	$(CC) $(CFLAGS) $(WARN) -o $@ $<

# Fully offline: fake sysfs tree, no GPU, no root, no network.
test: gen2-kick
	./tests/run-tests.sh

install: gen2-kick
	install -D -m 0755 gen2-kick $(DESTDIR)/usr/local/bin/gen2-kick
	install -D -m 0644 gen2-kick.service $(DESTDIR)/etc/systemd/system/gen2-kick.service
	install -D -m 0644 RUNBOOK-M1.md $(DESTDIR)/usr/local/share/gen2-service/RUNBOOK-M1.md

uninstall:
	rm -f $(DESTDIR)/usr/local/bin/gen2-kick
	rm -f $(DESTDIR)/etc/systemd/system/gen2-kick.service
	rm -f $(DESTDIR)/usr/local/share/gen2-service/RUNBOOK-M1.md

clean:
	rm -f gen2-kick

.PHONY: all test install uninstall clean
