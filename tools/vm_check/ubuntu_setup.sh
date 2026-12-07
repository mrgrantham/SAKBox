#!/usr/bin/env bash
# Sets up an Ubuntu 24.04 ARM64 VM for check.py, as root (check.py ubuntu
# --setup runs it): the compilers and packages the Linux check's Docker
# images have, Bazelisk, a headless Chrome for the web smoke test, and a
# desktop that logs in by itself on X11 and never blanks, for the tests that
# open a window. Running it again is harmless.
#
# Usage: ubuntu_setup.sh USER (the VM's desktop user)
set -euo pipefail
user="$1"

# GCC 14 and Clang 19 with GCC 14's standard library, as the Docker images
# have (Clang 19, not Ubuntu's default 18: libstdc++ 14 has std::expected
# only for a Clang that reports full C++20 concepts, 19 on); the X11, Mesa,
# Vulkan and ALSA packages the top-level README's Linux notes list; Python
# for the repo's tools; rsync to copy the checkout; and systemd's time sync
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq g++-14 clang-19 libstdc++-14-dev \
  libxinerama-dev libxrandr-dev libxcursor-dev libxi-dev \
  libglu1-mesa-dev libgl1-mesa-dev libegl1-mesa-dev libasound2-dev \
  libvulkan1 mesa-vulkan-drivers \
  python3 git curl ca-certificates rsync systemd-timesyncd >/dev/null

# Keep the clock right with NTP (it was off: Parallels sets the clock as the
# VM resumes, but not always after a long suspend, and the VM was once 25
# days behind)
timedatectl set-ntp true

# Bazelisk, which runs the Bazel version in .bazelversion. Downloaded beside
# it and moved into place, which works while it's running; prlctl exec's
# root has umask 077, so it's made runnable by everyone.
curl -fsSL -o /usr/local/bin/bazelisk.new \
  "https://github.com/bazelbuild/bazelisk/releases/download/v1.25.0/bazelisk-linux-$(dpkg --print-architecture)"
chmod 755 /usr/local/bin/bazelisk.new
mv /usr/local/bin/bazelisk.new /usr/local/bin/bazelisk

# Chrome for Testing's headless browser, chrome-headless-shell, for the web
# smoke test (//tools/web:web_smoke), which finds it on the PATH: Google
# Chrome has no Linux ARM64 build, and Ubuntu's chromium is a snap, kept
# from the hidden folders Bazel's tests run in. The version playwright-core
# (tools/web/package.json) is made for, with the libraries Playwright lists
# for Chromium on Ubuntu 24.04.
chrome=159.0.8154.6
chrome_dir=/opt/chrome-headless-shell-$chrome
apt-get install -y -qq unzip \
  libasound2t64 libatk-bridge2.0-0t64 libatk1.0-0t64 libatspi2.0-0t64 libcairo2 \
  libcups2t64 libdbus-1-3 libdrm2 libgbm1 libglib2.0-0t64 libnspr4 libnss3 \
  libpango-1.0-0 libx11-6 libxcb1 libxcomposite1 libxdamage1 libxext6 libxfixes3 \
  libxkbcommon0 libxrandr2 >/dev/null
if [ ! -x "$chrome_dir/chrome-headless-shell-linux-arm64/chrome-headless-shell" ]; then
  curl -fsSL -o /tmp/chrome-headless-shell.zip \
    "https://storage.googleapis.com/chrome-for-testing-public/$chrome/linux-arm64/chrome-headless-shell-linux-arm64.zip"
  echo "e1262e9f4f244c441dcb54aa0e9abe4cf7b266ab02dc666fd975bd55aba9b3dc  /tmp/chrome-headless-shell.zip" |
    sha256sum -c --quiet
  unzip -q -o /tmp/chrome-headless-shell.zip -d "$chrome_dir"
  rm /tmp/chrome-headless-shell.zip
  # (readable by the desktop's user: prlctl exec's umask is 077)
  chmod -R a+rX "$chrome_dir"
fi
ln -sf "$chrome_dir/chrome-headless-shell-linux-arm64/chrome-headless-shell" \
  /usr/local/bin/chrome-headless-shell

# Log the desktop user in at boot, on X11 (Ubuntu's default is Wayland), so
# windows can open with no one at the VM
conf=/etc/gdm3/custom.conf
if ! grep -q "^AutomaticLogin=$user" "$conf"; then
  sed -i "s/^\[daemon\]/[daemon]\nAutomaticLoginEnable=true\nAutomaticLogin=$user\nWaylandEnable=false/" "$conf"
  echo "Restart the VM once for the automatic login to take effect."
fi
# Never blank the screen (GNOME's default is after 15 idle minutes), so a
# window opened in a test or for a screenshot is seen, from its session
# (check.py runs this with the user logged in)
uid=$(id -u "$user")
sudo -u "$user" DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$uid/bus" \
  gsettings set org.gnome.desktop.session idle-delay 0
sudo -u "$user" DISPLAY=:0 XAUTHORITY="/run/user/$uid/gdm/Xauthority" xset dpms force on
echo "Set up."
