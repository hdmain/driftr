// What JavaScript does for the game
#pragma once
#include <cstdint>
#define JS(n) __attribute__((import_module("js"), import_name(#n))) js_##n
extern "C" {
void JS(log)(const wchar_t* p, int32_t n);
void JS(mesh)(int32_t id, const void* v, int32_t nv, const void* i, int32_t ni, int32_t dynamic); void JS(meshUpdate)(int32_t id, const void* v, int32_t nv); void JS(meshFree)(int32_t id);
int32_t JS(texture)(const wchar_t* name, int32_t n); int32_t JS(target)(int32_t w, int32_t h); void JS(targetFree)(int32_t id);
float JS(advance)(int32_t font, int32_t c); int32_t JS(glyph)(int32_t font, int32_t c, int32_t px, float* out); // u0 v0 u1 v1, then left, top, width and height in pixels from the pen on the baseline
void JS(music)(int32_t id, float volume); void JS(cursor)(int32_t show); void JS(quality)(int32_t q); void JS(maxFps)(float f); void JS(typing)(int32_t on);
int32_t JS(load)(char* p, int32_t cap); void JS(save)(const char* p, int32_t n); int32_t JS(paste)(wchar_t* p, int32_t cap); int32_t JS(args)(wchar_t* p, int32_t cap);
int32_t JS(wsOpen)(); void JS(wsClose)(int32_t h); int32_t JS(wsSend)(int32_t h, const uint8_t* p, int32_t n); int32_t JS(wsRecv)(int32_t h, uint8_t* p, int32_t cap); // -1 nothing there
void JS(link)(const wchar_t* url, int32_t n); double JS(now)(); void JS(random)(void* p, int32_t n);
}
