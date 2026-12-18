#!/usr/bin/env bash
# Installs a per-user menu entry for this checkout (no root needed). Only writes:
#   ~/.local/share/applications/deadair.desktop
#   ~/.local/share/icons/hicolor/64x64/apps/deadair.png
# Remove those two files to uninstall.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPS="$HOME/.local/share/applications"
ICONS="$HOME/.local/share/icons/hicolor/64x64/apps"
mkdir -p "$APPS" "$ICONS"
cp "$ROOT/packaging/deadair.png" "$ICONS/deadair.png"
sed -e "s|^Exec=.*|Exec=\"$ROOT/run_game.sh\"|" -e "s|^Icon=.*|Icon=deadair|" \
    "$ROOT/packaging/deadair.desktop" > "$APPS/deadair.desktop"
command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" || true
echo "installed: $APPS/deadair.desktop"
