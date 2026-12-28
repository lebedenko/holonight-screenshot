#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
python3 scripts/test-quality.py
python3 scripts/ci/test_qt_dependencies.py
task format-check
task license-check
task test
python3 scripts/screenshot_quality.py tidy --build build/dev
cmake --build --preset dev --target qml-lint
