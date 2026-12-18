#!/usr/bin/env bash
# Validates every GLSL program in shaders/ with glslangValidator after resolving #include
# directives exactly like the runtime ShaderManager does.
set -u
GLSLANG="${1:-glslangValidator}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
fail=0; count=0
expand() {  # file -> stdout with includes resolved (one level of nesting is enough for our tree)
    local f="$1"
    while IFS= read -r line || [ -n "$line" ]; do
        if [[ "$line" =~ ^[[:space:]]*#include[[:space:]]+\"([^\"]+)\" ]]; then
            local inc="$ROOT/shaders/${BASH_REMATCH[1]}"
            [ -f "$inc" ] || { echo "#error missing include ${BASH_REMATCH[1]}"; continue; }
            expand "$inc"
        else
            echo "$line"
        fi
    done < "$f"
}
while IFS= read -r f; do
    rel="${f#$ROOT/shaders/}"
    case "$f" in *.vert) stage=vert;; *.frag) stage=frag;; *) continue;; esac
    out="$TMP/$(echo "$rel" | tr '/' '_')"
    expand "$f" > "$out"
    count=$((count+1))
    if ! "$GLSLANG" -S $stage "$out" > "$TMP/log" 2>&1; then
        echo "FAIL $rel"; cat "$TMP/log"; fail=1
    else
        echo "ok   $rel"
    fi
done < <(find "$ROOT/shaders" -name '*.vert' -o -name '*.frag' | sort)
echo "$count shaders checked"
[ $count -gt 0 ] && exit $fail || exit 1
