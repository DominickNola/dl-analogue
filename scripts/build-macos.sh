#!/usr/bin/env bash
set -euo pipefail

# Build DL Analogue VST3, AU, and Standalone on macOS (Apple Silicon / Universal)
# and install directly into ~/Library/Audio/Plug-Ins/ for Ableton Live.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-macos"

echo "==> Configuring DL Analogue (Release, Universal arm64 + x86_64)..."
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DDL_ANALOGUE_COPY_PLUGIN=ON \
  -DDL_ANALOGUE_BUILD_TESTS=ON

echo "==> Building VST3, AU, Standalone, and DSP tests..."
cmake --build "${BUILD_DIR}" --config Release -j "$(sysctl -n hw.ncpu)"

echo "==> Running C++20 DSP physics unit tests..."
ctest --test-dir "${BUILD_DIR}" --output-on-failure

echo ""
echo "Done! Installed to:"
echo "  VST3: ~/Library/Audio/Plug-Ins/VST3/DL Analogue.vst3"
echo "  AU:   ~/Library/Audio/Plug-Ins/Components/DL Analogue.component"
echo "Rescan plug-ins in Ableton Live and drop 'DL Analogue' onto your Master or Mix Bus!"
