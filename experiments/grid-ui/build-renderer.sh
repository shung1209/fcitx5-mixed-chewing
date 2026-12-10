#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
set -euo pipefail
if [[ $# -lt 1 ]]; then echo "Usage: $0 /path/to/isolated-build-directory" >&2; exit 2; fi
experiment_dir=$(cd -- "$(dirname -- "$0")" && pwd)
mkdir -p -- "$1"
build_root=$(cd -- "$1" && pwd)
shift
source_dir="$build_root/fcitx5"
revision=373a3ad4983ac07054d6ce3967a59c356af942ec
if [[ ! -d "$source_dir/.git" ]]; then
  git clone --no-checkout https://github.com/fcitx/fcitx5.git "$source_dir"
  git -C "$source_dir" checkout --detach "$revision"
fi
[[ $(git -C "$source_dir" rev-parse HEAD) == "$revision" ]] || { echo 'Unexpected source revision' >&2; exit 1; }
if git -C "$source_dir" apply --check "$experiment_dir/renderer.patch"; then
  git -C "$source_dir" apply "$experiment_dir/renderer.patch"
elif ! git -C "$source_dir" apply --reverse --check "$experiment_dir/renderer.patch"; then
  echo 'Source differs from the supported patch; refusing to overwrite it' >&2; exit 1
fi
cp -- "$experiment_dir/mixedgridlayout.h" "$source_dir/src/ui/classic/"
cmake -S "$source_dir" -B "$build_root/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_SKIP_INSTALL_RPATH=TRUE \
  -DUSE_SYSTEM_YOGA=ON -DUSE_SYSTEM_PLASMA_WAYLAND_PROTOCOLS=OFF \
  -DENABLE_TEST=OFF -DENABLE_TESTING_ADDONS=OFF -DENABLE_ENCHANT=OFF \
  -DENABLE_EMOJI=OFF -DBUILD_SPELL_DICT=OFF "$@"
cmake --build "$build_root/build" --target mixedgridui mixedgridui.conf.in-fmt -j2
mkdir -p "$build_root/stage/usr/lib/fcitx5" "$build_root/stage/usr/share/fcitx5/addon"
DESTDIR="$build_root/stage" cmake --install "$build_root/build/src/ui/classic" --component Unspecified
cp "$build_root/build/src/ui/classic/mixedgridui.conf" "$build_root/stage/usr/share/fcitx5/addon/"
printf 'Built isolated UI at %s\nNo files installed; no input method restarted.\n' "$build_root/stage"
