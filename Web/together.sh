#!/bin/bash
# Real game and browser game in the same lobbies, on servers started for the test. No picture, so the graphics card stays free.
# Left: the game opens a lobby and a browser joins. Right: the other way round, on the busy highway, with a change of map.
cd "$(dirname "$0")/.."; L=Saved/Logs; for p in 7795 7796; do Web/.obj/devserver_t.exe -port=$p -webdir=Server/site > $L/tg_server$p.log 2>&1 & S="$S $!"; done; sleep 1
exe() { bash Scripts/play.sh "$1" "$2" "$3" "$4" "$5" -nullrhi -dfps=0 -dgfx=0 -dtele "${@:6}" > /dev/null; }
exe tgA 7 2 4 "20,TYPE=x,0;24,W,6;32,T,.1;32.5,TYPE=hej z exe~,0;46,QUIT,0" -dserver=127.0.0.1:7795 -dlobby -dnetname=EXE & A=$!
(sleep 10; node Web/peer.mjs "-dclean -dtele -dnetname=WEB -dcar=2 -dscript=2,Enter,.1;3,Down,.1;3.6,Enter,.1;8,Up,.1;9,Enter,.1;16,W,5;24,T,.1;24.5,TYPE=hej z web~,0" 36 7795 > $L/tg_a.log 2>&1) & B=$!
node Web/peer.mjs "-dclean -dtele -dnetname=WEB -dcar=8 -dplace=3 -dmood=1 -dlobby -dscript=24,W,6;34,T,.1;34.5,TYPE=hej z web~,0" 52 7796 > $L/tg_b.log 2>&1 & C=$!
exe tgB 0 0 5 "4,Enter,.1;5,Down,.1;5.6,Enter,.1;10,Up,.1;11,Enter,.1;24,W,8;36,T,.1;36.5,TYPE=hej z exe~,0;46,QUIT,0" -dserver=127.0.0.1:7796 -dnetname=EXE & D=$!
wait $A $B $C $D; kill $S
