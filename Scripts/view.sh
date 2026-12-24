#!/bin/bash
# view.sh PLACE TAG "pos,right,up,ahead,offset,height,fov": tries a viewpoint for the map pictures
cd "$(dirname "$0")/.."; bash Scripts/play.sh v$1$2 $1 0 1 "80,QUIT,0" -dmaps=$(($1*5))-$(($1*5)) "-dview=$3" | grep -E "Error|map"; cp Saved/Shots/T_Map_$1_0.png Saved/Shots/v$1$2.png
