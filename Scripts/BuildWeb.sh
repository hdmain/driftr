#!/bin/bash
# Builds the browser version into Server/site. Needs Web/.tools (zig), python and ffmpeg
set -e; cd "$(dirname "$0")/../Web"; O=../Server/site; mkdir -p $O/art $O/src
python core/gen.py ../Source/Driftr .; bash core/try.sh; bash core/link.sh; [ -f .obj/driftr.wasm ]
cp .obj/driftr.wasm $O/; cp src/*.js $O/src/; cp static/* $O/; cp ../Content/Fonts/Roboto-BlackItalic.ttf ../Content/Fonts/Roboto-BoldCondensed.ttf $O/art/
new() { [ ! -f "$2" ] || [ "$1" -nt "$2" ]; }
for f in ../SourceArt/T_Map_*.png; do t=$O/art/$(basename $f .png).webp; new $f $t && ffmpeg -v error -y -i $f -vf scale=720:-2 -c:v libwebp -quality 78 -pix_fmt yuv420p $t; done || true
for n in T_SignsH T_SignsV T_Gantry T_Polska T_Wolf; do new ../SourceArt/$n.png $O/art/$n.webp && ffmpeg -v error -y -i ../SourceArt/$n.png -c:v libwebp -quality 88 $O/art/$n.webp; done || true
new ../SourceArt/T_Noise.png $O/art/T_Noise.png && cp ../SourceArt/T_Noise.png $O/art/ || true; new ../SourceArt/T_Wolf.png $O/icon.png && ffmpeg -v error -y -i ../SourceArt/T_Wolf.png -vf scale=96:-1 $O/icon.png || true
for n in S_InkGarage S_NightRun; do new ../SourceArt/$n.wav $O/art/$n.ogg && ffmpeg -v error -y -i ../SourceArt/$n.wav -c:a libvorbis -q:a 5 $O/art/$n.ogg; done || true
find $O -name "*.gz" -delete; find $O -type f \( -name "*.js" -o -name "*.wasm" -o -name "*.html" -o -name "*.ttf" \) -exec gzip -9 -k {} +; du -sh $O; ls -la $O | tail -8
