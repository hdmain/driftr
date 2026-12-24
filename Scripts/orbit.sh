#!/bin/bash
# orbit.sh NAME CAR [place] [mood]: four views of a car round the garage camera, joined into Saved/Shots/NAME.png
cd "$(dirname "$0")/.."; for y in 148 32 90 180; do bash Scripts/capture.sh $1_$y ${3:-0} ${4:-2} $2 3 "4:-1" -dorbit=$y,${PITCH:--9},${DIST:-560} -dnohud | grep -iE "error|fatal|assert" & done; wait
python Scripts/sheet.py Saved/Shots/$1.png 2 Saved/Shots/$1_148_0.png Saved/Shots/$1_32_0.png Saved/Shots/$1_90_0.png Saved/Shots/$1_180_0.png
