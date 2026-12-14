#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Build an isolated SDK; never installs/restarts the system input method.
set -euo pipefail
[[ $# -ge 1 ]] || { echo "Usage: $0 /path/to/build-directory [extra CMake options]" >&2; exit 2; }
mkdir -p -- "$1"
build_root=$(cd -- "$1" && pwd)
shift
checkout() {
  local url=$1 revision=$2 destination=$3 ref=$4
  if [[ ! -d "$destination/.git" ]]; then
    [[ ! -e "$destination" ]] || { echo "Refusing existing non-Git directory: $destination" >&2; exit 1; }
    git clone --depth 1 --branch "$ref" "$url" "$destination"
  fi
  [[ $(git -C "$destination" rev-parse HEAD) == "$revision" ]] || { echo 'Unexpected dependency revision' >&2; exit 1; }
  git -C "$destination" diff --exit-code
  git -C "$destination" diff --cached --exit-code
}
checkout https://github.com/fmtlib/fmt.git a33701196adfad74917046096bf5a2aa0ab0bb50 "$build_root/fmt" 9.1.0
checkout https://github.com/fcitx/fcitx5.git 8274ece8224c78d338b5773f8a035b2b8eeb80a3 "$build_root/fcitx5" 5.1.7
prefix="$build_root/prefix"
cmake -S "$build_root/fmt" -B "$build_root/fmt-build" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DFMT_TEST=OFF -DFMT_DOC=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON
cmake --build "$build_root/fmt-build" -j2
cmake --install "$build_root/fmt-build"
cmake -S "$build_root/fcitx5" -B "$build_root/build" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$prefix${CMAKE_PREFIX_PATH:+;$CMAKE_PREFIX_PATH}" \
  -Dfmt_DIR="$prefix/lib/cmake/fmt" -DCMAKE_CXX_FLAGS='-include cstdint -include ctime' \
  -DENABLE_X11=OFF -DENABLE_WAYLAND=OFF -DENABLE_DBUS=OFF -DENABLE_SERVER=OFF \
  -DENABLE_KEYBOARD=OFF -DENABLE_LIBUUID=OFF -DENABLE_TEST=OFF -DENABLE_ENCHANT=OFF -DENABLE_EMOJI=OFF "$@"
cmake --build "$build_root/build" --target Fcitx5Core Fcitx5Config testfrontend testim -j2
cmake --install "$build_root/build/src/lib"
cmake --install "$build_root/build/src/modules" --component Devel
cmake --install "$build_root/build/testing/testfrontend"
cmake --install "$build_root/build/testing/testim"
printf 'Fcitx 5.1.7 SDK: %s\nPass -DCMAKE_PREFIX_PATH=%s when building mixed-chewing.\n' "$prefix" "$prefix"
