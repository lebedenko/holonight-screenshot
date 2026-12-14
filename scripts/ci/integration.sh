#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

prefix="$PWD/build/stage"
cmake --preset release -DCMAKE_INSTALL_PREFIX="$prefix"
cmake --build --preset release
cmake --install build/release

desktop-file-validate \
  "$prefix/share/applications/org.holonight.Screenshot.desktop" \
  "$prefix/share/applications/org.holonight.ColorPicker.desktop"

cmake --preset dev -B build/installed-consumer \
  -DSCREENSHOT_USE_INSTALLED_CAPTURE=ON -DCMAKE_PREFIX_PATH="$prefix"
cmake --build build/installed-consumer
LD_LIBRARY_PATH="$prefix/lib" ctest --test-dir build/installed-consumer --output-on-failure --no-tests=error

export LD_LIBRARY_PATH="$prefix/lib"
"$prefix/bin/holonight-screenshot" --help
picker="$prefix/bin/holonight-color-picker"
test -x "$picker"
dependencies=$(ldd "$picker")
printf '%s\n' "$dependencies"
if [[ "$dependencies" == *'not found'* ]]; then
  exit 1
fi
