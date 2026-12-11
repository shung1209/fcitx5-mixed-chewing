#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
installer="$project_dir/tools/linux_bundle_installer.py"
[[ -f "$installer" ]] || installer="$project_dir/linux_bundle_installer.py"
args=()
[[ -z "${DESTDIR:-}" ]] || args+=(--root "$DESTDIR")
exec python3 "$installer" install --bundle "$project_dir/package" "${args[@]}" "$@"
