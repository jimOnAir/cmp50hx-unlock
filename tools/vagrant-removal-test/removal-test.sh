#!/bin/bash
# removal-test.sh — end-to-end re-verification of cmp50hx-unlock install ->
# remove -> purge hygiene on a stock Ubuntu VM, replicating the exact
# llm2 2026-12-05 debris set (legacy apt pin, bench-era sbin/lib files,
# grub fallback fragment, orphan NVIDIA module) and asserting gap 9/10/11.
set -u
K="$(uname -r)"
FAILED=0
ok()   { echo "PASS_: $*"; }
bad()  { echo "FAIL_: $*"; FAILED=1; }
export DEBIAN_FRONTEND=noninteractive

echo "== deps"
apt-get update -qq >/dev/null 2>&1
apt-get install -y -qq dkms build-essential patch kmod pciutils python3 mokutil efibootmgr initramfs-tools linux-headers-generic >/dev/null 2>&1
for c in dkms lsinitramfs efibootmgr mokutil kmod; do
  command -v "$c" >/dev/null 2>&1 || bad "dependency missing after install: $c"
done
(( FAILED == 0 )) && ok "deps present (kernel $K)" || { echo "RESULT: VAGRANT_REMOVAL_RED (deps)"; exit 1; }

echo "== install deb under test (uploaded by Vagrantfile as to-install.deb)"
dpkg -i /home/vagrant/to-install.deb >/tmp/inst.log 2>&1
apt-get -f install -y >>/tmp/inst.log 2>&1
grep -q "PASS_CMP50HX_UNLOCK_DEB" /tmp/inst.log && ok "deb configured (summary PASS)" || { bad "deb install (hard stop)"; tail -20 /tmp/inst.log; echo "RESULT: VAGRANT_REMOVAL_RED (install)"; exit 1; }

echo "== guard proof: stock nvidia blocked WHILE installed"
cand=$(LC_ALL=C apt-cache policy nvidia-dkms-550 2>/dev/null | awk '/Candidate:/{print $2}')
[[ "$cand" == "(none)" ]] && ok "stock candidate hidden by our pin ($cand)" || bad "pin did not block stock: $cand"
[[ -e /etc/apt/preferences.d/cmp50hx-unlock ]] && ok "own pin file present" || bad "own pin missing"

echo "== plant llm2-era debris (legacy pin + bench files + grub fragment)"
touch /etc/apt/preferences.d/cmp-unlock-nvidia
mkdir -p /usr/local/sbin /usr/lib/cmp50hx-unlock /etc/grub.d
touch /usr/local/sbin/50hx-boot /usr/local/sbin/gpu-unwedge.sh \
      /usr/lib/cmp50hx-unlock/90hx-solo.sh
# real menuentry so the post-purge grub.cfg assertion is meaningful
cat > /etc/grub.d/40_custom_unlock_fallback <<'EOF'
#!/bin/sh
cat <<EOG
menuentry 'cmp unlock fallback' { echo fallback; }
EOG
EOF
chmod +x /etc/grub.d/40_custom_unlock_fallback
grub-mkconfig -o /boot/grub/grub.cfg >/dev/null 2>&1 || true
# Positive control (hunt: test-harness): the post-purge check is negative-only,
# so without proof the entry was ever planted it passes vacuously.
grep -q "cmp unlock fallback" /boot/grub/grub.cfg && ok "grub fallback entry planted (positive control)" || bad "grub-mkconfig did not plant the fallback entry"

echo "== remove (dkms teardown)"
apt-get remove -y cmp50hx-unlock >/tmp/remove.log 2>&1
[[ $? -eq 0 ]] && ok "remove rc=0" || { bad "remove rc != 0"; tail -5 /tmp/remove.log; }

echo "== plant orphan module files (old-generation leftover simulation)"
# two kernels — flat backup dirs would collide (gap 12: llm2 had the same
# .ko.zst name under several kernels)
FAKE_K="6.9.0-test-orphan-kernel"
mkdir -p "/lib/modules/${K}/updates/dkms" "/lib/modules/${FAKE_K}/updates/dkms"
printf 'fake-ko'  > "/lib/modules/${K}/updates/dkms/nvidia.ko.zst"
printf 'fake-ko2' > "/lib/modules/${FAKE_K}/updates/dkms/nvidia.ko.zst"

echo "== purge (gap 9/10/11 sweeps must fire)"
apt-get purge -y cmp50hx-unlock >/tmp/purge.log 2>&1
tail -15 /tmp/purge.log

