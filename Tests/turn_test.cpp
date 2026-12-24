#include <vector>
#include <algorithm>
// How hard the cars turn, next to what the textbook allows: v^2 / R = mu g, and delta = L / R + K ay
#include "Sim/DriftSim.h"
#include "Sim/Course.h"
#include <cstdio>
#include <cstring>
using namespace drift;
static const double DT = 1 / 120.0;
static Ground Flat(const V3& f, const V3& d, double len) { Ground g; const double t = -f.z / d.z; g.hit = t >= 0 && t <= len; g.p = V3(f.x, f.y, 0); return g; }
struct Turn { double g = 0, radius = 0, yaw = 0, t90 = 0, t50 = 0, wheels = 0, slipR = 0, slipF = 0, mode = 0, turned1 = 0, kmh = 0; };
// input: 0 keys, 1 wheel turned by `amount` (share of full lock). gas: 0 hold the speed, 1 flat out, 2 off
static Turn Run(const CarSpec& s, double kmh, int input, double amount, int gas, int level, double temp)
{
	Vehicle v; v.Setup(s, FactoryTune(s)); v.Reset(V3(), 0); SetAssistLevel(v.assists, level); v.assists.feather = input ? 0 : (level ? 1 : .5); v.assists.direct = input == 1; const double u = kmh / 3.6; v.vel = V3(u, 0, 0); for (auto& q : v.w) { q.omega = u / q.radius; q.temp = temp; }
	v.gear = 1; while (v.gear < int(s.gears.size()) && v.RpmIn(v.gear) > s.redline * .7) ++v.gear; v.engOmega = v.RpmIn(v.gear) * 2 * PI_D / 60; KeyShaper k; Turn r; std::vector<double> yaw; double head = 0, sum = 0, sy = 0, sv = 0, ss = 0; int n = 0;
	for (int i = 0; i < int(4.5 / DT); ++i)
	{
		const double t = i * DT - 1, st = t < 0 ? 0 : 1; const double hold = Clampd((u - v.Speed()) * .5 + .12, 0, 1), th = t < 0 ? hold : gas == 1 ? 1 : gas == 2 ? 0 : hold; Input in; k.Update(DT, input ? 0 : st, th, 0, v);
		in.steer = input ? st * std::min(amount, t / .25 * amount) : k.steer; if (in.steer < 0) in.steer = 0; in.throttle = gas == 1 ? k.throttle : th; v.Step(DT, in, Flat); if (t < 0) continue;
		yaw.push_back(v.om.z); head += v.om.z * DT; if (t < 1) r.turned1 = Deg(head); r.slipR = std::max(r.slipR, std::fabs(Deg(v.RearSlip()))); r.mode = std::max(r.mode, v.driftMode); if (t > 1.5 && t < 2.5) { sum += v.Speed() * v.om.z / 9.81; sy += v.om.z; sv += v.Speed(); ss += v.steerAngle; r.slipF += std::fabs(Deg(v.steerAngle - v.FrontTravel())); ++n; }
	}
	r.g = sum / n; r.yaw = Deg(sy / n); r.kmh = sv / n * 3.6; r.radius = sv / n / std::max(1e-3, sy / n); r.wheels = Deg(ss / n); r.slipF /= n; const double y = sy / n; for (size_t i = 0; i < yaw.size() && !r.t90; ++i) { if (!r.t50 && yaw[i] > y * .5) r.t50 = i * DT; if (yaw[i] > y * .9) r.t90 = i * DT; } return r;
}
// Keys held at speed: after the turn-in the car must keep turning. It used to lose a third of its turning for half a second.
static Ground TurnFlat(const V3& f, const V3& d, double l) { Ground g; const double t = -f.z / d.z; g.hit = t >= 0 && t <= l; g.p = V3(f.x, f.y, 0); return g; }
static int HoldsTurn()
{
	int bad = 0;
	for (const CarSpec& s : Catalogue()) for (int full : { 0, 1 })
	{
		Vehicle v; v.Setup(s, FactoryTune(s)); v.Reset(V3(), 0); SetAssistLevel(v.assists, 2); v.assists.feather = 1;
		const double u = 100 / 3.6, DT = 1 / 120.0; v.vel = V3(u, 0, 0); for (auto& q : v.w) q.omega = u / q.radius;
		v.gear = 1; while (v.gear < int(s.gears.size()) && v.RpmIn(v.gear) > s.redline * .7) ++v.gear; v.engOmega = v.RpmIn(v.gear) * 2 * PI_D / 60;
		KeyShaper k; std::vector<double> y;
		for (int i = 0; i < 480; ++i) { const bool on = i >= 60; const double hold = Clampd((u - v.Speed()) * .5 + .12, 0, 1); k.Update(DT, on ? 1 : 0, on && full ? 1 : hold, 0, v); Input in; in.steer = k.steer; in.throttle = on && full ? k.throttle : hold; v.Step(DT, in, TurnFlat); if (on) y.push_back(v.om.z * v.Speed() / 9.81); }
		double low = 1e9, steady = 0; size_t top = 0; for (size_t i = 0; i < 120; ++i) if (y[i] > y[top]) top = i; for (size_t i = top; i < 240; ++i) low = std::min(low, y[i]); for (size_t i = 240; i < y.size(); ++i) steady += y[i] / (y.size() - 240);
		const bool ok = low > steady * .85 && steady > .8; bad += !ok; printf("%s %-14s %s  lowest %.2f g, steady %.2f g\n", ok ? "ok  " : "FAIL", s.name.c_str(), full ? "full gas " : "held 100 ", low, steady);
	}
	printf(bad ? "%d turn checks FAILED\n" : "all turn checks passed\n", bad); return bad;
}
int main()
{
	const char* in[] = { "keys, speed held", "keys, flat out", "keys, gas off", "wheel 45 deg", "wheel 90 deg", "wheel 180 deg", "wheel full" };
	for (int lv = 2; lv >= 1; --lv) for (const CarSpec& s : Catalogue())
	{
		if (lv == 1 && s.id != Catalogue()[1].id) continue;
		Vehicle v; v.Setup(s, FactoryTune(s)); printf("%s, level %d, lock %.0f deg, tyre mu %.2f\n", s.name.c_str(), lv, Deg(v.Lock()), Compounds()[v.tune.compoundF].mu);
		for (int i = 0; i < 7; ++i) { const double wh[] = { 45, 90, 180, 360 }; const Turn r = Run(s, 100, i > 2, i > 2 ? wh[i - 3] / 360 : 1, i < 3 ? i : 0, lv, 60); printf("   %-17s %4.2f g  R %4.0f m  %4.1f deg/s  50%% %.2f s 90%% %.2f s  heading after 1 s %4.1f  front wheels %4.1f  slip F %4.1f R %4.1f  drift %.1f  %3.0f km/h\n", in[i], r.g, r.radius, r.yaw, r.t50, r.t90, r.turned1, r.wheels, r.slipF, r.slipR, r.mode, r.kmh); }
	}
	const CarSpec& s = Catalogue()[1]; printf("SPEED SWEEP %s, keys\n", s.name.c_str()); for (int k = 40; k <= 200; k += 20) { const Turn r = Run(s, k, 0, 1, 0, 2, 60), c = Run(s, k, 0, 1, 0, 2, 30); printf("   %3d km/h  %.2f g  R %4.0f m (at 0.90 g: %4.0f)  %4.1f deg/s  90%% %.2f s  cold tyres %.2f g\n", k, r.g, r.radius, k * k / 12.96 / 8.83, r.yaw, r.t90, c.g); }
	for (int c : { 1, 8, 9 }) { const CarSpec& q = Catalogue()[c]; printf("WHEEL SWEEP %s at 100 km/h, 720 degrees from end to end\n", q.name.c_str()); for (int d : { 10, 20, 30, 40, 50, 60, 75, 90, 120, 180, 270, 360 }) { const Turn r = Run(q, 100, 1, d / 360.0, 0, 2, 60); printf("   %3d deg  %.2f g  R %4.0f m\n", d, r.g, r.radius); } }
	const Course pass = MakeTouge(); printf("KUROKAMI corners, speed the road allows at 0.94 g\n"); for (int i = 3; i + 3 < int(pass.n.size()); ++i) { const double k = std::fabs(pass.n[i].k); bool top = k > .008; for (int j = -12; j <= 12; ++j) if (i + j >= 0 && i + j < int(pass.n.size()) && std::fabs(pass.n[i + j].k) > k) top = false; if (top) { printf("   at %4.0f m  R %3.0f m  %3.0f km/h\n", pass.n[i].s, 1 / k, std::sqrt(.94 * 9.81 / k) * 3.6); i += 12; } }
	return HoldsTurn();
}
