#!/bin/bash
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DMFR_BUILD_TESTS=OFF
cmake --build build --parallel
echo "VST3: build/MFRack_artefacts/Release/VST3  (copy to ~/.vst3)"
