// A UDP socket and little-endian packet reader/writer. Plain C++; Windows headers stay in the .cpp
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace drift::net
{
struct Addr { uint32_t ip = 0; uint16_t port = 0; bool operator==(const Addr& o) const { return ip == o.ip && port == o.port; } std::string Str(bool bPort = true) const; };
class Socket
{
public:
	Socket() {} ~Socket() { Close(); } Socket(const Socket&) = delete; Socket& operator=(const Socket&) = delete;
	bool Open(uint16_t port);                                    // 0 picks a free port. A busy port fails
	void Close(); bool IsOpen() const { return h != ~uint64_t(0); } uint16_t Port() const { return port; }
	bool Send(const Addr& to, const uint8_t* d, size_t n);
	int Recv(Addr& from, uint8_t* d, size_t cap);                // bytes read, 0 for a packet to skip, -1 when nothing is waiting
	bool Wait(int ms);                                           // sleeps until something arrives
private:
	uint64_t h = ~uint64_t(0); uint16_t port = 0;
};
bool Resolve(const std::string& host, uint16_t defPort, Addr& out); // "name", "1.2.3.4" or either with ":port". May take seconds
std::vector<uint32_t> LocalIps();                                // the one that leads to the internet comes first
double Now();                                                    // seconds, never goes back
uint64_t RandomBits();                                           // from the operating system

class Wr
{
public:
	std::vector<uint8_t> b;
	void Raw(const void* p, size_t n) { const uint8_t* q = static_cast<const uint8_t*>(p); b.insert(b.end(), q, q + n); }
	void U8(unsigned v) { b.push_back(uint8_t(v)); } void U16(unsigned v) { const uint16_t x = uint16_t(v); Raw(&x, 2); } void U32(uint32_t v) { Raw(&v, 4); } void U64(uint64_t v) { Raw(&v, 8); } void F32(double v) { const float x = float(v); Raw(&x, 4); }
	void Q16(double v, double scale) { double q = std::isfinite(v) ? v * scale : 0; q = q < -32767 ? -32767 : (q > 32767 ? 32767 : q); const int16_t x = int16_t(std::lround(q)); Raw(&x, 2); }
	void Q8(double v, double scale) { double q = std::isfinite(v) ? v * scale : 0; q = q < -127 ? -127 : (q > 127 ? 127 : q); b.push_back(uint8_t(int8_t(std::lround(q)))); }
	void P8(double v, double scale) { double q = std::isfinite(v) ? v * scale : 0; q = q < 0 ? 0 : (q > 255 ? 255 : q); b.push_back(uint8_t(std::lround(q))); }
	void Str(const std::string& s, size_t max) { const size_t n = s.size() < max ? s.size() : max; U8(unsigned(n)); Raw(s.data(), n); }
};
// Every read is checked. After the first bad one ok is false and all values read as zero
class Rd
{
public:
	Rd(const uint8_t* d, size_t n) : p(d), e(d + n) {} bool ok = true; size_t Left() const { return size_t(e - p); }
	bool Raw(void* o, size_t n) { if (!ok || Left() < n) { ok = false; std::memset(o, 0, n); return false; } std::memcpy(o, p, n); p += n; return true; }
	uint8_t U8() { uint8_t v; Raw(&v, 1); return v; } uint16_t U16() { uint16_t v; Raw(&v, 2); return v; } uint32_t U32() { uint32_t v; Raw(&v, 4); return v; } uint64_t U64() { uint64_t v; Raw(&v, 8); return v; }
	double F32() { float v; Raw(&v, 4); if (!std::isfinite(v)) { ok = false; return 0; } return v; }
	double Q16(double scale) { int16_t v; Raw(&v, 2); return v / scale; } double Q8(double scale) { return int8_t(U8()) / scale; } double P8(double scale) { return U8() / scale; }
	std::string Str(size_t max) { const size_t n = U8(); if (n > max || Left() < n) { ok = false; return {}; } std::string s(reinterpret_cast<const char*>(p), n); p += n; return s; }
	const uint8_t* Take(size_t n) { if (!ok || Left() < n) { ok = false; return nullptr; } const uint8_t* q = p; p += n; return q; }
private:
	const uint8_t *p, *e;
};
}
