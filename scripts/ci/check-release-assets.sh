#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
assets=$(realpath -- "$1")
root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
image=$(<"$root/scripts/ci/image.txt")
(cd "$assets" && sha256sum -c SHA256SUMS)
# shellcheck disable=SC2016
docker run --rm -v "$assets:/assets:ro" --entrypoint bash "$image" -euc '
  printf "%s\n" "Server = https://geo.mirror.pkgbuild.com/\$repo/os/\$arch" > /etc/pacman.d/mirrorlist
  pacman-key --init
  pacman -Syu --noconfirm archlinux-keyring grim wl-clipboard
  pacman -U --noconfirm /assets/*.pkg.tar.zst
  desktop-file-validate /usr/share/applications/org.holonight.{Screenshot,ColorPicker}.desktop
  QT_QPA_PLATFORM=offscreen holonight-screenshot --version
  for app in holonight-screenshot holonight-color-picker; do
    deps=$(ldd "/usr/bin/$app")
    [[ $deps != *"not found"* ]]
  done
  mkdir /tmp/consumer
  tar -xzf /assets/holonight-screenshot-*.tar.gz -C /tmp/consumer --strip-components=1
  cmake --preset dev -S /tmp/consumer -B /tmp/consumer/build -DSCREENSHOT_USE_INSTALLED_CAPTURE=ON
  cmake --build /tmp/consumer/build
  QT_QPA_PLATFORM=offscreen ctest --test-dir /tmp/consumer/build --output-on-failure --no-tests=error
  touch /usr/bin/unrelated-release-test
  pacman -R --noconfirm holonight-screenshot
  test ! -e /usr/bin/holonight-screenshot
  test -e /usr/bin/unrelated-release-test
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
