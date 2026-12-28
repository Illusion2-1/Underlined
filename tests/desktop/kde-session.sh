#!/usr/bin/env bash
# Run only in a fresh virtual display and D-Bus session. No host service activation.
set -eu
work=$(mktemp -d)
export XDG_RUNTIME_DIR="$work" XDG_CONFIG_HOME="$work/config" XDG_CACHE_HOME="$work/cache"
export XDG_DATA_HOME="$work/data" HOME="$work" XDG_CURRENT_DESKTOP=KDE
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET DBUS_SESSION_BUS_ADDRESS OPENAI_API_KEY DEEPL_AUTH_KEY
trap 'rm -rf -- "$work"' EXIT
cat >"$work/bus.conf" <<'BUS'
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow send_destination="*"/>
    <allow receive_sender="*"/>
    <allow own="*"/>
  </policy>
</busconfig>
BUS
Xvfb -displayfd 1 -screen 0 1024x768x24 -nolisten tcp >"$work/display" &
xvfb=$!
trap 'kill "$xvfb" 2>/dev/null || true; wait "$xvfb" || true; rm -rf -- "$work"' EXIT
for i in {1..50}; do
    [ -s "$work/display" ] && break
    sleep 0.1
done
test -s "$work/display"
export DISPLAY=":$(cat "$work/display")" WAYLAND_DISPLAY=underlined-test QT_QPA_PLATFORM=wayland
export QT_QUICK_BACKEND=software QT_FORCE_STDERR_LOGGING=1
dbus-run-session --config-file="$work/bus.conf" -- bash -eu -c '
    kwin_wayland --x11-display "$DISPLAY" --no-lockscreen --no-kactivities --socket "$WAYLAND_DISPLAY" &
    kwin=$!
    trap "kill $kwin 2>/dev/null || true" EXIT
    for i in {1..60}; do
        [ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] && break
        sleep 0.1
    done
    test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
    "$1"
' bash "$1"
