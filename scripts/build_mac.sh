#!/bin/bash
# Needs Xcode, CMake and Git. Builds for Intel and Apple Silicon and installs into the user's plug-in folders.
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DMFR_BUILD_TESTS=OFF -DMFR_INSTALL=ON
cmake --build build --config Release --parallel
echo "Installed: ~/Library/Audio/Plug-Ins/VST3 and ~/Library/Audio/Plug-Ins/Components"
