#!/usr/bin/env bash
# SLOPARENA - launch the client. Builds it first if needed.
# Extra arguments are passed through, e.g.: ./run_game.sh --connect=192.168.1.20:27960 --r_scale=0.75
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="${DEADAIR_BUILD_DIR:-$ROOT/build}"
export PATH="$HOME/.local/bin:$PATH"   # user-space CMake, if installed there

if [[ ! -x "$BUILD/deadair" ]]; then
    echo "[run_game] building client in $BUILD ..."
    cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DDEADAIR_BUILD_CLIENT=ON
    cmake --build "$BUILD" -j"$(nproc)"
fi
export DEADAIR_DATA="$ROOT"
exec "$BUILD/deadair" "$@"
