// The game's side of online play: talks over UDP to DriftrServer.exe (Server/, written in Go), which relays cars,
// runs the expressway traffic and referees races. Plain C++, shared by the game and the tests.
#pragma once
#include <atomic>
#include <deque>
#include <memory>
#include "Net/NetSocket.h"
#include "Sim/Traffic.h"

namespace drift::net
{
constexpr int MaxPlayers = 12, Protocol = 5, NumMaps = 8, NumSkies = 5; constexpr uint16_t DefaultPort = 7777;
extern const char *PlaceIds[NumMaps], *MoodIds[NumSkies];
std::string CleanText(const std::string& s, size_t maxChars); // printable Latin, Greek and Cyrillic only, valid UTF-8

// Everything needed to draw and hear somebody else's car
struct CarState
{
	V3 pos, vel, om; Q4 rot; double steer = 0, wf = 0, wr = 0, s[4] = {}, slip[4] = {}, sat[4] = {}, rpm = 900, thr = 0, boost = 0; int gear = 1; bool brake = false, ghost = false; uint8_t map = 0, moved = 0, pops = 0, blow = 0; uint32_t score = 0;
	void Put(Wr& w) const; bool Get(Rd& r);
};
struct Identity { std::string name = "DRIVER"; int car = 1; uint8_t look[13] = {}; void Put(Wr& w) const; bool Get(Rd& r); };
struct RaceInfo { int no = 0; uint32_t startMs = 0; bool on = false; std::vector<uint8_t> grid; struct Finish { uint8_t id; uint32_t ms; std::string name; }; std::vector<Finish> done; };

// Messages that must arrive, in order. They ride along with the regular packets until the other side confirms them
class Channel
{
public:
	void Send(const std::vector<uint8_t>& m) { if (out.size() < 400) out.push_back({ next++, -1, m }); else over = true; }
	void Write(Wr& w, double now, double rtt, size_t room); bool Read(Rd& r, const std::function<void(Rd&)>& fn); bool Overflow() const { return over; } bool Idle() const { return out.empty(); }
private:
	struct Msg { uint16_t seq; double at; std::vector<uint8_t> d; }; std::deque<Msg> out; uint16_t next = 1, seen = 0; bool over = false;
};
// The other side's clock as seen from here, without the jitter of single packets
struct Clock { bool set = false; double off = 0; void Hear(double local, double remote) { const double d = local - remote; if (!set || std::fabs(d - off) > .5) { off = d; set = true; } else off += (d - off) * (d < off ? .12 : .02); } };

struct ServerInfo { Addr at; std::string name; int place = 0, mood = 0, players = 0, max = 0; bool code = false, sameVersion = true; double seen = 0; };

// One of the many games on a shared server. Joining with id NewLobby opens one with the rest of this
constexpr uint32_t NewLobby = 0xFFFFFFFFu;
struct Lobby { uint32_t id = 0; std::string name; int place = 0, mood = 0, players = 0, max = 8; bool code = false, racing = false, collide = true, traffic = true; };

struct Peer { bool used = false, haveCar = false; Identity who; CarState car; double at = 0, rtt = 0, heard = 0, prevAt = 0; V3 acc; Clock clock; unsigned rev = 0; }; // rev changes when the car has to be built again
struct News { enum Type { Joined, Left, Said, MapChanged, RaceSet, RaceOver, Finished, Bumped, NewLeader, Rules } type; int id = -1; std::string text; double a = 0; V3 at, push; };

struct Look { std::atomic<int> done{ 0 }; Addr a; }; std::shared_ptr<Look> LookUp(const std::string& host); // done: 1 found, 2 no such address

class Client
{
public:
	enum class State { Off, Finding, Asking, Joining, Online, Failed }; State st = State::Off; std::string error;
	~Client() { Leave(); } void Join(const std::string& host, const std::string& code, const Identity& me, uint64_t admin = 0, const Lobby& lobby = Lobby()); void Leave(); void Poll(double now);
	bool Online() const { return st == State::Online; } bool Busy() const { return st == State::Finding || st == State::Asking || st == State::Joining; }
	int me = -1, leader = -1, place = 0, mood = 0, max = 0; uint8_t mapNo = 0; bool collide = true, traffic = true; std::string serverName; Peer peer[MaxPlayers]; RaceInfo race; std::vector<News> news; double rtt = 0; bool Lead() const { return Online() && me == leader; }
	double ServerNow(double now) const { return now - srv.off + rtt * .5; } // on the server's clock, in seconds
	void SetCar(const CarState& c) { mine = c; mineAt = Now(); haveCar = true; } void SetWho(const Identity& w);
	void Say(const std::string& s); void Push(size_t car, double x, double y, double jx, double jy); void Bump(int id, const V3& at, const V3& dv); void SetMap(int place, int mood); void SetRules(bool collide, bool traffic); void StartRace(); void StopRace(); void Kick(int id); void Finish(int no, uint32_t ms);
	bool Predict(int id, double now, CarState& o) const; // where that car is right now
	void Feed(Traffic& t, double now);                    // hands the traffic news to the local copy of the road
private:
	Socket sock; Addr to; Identity who; std::string code; uint64_t admin = 0, cookie = 0; Lobby lob; uint32_t nonce = 0, token = 0, seq = 0, seen = 0; double begun = 0, sentAt = 0, heard = 0; CarState mine; double mineAt = 0; bool haveCar = false; Channel ch; Clock srv; uint32_t srvMs = 0; double srvAt = 0; std::shared_ptr<Look> look; struct TrafNews { uint16_t i; TrafficCar c; double t; }; std::vector<TrafNews> traf;
	void Packet(const uint8_t* d, size_t n, double now); void Event(Rd& r, double now); void Fail(const std::string& e);
};
// Keeps the list of lobbies on the shared server
class Hall
{
public:
	std::vector<Lobby> lobbies; int players = 0; enum class State { Off, Asking, Here, Silent, OtherVersion } st = State::Off;
	void Start(const std::string& host); void Stop() { sock.Close(); look.reset(); st = State::Off; } void Poll(double now);
private:
	Socket sock; std::shared_ptr<Look> look; Addr to; uint32_t nonce = 0; double at = -9, heard = 0; std::vector<Lobby> next; int page = 0; void Ask(double now);
};
// Looks for games on the same network
class Finder
{
public:
	std::vector<ServerInfo> found; void Start(); void Stop() { sock.Close(); found.clear(); } void Poll(double now); bool On() const { return sock.IsOpen(); }
private:
	Socket sock; uint32_t nonce = 0; double at = -9;
};
}
