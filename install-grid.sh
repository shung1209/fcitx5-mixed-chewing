#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
installer="$project_dir/experiments/grid-ui/grid_installer.py"
[[ -f "$installer" ]] || installer="$project_dir/grid_installer.py"
args=()
[[ -z "${DESTDIR:-}" ]] || args+=(--root "$DESTDIR")
exec python3 "$installer" install --bundle "$project_dir/grid-package" "${args[@]}" "$@"
