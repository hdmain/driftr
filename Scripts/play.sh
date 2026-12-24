#!/bin/bash
# play.sh NAME PLACE MOOD CAR "script" [extra]: drives the real game with key events (see ADriftPC::Script)
R="$(cd "$(dirname "$0")/.." && pwd -W)"
timeout 150 "/c/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$R/Driftr.uproject" -game -RenderOffScreen -windowed -ResX=${W:-1600} -ResY=${H:-900} -nosound -nosplash -unattended -dclean -dname=$1 -dplace=$2 -dmood=$3 -dcar=$4 "-dscript=$5" -abslog="$R/Saved/Logs/play_$1.log" ${@:6} >/dev/null 2>&1; echo "[$1] exit $?"
grep -hE "DRIFTR|Failed to compile|error X|Error:|Assertion|Fatal|: error" "$R/Saved/Logs/play_$1.log" | grep -v aqProf | sed 's/.*Display: //' | cut -c1-260 | head -30
