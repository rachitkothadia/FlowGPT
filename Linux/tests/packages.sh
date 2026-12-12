#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../dist"
dist="$PWD"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
# Ubuntu's AppArmor policy can reject user namespaces for unpacked Electron.
# Disable its restriction only on this disposable CI machine. Keep Chromium sandboxing on.
if [[ ${GITHUB_ACTIONS:-} == true ]] && sysctl -n kernel.apparmor_restrict_unprivileged_userns >/dev/null 2>&1; then
  sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0
fi
run_smoke() {
  local name="$1"
  shift
  local root="$tmp/$name"
  mkdir -p "$root/runtime"
  chmod 700 "$root/runtime"
  XDG_CONFIG_HOME="$root/config" XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" \
    XDG_STATE_HOME="$root/state" XDG_RUNTIME_DIR="$root/runtime" \
    XDG_SESSION_TYPE=x11 FLOWGPT_SMOKE_REPORT="$dist/$name.json" \
    timeout 70s dbus-run-session -- xvfb-run -a "$@" --ozone-platform=x11 --smoke-test
  test -f "$root/data/flowgpt/history.json"
}
chmod +x ./*.AppImage
APPIMAGE_EXTRACT_AND_RUN=1 run_smoke appimage ./*.AppImage
sudo apt-get install -y ./*.deb
test -f /usr/share/applications/flowgpt.desktop
run_smoke deb "$(command -v flowgpt)"
# Run the installed helper against a real, external GTK text provider.
helper='/opt/FlowGPT/resources/app.asar.unpacked/generated/insert'
export FLOWGPT_EDITOR_FIXTURE="$(realpath ../tests/editor.py)" FLOWGPT_INSERT_HELPER="$helper"
export FLOWGPT_EDITOR_VALUE="$tmp/gtk-value"
timeout 25s dbus-run-session -- xvfb-run -a bash -ec '
  export GTK_MODULES=atk-bridge NO_AT_BRIDGE=0
  openbox >/dev/null 2>&1 &
  compositor=$!
  for n in {1..30}; do xprop -root _NET_SUPPORTING_WM_CHECK | grep -q "window id" && break; sleep .1; done
  /usr/bin/python3 "$FLOWGPT_EDITOR_FIXTURE" &
  editor=$!
  trap "kill $editor $compositor 2>/dev/null || true" EXIT
  xdotool search --sync --onlyvisible --name "^FlowGPT test editor$" windowactivate --sync
  for n in {1..30}; do
    token=$("$FLOWGPT_INSERT_HELPER" capture "$$") && break
    sleep .2
  done
  test "${#token}" -eq 64 || { echo "No focused writable GTK field was found"; exit 1; }
  printf "नमस्ते 🌱" | "$FLOWGPT_INSERT_HELPER" insert "$$" "$token"
  test "$(cat "$FLOWGPT_EDITOR_VALUE")" = "Before नमस्ते 🌱 after" || { echo "GTK text insertion did not match"; exit 1; }
  if printf "duplicate" | "$FLOWGPT_INSERT_HELPER" insert "$$" "$token"; then exit 1; fi
'

sudo apt-get purge -y flowgpt
test ! -e /usr/share/applications/flowgpt.desktop
test -f "$tmp/deb/data/flowgpt/history.json"
# Exercise the RPM database and installed payload without mixing distro dependency managers.
sudo rpm -i --nodeps ./*.rpm
run_smoke rpm "$(command -v flowgpt)"
sudo rpm -e --nodeps flowgpt
if rpm -q flowgpt; then exit 1; fi
test -f "$tmp/rpm/data/flowgpt/history.json"
# Native Wayland Chromium startup lifecycle under a real headless Weston compositor.
root="$tmp/wayland"
mkdir -p "$root/runtime"
chmod 700 "$root/runtime"
export XDG_CONFIG_HOME="$root/config" XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache"
export XDG_STATE_HOME="$root/state" XDG_RUNTIME_DIR="$root/runtime" XDG_SESSION_TYPE=wayland
export FLOWGPT_SMOKE_REPORT="$dist/wayland.json" APPIMAGE_EXTRACT_AND_RUN=1 WAYLAND_DISPLAY=wayland-flow
export FLOWGPT_APPIMAGE
FLOWGPT_APPIMAGE="$(realpath ./*.AppImage)"
timeout 85s dbus-run-session -- bash -ec '
  weston --backend=headless-backend.so --socket="$WAYLAND_DISPLAY" --idle-time=0 > "$XDG_RUNTIME_DIR/weston.log" 2>&1 &
  compositor=$!
  trap "kill $compositor" EXIT
  for n in {1..80}; do [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break; sleep .1; done
  test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
  "$FLOWGPT_APPIMAGE" --ozone-platform=wayland --smoke-test
'
sha256sum ./*.AppImage ./*.deb ./*.rpm > SHA256SUMS.txt
