#!/usr/bin/env bash
# Build the LooperCloud VST3 locally.
#
#   ./scripts/build_plugin.sh            # VSTGUI editor ON (needs X11/cairo/pango dev libs on Linux)
#   LOOPCLOUD_HEADLESS=1 ./scripts/build_plugin.sh   # audio-only, no editor
#
# Uses a local VST3 SDK checkout if VST3_SDK_PATH is set, otherwise
# CMake FetchContent clones it (including submodules) automatically.
set -euo pipefail

cd "$(dirname "$0")/.."

# CMake + Ninja via a venv when they are not on PATH (PyPI only).
if ! command -v cmake >/dev/null 2>&1 || ! command -v ninja >/dev/null 2>&1; then
  echo "cmake/ninja not found — installing into .venv-build …"
  python3 -m venv .venv-build
  .venv-build/bin/pip install -q cmake ninja
  export PATH="$PWD/.venv-build/bin:$PATH"
fi

GUI_ON=ON
if [ "${LOOPCLOUD_HEADLESS:-0}" = "1" ]; then
  GUI_ON=OFF
fi

ARGS=(-S plugin -B plugin/build -G Ninja -DCMAKE_BUILD_TYPE=Release
      -DLOOPCLOUD_ENABLE_VSTGUI="$GUI_ON")
if [ -n "${VST3_SDK_PATH:-}" ]; then
  ARGS+=(-DVST3_SDK_PATH="$VST3_SDK_PATH")
fi

cmake "${ARGS[@]}"
cmake --build plugin/build -j"$(nproc 2>/dev/null || echo 2)"

if [ -x plugin/build/bin/Release/validator ]; then
  echo "Running the Steinberg validator…"
  plugin/build/bin/Release/validator plugin/build/VST3/Release/loopercloud.vst3
fi

echo
echo "Built: plugin/build/VST3/Release/loopercloud.vst3"
echo "DAW plugin folders: ~/.vst3 (Linux) · C:\\Program Files\\Common Files\\VST3 (Windows)"
