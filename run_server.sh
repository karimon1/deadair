#!/usr/bin/env bash
# DEAD AIR - launch a dedicated server (no window, no GPU, no audio needed). Builds it if needed.
# Examples:
#   ./run_server.sh                                  # uses config/server.cfg
#   ./run_server.sh --sv_port=27961 --sv_bots=0      # override any setting
#   ./run_server.sh --config=$HOME/my_server.cfg
# Type 'help' in the terminal for the admin console.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="${DEADAIR_BUILD_DIR:-$ROOT/build}"
export PATH="$HOME/.local/bin:$PATH"

if [[ ! -x "$BUILD/deadair_server" ]]; then
    echo "[run_server] building server in $BUILD ..."
    cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD" -j"$(nproc)" --target deadair_server
fi
export DEADAIR_DATA="$ROOT"
exec "$BUILD/deadair_server" "$@"
