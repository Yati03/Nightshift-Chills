#!/bin/bash
# Records the Ubuntu/QNX dev environment into env/. Never copies keys or ~/qnxvm/local.
set -e
cd "$(dirname "$0")/.."
source ~/qnx800/qnxsdp-env.sh > /dev/null
{
  echo "date: $(date -I)"
  grep PRETTY_NAME /etc/os-release
  echo "wsl kernel: $(uname -r)"
  echo "qemu: $(qemu-system-x86_64 --version | head -1)"
  echo "qcc: $(qcc -V 2>&1 | head -2 | tr '\n' ' ')"
  echo "QNX_HOST=$QNX_HOST"
  echo "QNX_TARGET=$QNX_TARGET"
  echo "openqnx/oss commit: $(git -C ~/oss rev-parse HEAD)"
  echo "oss .sdp: $(grep version ~/oss/.sdp)"
} > env/host-versions.txt
apt list --installed 2>/dev/null | grep -E 'qemu|libvirt|bridge-utils|net-tools|gitleaks' > env/apt-packages.txt
groups > env/groups.txt
IP=$(cd ~/qnxvm && mkqnximage --getip 2>/dev/null || true)
if [ -n "$IP" ]; then
  ssh root@$IP 'uname -a; . /data/oss/etc/oss-env.sh; node -v; apk info -v' > env/target-versions.txt
  ssh root@$IP 'cat ~/.profile' > env/target-profile.txt
fi
echo "Captured into env/. Review with: git diff env/"
