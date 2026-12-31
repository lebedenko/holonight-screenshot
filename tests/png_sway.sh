#!/bin/sh
# Run a command with a private headless compositor from build/m17.
set -eu
export XDG_RUNTIME_DIR=$(mktemp -d "$PWD/runtime.XXXXXX")
export XDG_CONFIG_HOME="$XDG_RUNTIME_DIR/config" XDG_STATE_HOME="$XDG_RUNTIME_DIR/state"
export XDG_CURRENT_DESKTOP=sway WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=$1
export QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software
export QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_RULES="*.warning=true;default.info=true"
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK
shift
cat > "$XDG_RUNTIME_DIR/sway.conf" <<'CONFIG'
default_border none
for_window [title=HEADLESS-2] move to output HEADLESS-2
for_window [title=HEADLESS-1] move to output HEADLESS-1
for_window [app_id="holonight-screenshot"] floating enable
output HEADLESS-1 mode 3840x2160 pos 0 0
CONFIG
if [ "$WLR_HEADLESS_OUTPUTS" = 2 ]; then
  cat >> "$XDG_RUNTIME_DIR/sway.conf" <<'CONFIG'
output HEADLESS-1 mode 1920x1080 pos 0 0
output HEADLESS-2 mode 3840x2160 pos 1920 0 scale 2
CONFIG
fi
sway -c "$XDG_RUNTIME_DIR/sway.conf" > "$XDG_RUNTIME_DIR/log" 2>&1 &
pid=$!
trap 'kill "$pid" || true' EXIT
sleep 1
export WAYLAND_DISPLAY=$(basename "$(find "$XDG_RUNTIME_DIR" -type s -name 'wayland-*' | head -1)")
export SWAYSOCK=$(find "$XDG_RUNTIME_DIR" -type s -name 'sway-ipc.*.sock' | head -1)
wlr-randr
"$@"
