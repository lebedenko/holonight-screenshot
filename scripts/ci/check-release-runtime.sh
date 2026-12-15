#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

fail() {
  echo "$*" >&2
  exit 1
}

if [[ ${1:-} == --session ]]; then
  cd "$HOME"
  export XDG_RUNTIME_DIR="$HOME/runtime" XDG_CURRENT_DESKTOP=sway
  export WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman
  export QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software
  mkdir -m 700 "$XDG_RUNTIME_DIR"
  printf '%s\n' 'xwayland disable' 'output * mode --custom 800x600' > sway.conf

  sway --debug --config sway.conf > sway.log 2>&1 &
  sway_pid=$!
  launcher_pid=
  # shellcheck disable=SC2317,SC2329 # Invoked by the EXIT trap.
  cleanup() {
    local status=$?
    if (( status != 0 )); then
      for log in sway.log launcher.log capture.log outputs.json tree.json png.log; do
        if [[ -f $log ]]; then
          printf '\n--- %s ---\n' "$log" >&2
          cat "$log" >&2
        fi
      done
    fi
    if [[ -n $launcher_pid ]]; then
      kill "$launcher_pid" 2>/dev/null || true
    fi
    kill "$sway_pid" 2>/dev/null || true
  }
  trap 'cleanup' EXIT

  shopt -s nullglob
  ready=0
  deadline=$((SECONDS + 15))
  while (( SECONDS < deadline )); do
    ipc=("$XDG_RUNTIME_DIR"/sway-ipc.*.sock)
    wayland=("$XDG_RUNTIME_DIR"/wayland-*)
    if [[ ${#ipc[@]} == 1 && -S ${wayland[0]:-} ]]; then
      export SWAYSOCK="${ipc[0]}" WAYLAND_DISPLAY="${wayland[0]##*/}"
      if timeout 2s swaymsg -r -t get_outputs > outputs.json 2>/dev/null &&
        jq -e '[.[] | select(.active)] | length == 1 and
          (.[0].rect | .width == 800 and .height == 600)' outputs.json >/dev/null; then
        ready=1
        break
      fi
    fi
    kill -0 "$sway_pid" 2>/dev/null || fail "Headless Sway exited"
    sleep .1
  done
  (( ready )) || fail "Sway did not report one active 800 x 600 output"

  /usr/bin/holonight-screenshot > launcher.log 2>&1 &
  launcher_pid=$!
  mapped=0
  deadline=$((SECONDS + 15))
  while (( SECONDS < deadline )); do
    if timeout 2s swaymsg -r -t get_tree > tree.json 2>/dev/null &&
      jq -e --argjson pid "$launcher_pid" 'any(.. | objects;
        .pid == $pid and .app_id == "org.holonight.Screenshot" and .visible == true and
        .name == "HoloNight Screenshot")' tree.json >/dev/null; then
      mapped=1
      break
    fi
    kill -0 "$launcher_pid" 2>/dev/null || fail "Installed Screenshot launcher exited"
    sleep .1
  done
  (( mapped )) || fail "Sway did not report a mapped Screenshot launcher"

  timeout -k 2s 30s /usr/bin/holonight-screenshot --target screen --output screen.png > capture.log 2>&1
  timeout 10s magick +ping screen.png -format '%m %w %h' info: > png.log 2>&1
  [[ $(<png.log) == "PNG 800 600" ]] || fail "Expected an 800 x 600 PNG"
  echo "Installed Screenshot launcher mapped and screen capture passed PNG validation (800 x 600)"
  exit 0
fi

printf '%s\n' "Server = https://geo.mirror.pkgbuild.com/\$repo/os/\$arch" > /etc/pacman.d/mirrorlist
pacman-key --init
pacman -Syu --noconfirm archlinux-keyring sway wlr-randr jq imagemagick dbus ttf-dejavu
for package in tomlplusplus base-devel cmake ninja pkgconf gcc clang make; do
  if pacman -Q "$package" 2>/dev/null; then
    fail "Unexpected package in runtime fixture: $package"
  fi
done

pacman -U --noconfirm /assets/*.pkg.tar.zst
icon=/usr/share/icons/hicolor/scalable/apps/holonight-color-picker.svg
capture_version=/usr/lib/cmake/HolonightScreenshot/HolonightScreenshotConfigVersion.cmake
for path in "$icon" "$capture_version"; do
  [[ -s $path ]] || fail "Pacman did not install $path"
done
missing=0
for app in holonight-screenshot holonight-color-picker; do
  if ! deps=$(ldd "/usr/bin/$app" 2>&1) || [[ $deps == *"not found"* ]]; then
    printf 'Unresolved shared libraries for /usr/bin/%s\n%s\n' "$app" "$deps" >&2
    missing=1
  fi
done
(( missing == 0 )) || exit 1
pacman -Q tomlplusplus

# Arch's Sway can carry CAP_SYS_NICE, which the container does not grant.
if [[ -n $(getcap /usr/bin/sway) ]]; then
  setcap -r /usr/bin/sway
fi
useradd --create-home screenshot-test
runuser -u screenshot-test -- timeout -k 5s 90s dbus-run-session -- bash "$0" --session

touch /usr/bin/unrelated-release-test
pacman -R --noconfirm holonight-screenshot
for path in /usr/bin/holonight-{screenshot,color-picker} /usr/share/applications/org.holonight.{Screenshot,ColorPicker}.desktop \
    "$icon" "$capture_version"; do
  [[ ! -e $path && ! -L $path ]] || fail "Pacman left installed path: $path"
done
test -f /usr/bin/unrelated-release-test
