# stagep — host face of common/gen2_policy.h (drift gates + payload emit)
CC ?= cc
WARN := -Wall -Wextra -Werror -std=gnu11

stagep: stagep.c ../../common/gen2_policy.h ../../common/cmp50hx_regs.h
	$(CC) -O2 -g $(WARN) -o $@ $<

# Full module verification, no hardware:
#  1. golden selftest (invariants + run #9/#10 named vectors)
#  2. projection equality: canonical header dump == shipped gen2-kick binary
#  3. lineage: every GEN2_CTX_PATCH row still present in patch 04 text
test: stagep ../gen2-service/gen2-kick
	@fail=0; \
	echo "== stagep golden =="; \
	./stagep golden || fail=1; \
	echo "== stagep feat-ontology (exhaustive vs historical EFI logic) =="; \
	./stagep feat || fail=1; \
	echo "== dump drift (header vs shipped kick binary) =="; \
	if diff <(./stagep dump) <(../gen2-service/gen2-kick --dump-words); then \
		echo "[ OK ] projections identical"; \
	else \
		echo "[FAIL] header and compiled gen2-kick tables diverge"; fail=1; \
	fi; \
	echo "== patch-04 lineage =="; \
	./stagep check-patch ../../patches/cmp50hx/04-cmp50-pcie-gen2.patch || fail=1; \
	exit $$fail

clean:
	rm -f stagep

.PHONY: test clean
