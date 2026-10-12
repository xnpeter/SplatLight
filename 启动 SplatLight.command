#!/bin/bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")" && pwd)"
app_path="$project_root/dist/SplatLight.app"
if [[ ! -d "$app_path" ]]; then app_path="$project_root/build/app/SplatLight.app"; fi
open -a "$app_path" --args "$project_root/web_renderer/data/cook_spinach_web_sh0_2m_opt.ply"
