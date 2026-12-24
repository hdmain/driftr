# Does every map have the same walls in the game and in the browser?   solids.sh exe|web
cd "$(dirname "$0")"
if [ "$1" = exe ]; then for s in 0 4; do for p in $s $((s+1)) $((s+2)) $((s+3)); do bash ../Scripts/play.sh sol$p $p 1 1 "2,QUIT,0" -dsolids -nullrhi | grep "solids [0-9]*:" | sed "s/^/$p /" & done; wait; done | sort
else for s in 0 4; do for p in $s $((s+1)) $((s+2)) $((s+3)); do node run.mjs "-dplace=$p -dmood=1 -dsolids" 7 | grep "solids [0-9]*:" | sed "s/^/$p /" & done; wait; done | sort; fi
