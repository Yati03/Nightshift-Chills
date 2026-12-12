#!/bin/bash
# Rebuilds the Nightshift dev environment on Ubuntu 24.04 (WSL2).
# Prereqs (manual): QNX account + free license; QNX SDP 8.0 installed to ~/qnx800, updated to 8.0.6.
set -e
sudo add-apt-repository -y universe
sudo apt update
sudo apt install -y qemu-system-x86 qemu-utils bridge-utils libvirt-daemon-system libvirt-clients net-tools
sudo usermod -aG kvm "$USER"          # needed for KVM; restart WSL afterwards (wsl --shutdown)
[ -f ~/.ssh/id_ed25519 ] || ssh-keygen -q -t ed25519 -N '' -f ~/.ssh/id_ed25519
grep -q qnxsdp-env ~/.bashrc || echo 'source ~/qnx800/qnxsdp-env.sh > /dev/null' >> ~/.bashrc
source ~/qnx800/qnxsdp-env.sh
mkdir -p ~/qnxvm && cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 \
  --ssh-ident=$HOME/.ssh/id_ed25519.pub --sshd-pregen=yes \
  --data-size=4096 --data-inodes=200000 --build
[ -d ~/oss ] || git clone https://github.com/openqnx/oss ~/oss
printf 'root=%s\nversion=8.0.6\n' "$HOME/qnx800" > ~/oss/.sdp
echo "Next: mkqnximage --run (in ~/qnxvm), then ~/oss/scripts/target-bootstrap <ip>, then on target: apk add nodejs npm"
