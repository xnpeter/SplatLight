#!/bin/bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$project_root/dist"
ditto "$project_root/build/app/SplatLight.app" "$project_root/dist/SplatLight.app"
macdeployqt "$project_root/dist/SplatLight.app" -always-overwrite
codesign --force --deep --sign - "$project_root/dist/SplatLight.app"
