#!/bin/bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$project_root/dist"
ditto "$project_root/build/app/SplatLight.app" "$project_root/dist/SplatLight.app"
mkdir -p "$project_root/dist/SplatLight.app/Contents/Resources/magic_mask"
cp "$project_root"/tools/magic_mask/*.py "$project_root"/tools/magic_mask/requirements.txt "$project_root/dist/SplatLight.app/Contents/Resources/magic_mask/"
macdeployqt "$project_root/dist/SplatLight.app" -always-overwrite
codesign --force --deep --sign - "$project_root/dist/SplatLight.app"
