#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
set -euo pipefail
[[ $# == 3 ]] || { echo 'Usage: package-trial.sh ENGINE_BUILD UI_BUILD OUTPUT_DIRECTORY' >&2; exit 2; }
repo=$(cd -- "$(dirname -- "$0")/../.." && pwd)
output=$(realpath -m -- "$3")
[[ ! -e "$output" ]] || { echo 'Output already exists' >&2; exit 1; }
mkdir -p -- "$output"
python3 "$repo/experiments/grid-ui/make_package.py" --engine-build "$1" --ui-build "$2" --output "$output/grid-package"
cp "$repo/install-grid.sh" "$repo/restore-grid.sh" "$output/"
cp "$repo/experiments/grid-ui/grid_installer.py" "$output/"
cp "$repo/experiments/grid-ui/TRIAL.zh-TW.md" "$output/README.zh-TW.md"
cp -r "$repo/LICENSES" "$output/"
cp "$repo/data/standard-dictionary/Copyright" "$output/LICENSES/SCOWL-Copyright.txt"
mkdir "$output/source"
cp "$repo/experiments/grid-ui/renderer.patch" "$repo/experiments/grid-ui/mixedgridlayout.h" "$repo/experiments/grid-ui/build-renderer.sh" "$repo/experiments/grid-ui/README.md" "$output/source/"
revision=${GITHUB_SHA:-}
[[ -n "$revision" ]] || revision=$(git -C "$repo" rev-parse HEAD)
[[ $revision =~ ^[0-9a-f]{40}$ ]] || { echo 'Invalid source revision' >&2; exit 1; }
printf '%s\n' "Engine: https://github.com/shung1209/fcitx5-mixed-chewing/tree/$revision" 'Renderer: https://github.com/fcitx/fcitx5/tree/373a3ad4983ac07054d6ce3967a59c356af942ec' > "$output/SOURCE.txt"
