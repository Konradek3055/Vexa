#!/bin/sh
# Vexa (VX language + VX Engine): builds everything on Linux. ./build.sh [Debug]
# Needs: a compiler with C++20, CMake, Git and the headers of X11. On Windows: build.bat
set -e
cd "$(dirname "$0")"
CONFIG=${1:-Release}
cmake -S . -B build-pc -DVXE_DESKTOP=ON -DCMAKE_BUILD_TYPE=$CONFIG
cmake --build build-pc --target vxengine vx vxpm --parallel "$(nproc)"
mkdir -p out/VXEngine
cp build-pc/vxengine build-pc/vx build-pc/vxpm out/VXEngine/
cp -r build-pc/examples out/VXEngine/
cp third_party/LICENCES.txt out/VXEngine/
echo "Done: $(pwd)/out/VXEngine/vxengine"
