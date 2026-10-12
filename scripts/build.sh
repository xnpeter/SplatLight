#!/bin/bash
set -euo pipefail
project_root="$(cd "$(dirname "$0")/.." && pwd)"
qt_arguments=()
if [[ -d "$project_root/build/deps/qtshadertools/lib/cmake/Qt6ShaderTools" ]]; then
  qt_arguments+=("-DQt6ShaderTools_DIR=$project_root/build/deps/qtshadertools/lib/cmake/Qt6ShaderTools")
  qt_arguments+=("-DQt6ShaderToolsTools_DIR=$project_root/build/deps/qtshadertools/lib/cmake/Qt6ShaderToolsTools")
fi
cmake -S "$project_root" -B "$project_root/build/app" -DCMAKE_BUILD_TYPE=Release "${qt_arguments[@]}"
cmake --build "$project_root/build/app" --parallel 8
ctest --test-dir "$project_root/build/app" --output-on-failure
