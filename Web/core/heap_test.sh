#!/bin/bash
# Shuffles two hundred thousand pieces about and looks at every byte of them
cd "$(dirname "$0")"; D=../.obj/heap; mkdir -p $D; cat > $D/t.cpp <<'X'
#include "../../core/heap.cpp"
#include <vector>
static uint32_t R = 1; static uint32_t Rn() { R ^= R << 13; R ^= R >> 17; R ^= R << 5; return R; }
struct P { uint8_t* p; uint32_t n; uint8_t c; }; static P A[3000];
static bool Ok(const P& q, uint32_t n) { for (uint32_t i = 0; i < n; ++i) if (q.p[i] != q.c) return false; return true; }
static bool Walk() { U a = U((Base() + 15) & ~size_t(15)) + 8, pv = 0; bool f = false; while (a != End) { if (a > End || At(a).prev != pv) return false; const bool g = At(a).size & Free; if (f && g) return false; f = g; pv = At(a).size & ~U(15); if (!pv) return false; a += pv; } return At(a).prev == pv; }
extern "C" __attribute__((export_name("run"))) int run(int seed) { R = uint32_t(seed) * 7919 + 1; for (int i = 0; i < 200000; ++i) { P& q = A[Rn() % 3000]; const uint32_t k = Rn() % 100, n = k < 80 ? Rn() % 300 : k < 98 ? Rn() % 20000 : Rn() % 900000; if (!q.p) { const uint32_t al = Rn() % 8 ? 16 : 16u << (Rn() % 6); q.p = (uint8_t*)(al > 16 ? aligned_alloc(al, n) : malloc(n)); if (!q.p) return 1; if (size_t(q.p) % al) return 2; if (malloc_usable_size(q.p) < n) return 3; q.n = n; q.c = uint8_t(Rn()); memset(q.p, q.c, n); } else if (Rn() % 3 == 0) { q.p = (uint8_t*)realloc(q.p, n); if (!q.p || size_t(q.p) % 16) return 4; if (!Ok(q, n < q.n ? n : q.n)) return 5; q.n = n; memset(q.p, q.c, n); } else { if (!Ok(q, q.n)) return 6; free(q.p); q.p = nullptr; } if (i % 5000 == 0 && !Walk()) return 7; } for (P& q : A) if (q.p) { if (!Ok(q, q.n)) return 8; free(q.p); q.p = nullptr; } if (!Walk()) return 9; const size_t s = Pages(); void* b = malloc((s - s / 8 - 100) * 65536); if (!b || Pages() != s) return 10; free(b); return 0; }
X
../.tools/ziglang/zig.exe c++ -target wasm32-wasi -mexec-model=reactor -std=c++20 -O2 -fno-strict-aliasing -fno-builtin -fno-exceptions -Wl,--export-memory $D/t.cpp -o $D/t.wasm 2>&1 | grep -E "error|duplicate" ; node -e "const fs=require('fs');WebAssembly.instantiate(fs.readFileSync('$D/t.wasm'),{wasi_snapshot_preview1:new Proxy({},{get:()=>()=>0})}).then(({instance:{exports:e}})=>{e._initialize?.();const r=[];for(let s=1;s<=12;s++)r.push(e.run(s));console.log('heap',r.join(' '),(e.memory.buffer.byteLength/1e6|0)+' MB')})"
