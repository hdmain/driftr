#include "Net/DriftNet.h"
#include <algorithm>
#ifndef DRIFTR_WEB
#include <thread>
#endif

namespace drift::net
{
const char *PlaceIds[NumMaps] = { "touge", "city", "docks", "highway", "circuit", "snow", "airfield", "biedronka" }, *MoodIds[NumSkies] = { "sunset", "midnight", "clear", "storm", "snow" };
enum Kind : uint8_t { KQuery = 1, KInfo, KHello, KChallenge, KJoin, KDeny, KWelcome, KClient, KServer, KTraffic, KBye, KLobbies, KLobbyList };
enum Msg : uint8_t { MWho = 1, MLeft, MSay, MMap, MRace, MRaceOver, MFinish, MBump, MLead, MPush, MKick, MStart, MStop, MRules };
// The packet format. The other half lives in Server/wire.go and must match byte for byte
static const uint32_t Magic = 0x54465244; static const size_t Pad = 120, Mtu = 1200; static const double SendEvery = 1 / 30.; static const double Silence = 25;
static Wr Head(Kind k) { Wr w; w.U32(Magic); w.U8(Protocol); w.U8(k); return w; }
static Wr Tell(Msg m) { Wr w; w.U8(m); return w; }
static void Fill(Wr& w, size_t to = Pad) { while (w.b.size() < to) w.U8(0); } // questions are longer than answers, so the server is no use for flooding others

std::string CleanText(const std::string& s, size_t maxChars)
{
	std::string o; size_t n = 0;
	for (size_t i = 0; i < s.size() && n < maxChars;)
	{
		const unsigned char c = s[i]; if (c < 0x80) { if (c >= 32 && c < 127) { o += char(c); ++n; } ++i; continue; }
		if (c >= 0xC2 && c <= 0xDF && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) { const unsigned u = (c & 31u) << 6 | (static_cast<unsigned char>(s[i + 1]) & 63u); if ((u >= 0xA1 && u <= 0x24F) || (u >= 0x370 && u <= 0x52F)) { o += s[i]; o += s[i + 1]; ++n; } i += 2; continue; }
		++i;
	}
	while (!o.empty() && o.back() == ' ') o.pop_back(); while (!o.empty() && o.front() == ' ') o.erase(o.begin()); return o;
}
void CarState::Put(Wr& w) const
{
	w.F32(pos.x); w.F32(pos.y); w.F32(pos.z); w.Q16(rot.x, 32767); w.Q16(rot.y, 32767); w.Q16(rot.z, 32767); w.Q16(rot.w, 32767); w.Q16(vel.x, 200); w.Q16(vel.y, 200); w.Q16(vel.z, 200); w.Q16(om.x, 1000); w.Q16(om.y, 1000); w.Q16(om.z, 1000); w.Q8(steer, 100); w.Q16(wf, 40); w.Q16(wr, 40);
	for (double v : s) w.Q8(v, 500); for (double v : slip) w.P8(v, 10); for (double v : sat) w.P8(v, 60); w.U16(unsigned(Clampd(rpm, 0, 30000))); w.P8(thr, 255); w.P8(boost, 255); w.U8(uint8_t(int8_t(gear))); w.U8((brake ? 1 : 0) | (ghost ? 2 : 0)); w.U8(map); w.U8(moved); w.U8(pops); w.U8(blow); w.U32(score);
}
bool CarState::Get(Rd& r)
{
	pos.x = r.F32(); pos.y = r.F32(); pos.z = r.F32(); rot.x = r.Q16(32767); rot.y = r.Q16(32767); rot.z = r.Q16(32767); rot.w = r.Q16(32767); vel.x = r.Q16(200); vel.y = r.Q16(200); vel.z = r.Q16(200); om.x = r.Q16(1000); om.y = r.Q16(1000); om.z = r.Q16(1000); steer = r.Q8(100); wf = r.Q16(40); wr = r.Q16(40);
	for (double& v : s) v = r.Q8(500); for (double& v : slip) v = r.P8(10); for (double& v : sat) v = r.P8(60); rpm = r.U16(); thr = r.P8(255); boost = r.P8(255); gear = int8_t(r.U8()); const unsigned f = r.U8(); brake = f & 1; ghost = (f & 2) != 0; map = r.U8(); moved = r.U8(); pops = r.U8(); blow = r.U8(); score = r.U32();
	const double q = std::sqrt(rot.x * rot.x + rot.y * rot.y + rot.z * rot.z + rot.w * rot.w); if (!r.ok || q < .5 || std::fabs(pos.x) > 20000 || std::fabs(pos.y) > 20000 || std::fabs(pos.z) > 5000) return false;
	rot.x /= q; rot.y /= q; rot.z /= q; rot.w /= q; rpm = std::min(rpm, 30000.0); gear = std::max(-1, std::min(12, gear)); return true;
}
void Identity::Put(Wr& w) const { w.Str(name, 40); w.U8(unsigned(car)); w.Raw(look, 13); }
bool Identity::Get(Rd& r) { name = CleanText(r.Str(40), 16); if (name.empty()) name = "DRIVER"; car = r.U8(); r.Raw(look, 13); return r.ok; }

void Channel::Write(Wr& w, double now, double rtt, size_t room)
{
	w.U16(seen); const size_t at = w.b.size(); w.U8(0); unsigned n = 0; const double again = Clampd(rtt * 1.25, .05, .5);
	for (Msg& m : out) { if (n >= 60 || uint16_t(m.seq - out.front().seq) > 200) break; if (m.at >= 0 && now - m.at < again) continue; if (w.b.size() + m.d.size() + 4 > room) break; w.U16(m.seq); w.U16(unsigned(m.d.size())); w.Raw(m.d.data(), m.d.size()); m.at = now; ++n; } w.b[at] = uint8_t(n);
}
bool Channel::Read(Rd& r, const std::function<void(Rd&)>& fn)
{
	const uint16_t ack = r.U16(); const unsigned n = r.U8(); if (!r.ok) return false; while (!out.empty() && int16_t(ack - out.front().seq) >= 0 && out.front().at >= 0) out.pop_front();
	for (unsigned i = 0; i < n; ++i) { const uint16_t q = r.U16(); const size_t len = r.U16(); const uint8_t* d = r.Take(len); if (!d) return false; if (q != uint16_t(seen + 1)) continue; seen = q; Rd m(d, len); fn(m); }
	return r.ok;
}

// Looking a name up can take seconds, so it happens elsewhere
#ifdef DRIFTR_WEB
std::shared_ptr<Look> LookUp(const std::string& host) { auto L = std::make_shared<Look>(); L->done = Resolve(host, DefaultPort, L->a) ? 1 : 2; return L; } // a page only ever talks to the server it came from
#else
std::shared_ptr<Look> LookUp(const std::string& host) { auto L = std::make_shared<Look>(); std::thread([L, host] { L->done = Resolve(host, DefaultPort, L->a) ? 1 : 2; }).detach(); return L; }
#endif

// ---------------------------------------------------------------- Client
void Client::Fail(const std::string& e) { Leave(); st = State::Failed; error = e; }
void Client::Join(const std::string& host, const std::string& cd, const Identity& w, uint64_t adm, const Lobby& lobby)
{
	Leave(); who = w; who.name = CleanText(who.name, 16); code = cd; admin = adm; lob = lobby; nonce = uint32_t(RandomBits()) | 1; begun = Now(); sentAt = -9; st = State::Finding; look = LookUp(host);
}
void Client::Leave()
{
	if (st == State::Online || st == State::Joining) { Wr w = Head(KBye); w.U32(token); for (int k = 0; k < 3; ++k) sock.Send(to, w.b.data(), w.b.size()); }
	sock.Close(); st = State::Off; error.clear(); me = leader = -1; token = seq = seen = 0; haveCar = false; ch = Channel(); srv = Clock(); rtt = 0; for (Peer& p : peer) p = Peer(); race = RaceInfo(); news.clear(); traf.clear(); mapNo = 0; look.reset(); srvMs = 0;
}
void Client::SetWho(const Identity& w) { const std::string n = who.name; who = w; who.name = n; if (!Online()) return; Wr m = Tell(MWho); who.Put(m); ch.Send(m.b); }
void Client::Say(const std::string& s) { const std::string t = CleanText(s, 90); if (!Online() || t.empty()) return; Wr w = Tell(MSay); w.Str(t, 200); ch.Send(w.b); }
void Client::Push(size_t i, double x, double y, double jx, double jy) { if (!Online()) return; Wr w = Tell(MPush); w.U16(unsigned(i)); w.F32(x); w.F32(y); w.F32(jx); w.F32(jy); ch.Send(w.b); }
void Client::Bump(int id, const V3& at, const V3& dv) { if (!Online()) return; Wr w = Tell(MBump); w.U8(id); w.F32(at.x); w.F32(at.y); w.F32(at.z); w.F32(dv.x); w.F32(dv.y); ch.Send(w.b); }
void Client::SetMap(int p, int m) { Wr w = Tell(MMap); w.U8(p); w.U8(m); if (Lead()) ch.Send(w.b); }
void Client::SetRules(bool c, bool t) { Wr w = Tell(MRules); w.U8((c ? 1 : 0) | (t ? 2 : 0)); if (Lead()) ch.Send(w.b); }
void Client::StartRace() { if (Lead()) ch.Send(Tell(MStart).b); }
void Client::StopRace() { if (Lead()) ch.Send(Tell(MStop).b); }
void Client::Kick(int id) { Wr w = Tell(MKick); w.U8(id); if (Lead()) ch.Send(w.b); }
void Client::Finish(int no, uint32_t ms) { Wr w = Tell(MFinish); w.U16(no); w.U32(ms); if (Online()) ch.Send(w.b); }
void Client::Packet(const uint8_t* d, size_t n, double now)
{
	Rd r(d, n); if (r.U32() != Magic) return; const int ver = r.U8(); const int k = r.U8(); if (!r.ok) return;
	if (k == KDeny) { if (r.U32() == nonce && (st == State::Asking || st == State::Joining)) { const std::string e = CleanText(r.Str(90), 80); Fail(e); } return; } if (ver != Protocol) return;
	if (k == KChallenge) { if (r.U32() == nonce && st == State::Asking) { cookie = r.U64(); if (r.ok) { st = State::Joining; sentAt = -9; } } return; }
	if (k == KWelcome) { if (r.U32() == nonce && st == State::Joining) { token = r.U32(); me = r.U8(); if (!r.ok || me >= MaxPlayers) { Fail("The server sent something odd"); return; } st = State::Online; heard = now; } return; }
	if (st != State::Online || r.U32() != token || !r.ok) return;
	if (k == KBye) { const std::string e = CleanText(r.Str(60), 60); Fail(e.empty() ? "The connection was closed" : e); return; }
	if (k == KTraffic)
	{
		const double t = r.U32() * .001; const uint8_t* h = r.Take(4); const unsigned c = r.U8(); if (!h || h[0] != mapNo || traf.size() > 4000) return;
		for (unsigned i = 0; i < c && r.ok; ++i) { TrafNews q; q.t = t; q.i = r.U16(); TrafficCar& v = q.c; v.type = r.U8(); const unsigned f = r.U8(); v.dir = f & 1 ? 1 : -1; v.loose = (f & 2) != 0; v.brake = (f & 4) != 0; v.blink = f & 8 ? 1 : (f & 16 ? -1 : 0); const uint32_t lo = r.U16(); v.s = (lo | uint32_t(r.U8()) << 16) * .001; v.lat = r.Q16(500); v.v = r.Q16(200); v.latV = r.Q16(500); v.yaw = r.Q16(10000); v.om = r.Q8(25); if (r.ok && q.i < 1024) traf.push_back(q); } return;
	}
	if (k != KServer) return; const uint32_t q = r.U32(), ms = r.U32(), echo = r.U32(); const double hold = r.U16() * .001; const unsigned map = r.U8(), c = r.U8(); if (!r.ok || c > unsigned(MaxPlayers)) return; heard = now; const bool fresh = int32_t(q - seen) > 0;
	if (fresh) { seen = q; srv.Hear(now, ms * .001); if (echo) { const double x = now - echo * .001 - hold; if (x >= 0 && x < 5) rtt = rtt == 0 ? x : rtt + (x - rtt) * (x < rtt ? .15 : .04); } }
	for (unsigned i = 0; i < c; ++i)
	{
		const unsigned b = r.U8(), id = b & 127; const double pr = r.U16() * .001; if (!r.ok || id >= unsigned(MaxPlayers)) return; Peer& p = peer[id]; if (fresh) p.rtt = pr; if (!(b & 128)) { if (fresh) p.haveCar = false; continue; } const double t = r.U32() * .001; CarState s; if (!s.Get(r)) return; if (!fresh || map != mapNo) continue;
		if (p.haveCar && t <= p.at) continue; p.clock.Hear(now, t); if (p.haveCar && s.moved == p.car.moved && t - p.at < .3) { const V3 g = (s.vel - p.car.vel) * (1 / (t - p.at)); p.acc = p.acc + (g - p.acc) * .4; } else p.acc = V3(); const double l = p.acc.Len(); if (l > 25) p.acc = p.acc * (25 / l); p.car = s; p.at = t; p.haveCar = true; p.heard = now;
	}
	ch.Read(r, [&](Rd& m) { if (st == State::Online) Event(m, now); });
}
void Client::Event(Rd& r, double)
{
	switch (r.U8())
	{
	case MMap: { const int p = r.U8(), m = r.U8(); const uint8_t no = r.U8(); max = r.U8(); const unsigned f = r.U8(); serverName = CleanText(r.Str(60), 24); if (!r.ok) return; place = std::min(p, NumMaps - 1); mood = std::min(m, NumSkies - 1); mapNo = no; collide = f & 1; traffic = (f & 2) != 0; haveCar = false; traf.clear(); race.on = false; for (Peer& q : peer) q.haveCar = false; news.push_back({ News::MapChanged }); break; }
	case MWho: { const int id = r.U8(); Identity w; if (!w.Get(r) || id >= MaxPlayers) return; Peer& p = peer[id]; const bool neu = !p.used; if (neu) p = Peer(); p.used = true; p.who = w; ++p.rev; if (id == me) who.name = w.name; if (neu) news.push_back({ News::Joined, id, w.name }); break; }
	case MLeft: { const int id = r.U8(); const std::string y = CleanText(r.Str(60), 60); if (id >= MaxPlayers || !peer[id].used) return; news.push_back({ News::Left, id, peer[id].who.name }); peer[id] = Peer(); break; }
	case MSay: { const int id = r.U8(); const std::string t = CleanText(r.Str(200), 90); if (r.ok) news.push_back({ News::Said, id < MaxPlayers ? id : -1, t }); break; }
	case MLead: { const int id = r.U8(); leader = r.ok && id < MaxPlayers ? id : -1; news.push_back({ News::NewLeader, leader }); break; }
	case MRules: { const unsigned f = r.U8(); collide = f & 1; traffic = (f & 2) != 0; news.push_back({ News::Rules }); break; }
	case MRace: { RaceInfo q; q.no = r.U16(); q.startMs = r.U32(); const unsigned n = r.U8(); for (unsigned i = 0; i < n && r.ok; ++i) q.grid.push_back(r.U8()); if (!r.ok || n > unsigned(MaxPlayers)) return; q.on = true; race = q; news.push_back({ News::RaceSet }); break; }
	case MRaceOver: if (r.U16() == race.no) { race.on = false; news.push_back({ News::RaceOver }); } break;
	case MFinish: { const int no = r.U16(); const int id = r.U8(); const uint32_t ms = r.U32(); const std::string n = CleanText(r.Str(40), 16); if (!r.ok || no != race.no || race.done.size() >= size_t(MaxPlayers)) return; race.done.push_back({ uint8_t(id), ms, n }); News w{ News::Finished, id, n }; w.a = ms * .001; news.push_back(w); break; }
	case MBump: { News w{ News::Bumped }; w.id = r.U8(); w.at.x = r.F32(); w.at.y = r.F32(); w.at.z = r.F32(); w.push.x = r.F32(); w.push.y = r.F32(); if (r.ok && w.id < MaxPlayers) news.push_back(w); break; }
	default: break;
	}
	if (news.size() > 500) news.erase(news.begin(), news.begin() + 250);
}
void Client::Poll(double now)
{
	if (st == State::Off || st == State::Failed) return;
	if (st == State::Finding) { const int d = look->done; if (d == 0) { if (now - begun > 12) Fail("Could not look up that address"); return; } if (d == 2) { Fail("That address does not exist"); return; } to = look->a; if (!sock.Open(0)) { Fail("Windows would not open a network port"); return; } st = State::Asking; begun = now; }
	uint8_t b[2048]; Addr a; for (int k = 0; k < 4000 && sock.IsOpen(); ++k) { const int n = sock.Recv(a, b, sizeof(b)); if (n < 0) break; if (n > 0 && a == to) Packet(b, size_t(n), now); }
	if (st == State::Asking || st == State::Joining)
	{
		if (now - begun > 8) { Fail("No answer. Check the address, or the host's firewall and port"); return; } if (now - sentAt < .25) return; sentAt = now; Wr w = Head(st == State::Asking ? KHello : KJoin); w.U32(nonce); if (st == State::Joining) { w.U64(cookie); who.Put(w); w.Str(code, 60); w.U64(admin); w.U32(lob.id); if (lob.id == NewLobby) { w.Str(lob.name, 60); w.U8(lob.place); w.U8(lob.mood); w.U8(lob.max); w.U8((lob.collide ? 1 : 0) | (lob.traffic ? 2 : 0)); } } Fill(w); sock.Send(to, w.b.data(), w.b.size()); return;
	}
	if (st != State::Online) return; if (now - heard > Silence) { Fail("Connection lost"); return; } if (now - sentAt < SendEvery * .95) return; sentAt = now;
	Wr w = Head(KClient); w.U32(token); w.U32(++seq); w.U32(uint32_t(int64_t(now * 1000))); w.U16(unsigned(Clampd(rtt * 1000, 0, 60000))); w.U8(haveCar ? 1 : 0); if (haveCar) { CarState c = mine; c.map = mapNo; c.pos += c.vel * Clampd(now - mineAt, 0, .1); c.Put(w); } ch.Write(w, now, rtt, Mtu); sock.Send(to, w.b.data(), w.b.size()); if (ch.Overflow()) Fail("Connection too slow");
}
bool Client::Predict(int id, double now, CarState& o) const
{
	const Peer& p = peer[id]; if (!p.used || !p.haveCar || now - p.heard > 1.5) return false; o = p.car; const double t = Clampd(now - p.clock.off - p.at + (rtt + p.rtt) * .5, 0, .45);
	// Keeps turning as it turned: velocity follows the measured acceleration, the body its spin
	const double h = std::min(t, .25); o.pos = p.car.pos + p.car.vel * t + p.acc * (.5 * h * h); o.vel = p.car.vel + p.acc * h; if (p.car.vel.Len() < .5) o.vel = p.car.vel; o.rot.Integrate(p.car.om, t); return true;
}
void Client::Feed(Traffic& t, double now) { const double s = ServerNow(now); for (const TrafNews& q : traf) t.Remote(q.i, q.c, s - q.t); traf.clear(); }

void Hall::Start(const std::string& host) { Stop(); lobbies.clear(); players = page = 0; next.clear(); sock.Open(0); nonce = uint32_t(RandomBits()) | 1; at = -9; heard = Now(); st = State::Asking; look = LookUp(host); }
void Hall::Ask(double now) { at = now; Wr w = Head(KLobbies); w.U32(nonce); w.U8(page); Fill(w, 1100); sock.Send(to, w.b.data(), w.b.size()); }
void Hall::Poll(double now)
{
	if (!sock.IsOpen() || !look) return; if (now - heard > 6) { st = State::Silent; lobbies.clear(); players = 0; } if (look->done != 1) return; to = look->a;
	uint8_t b[2048]; Addr a; for (int k = 0; k < 50; ++k)
	{
		const int n = sock.Recv(a, b, sizeof(b)); if (n < 0) break; if (n == 0 || !(a == to)) continue; Rd r(b, size_t(n)); if (r.U32() != Magic) continue; const int ver = r.U8(); if (r.U8() != KLobbyList || r.U32() != nonce) continue;
		if (ver != Protocol) { heard = now; st = State::OtherVersion; lobbies.clear(); continue; } r.U16(); const int all = r.U16(), pg = r.U8(), pages = r.U8(), c = r.U8(); if (!r.ok || pg != page) continue; if (!pg) next.clear();
		for (int i = 0; i < c; ++i) { Lobby l; l.id = r.U32(); l.name = CleanText(r.Str(60), 24); l.place = std::min(int(r.U8()), NumMaps - 1); l.mood = std::min(int(r.U8()), NumSkies - 1); l.players = r.U8(); l.max = r.U8(); const int f = r.U8(); l.code = f & 1; l.racing = (f & 2) != 0; if (r.ok) next.push_back(l); }
		heard = now; st = State::Here; players = all; if (++page < pages && next.size() < 1000) Ask(now); else { page = 0; lobbies.swap(next); next.clear(); }
	}
	if (now - at > 1.5) { page = 0; Ask(now); }
}

void Finder::Start() { if (!sock.IsOpen()) sock.Open(0); nonce = uint32_t(RandomBits()) | 1; at = -9; found.clear(); }
void Finder::Poll(double now)
{
	if (!sock.IsOpen()) return;
	if (now - at > 1.5) { at = now; Wr w = Head(KQuery); w.U32(nonce); Fill(w); std::vector<uint32_t> to = { 0xFFFFFFFFu, 0x7F000001u }; for (uint32_t ip : LocalIps()) to.push_back(ip | 255); for (uint32_t ip : to) for (int k = 0; k < 4; ++k) sock.Send({ ip, uint16_t(DefaultPort + k) }, w.b.data(), w.b.size()); }
	uint8_t b[2048]; Addr a; for (int k = 0; k < 200; ++k)
	{
		const int n = sock.Recv(a, b, sizeof(b)); if (n < 0) break; Rd r(b, size_t(n)); if (r.U32() != Magic) continue; const int ver = r.U8(); if (r.U8() != KInfo || r.U32() != nonce) continue; ServerInfo i; i.at = a; i.name = CleanText(r.Str(60), 24); i.place = std::min(int(r.U8()), NumMaps - 1); i.mood = std::min(int(r.U8()), NumSkies - 1); i.players = r.U8(); i.max = r.U8(); i.code = r.U8() != 0; i.sameVersion = ver == Protocol; i.seen = now; if (!r.ok) continue;
		// This computer answers on several addresses. One line is enough
		const auto mine = LocalIps(); auto Here = [&](const Addr& q) { return (q.ip >> 24) == 127 || std::find(mine.begin(), mine.end(), q.ip) != mine.end(); }; bool old = false; for (ServerInfo& f : found) if (f.at == a || (f.at.port == a.port && Here(f.at) && Here(a))) { const Addr k2 = f.at; f = i; f.at = k2; old = true; } if (!old && found.size() < 20) found.push_back(i);
	}
	found.erase(std::remove_if(found.begin(), found.end(), [&](const ServerInfo& f) { return now - f.seen > 5; }), found.end());
}
}
