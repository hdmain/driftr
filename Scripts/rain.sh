#!/bin/bash
# rain.sh: rain on the expressway and in the city, parked, fast, from the seat and from the front, on one sheet
cd "$(dirname "$0")/.."; export W=1280 H=720
(bash Scripts/capture.sh ra 3 3 1 6 "2.2:0;12:0;15:4;17:2" -dfps=2 $1 | grep -E "avg|rror") & (bash Scripts/capture.sh rb 1 3 1 6 "2.2:0;10:4;13:3;15:1" -dfps=2 $1 | grep -E "avg|rror") & wait
python Scripts/shots_sheet.py ra_0 rb_0 ra_1 rb_1 ra_2 rb_2 ra_3 rb_3
