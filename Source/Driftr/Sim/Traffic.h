// Solid shapes and the traffic on the expressway. Plain C++, shared by the game and the tests.
#pragma once
#include "Sim/Course.h"

namespace drift
{
struct Obb { double x = 0, y = 0, c = 1, s = 0, hx = 1, hy = 1; Obb() {} Obb(double X, double Y, double yaw, double Hx, double Hy) : x(X), y(Y), c(std::cos(yaw)), s(std::sin(yaw)), hx(Hx), hy(Hy) {} };
struct Contact { double nx = 1, ny = 0, depth = 0, px = 0, py = 0; };       // n pushes the first shape out of the second
bool Overlap(const Obb& a, const Obb& b, Contact& o);
bool OverlapCircle(const Obb& a, double x, double y, double r, Contact& o);

// Everything that stands still. Boxes and round posts in a grid, so thousands of trees cost nothing.
class SolidSet
{
public:
	void Box(double x, double y, double yaw, double hx, double hy, double z0, double z1);
	void Post(double x, double y, double r, double z0, double z1);
	// Calls fn for each solid touching the box between the two heights
	void Touch(const Obb& a, double z0, double z1, const std::function<void(const Contact&)>& fn) const;
	size_t Count() const { return all.size(); } const Obb& Shape(size_t i, double& z) const { z = all[i].z0; return all[i].b; }
	void Clear() { all.clear(); cells.clear(); }
private:
	struct Solid { Obb b; double r, z0, z1; };
	std::vector<Solid> all; std::vector<std::vector<int>> cells; static int Key(int i, int j) { return int((unsigned(i) * 73856093u ^ unsigned(j) * 19349663u) & 8191u); }
	void Put(int id, double ex, double ey); mutable std::vector<int> seen; mutable int stamp = 0;
};

struct Highway // lateral positions in metres, measured from the centre of the player's carriageway
{
	static constexpr double Lane[4] = { -5.4, -1.8, 1.8, 5.4 }, Median = -8.6, Left = -8.2, Right = 10.8, Shoulder = 9.0;
	static double Mirror(double lat) { return 2 * Median - lat; }
};
Course MakeHighway();

struct TrafficType { double hx = 2.2, hy = .9, h = 1.4, mass = 1400; bool heavy = false; };
double Turn(double a); // the same angle between -pi and pi
std::vector<TrafficType> TrafficTypes(); // sizes of the models the game builds. Server/road.go has the same table
struct TrafficCar
{
	int type = 0, dir = 1, lane = 0, blink = 0; bool on = false, loose = false, brake = false;
	double s = 0, lat = 0, v = 0, want = 28, acc = 0, latV = 0, cool = 0, blinkT = 0, looseT = 0, hitT = 0, lastDs = 0, yaw = 0, om = 0;
	double mine = 0, quiet = 0, es = 0, el = 0, ey = 0; // online: seconds we steer it ourselves after a hit, since the last news, and errors being smoothed away
	V3 pos, vel;
};
struct Player { V3 pos, vel; double yaw = 0, hx = 2.1, hy = .9, s = 0, lat = 0, v = 0; bool solid = true; };

class Traffic
{
public:
	std::vector<TrafficType> types; std::vector<TrafficCar> cars; std::vector<double> nearMiss; // near-miss gaps in metres, drained by the game
	void Start(const Course* c, int own, int opposite, const Player& p);     // fill the road round the player
	void Step(double dt, const Player& p);
	// Online the server moves the cars. Follow() glides them between the positions it sends
	void Bind(const Course* c) { course = c; cars.clear(); nearMiss.clear(); }
	void Remote(size_t i, const TrafficCar& c, double age); void Follow(double dt, const Player& p); void Mine(size_t i) { cars[i].mine = .7; }
	void Clear(double s, double lat, double ahead, double behind);            // make room for a reset
	Obb Box(const TrafficCar& c) const { const TrafficType& t = types[c.type]; return Obb(c.pos.x, c.pos.y, c.yaw, t.hx, t.hy); }
	bool Hit(size_t i, const Obb& a, double z, Contact& o) const;
	V3 VelAt(size_t i, double x, double y) const { const TrafficCar& c = cars[i]; return V3(c.vel.x - c.om * (y - c.pos.y), c.vel.y + c.om * (x - c.pos.x), c.vel.z); }
	double InvMass(size_t i, double x, double y, double nx, double ny) const;
	void Push(size_t i, double x, double y, double jx, double jy);
	double Wrap(double d) const { const double L = course->length; d = std::fmod(d, L); return d > L / 2 ? d - L : (d < -L / 2 ? d + L : d); }
	// Picks a lane and a safe speed for a driver that is not a person
	void Pilot(const Player& p, double cruise, double& offset, double& speed) const;
private:
	const Course* course = nullptr; unsigned seed = 86; double Rnd() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; }
	double Ahead = 960, Behind = 260;
	bool Free(const TrafficCar& c, double s, double lat, double front, double back) const; void Pose(TrafficCar& c, double dt);
	void Misses(const Player& p);
	bool Spawn(TrafficCar& c, double ds, const Player& p); void Loose(TrafficCar& c, double dt);
};
}
