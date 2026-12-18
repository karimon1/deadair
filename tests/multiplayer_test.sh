#!/usr/bin/env bash
# Multi-process multiplayer test: one dedicated server process and independent headless client
# processes on localhost. Verifies that gameplay state observed by each client agrees with what
# the other clients report, including after a simulated connection loss + reconnect.
set -u
SERVER="$1"; CLIENT="$2"
PORT=$((38000 + RANDOM % 1000))
TMP=$(mktemp -d)
trap 'kill $SVPID 2>/dev/null; wait $SVPID 2>/dev/null; rm -rf "$TMP"' EXIT

"$SERVER" +sv_port $PORT +sv_bots 1 +sv_botskill 2 +sv_maxplayers 6 +sv_name "MP TEST" > "$TMP/server.log" 2>&1 &
SVPID=$!
for i in $(seq 1 50); do grep -q "listening" "$TMP/server.log" && break; sleep 0.1; done
grep -q "listening" "$TMP/server.log" || { echo "server failed to start"; cat "$TMP/server.log"; exit 1; }

# A runs around then stops; B idles and watches; C drops its connection mid-game and must recover.
# All three report at the same wall-clock instant so their observations are comparable.
END=$(python3 -c 'import time; print(time.time() + 11)')
"$CLIENT" --port=$PORT --name=RUNNER --pattern=run --seconds=30 --end-at=$END --stop-after=3.5 > "$TMP/a.log" 2>&1 &
A=$!
"$CLIENT" --port=$PORT --name=WATCHER --pattern=idle --seconds=30 --end-at=$END > "$TMP/b.log" 2>&1 &
B=$!
"$CLIENT" --port=$PORT --name=DROPPER --pattern=circle --seconds=30 --end-at=$END --stop-after=3.5 --drop-at=1.5 > "$TMP/c.log" 2>&1 &
C=$!
wait $A; RA=$?; wait $B; RB=$?; wait $C; RC=$?

for f in a b c; do echo "--- client $f"; grep -E "SELF|SEEN|SCORE|STATS|RESULT" "$TMP/$f.log"; done
[ $RA -eq 0 ] && [ $RB -eq 0 ] && [ $RC -eq 0 ] || { echo "a client failed"; tail -20 "$TMP/server.log"; exit 1; }

python3 - "$TMP" <<'PY'
import sys, math, re
tmp = sys.argv[1]
def parse(name):
    d = {"self": None, "seen": {}, "scores": {}, "stats": ""}
    for line in open(f"{tmp}/{name}.log"):
        p = line.split()
        if not p: continue
        if p[0] == "SELF": d["self"] = (int(p[1]), tuple(map(float, p[2:5])))
        elif p[0] == "SEEN": d["seen"][int(p[1])] = tuple(map(float, p[2:5]))
        elif p[0] == "SCORE": d["scores"][int(p[1])] = p[2]
        elif p[0] == "STATS": d["stats"] = line.strip()
    return d
a, b, c = parse("a"), parse("b"), parse("c")
ok = True
def dist(p, q): return math.dist(p, q)
for me, others in (("a", (b, c)), ("b", (a, c)), ("c", (a, b))):
    pass
# every client must see the other two humans (+1 bot) and agree on their positions
for viewer_name, viewer in (("WATCHER", b), ("RUNNER", a), ("DROPPER", c)):
    for subj_name, subj in (("RUNNER", a), ("WATCHER", b), ("DROPPER", c)):
        if subj is viewer: continue
        sid, spos = subj["self"]
        if sid not in viewer["seen"]:
            print(f"FAIL {viewer_name} does not see {subj_name}"); ok = False; continue
        e = dist(viewer["seen"][sid], spos)
        print(f"{viewer_name} sees {subj_name}: error {e:.2f} units")
        if e > 6.0: ok = False
    if len(viewer["scores"]) != 4:
        print(f"FAIL {viewer_name} roster has {len(viewer['scores'])} entries, expected 4"); ok = False
if "reconnects=1" not in c["stats"]:
    print("FAIL dropper did not reconnect exactly once:", c["stats"]); ok = False
print("MULTIPLAYER SYNC", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