echo "== assertions"
for f in /etc/apt/preferences.d/cmp50hx-unlock /etc/apt/preferences.d/cmp-unlock-nvidia \
         /usr/local/sbin/50hx-boot /usr/local/sbin/gpu-unwedge.sh \
         /usr/lib/cmp50hx-unlock/90hx-solo.sh /etc/grub.d/40_custom_unlock_fallback \
         "/lib/modules/${K}/updates/dkms/nvidia.ko.zst" \
         "/lib/modules/${FAKE_K}/updates/dkms/nvidia.ko.zst"; do
  [[ -e "$f" ]] && bad "survivor: $f" || ok "gone: $f"
done
orph=$(ls -d /root/cmp50hx-unlock-orphan-modules-* 2>/dev/null | tail -1)
left=$(ls -d /root/cmp50hx-unlock-purge-leftovers-* 2>/dev/null | tail -1)
[[ -n "$orph" && -e "$orph/${K}/nvidia.ko.zst" ]] && ok "orphan (${K}) preserved in $orph" || bad "orphan backup missing for ${K}"
[[ -n "$orph" && -e "$orph/${FAKE_K}/nvidia.ko.zst" ]] && ok "orphan (${FAKE_K}) preserved (gap-12 per-kernel dirs, no collision)" || bad "second-kernel orphan lost (flat backup collision?)"
[[ -n "$left" && -e "$left/50hx-boot" ]] && ok "bench files preserved in $left" || bad "leftover backup missing"
grep -qE "removed stale lineage apt pin" /tmp/remove.log /tmp/purge.log && ok "gap-9 log line present (remove|purge)" || bad "gap-9 log line missing"
grep -q "swept bench-era file" /tmp/purge.log && ok "gap-11 log line present" || bad "gap-11 log line missing"

echo "== post-purge: full package footprint gone (conffiles, units, dkms tree, initrd, grub.cfg)"
surv=$(ls /etc/modprobe.d/ 2>/dev/null | grep -E "cmp-unlock|gpu-unlock|cmp50hx|rtd3-keep" || true)
[[ -z "$surv" ]] && ok "no cmp*/gpu-unlock modprobe.d conffiles" || bad "modprobe.d survivors: $surv"
surv=$(ls /etc/systemd/system/ /etc/systemd/system/*.wants/ 2>/dev/null | grep -E "cmp50hx|cmp90hx|cmp-idle|cmp-governor|cmp-unlock" || true)
[[ -z "$surv" ]] && ok "no cmp* systemd units or wants symlinks" || bad "systemd survivors: $surv"
surv=$(ls -d /var/lib/dkms/* 2>/dev/null | grep -E "cmp50hx|nvidia|gpu-unlock" || true)
[[ -z "$surv" ]] && ok "no cmp*/nvidia/gpu-unlock dkms trees" || bad "dkms survivors: $surv"
if [[ -e "/boot/initrd.img-${K}" ]]; then
  if iram="$(lsinitramfs "/boot/initrd.img-${K}" 2>/dev/null)"; then
    grep -q "updates/dkms/nvidia" <<<"$iram" && bad "nvidia module still baked in /boot/initrd.img-${K}" || ok "regenerated initrd carries no nvidia module"
  else
    bad "lsinitramfs failed on initrd.img-${K} — content unchecked, cannot PASS this leg"
  fi
else
  ok "no initrd for ${K} (skip initrd content check)"
fi
if [[ -e /boot/grub/grub.cfg ]]; then
  grep -qi "cmp unlock fallback" /boot/grub/grub.cfg && bad "fallback menuentry still in generated grub.cfg" || ok "grub.cfg regenerated without fallback entry"
else
  ok "no /boot/grub/grub.cfg (skip grub entry check)"
fi

echo "== post-purge: stock nvidia candidates visible again"
cand2=$(LC_ALL=C apt-cache policy nvidia-dkms-550 2>/dev/null | awk '/Candidate:/{print $2}')
[[ "$cand2" != "(none)" && -n "$cand2" ]] && ok "unblocked (candidate $cand2)" || bad "still blocked after purge"
modinfo -F version nvidia >/dev/null 2>&1 && bad "a kernel nvidia module still resolves!" || ok "no nvidia module on disk (driverless, as expected)"

echo "== post-purge package truly forgotten (local deb: apt forgets the name — rc 100 expected)"
apt-get purge -y cmp50hx-unlock >/tmp/purge2.log 2>&1; p2=$?
[[ $p2 -eq 0 || $p2 -eq 100 ]] && ok "second purge rc=$p2 (0=idempotent, 100=forgotten name — both fine)" || bad "unexpected second purge rc=$p2"

echo "RESULT: $([[ $FAILED -eq 0 ]] && echo VAGRANT_REMOVAL_GREEN || echo VAGRANT_REMOVAL_RED)"
exit $FAILED
