// The game speaks in packets. In a browser they travel through a WebSocket to the server that sent the page.
#include "Net/NetSocket.h"
#include "js.h"
namespace drift::net
{
std::string Addr::Str(bool bPort) const { std::string s = std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) + "." + std::to_string(ip & 255); return bPort ? s + ":" + std::to_string(port) : s; }
bool Socket::Open(uint16_t) { Close(); h = uint64_t(js_wsOpen()); port = 1; return true; }
void Socket::Close() { if (IsOpen()) js_wsClose(int32_t(h)); h = ~uint64_t(0); port = 0; }
bool Socket::Send(const Addr&, const uint8_t* d, size_t n) { return IsOpen() && js_wsSend(int32_t(h), d, int32_t(n)); }
int Socket::Recv(Addr& from, uint8_t* d, size_t cap) { if (!IsOpen()) return -1; from.ip = 0x7F000001; from.port = 7777; return js_wsRecv(int32_t(h), d, int32_t(cap)); }
bool Socket::Wait(int) { return false; }
bool Resolve(const std::string&, uint16_t, Addr& out) { out.ip = 0x7F000001; out.port = 7777; return true; }
std::vector<uint32_t> LocalIps() { return {}; }
double Now() { return js_now(); }
uint64_t RandomBits() { uint64_t v; js_random(&v, 8); return v; }
}
extern "C" int __cxa_thread_atexit(void (*)(void*), void*, void*) { return 0; } // one thread that never ends
