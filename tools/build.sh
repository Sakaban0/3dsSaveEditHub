#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 tools/packages.py
export PATH="$PWD/build-tools:$PATH"
make SaveEditHub.smdh SaveEditHub.bnr
docker run --rm --network none --user "$(id -u):$(id -g)" -v "$PWD:/src" -w /src devkitpro/devkitarm:latest make SaveEditHub.elf SaveEditHub.3dsx
make SaveEditHub.cia
