# quick: only copy the page's own files
cd "$(dirname "$0")"; O=../Server/site; cp src/*.js $O/src/; cp static/* $O/; [ -f .obj/driftr.wasm ] && cp .obj/driftr.wasm $O/; for f in $O/src/*.js $O/*.html $O/driftr.wasm; do gzip -5 -kf $f; done
