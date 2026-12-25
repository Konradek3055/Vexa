#!/bin/sh
# For a copy that was built from this repository: gets the newest sources and builds them.
set -e
cd "$(dirname "$0")"
git pull --ff-only
./build_pc.sh
