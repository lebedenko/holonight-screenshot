#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 || ( $# == 2 && $2 != --runtime-only ) ]]; then
  echo "Usage: $0 <asset-directory> [--runtime-only]" >&2
  exit 2
fi
assets=$(realpath -- "$1")
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
(cd "$assets" && sha256sum -c SHA256SUMS)

image=$(<"$root/scripts/ci/image.txt")
docker run --rm --network none -v "$assets:/assets:ro" \
  -v "$root/scripts/ci/check_qt_dependencies.py:/check_qt_dependencies.py:ro" \
  --entrypoint python3 "$image" /check_qt_dependencies.py /assets

runtime_image=docker.io/library/archlinux@sha256:3c64b538588416593f69a1aebd2f2ec0f2541b29159f32556fa7def2167147a0
docker run --rm --platform linux/amd64 -v "$assets:/assets:ro" \
  -v "$root/scripts/ci/check-release-runtime.sh:/check-release-runtime.sh:ro" \
  --entrypoint bash "$runtime_image" /check-release-runtime.sh
if [[ $# == 2 ]]; then
  exit 0
fi

# shellcheck disable=SC2016
docker run --rm -v "$assets:/assets:ro" --entrypoint bash "$image" -euc '
  printf "%s\n" "Server = https://geo.mirror.pkgbuild.com/\$repo/os/\$arch" > /etc/pacman.d/mirrorlist
  pacman-key --init
  pacman -Syu --noconfirm archlinux-keyring grim wl-clipboard
  pacman -U --noconfirm /assets/*.pkg.tar.zst
  desktop-file-validate /usr/share/applications/org.holonight.{Screenshot,ColorPicker}.desktop
  QT_QPA_PLATFORM=offscreen holonight-screenshot --version
  mkdir /tmp/consumer
  tar -xzf /assets/holonight-screenshot-*.tar.gz -C /tmp/consumer --strip-components=1
  cmake --preset dev -S /tmp/consumer -B /tmp/consumer/build -DSCREENSHOT_USE_INSTALLED_CAPTURE=ON
  cmake --build /tmp/consumer/build
  QT_QPA_PLATFORM=offscreen ctest --test-dir /tmp/consumer/build --output-on-failure --no-tests=error
'
# shellcheck disable=SC2016
docker run --rm --network none -v "$assets:/assets:ro" --entrypoint bash "$image" -euc '
  useradd --create-home screenshot-test
  runuser -u screenshot-test -- bash -euc '"'"'
    cd "$HOME"
    tar -xzf /assets/holonight-screenshot-*.tar.gz
    cd holonight-screenshot-*
    scripts/install.sh
    scripts/install.sh
    QT_QPA_PLATFORM=offscreen "$HOME/.local/bin/holonight-screenshot" --version
    test -x "$HOME/.local/bin/holonight-color-picker"
    desktop-file-validate "$HOME"/.local/share/applications/*.desktop
    mkdir "$HOME/failing-build"
    printf "%s\n" "#!/bin/sh" "exit 42" > "$HOME/failing-build/cmake"
    chmod +x "$HOME/failing-build/cmake"
    if PATH="$HOME/failing-build:$PATH" scripts/install.sh; then exit 1; fi
    test -x "$HOME/.local/bin/holonight-screenshot"
    printf "\n# Local edit\n" >> "$HOME/.local/share/applications/org.holonight.Screenshot.desktop"
    scripts/install.sh --uninstall
    grep -q "Local edit" "$HOME/.local/share/applications/org.holonight.Screenshot.desktop"
    test ! -e "$HOME/.local/bin/holonight-screenshot"
    touch "$HOME/.local/bin/holonight-screenshot"
    if scripts/install.sh; then exit 1; fi
    test -f "$HOME/.local/bin/holonight-screenshot"
  '"'"'
'
