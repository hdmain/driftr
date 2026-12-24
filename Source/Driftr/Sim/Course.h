// Course centrelines, drift scoring and the AI drift driver. Plain C++, shared by the game and the tests.
#pragma once
#include "Sim/DriftSim.h"

namespace drift
{
struct Node { V3 p, dir, right; double s = 0, k = 0, half = 4.6; }; // k = curvature, + turns right
struct Course
{
	std::vector<Node> n; bool loop = false; double length = 0;
	int Nearest(const V3& p, int hint, int window) const; // hint < 0 searches everything
	Node At(double s) const;
	void Finish(double half); // 0 keeps the width each node already has
	double Hill(double x, double y, double* edge = nullptr) const; // the mountain round a pass road; edge: metres beyond the asphalt
};
Course MakeTouge();
Course MakeCity(double pitch);
Course MakeDocks();
Course MakeCircuit();
Course MakeSnow();
Course MakeAirfield();
Course MakeBiedronka();
double SnowGround(const Course& c, double x, double y, double* edge = nullptr); // the snowfield round its road, down to the frozen lake
constexpr double SnowGrip = .58; // packed snow under winter tyres, against 1 for dry asphalt
constexpr double SnowIce = -4.0; // height of the lake
struct Paving { double x0, y0, x1, y1; }; // concrete of the airfield, in rectangles that never overlap
extern const Paving AirfieldPaving[8];

struct ScoreEvent { enum Type { None, Bank, Lost, Transition, Clip, Wall, Tier, Near } type = None; double value = 0; };
class DriftScore
{
public:
	double total = 0, chain = 0, mult = 1, grace = 0, best = 0, driftTime = 0, longest = 0, angle = 0, maxAngle = 0;
	bool active = false; int tier = 0, transitions = 0;
	std::vector<ScoreEvent> events; // drained by the UI each frame
	void Reset() { *this = DriftScore(); }
	void Update(double dt, const Vehicle& v, double wallDistance);
	void Clip(); void Crash(double impact); void Near(double gap); int nearMisses = 0; double topSpeed = 0; bool highway = false; // on the expressway speed itself keeps the chain alive
	void BankNow();
	static int TierOf(double chain);
private:
	double wallHold = 0; int side = 0; double sideT = 0;
};

class DriftAI
{
public:
	double aggression = 1.0; int hint = -1;
	Input Drive(const Vehicle& v, const Course& c, double dt);
	double lateral = 0, vmax = 38, offset = 0; bool grip = false; // grip: drive it like a road car, using only on/off keys
private:
	double hb = 0, prevB = 0, cool = 0;
};
}
