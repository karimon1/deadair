#!/usr/bin/env bash
# Installs the `sloparena` command and menu entry for this checkout (per user, no root). Writes:
#   ~/.local/bin/sloparena
#   ~/.local/share/applications/sloparena.desktop
#   ~/.local/share/icons/hicolor/64x64/apps/sloparena.png
# Remove those three files to uninstall. Settings in ~/.config/deadair are never touched.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$HOME/.local/bin"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
APPS="$DATA/applications"
ICONS="$DATA/icons/hicolor/64x64/apps"
mkdir -p "$BIN" "$APPS" "$ICONS"

if [[ -e "$BIN/sloparena" ]] && ! grep -q "SLOPARENA launcher" "$BIN/sloparena"; then
    echo "refusing to overwrite $BIN/sloparena: it was not created by this script" >&2
    exit 1
fi
cat > "$BIN/sloparena" <<EOF
#!/usr/bin/env bash
# SLOPARENA launcher (dmenu, desktop menus, terminals). Runs the checkout below.
# Without a terminal, output goes to launcher.log in the settings directory.
GAME="$ROOT/run_game.sh"
if [[ ! -x "\$GAME" ]]; then
    command -v notify-send >/dev/null && notify-send "SLOPARENA" "Game not found: \$GAME"
    echo "SLOPARENA not found: \$GAME" >&2
    exit 1
fi
if [[ ! -t 1 ]]; then
    LOG="\${XDG_CONFIG_HOME:-\$HOME/.config}/deadair"
    mkdir -p "\$LOG"
    exec "\$GAME" "\$@" > "\$LOG/launcher.log" 2>&1
fi
exec "\$GAME" "\$@"
EOF
chmod +x "$BIN/sloparena"
cp "$ROOT/packaging/deadair.png" "$ICONS/sloparena.png"
sed "s|^Exec=.*|Exec=\"$BIN/sloparena\"|" "$ROOT/packaging/sloparena.desktop" > "$APPS/sloparena.desktop"
command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" || true
echo "installed: $BIN/sloparena, $APPS/sloparena.desktop"
