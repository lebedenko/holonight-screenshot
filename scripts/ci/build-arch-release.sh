#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

if [[ $# != 2 ]]; then
  echo "Usage: $0 <release-input-directory> <new-output-directory>" >&2
  exit 2
fi

input=$(realpath -- "$1")
archives=("$input"/holonight-screenshot-*.tar.gz)
[[ -f "$input/PKGBUILD" && ${#archives[@]} == 1 && -f "${archives[0]}" ]]
output=$(realpath -m -- "$2")
mkdir -- "$output"
boot_log="$output/arch-vm-boot.log"

script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
vm_dir=$(mktemp -d)
vm_pid=
cleanup() {
  if [[ -n "$vm_pid" ]]; then
    kill "$vm_pid" 2>/dev/null || true
    wait "$vm_pid" || true
  fi
  rm -rf -- "$vm_dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

image_url=https://fastly.mirror.pkgbuild.com/images/latest/Arch-Linux-x86_64-cloudimg.qcow2
if [[ -n ${ARCH_VM_IMAGE:-} ]]; then
  image=$(realpath -- "$ARCH_VM_IMAGE")
  signature="$image.sig"
else
  image="$vm_dir/arch.qcow2"
  signature="$image.sig"
  curl --fail --silent --show-error --location --http1.1 --retry 3 --retry-all-errors \
    --output "$image" "$image_url"
  curl --fail --silent --show-error --location --retry 3 --output "$signature" "$image_url.sig"
fi

# Trust only the release key published by the archlinux/arch-boxes project.
mkdir -m 700 "$vm_dir/gnupg"
gpg --homedir "$vm_dir/gnupg" --dearmor --output "$vm_dir/arch-boxes.gpg" \
  "$script_dir/arch-boxes-signing-key.asc"
gpgv --homedir "$vm_dir/gnupg" --keyring "$vm_dir/arch-boxes.gpg" "$signature" "$image"

qemu-img create -q -f qcow2 -F qcow2 -b "$image" "$vm_dir/build.qcow2" 24G
ssh-keygen -q -t ed25519 -N '' -C release-client -f "$vm_dir/client"
ssh-keygen -q -t ed25519 -N '' -C release-guest -f "$vm_dir/host"
port=${ARCH_VM_SSH_PORT:-2222}
printf '[127.0.0.1]:%s %s\n' "$port" "$(cat "$vm_dir/host.pub")" > "$vm_dir/known_hosts"
cat > "$vm_dir/user-data" <<CLOUD_CONFIG
#cloud-config
users:
  - name: builder
    shell: /bin/bash
    sudo: ALL=(ALL) NOPASSWD:ALL
    ssh_authorized_keys:
      - $(cat "$vm_dir/client.pub")
ssh_pwauth: false
ssh_keys:
  ed25519_private: |
$(sed 's/^/    /' "$vm_dir/host")
  ed25519_public: $(cat "$vm_dir/host.pub")
CLOUD_CONFIG
printf 'instance-id: holonight-release\nlocal-hostname: holonight-release\n' > "$vm_dir/meta-data"
xorriso -as mkisofs -quiet -V cidata -J -r -o "$vm_dir/seed.iso" \
  "$vm_dir/user-data" "$vm_dir/meta-data"

accel=(-accel tcg -cpu max)
if [[ ${ARCH_VM_FORCE_TCG:-0} != 1 && -r /dev/kvm && -w /dev/kvm ]]; then
  accel=(-machine accel=kvm:tcg -cpu max)
fi
jobs=${ARCH_VM_JOBS:-4}
echo "Starting Arch VM. Serial console and QEMU diagnostics are in $boot_log"
qemu-system-x86_64 "${accel[@]}" -smp "$jobs" -m 5G \
  -device virtio-rng-pci \
  -drive "file=$vm_dir/build.qcow2,if=virtio,format=qcow2" \
  -drive "file=$vm_dir/seed.iso,media=cdrom,readonly=on,format=raw" \
  -netdev "user,id=net0,hostfwd=tcp:127.0.0.1:$port-:22" -device virtio-net-pci,netdev=net0 \
  -display none -monitor none -serial stdio > "$boot_log" 2>&1 &
vm_pid=$!

ssh_options=(-o BatchMode=yes -o ConnectTimeout=5 -o StrictHostKeyChecking=yes
  -o "UserKnownHostsFile=$vm_dir/known_hosts" -o IdentitiesOnly=yes -i "$vm_dir/client")
guest=builder@127.0.0.1
deadline=$((SECONDS + 600))
until ssh "${ssh_options[@]}" -p "$port" "$guest" true >/dev/null 2>&1; do
  if ! kill -0 "$vm_pid" 2>/dev/null || ((SECONDS >= deadline)); then
    tail -n 80 "$boot_log" >&2
    echo "Arch VM did not become reachable over SSH" >&2
    exit 1
  fi
  sleep 3
done

ssh "${ssh_options[@]}" -p "$port" "$guest" 'cloud-init status --wait && mkdir release'
scp "${ssh_options[@]}" -P "$port" "$input/PKGBUILD" "${archives[0]}" "$guest:release/"
ssh "${ssh_options[@]}" -p "$port" "$guest" bash -s <<'GUEST'
set -euo pipefail
sudo pacman -Syu --needed --noconfirm base-devel
export CMAKE_BUILD_PARALLEL_LEVEL
CMAKE_BUILD_PARALLEL_LEVEL=$(nproc)
cd release
makepkg --cleanbuild --force --syncdeps --noconfirm
GUEST

scp "${ssh_options[@]}" -P "$port" "$guest:release/holonight-screenshot-*.pkg.tar.zst" "$output/"
cp -- "${archives[0]}" "$output/"
(cd "$output" && sha256sum holonight-screenshot-*.pkg.tar.zst holonight-screenshot-*.tar.gz > SHA256SUMS)
