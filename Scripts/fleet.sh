#!/bin/bash
# fleet.sh TAG MOOD "first,count,turn,step along,first offset,step across" "pos,right,up,ahead,offset,height,fov": lines the traffic models up for a picture
cd "$(dirname "$0")/.."; bash Scripts/play.sh fl$1 3 $2 1 "80,QUIT,0" -dmaps=$((15+$2))-$((15+$2)) "-dfleet=$3" "-dview=$4" -dfile=fl$1 -dname=fl$1 | grep -E "rror|map|body"
