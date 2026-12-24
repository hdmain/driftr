#!/bin/bash
# online.sh NAME PLACE MOOD "host script" "guest script" [guests] [extra]: one game hosts, the others join it over the network
R="$(cd "$(dirname "$0")/.." && pwd -W)"; N=$1; G=${6:-1}
run() { timeout 110 "/c/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$R/Driftr.uproject" -game -RenderOffScreen -windowed -ResX=1280 -ResY=720 -nosound -nosplash -unattended -dclean -dtele -dgfx=0 -dfps=2 "$@" >/dev/null 2>&1; }
run -dhost -dnetname=HOST -dname=${N}_h -dplace=$2 -dmood=$3 -dcar=3 "-dscript=$4" -abslog="$R/Saved/Logs/on_${N}_h.log" ${@:7} & sleep 5
for ((i = 1; i <= G; ++i)); do run -djoin=127.0.0.1 -dnetname=GUEST$i -dname=${N}_g$i -dcar=$((7 + i)) "-dscript=$5" -abslog="$R/Saved/Logs/on_${N}_g$i.log" ${@:7} & done; wait
