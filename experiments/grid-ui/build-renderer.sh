#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
set -euo pipefail
[[ $# -ge 1 ]] || { echo "Usage: $0 /path/to/isolated-build-directory [extra CMake options]" >&2; exit 2; }
experiment_dir=$(cd -- "$(dirname -- "$0")" && pwd)
mkdir -p -- "$1"
build_root=$(cd -- "$1" && pwd)
shift
revision=8274ece8224c78d338b5773f8a035b2b8eeb80a3
source_dir="$build_root/fcitx5"
# Fmt 9 is header-only in this renderer and is also available in Ubuntu 24.04.
# A pinned local SDK avoids accidentally picking the build host's newer fmt.
helper="$experiment_dir/../../tools/build_fcitx_baseline.sh"
[[ -f "$helper" ]] || helper="$experiment_dir/build_fcitx_baseline.sh"
if [[ -n "${MIXED_FCITX_BASELINE_SDK:-}" ]]; then
  sdk_prefix=$(cd -- "$MIXED_FCITX_BASELINE_SDK" && pwd)
  grep -Fq 'set(PACKAGE_VERSION "5.1.7")' "$sdk_prefix/lib/cmake/Fcitx5Core/Fcitx5CoreConfigVersion.cmake"
else
  bash "$helper" "$build_root/sdk" "$@"
  sdk_prefix="$build_root/sdk/prefix"
fi
if [[ ! -d "$source_dir/.git" ]]; then
  [[ ! -e "$source_dir" ]] || { echo 'Refusing an existing non-Git source directory' >&2; exit 1; }
  git clone --depth 1 --branch 5.1.7 https://github.com/fcitx/fcitx5.git "$source_dir"
fi
[[ $(git -C "$source_dir" rev-parse HEAD) == "$revision" ]] || { echo 'Unexpected source revision; use a fresh build directory' >&2; exit 1; }
patch="$experiment_dir/renderer-5.1.7.patch"
if git -C "$source_dir" apply --check "$patch"; then
  git -C "$source_dir" apply "$patch"
elif ! git -C "$source_dir" apply --reverse --check "$patch"; then
  echo 'Source differs from the supported patch; refusing to overwrite it' >&2; exit 1
fi
cp -- "$experiment_dir/mixedgridgeometry.h" "$source_dir/src/ui/classic/"
cmake -S "$source_dir" -B "$build_root/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
  -DCMAKE_SKIP_RPATH=ON -DCMAKE_PREFIX_PATH="$sdk_prefix${CMAKE_PREFIX_PATH:+;$CMAKE_PREFIX_PATH}" \
  -Dfmt_DIR="$sdk_prefix/lib/cmake/fmt" -DCMAKE_CXX_FLAGS='-include cstdint -include ctime' \
  -DENABLE_TEST=OFF -DENABLE_SERVER=OFF -DENABLE_ENCHANT=OFF -DENABLE_EMOJI=OFF "$@"
cmake --build "$build_root/build" --target mixedgridui mixedgridui.conf.in-fmt -j2
mkdir -p "$build_root/stage/usr/lib/fcitx5" "$build_root/stage/usr/share/fcitx5/addon"
DESTDIR="$build_root/stage" cmake --install "$build_root/build/src/ui/classic" --component Unspecified
cp "$build_root/build/src/ui/classic/mixedgridui.conf" "$build_root/stage/usr/share/fcitx5/addon/"
printf 'Built isolated 5.1.7-compatible UI: %s\nNo system files installed or input methods restarted.\n' "$build_root/stage"
