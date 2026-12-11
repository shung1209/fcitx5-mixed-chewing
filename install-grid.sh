#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# Compatibility entry point; complete bundles use the one installer.
if [[ -f "$project_dir/package/manifest.json" ]]; then
    exec bash "$project_dir/install.sh" "$@"
fi
installer="$project_dir/experiments/grid-ui/grid_installer.py"
[[ -f "$installer" ]] || installer="$project_dir/grid_installer.py"
args=()
[[ -z "${DESTDIR:-}" ]] || args+=(--root "$DESTDIR")
exec python3 "$installer" install --bundle "$project_dir/grid-package" "${args[@]}" "$@"
