#include "Net/NetSocket.h"
#include <chrono>
#include <random>
#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#if __has_include("Windows/AllowWindowsPlatformTypes.h")
#include "Windows/AllowWindowsPlatformTypes.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include "Windows/HideWindowsPlatformTypes.h"
#else
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

namespace drift::net
{
static bool Boot() { static const bool ok = [] { WSADATA w; return ::WSAStartup(MAKEWORD(2, 2), &w) == 0; }(); return ok; }
std::string Addr::Str(bool bPort) const { std::string s = std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) + "." + std::to_string(ip & 255); return bPort ? s + ":" + std::to_string(port) : s; }
bool Socket::Open(uint16_t want)
{
	Close(); if (!Boot()) return false; const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == INVALID_SOCKET) return false;
	int on = 1; ::setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&on), sizeof(on)); ::setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on));
	int buf = 1 << 20; ::setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&buf), sizeof(buf)); ::setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&buf), sizeof(buf));
	u_long nb = 1; ::ioctlsocket(s, FIONBIO, &nb);
	// Without this, one player who quits makes the next read on the socket fail
	{ unsigned long off = 0, got = 0; ::WSAIoctl(s, 0x9800000Cu, &off, sizeof(off), nullptr, 0, &got, nullptr, nullptr); }
	sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_addr.s_addr = ::htonl(INADDR_ANY); a.sin_port = ::htons(want); if (::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) { ::closesocket(s); return false; }
	int n = sizeof(a); ::getsockname(s, reinterpret_cast<sockaddr*>(&a), &n); port = ::ntohs(a.sin_port); h = uint64_t(s); return true;
}
void Socket::Close() { if (IsOpen()) ::closesocket(SOCKET(h)); h = ~uint64_t(0); port = 0; }
bool Socket::Send(const Addr& to, const uint8_t* d, size_t n)
{
	if (!IsOpen()) return false; sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_addr.s_addr = ::htonl(to.ip); a.sin_port = ::htons(to.port); return ::sendto(SOCKET(h), reinterpret_cast<const char*>(d), int(n), 0, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == int(n);
}
int Socket::Recv(Addr& from, uint8_t* d, size_t cap)
{
	if (!IsOpen()) return -1; sockaddr_in a = {}; int al = sizeof(a); const int n = ::recvfrom(SOCKET(h), reinterpret_cast<char*>(d), int(cap), 0, reinterpret_cast<sockaddr*>(&a), &al);
	if (n < 0) { const int e = ::WSAGetLastError(); return e == WSAEMSGSIZE || e == WSAECONNRESET || e == WSAENETRESET ? 0 : -1; } from.ip = ::ntohl(a.sin_addr.s_addr); from.port = ::ntohs(a.sin_port); return n;
}
bool Socket::Wait(int ms) { if (!IsOpen()) return false; fd_set f; FD_ZERO(&f); FD_SET(SOCKET(h), &f); timeval t = { ms / 1000, (ms % 1000) * 1000 }; return ::select(0, &f, nullptr, nullptr, &t) > 0; }
bool Resolve(const std::string& text, uint16_t defPort, Addr& out)
{
	std::string s; for (char c : text) if (c > ' ') s += c; out.port = defPort; const size_t c = s.rfind(':');
	if (c != std::string::npos) { int v = 0; if (c + 1 >= s.size() || s.size() - c > 6) return false; for (size_t i = c + 1; i < s.size(); ++i) { if (s[i] < '0' || s[i] > '9') return false; v = v * 10 + (s[i] - '0'); } if (v < 1 || v > 65535) return false; out.port = uint16_t(v); s.resize(c); }
	if (s.empty() || !Boot()) return false; addrinfo q = {}, *r = nullptr; q.ai_family = AF_INET; q.ai_socktype = SOCK_DGRAM; if (::getaddrinfo(s.c_str(), nullptr, &q, &r) != 0 || !r) return false;
	out.ip = ::ntohl(reinterpret_cast<sockaddr_in*>(r->ai_addr)->sin_addr.s_addr); ::freeaddrinfo(r); return out.ip != 0;
}
std::vector<uint32_t> LocalIps()
{
	std::vector<uint32_t> v; char n[256] = {}; if (!Boot() || ::gethostname(n, sizeof(n) - 1) != 0) return v; addrinfo q = {}, *r = nullptr; q.ai_family = AF_INET; q.ai_socktype = SOCK_DGRAM; if (::getaddrinfo(n, nullptr, &q, &r) != 0) return v;
	for (addrinfo* a = r; a; a = a->ai_next) { const uint32_t ip = ::ntohl(reinterpret_cast<sockaddr_in*>(a->ai_addr)->sin_addr.s_addr); if ((ip >> 24) != 127 && (ip >> 16) != 0xA9FE) v.push_back(ip); } ::freeaddrinfo(r);
	// Asks Windows for the route only. Nothing is sent
	const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s != INVALID_SOCKET) { sockaddr_in t = {}; t.sin_family = AF_INET; t.sin_addr.s_addr = ::htonl(0x01010101u); t.sin_port = ::htons(53); int l = sizeof(t); if (::connect(s, reinterpret_cast<sockaddr*>(&t), sizeof(t)) == 0 && ::getsockname(s, reinterpret_cast<sockaddr*>(&t), &l) == 0) { const uint32_t m = ::ntohl(t.sin_addr.s_addr); for (size_t i = 1; i < v.size(); ++i) if (v[i] == m) std::swap(v[0], v[i]); } ::closesocket(s); }
	return v;
}
double Now() { static const auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
uint64_t RandomBits() { std::random_device r; return (uint64_t(r()) << 32) ^ r(); }
}
