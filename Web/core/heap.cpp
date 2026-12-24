// The game's own heap. The compiler's rounds big pieces up to powers of two and grows the memory page by page, which wastes
// half of it and takes half a minute for a big map. This one is a two-level segregated fit: constant time, neighbours join at once.
#include <cstddef>
#include <cstdint>
#include <cstring>
#ifdef __wasm__
static size_t Pages() { return __builtin_wasm_memory_size(0); } static bool Grow(size_t n) { return __builtin_wasm_memory_grow(0, n) != size_t(-1); } extern "C" unsigned char __heap_base;
static size_t Base() { return size_t(&__heap_base); }
#endif
namespace
{
typedef uint32_t U; const U Free = 1; // the lowest bit of a size: this piece is free
struct Block { U prev, size, next, back; }; // sizes include these first 8 bytes. next and back only mean something while free
const int Fl = 28, Sl = 16; U Bin[Fl][Sl], Fm, Sm[Fl]; U End = 0; // End: the piece of size 0 that closes the heap
Block& At(U a) { return *reinterpret_cast<Block*>(uintptr_t(a)); }
void Slot(U n, int& f, int& s) { if (n < 256) { f = 0; s = int(n >> 4); return; } const int b = 31 - __builtin_clz(n); f = b - 7; s = int(n >> (b - 4)) & 15; }
void Put(U a) { Block& b = At(a); int f, s; Slot(b.size & ~U(15), f, s); b.size |= Free; b.back = 0; b.next = Bin[f][s]; if (b.next) At(b.next).back = a; Bin[f][s] = a; Fm |= U(1) << f; Sm[f] |= U(1) << s; }
void Take(U a) { Block& b = At(a); int f, s; Slot(b.size & ~U(15), f, s); if (b.next) At(b.next).back = b.back; if (b.back) At(b.back).next = b.next; else if (!(Bin[f][s] = b.next)) { if (!(Sm[f] &= ~(U(1) << s))) Fm &= ~(U(1) << f); } b.size &= ~Free; }
U Join(U a) // a: in use but wanted no more. Joins it with free neighbours, returns where it now starts
{
	Block& b = At(a); const U n = a + b.size; if (At(n).size & Free) { const U z = At(n).size & ~U(15); Take(n); b.size += z; } if (b.prev && At(a - b.prev).size & Free) { const U p = a - b.prev; Take(p); At(p).size += b.size; a = p; } At(a + At(a).size).prev = At(a).size; return a;
}
void Cut(U a, U n) { Block& b = At(a); const U z = b.size - n; if (z < 32) return; b.size = n; const U r = a + n; At(r).prev = n; At(r).size = z; At(r + z).prev = z; Put(Join(r)); }
bool More(U n)
{
	if (!End) { End = U((Base() + 15) & ~size_t(15)) + 8; At(End).prev = 0; At(End).size = 0; const U top = U(Pages() * 65536), z = (top - End - 16) & ~U(15); if (top > End + 64) { const U a = End; At(a).size = z; End = a + z; At(End).prev = z; At(End).size = 0; Put(a); return true; } }
	const uint64_t old = uint64_t(Pages()) * 65536; uint64_t want = uint64_t(n) + 64; const uint64_t slack = old - End - 8; want = want > slack ? want - slack : 65536; const uint64_t big = want > (32u << 20) ? want : 32u << 20; if (!Grow(size_t((big + 65535) / 65536)) && !Grow(size_t((want + 65535) / 65536))) return false;
	const U top = U(uint64_t(Pages()) * 65536 - 1), z = (top - End - 15) & ~U(15), a = End; At(a).size = z; End = a + z; At(End).prev = z; At(End).size = 0; Put(Join(a)); return true;
}
U Find(U n)
{
	int f, s; const U up = n < 256 ? n : n + (U(1) << (31 - __builtin_clz(n) - 4)) - 1; Slot(up, f, s); if (f >= Fl) return 0; U m = Sm[f] & (~U(0) << s); if (!m) { const U g = f + 1 < 32 ? Fm & (~U(0) << (f + 1)) : 0; if (!g) return 0; f = __builtin_ctz(g); m = Sm[f]; } return Bin[f][__builtin_ctz(m)];
}
U Need(size_t n) { const size_t z = (n + 8 + 15) & ~size_t(15); return U(z < 32 ? 32 : z); }
}
extern "C"
{
void* malloc(size_t n) { if (n > 0x78000000) return nullptr; const U z = Need(n); U a; while (!(a = Find(z))) if (!More(z + z / 16 + 64)) return nullptr; Take(a); Cut(a, z); return reinterpret_cast<void*>(uintptr_t(a) + 8); }
void free(void* p) { if (p) Put(Join(U(reinterpret_cast<uintptr_t>(p)) - 8)); }
void* calloc(size_t a, size_t b) { const uint64_t n = uint64_t(a) * b; if (n > 0x78000000) return nullptr; void* p = malloc(size_t(n)); if (p) memset(p, 0, size_t(n)); return p; }
size_t malloc_usable_size(void* p) { return p ? At(U(reinterpret_cast<uintptr_t>(p)) - 8).size - 8 : 0; }
void* realloc(void* p, size_t n)
{
	if (!p) return malloc(n); if (n > 0x78000000) return nullptr; const U a = U(reinterpret_cast<uintptr_t>(p)) - 8, z = Need(n); const size_t had = At(a).size - 8; if (z > At(a).size) { const U k = a + At(a).size; if (At(k).size & Free && At(a).size + (At(k).size & ~U(15)) >= z) { const U q = At(k).size & ~U(15); Take(k); At(a).size += q; At(a + At(a).size).prev = At(a).size; } } if (z <= At(a).size) { Cut(a, z); return p; }
	void* q = malloc(n); if (!q) return nullptr; memcpy(q, p, had < n ? had : n); free(p); return q;
}
void* aligned_alloc(size_t al, size_t n)
{
	if (al <= 16) return malloc(n); uint8_t* p = static_cast<uint8_t*>(malloc(n + al + 32)); if (!p) return nullptr; U a = U(reinterpret_cast<uintptr_t>(p)) - 8; size_t w = (reinterpret_cast<size_t>(p) + al - 1) & ~(al - 1); U d = U(w - reinterpret_cast<size_t>(p)); if (d && d < 32) d += U(al); if (d) { const U z = At(a).size, r = a + d; At(a).size = d; At(r).prev = d; At(r).size = z - d; At(r + z - d).prev = z - d; Put(Join(a)); a = r; } Cut(a, Need(n)); return reinterpret_cast<void*>(uintptr_t(a) + 8);
}
void* memalign(size_t al, size_t n) { return aligned_alloc(al, n); }
int posix_memalign(void** o, size_t al, size_t n) { void* p = aligned_alloc(al, n); if (!p) return 48; *o = p; return 0; }
}
