// Steering wheel, pedals, clutch and shifter, without the hardware: Tests/run_wheel_tests.bat
#include "Sim/WheelMap.h"
#include <cstdio>
#include <string>
using namespace drift;
static const double DT = 1 / 120.0; static int bad = 0;
static void ck(bool ok, const std::string& what, double v = 0) { if (!ok) ++bad; if (!ok) printf("  FAIL %s (%.3f)\n", what.c_str(), v); }
static Ground Flat(const V3& f, const V3& d, double len) { Ground g; double t = -f.z / d.z; g.hit = t >= 0 && t <= len; g.p = V3(f.x, f.y, 0); return g; }
struct Rig
{
	Vehicle v; GearHand h; WheelRaw r; double steer = 0; int binds[wbCount];
	Rig(const CarSpec& s, int level = 2) { v.Setup(s, FactoryTune(s)); v.Reset(V3(), 0); SetAssistLevel(v.assists, level); v.assists.feather = 0; v.assists.direct = true; v.assists.autoGears = false; std::copy(G29Binds(), G29Binds() + wbCount, binds); r.devs = 1; for (int i : { 1, 5, 6 }) { r.ax[i] = 65535; r.still[i] = false; } }
	void Pedal(int slot, double x) { r.ax[G29Binds()[slot] % 1000] = int(65535 * (1 - x)); }
	void Lever(int g) { for (int i = 12; i < 19; ++i) r.btn[i] = 0; if (g) r.btn[g < 0 ? 18 : 11 + g] = 1; }
	int Gate() const { for (int i = 0; i < 6; ++i) if (ReadBind(r, G29Binds()[wbGear1 + i]) > .5) return i + 1; return ReadBind(r, G29Binds()[wbReverse]) > .5 ? -1 : 0; }
	ShiftSays Step(double secs, bool up = false, bool down = false)
	{
		ShiftSays last = ShiftSays::Nothing;
		for (int i = 0; i < std::max(1, int(secs / DT)); ++i) { const double c = ReadPedal(r, 2006); const ShiftSays s = h.Update(v, Gate(), up && !i, down && !i, c, true); if (s != ShiftSays::Nothing) last = s; Input in; in.steer = steer; in.throttle = ReadPedal(r, 2001); in.brake = ReadPedal(r, 2005); in.clutch = Smooth(.12, .7, c); in.handbrake = ReadHand(r, binds); v.Step(DT, in, Flat); }
		return last;
	}
	double Kmh() const { return v.Speed() * 3.6; }
};
int main()
{
	{ // Reading
		WheelRaw r; ck(ReadPedal(r, 2001) == 0 && ReadPedal(r, 2006) == 0, "a pedal that has not reported yet counts as released"); r.ax[1] = 65535; ck(ReadPedal(r, 2001) == 0, "released gas"); r.ax[1] = 0; r.still[1] = false; ck(ReadPedal(r, 2001) == 1, "full gas"); r.ax[1] = 32767; ck(std::fabs(ReadPedal(r, 2001) - .5) < .01, "half gas");
		r.ax[0] = 65535; ck(ReadSteer(r, 1000) == 1 && ReadSteer(r, 2000) == -1, "steering ends"); ck(ReadBind(r, 99999) == 0 && ReadBind(r, -1) == 0 && ReadSteer(r, -5) == 0, "broken bindings are harmless");
		double e = 0; bool mono = true; for (double s : { .5, 1., 1.25, 3., 5. }) for (double c : { 1., 1.5, 2. }) for (double d : { 0., .05, .1 }) { double was = -2; for (double x = -1; x <= 1.0001; x += .01) { const double m = SteerMap(x, s, c, d); mono &= m >= was; was = m; if (std::fabs(m) > 1e-6 && std::fabs(m) < .999) e = std::max(e, std::fabs(SteerUnmap(m, s, c, d) - x)); } ck(SteerMap(0, s, c, d) == 0, "centre stays centre"); } ck(mono, "steering never goes backwards"); ck(e < 1e-6, "steering map can be reversed", e);
		WheelRaw a, b; a.devs = b.devs = 1; b.btn[14] = 1; ck(FindBind(a, b, wbGear1, 1000) == 14, "finds a button"); b = a; a.ax[5] = 65535; a.still[5] = false; b = a; b.ax[5] = 9000; ck(FindBind(a, b, wbBrake, 1000) == 2005, "finds a pedal"); b = a; b.ax[0] = 60000; b.still[0] = false; ck(FindBind(a, b, wbBrake, 1000) == -1, "ignores the steering while a pedal is asked for"); ck(FindBind(a, b, wbSteer, 1000) == 1000, "finds the steering"); WheelRaw u, w; w.ax[6] = 20000; w.still[6] = false; ck(FindBind(u, w, wbClutch, 1000) == 2006, "finds a pedal that wakes up", FindBind(u, w, wbClutch, 1000));
	}
	for (const CarSpec& s : Catalogue())
	{
		const std::string n = s.name + ": "; const int top = int(s.gears.size()); Rig q(s); q.Step(.3); ck(q.v.gear == 1, n + "starts in first with the paddles"); 
		q.Lever(2); ck(q.Step(.5) == ShiftSays::NeedClutch && q.v.gear == 0, n + "no gear without the clutch", q.v.gear); q.Pedal(wbGas, 1); q.Step(1); ck(q.Kmh() < 2, n + "does not drive in neutral", q.Kmh()); q.Pedal(wbGas, 0); q.Pedal(wbClutch, 1); ck(q.Step(.2) == ShiftSays::Done && q.v.gear == 2, n + "gear goes in with the clutch", q.v.gear);
		q.Lever(1); q.Step(.2); ck(q.v.gear == 1, n + "first"); q.Pedal(wbGas, .7); q.Pedal(wbClutch, 0); double was = 0; for (int g = 2; g <= std::min(4, top); ++g) { q.Step(g == 2 ? 2.5 : 3.5); ck(q.Kmh() > was + 5, n + "pulls in gear " + std::to_string(g - 1), q.Kmh()); was = q.Kmh(); q.Pedal(wbGas, 0); q.Pedal(wbClutch, 1); q.Step(.12); q.Lever(0); q.Step(.05); q.Lever(g); q.Step(.15); ck(q.v.gear == g, n + "shifts up", q.v.gear); q.Pedal(wbClutch, 0); q.Pedal(wbGas, .8); } q.Step(1.5); ck(q.Kmh() > was, n + "pulls after the shifts", q.Kmh());
		const double fast = q.Kmh(); q.Pedal(wbClutch, 1); q.Lever(-1); ck(q.Step(.2) == ShiftSays::TooFast && q.v.gear == 0, n + "no reverse at speed", q.v.gear); q.Lever(3); q.Step(.2); q.Pedal(wbClutch, 0); ck(q.v.gear == 3 || fast > 150, n + "third again", q.v.gear);
		if (q.v.gear > 0) { const int g = q.v.gear; ck(q.Step(DT, false, true) == ShiftSays::NeedClutch && q.v.gear == g, n + "paddles need the clutch too", q.v.gear); q.Pedal(wbClutch, 1); if (g < top) { q.Step(DT, true); ck(q.v.gear == g + 1, n + "paddle up", q.v.gear); } }
		q.Pedal(wbClutch, 1); q.Pedal(wbGas, 0); q.Lever(6); const ShiftSays six = q.Step(.1); ck(top >= 6 ? six == ShiftSays::Done : six == ShiftSays::NoGear && q.v.gear == 0, n + "sixth gate", q.v.gear);
		q.Pedal(wbBrake, 1); q.Step(9); ck(q.Kmh() < 3, n + "stops", q.Kmh()); q.Pedal(wbBrake, 0); q.Lever(-1); q.Step(.2); ck(q.v.gear == -1, n + "reverse", q.v.gear); q.Pedal(wbClutch, 0); q.Pedal(wbGas, .5); q.Step(2.5); ck(q.v.Forward() < -1, n + "backs up on the gas", q.v.Forward());
		q.v.Reset(V3(), 0); q.Pedal(wbGas, 0); q.Lever(-1); q.Step(.1); ck(q.v.gear == -1, n + "a reset keeps the lever's gear", q.v.gear); q.Lever(0); q.Step(.1); ck(q.v.gear == 0, n + "neutral", q.v.gear);
		q.v.assists.autoGears = true; Input in; in.throttle = 1; for (int i = 0; i < 360; ++i) q.v.Step(DT, in, Flat); ck(q.Kmh() > 25, n + "automatic leaves neutral", q.Kmh());
		// The clutch pedal as clutch and handbrake at once: half way changes gear with the wheels rolling, all the way locks the rear
		for (int slot : { int(wbHand), int(wbHand2) })
		{
			Rig p(s, 1); p.binds[slot] = 2006; p.Step(.2); p.v.vel = V3(20, 0, 0); for (auto& x : p.v.w) x.omega = 20 / x.radius; p.Pedal(wbClutch, .6); p.Lever(2); ck(p.Step(.3) == ShiftSays::Done && p.v.gear == 2, n + "a shared pedal still changes gear", p.v.gear); ck(ReadHand(p.r, p.binds) == 0 && p.v.w[2].omega * p.v.w[2].radius > 18, n + "without the handbrake half way down", p.v.w[2].omega * p.v.w[2].radius);
			p.Pedal(wbClutch, 1); p.steer = .5; ck(ReadHand(p.r, p.binds) == 1 && p.h.Try(p.v, 3, ReadPedal(p.r, 2006), true) == ShiftSays::Done, n + "all the way down is both", ReadHand(p.r, p.binds)); double most = 0; for (int i = 0; i < 12; ++i) { p.Step(.1); most = std::max(most, std::fabs(Deg(p.v.DriftAngle()))); } ck(most > 14 || s.guarded, n + "and starts a drift", most); p.r.btn[0] = 1; p.Pedal(wbClutch, 0); if (slot == wbHand2) ck(ReadHand(p.r, p.binds) == 1, n + "the first handbrake button still works"); else ck(ReadHand(p.r, p.binds) == 0, n + "releases");
		}
		// Steering and force feedback
		Rig c(s); c.Step(.2); c.v.vel = V3(20, 0, 0); for (auto& x : c.v.w) x.omega = 20 / x.radius; c.Pedal(wbClutch, 1); c.steer = .25; c.Step(.6); ck(std::fabs(c.v.steerAngle - .25 * c.v.Lock()) < .01, n + "front wheels point where the wheel does", c.v.steerAngle); const WheelForce f = FeelRoad(c.v, 1.25, 1, 0); const double hand = SteerUnmap(.25, 1.25, 1, 0); ck(f.centre < hand - .03, n + "the wheel pulls back out of a corner", f.centre - hand); ck(f.spring > .2 && f.spring <= 1, n + "with some strength", f.spring);
		Rig d(s); d.Step(.2); const double a = Rad(25); d.v.vel = V3(18 * std::cos(a), 18 * std::sin(a), 0); ck(FeelRoad(d.v, 1.25, 1, 0).centre > .15, n + "in a slide the wheel pulls into the counter-steer", FeelRoad(d.v, 1.25, 1, 0).centre);
		// Hands off: the wheel follows its motor with a little lag and must settle
		Rig o(s); o.Step(.2); o.v.vel = V3(25, 0, 0); for (auto& x : o.v.w) x.omega = 25 / x.radius; o.Pedal(wbClutch, 1); double hd = .3, vel = 0, tail = 0; for (int i = 0; i < 480; ++i) { const WheelForce m = FeelRoad(o.v, 1.25, 1, 0); vel += ((m.centre - hd) * m.spring * 260 - vel * (4 + m.damper * 22)) * DT; hd += vel * DT; o.steer = SteerMap(hd, 1.25, 1, 0); o.Step(DT); if (i > 360) tail = std::max(tail, std::fabs(hd)); } ck(tail < .06, n + "a released wheel settles in the middle", tail);
		ck(std::isfinite(o.v.pos.x + c.v.pos.x + q.v.pos.x), n + "numbers stay finite");
	}
	printf(bad ? "%d wheel check(s) failed\n" : "all wheel checks passed\n", bad); return bad != 0;
}
