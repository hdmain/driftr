#!/bin/bash
# load.sh NAME PLACE MOOD CAM GFX CAP: drives for a while at 1920x1080 and prints fps, graphics card load, watts and clock. GFX 0-2, CAP index into FpsCaps
cd "$(dirname "$0")/.."; L=Intermediate/load_$1.csv
nvidia-smi --query-gpu=utilization.gpu,power.draw,clocks.gr --format=csv,noheader,nounits -lms 250 > $L & N=$!
R=$(W=1920 H=1080 bash Scripts/capture.sh $1 $2 $3 1 6 "3:$4;13:$4" -ForceRes -dgfx=$5 -dfps=$6 ${@:7} | grep "avg"); kill $N
python - "$1" $L "$(echo "$R" | grep -o 'avg [0-9.]*')" <<'P'
import sys
r=[[float(x) for x in l.split(",")] for l in open(sys.argv[2]) if l.count(",")==2][-34:-8]; n=len(r)
print(f"{sys.argv[1]:8} {sys.argv[3]:10} load {sum(x[0] for x in r)/n:3.0f}%  {sum(x[1] for x in r)/n:4.0f} W  {sum(x[2] for x in r)/n:5.0f} MHz")
P
