cd "$(dirname "$0")"; mkdir -p ../.obj
S=../../Source/Driftr; Z=../.tools/ziglang/zig.exe
export ZIG_GLOBAL_CACHE_DIR="$(cd ..; pwd -W)/.tools/cache" ZIG_LOCAL_CACHE_DIR="$(cd ..; pwd -W)/.tools/cache"
F="-target wasm32-wasi -mcpu=generic+simd128+bulk_memory+nontrapping_fptoint+sign_ext -std=c++20 -O2 -fno-exceptions -fwrapv -DDRIFTR_WEB=1 -Ishim -Ishim/stub -Ishim/gen -I. -I$S -Wno-everything -ferror-limit=${LIM:-12}"
if [ -n "$(find shim *.h $S -name "*.h" -newer ../.obj/stamp 2>/dev/null | head -1)" ] || [ ! -f ../.obj/stamp ]; then ALL=1; fi; touch ../.obj/stamp
for f in ${@:-$S/*/*.cpp shim/*.cpp *.cpp}; do case $f in */NetSocket.cpp|*/WheelDevice.cpp|*/Driftr.cpp) continue;; esac; o=../.obj/$(basename $f .cpp).o; if [ ! -f $o ] || [ $f -nt $o ] || [ -n "$ALL" ]; then echo "$f" ; fi; done | xargs -P 6 -I{} sh -c 'f={}; o=../.obj/$(basename $f .cpp).o; rm -f $o; '"$Z"' c++ '"$F"' $([ $f = heap.cpp ] && echo "-fno-strict-aliasing -fno-builtin") -c $f -o $o 2>&1 | grep -E "error|note: cand" | head -'"${LIM:-12}"
