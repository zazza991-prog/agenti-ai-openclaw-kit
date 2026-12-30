#!/usr/bin/env bash
set -Eeuo pipefail

export DISPLAY=:99

PROFILE="/data/chromium"
LOCK="/tmp/.X99-lock"
SOCKET="/tmp/.X11-unix/X99"

mkdir -p "$PROFILE" /tmp/.X11-unix

PIDS=()

cleanup() {
    trap - EXIT TERM INT

    for pid in "${PIDS[@]}"; do
        kill "$pid" 2>/dev/null || true
    done

    wait 2>/dev/null || true
}

trap cleanup EXIT
trap 'exit 143' TERM
trap 'exit 130' INT

echo "[agente] Starting browser environment"

# Check for an existing X server before removing stale locks.
if [ -e "$LOCK" ] || [ -S "$SOCKET" ]; then
    if [ -L "$SOCKET" ] || [ -S "$SOCKET" ]; then
        if python3 -c '
import socket
s = socket.socket(socket.AF_UNIX)
s.settimeout(1)
s.connect("/tmp/.X11-unix/X99")
s.close()
' 2>/dev/null; then
            echo "[agente] Display :99 is already active"
            exit 1
        fi
    fi

    echo "[agente] Removing stale X11 locks"
    rm -f "$LOCK" "$SOCKET"
fi

# Start Xvfb.
Xvfb :99 -screen 0 1600x900x24 -nolisten tcp &
XVFB_PID=$!
PIDS+=("$XVFB_PID")

# Wait until the X11 socket accepts connections.
READY=0

for i in $(seq 1 30); do
    if ! kill -0 "$XVFB_PID" 2>/dev/null; then
        echo "[agente] Xvfb exited unexpectedly"
        exit 1
    fi

    if python3 -c '
import socket
s = socket.socket(socket.AF_UNIX)
s.settimeout(1)
s.connect("/tmp/.X11-unix/X99")
s.close()
' 2>/dev/null; then
        READY=1
        break
    fi

    sleep 0.2
done

if [ "$READY" -ne 1 ]; then
    echo "[agente] Xvfb failed to become ready"
    exit 1
fi

echo "[agente] Xvfb ready"

# Remove stale Chromium profile locks only if they belong
# to a previous container instance.
if [ -L "$PROFILE/SingletonLock" ]; then
    LOCK_TARGET=$(readlink "$PROFILE/SingletonLock")

    CURRENT_HOST=$(hostname)

    case "$LOCK_TARGET" in
        "$CURRENT_HOST"-*)
            echo "[agente] Chromium profile lock belongs to this container"
            ;;
        *)
            echo "[agente] Removing stale Chromium profile locks"
            rm -f \
                "$PROFILE/SingletonLock" \
                "$PROFILE/SingletonSocket" \
                "$PROFILE/SingletonCookie"
            ;;
    esac
fi

# Start window manager.
openbox &
PIDS+=("$!")

# Start VNC server.
x11vnc \
    -display :99 \
    -localhost \
    -forever \
    -shared \
    -nopw \
    -rfbport 5900 &
PIDS+=("$!")

# Start noVNC.
websockify \
    --web=/usr/share/novnc \
    0.0.0.0:6080 \
    localhost:5900 &
PIDS+=("$!")

# Start CDP proxy.
python3 /usr/local/bin/cdp-proxy.py &
PIDS+=("$!")

echo "[agente] Starting Chromium"

chromium \
    --user-data-dir="$PROFILE" \
    --remote-debugging-port=9223 \
    --remote-debugging-address=127.0.0.1 \
    --remote-allow-origins='*' \
    --no-first-run \
    --no-default-browser-check \
    --disable-dev-shm-usage \
    --disable-gpu \
    --no-sandbox \
    about:blank &

CHROMIUM_PID=$!
PIDS+=("$CHROMIUM_PID")

wait "$CHROMIUM_PID"
