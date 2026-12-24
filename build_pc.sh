#!/bin/sh
# VX Engine – budowanie na Linuksie (GLFW, OpenGL 3.3). Potrzebne: cmake, g++, git, pakiety X11/OpenGL (dev).
set -e
cd "$(dirname "$0")"
CONFIG=${1:-Release}
cmake -S . -B build-pc -DVXE_DESKTOP=ON -DCMAKE_BUILD_TYPE=$CONFIG
cmake --build build-pc --target vxengine vx vxpm --parallel "$(nproc)"
mkdir -p out/VXEngine
cp build-pc/vxengine build-pc/vx build-pc/vxpm out/VXEngine/
cp -r build-pc/examples out/VXEngine/
cp third_party/LICENCES.txt out/VXEngine/
echo "Gotowe: $(pwd)/out/VXEngine/vxengine"
