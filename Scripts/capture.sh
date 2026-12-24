#!/bin/bash
# capture.sh NAME PLACE MOOD CAR SCREEN "t:cam;t:cam" [extra args]   (screen 6 = driving, cam -1 = leave alone)
R="$(cd "$(dirname "$0")/.." && pwd -W)"; N=$1
timeout 170 "/c/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$R/Driftr.uproject" -game -RenderOffScreen -windowed -ResX=${W:-1600} -ResY=${H:-900} -nosound -nosplash -unattended -dclean -dai -dname=$N -dplace=$2 -dmood=$3 -dcar=$4 -dscreen=$5 "-dshots=$6" -abslog="$R/Saved/Logs/cap_$N.log" ${@:7} >/dev/null 2>&1
grep -hE "DRIFTR (world|capture)|Failed to compile|error X|Error:|Assertion|Fatal|: error" "$R/Saved/Logs/cap_$N.log" | grep -vE "LogWindows: Failed|aqProf" | sort | uniq -c | cut -c1-330 | head -${LINES_MAX:-14}
