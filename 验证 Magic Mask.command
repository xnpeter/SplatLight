#!/bin/bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")" && pwd)"
kind="${1:-dynamic}"
case "$kind" in static|dynamic) ;; *) echo "Usage: $0 [static|dynamic]"; exit 2 ;; esac
project_file="$project_root/artifacts/magic-mask/validation/cook-$kind.splatlight"
if [[ ! -f "$project_file" ]]; then
  echo "验证素材尚未生成，请查看 docs/MAGIC_MASK_PROTOTYPE.md。"
  exit 1
fi
app_path="$project_root/dist/SplatLight.app"
if [[ ! -d "$app_path" ]]; then app_path="$project_root/build/app/SplatLight.app"; fi
open -n -a "$app_path" --args "$project_file"
