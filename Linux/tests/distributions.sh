#!/usr/bin/env bash
set -euo pipefail
flavor="$1"
case "$flavor" in
  debian|mint)
    if [[ "$flavor" == mint ]]; then
      apt-cache policy mintsystem
      test -f /etc/apt/sources.list.d/official-package-repositories.list || grep -Rqs packages.linuxmint.com /etc/apt
    fi
    apt-get update -qq
    audio_package=libasound2
    if [[ "$flavor" == mint ]]; then audio_package=libasound2t64; fi
    apt-get install -y -qq dbus-x11 xvfb xauth libgtk-3-0 libnss3 "$audio_package" libgbm1 libnotify4 xdg-utils passwd
    if [[ "$flavor" == mint ]]; then
      apt-cache show mintsystem | sed -n '1,6p'
      apt-cache show mintsystem | grep "^Package: mintsystem$" >/dev/null
    fi
    apt-get install -y /packages/*.deb
    executable="$(command -v flowgpt)"
    ;;
  fedora)
    dnf install -y dbus-x11 xorg-x11-server-Xvfb xauth gtk3 nss alsa-lib mesa-libgbm libnotify xdg-utils shadow-utils
    dnf install -y /packages/*.rpm
    executable="$(command -v flowgpt)"
    ;;
  arch)
    pacman -Syu --noconfirm --needed dbus xorg-server-xvfb xorg-xauth gtk3 nss alsa-lib mesa libnotify xdg-utils shadow
    executable="$(find /packages -maxdepth 1 -name '*.AppImage' -print -quit)"
    export APPIMAGE_EXTRACT_AND_RUN=1
    ;;
  *) exit 2 ;;
esac
useradd --create-home --shell /bin/bash flowcheck
profile=/home/flowcheck
install -d -o flowcheck -g flowcheck -m 700 "$profile/runtime"
if [[ "$flavor" != arch ]]; then
  # The container's namespace probe can succeed while Chromium's sandbox
  # initialization cannot. Use the bundled SUID sandbox in this disposable test.
  chown root:root /opt/FlowGPT/chrome-sandbox
  chmod 4755 /opt/FlowGPT/chrome-sandbox
  stat -c 'Chromium sandbox: %U %a' /opt/FlowGPT/chrome-sandbox
fi
runuser -u flowcheck -- env XDG_SESSION_TYPE=x11 XDG_RUNTIME_DIR="$profile/runtime" \
  FLOWGPT_SMOKE_REPORT="$profile/report.json" timeout 80s dbus-run-session -- \
  xvfb-run -a "$executable" --ozone-platform=x11 --smoke-test
cat "$profile/report.json"
test -s "$profile/.local/share/flowgpt/history.json"
case "$flavor" in
  debian|mint) apt-get purge -y flowgpt ;;
  fedora) dnf remove -y flowgpt ;;
esac
if [[ "$flavor" != arch ]]; then
  ! command -v flowgpt
  test ! -f /usr/share/applications/flowgpt.desktop
fi
test -s "$profile/.local/share/flowgpt/history.json"
