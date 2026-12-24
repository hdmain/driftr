// Driving test for DRIFTR: Tests/run_sim_tests.bat
// Part 1 asks "is it a car?": grip, stability, no accidental drifts. Part 2 asks "does it drift on request?".
#include "Sim/Course.h"
#include "Sim/Traffic.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
using namespace drift;
static const double DT = 1 / 120.0;
static Ground Flat(const V3& f, const V3& d, double len) { Ground g; double t = -f.z / d.z; g.hit = t >= 0 && t <= len; g.p = V3(f.x, f.y, 0); return g; }
static double Kmh(const Vehicle& v) { return v.Speed() * 3.6; }
static Tune Stock(const CarSpec& s) { return FactoryTune(s); }

struct Rig // a car plus a keyboard player
{
	Vehicle v; KeyShaper k; double t = 0, maxSlip = 0, maxBeta = 0, latSum = 0; int n = 0; Input extra;
	Rig(const CarSpec& s, const Tune& tn, double kmh, int level = 2)
	{
		v.Setup(s, tn); v.Reset(V3(), 0); SetAssistLevel(v.assists, level); v.assists.feather = level ? 1 : 0.5; const double u = kmh / 3.6; v.vel = V3(u, 0, 0); for (auto& q : v.w) q.omega = u / q.radius;
		v.gear = 1; while (v.gear < int(s.gears.size()) && u / s.radiusR * s.gears[v.gear - 1] * s.finalDrive * 9.55 > s.redline * 0.62) ++v.gear; v.engOmega = std::max(100.0, u / s.radiusR * s.gears[v.gear - 1] * s.finalDrive * tn.finalDrive); for (int i = 0; i < 40; ++i) Keys(0, kmh > 1 ? 0.0 : 0, 0); t = maxSlip = maxBeta = latSum = 0; n = 0;
	}
	void Keys(double st, double th, double br, double hb = 0, double cl = 0) { k.Update(DT, st, th, br, v); Input in; in.steer = k.steer; in.throttle = k.throttle; in.brake = k.brake; in.handbrake = hb; in.clutch = cl; Raw(in); }
	double grip = 1;
	void Raw(const Input& in) { const double gr = grip; v.Step(DT, in, [gr](const V3& f, const V3& d, double l) { Ground g = Flat(f, d, l); g.grip = gr; return g; }); t += DT; ++n; if (v.Speed() > 3) { maxSlip = std::max(maxSlip, std::fabs(Deg(v.RearSlip()))); maxBeta = std::max(maxBeta, std::fabs(Deg(v.DriftAngle()))); } latSum += std::fabs(v.accelBody.y) / 9.81; }
	double Yaw() const { const V3 x = v.rot.Rot(V3(1, 0, 0)); return Deg(std::atan2(x.y, x.x)); }
};

struct Out
{
	double t100 = -1, top = 0, brake = 0, park = 0, loadErr = 0; bool nan = false;
	double tap[3] = {}, tapYaw[3] = {}, hold[3] = {}, holdG[3] = {}, slalom = 0, launchDev = 0, brakeTurn = 0, liftOff = 0, chicane = 0, recover = 0;
	double hbPeak = 0, hbAngle = 0, hbHold = 0, hbExit = 0, hbOver = 0, ckAngle = 0, flAngle = 0, ctlMin = 90, ctlMax = 0, manji = 0, simCruise = 0, simPower = 0, spPower = 0, understeer = 0, padHold = 0, wet = 0, preset[4] = {};
};
static const double Speeds[3] = { 50, 90, 140 };

// Keyboard player who wants about `want` degrees
static void DriftKeys(Rig& r, double want, double& prev) { const double b = Deg(r.v.RearSlip()), db = (b - prev) / DT; prev = b; const double e = want - b - db * 0.15, sd = Sgn(want); r.Keys(e > 7 ? 1 : (e < -7 ? -1 : 0), b * sd < 48, 0); }

static Out RunCar(const CarSpec& s)
{
	Out o; const Tune tn = Stock(s);
	{ Rig r(s, tn, 0); for (int i = 0; i < 400; ++i) r.Keys(0, 0, 0, 1); double L = 0; for (auto& q : r.v.w) L += q.load; o.loadErr = L / (r.v.mass * 9.81) - 1; const V3 p = r.v.pos; for (int i = 0; i < 400; ++i) r.Keys(0, 0, 0, 1); o.park = (r.v.pos - p).Len(); }
	{ // Flat-out launch with nothing but the throttle, then braking
		Rig r(s, tn, 0); while (r.t < 45) { r.Keys(0, 1, 0); if (o.t100 < 0 && Kmh(r.v) > 100) { o.t100 = r.t; o.launchDev = std::fabs(r.v.pos.y); } o.top = std::max(o.top, Kmh(r.v)); }
		while (Kmh(r.v) > 100) r.Keys(0, 0, 1); const V3 p = r.v.pos; const double t0 = r.t; while (Kmh(r.v) > 2 && r.t < t0 + 12) r.Keys(0, 0, 1); o.brake = (r.v.pos - p).Len(); }
	for (int i = 0; i < 3; ++i)
	{
		{ Rig r(s, tn, Speeds[i]); while (r.t < 2.5) r.Keys(r.t < 0.15, 1, 0); o.tap[i] = r.maxSlip; o.tapYaw[i] = std::fabs(r.Yaw()); }           // tap a steering key at full throttle
		{ Rig r(s, tn, Speeds[i]); while (r.t < 5) { if (r.t < 1) { r.latSum = 0; r.n = 0; } r.Keys(1, 1, 0); } o.hold[i] = r.maxSlip; o.holdG[i] = r.latSum / r.n; } // hold steer AND throttle flat
	}
	{ Rig r(s, tn, 80); while (r.t < 8) r.Keys(std::fmod(r.t, 1.4) < 0.7 ? 1 : -1, 1, 0); o.slalom = r.maxSlip; }
	{ Rig r(s, tn, 80); while (r.t < 4) r.Keys(r.t < 1.0 ? 1 : (r.t < 2.0 ? -1 : 0), r.t < 0.6 || r.t > 1.4, 0); o.chicane = r.maxSlip; } // lift through a chicane, no brake
	{ Rig r(s, tn, 120); while (r.t < 3) r.Keys(1, 0, 1); o.brakeTurn = r.maxSlip; }
	{ Rig r(s, tn, 90); while (r.t < 5) r.Keys(1, r.t < 2, 0); o.liftOff = r.maxSlip; }
	{ // Handbrake drift, held with keys, then let go of everything
		Rig r(s, tn, 70); double prev = 0; while (r.t < 0.75) r.Keys(1, 1, 0, r.t > 0.25); while (r.t < 1.5) DriftKeys(r, 30, prev); o.hbAngle = Deg(r.v.RearSlip());
		while (r.t < 10) { DriftKeys(r, 30, prev); if (Deg(r.v.RearSlip()) > 12 && Deg(r.v.RearSlip()) < 60 && r.v.Speed() > 5) o.hbHold += DT; }
		{ const double t0 = r.t; double calm = t0; double worst = 0; while (r.t < t0 + 4) { r.Keys(0, 0, 0); const double b = Deg(r.v.RearSlip()); if (std::fabs(b) > 6) calm = r.t; if (r.t > t0) worst = std::max(worst, -b); } o.hbExit = calm - t0; o.hbOver = worst; } }
	{ Rig r(s, tn, 70); while (r.t < 2) r.Keys(1, 0, 0, r.t > 0.3 && r.t < 1.0); o.hbPeak = r.maxSlip; }
	{ // Player can choose the angle: ask for 18 then 40 degrees
		for (int g = 0; g < 2; ++g) { Rig r(s, tn, 70); double prev = 0, sum = 0; int m = 0; while (r.t < 0.75) r.Keys(1, 1, 0, r.t > 0.25); while (r.t < 9) { DriftKeys(r, g ? 40 : 18, prev); if (r.t > 4) { sum += Deg(r.v.RearSlip()); ++m; } } (g ? o.ctlMax : o.ctlMin) = sum / m; } }
	{ Rig r(s, tn, 70); double prev = 0; int last = 1; while (r.t < 0.75) r.Keys(1, 1, 0, r.t > 0.25); while (r.t < 24) { const int sd = int(r.t / 4) & 1 ? -1 : 1; DriftKeys(r, 30 * sd, prev); if (r.n % 480 == 470 && Deg(r.v.RearSlip()) * sd > 12) ++o.manji; last = sd; } (void)last; }
	{ Rig r(s, tn, 60); double prev = 0; while (r.t < 1.1) r.Keys(1, 1, 0, 0, r.t > 0.5 && r.t < 0.75); while (r.t < 3) { DriftKeys(r, 30, prev); o.ckAngle = std::max(o.ckAngle, Deg(r.v.RearSlip())); } }
	{ Rig r(s, tn, 90); double prev = 0; while (r.t < 0.8) r.Keys(-1, 1, 0); while (r.t < 1.05) r.Keys(1, 0, 1); while (r.t < 1.6) r.Keys(1, 1, 0); while (r.t < 3.5) { DriftKeys(r, 30, prev); o.flAngle = std::max(o.flAngle, Deg(r.v.RearSlip())); } }
	{ // Analogue pad, sport level
		Rig r(s, tn, 70, 1); r.v.assists.feather = 0; double prev = 0; while (r.t < 11) { const double b = Deg(r.v.RearSlip()), db = (b - prev) / DT; prev = b; Input in; if (r.t < 0.75) { in.steer = 1; in.throttle = 0.7; in.handbrake = r.t > 0.25; } else { in.steer = Clampd((32 - b) * 0.035 - db * 0.010, -1, 1); in.throttle = Clampd(0.85 + (32 - b) * 0.02, 0.2, 1); } r.Raw(in); if (r.t > 2 && b > 12 && b < 60 && r.v.Speed() > 5) o.padHold += DT; } }
	{ // Every aid off: moderate driving must still grip, and flat throttle in a corner must show the drivetrain
		Rig r(s, tn, 80, 0); r.v.assists.steerLimit = 0; while (r.t < 6) { Input in; in.steer = std::min(0.20, r.t * 0.2); in.throttle = Clampd((22 - r.v.Speed()) * 0.3, 0, 0.5 * std::min(1.0, 450 / r.v.PeakPowerKw())); r.Raw(in); } o.simCruise = r.maxSlip;
		for (int l = 0; l < 2; ++l) { Rig q(s, tn, 45, l); while (q.t < 1.5) { Input in; in.steer = std::min(0.8, q.t * 2); in.throttle = 0.25; q.Raw(in); } double fr = 0; int m = 0; while (q.t < 4) { Input in; in.steer = 0.8; in.throttle = 1; q.Raw(in); const V3 lv = q.v.rot.Inv(q.v.vel), lo = q.v.rot.Inv(q.v.om); const double af = std::fabs(std::atan2(lv.y + lo.z * q.v.w[0].mount.x, std::max(1.0, lv.x)) - q.v.steerAngle), ar = std::fabs(q.v.RearSlip()); fr += Deg(af - ar); ++m; } (l ? o.spPower : o.simPower) = q.maxSlip; if (!l) o.understeer = fr / m; } }
	{ Rig r(s, tn, 80); r.grip = 0.8; while (r.t < 5) r.Keys(1, 1, 0); o.wet = r.maxSlip; }
	for (int p = 1; p < 4; ++p) { Rig r(s, PresetTune(s, p), 80); while (r.t < 5) r.Keys(1, 1, 0); o.preset[p] = r.maxSlip; }
	{ Rig r(s, tn, 80); r.v.om.z = 1.6; while (r.t < 2) r.Keys(0, 0, 0); o.recover = std::fabs(Deg(r.v.RearSlip())) + std::fabs(r.v.om.z) * 10; }                   // knocked sideways: does it settle?
	return o;
}

struct Lap { double time = 0, prog = 0, off = 0, maxLat = 0, score = 0, drift = 0, slip = 0, kmh = 0; };
// The mountain road itself: wide enough to drift on, never crossing itself, and no ground poking through the asphalt
static int PassShape()
{
	const Course c = MakeTouge(); const int N = int(c.n.size()); int bad = 0; auto ck = [&](bool ok, const char* w, double v) { if (!ok) { printf("  FAIL pass road: %s (%.2f)\n", w, v); ++bad; } };
	double thin = 99, turn = 1e9, gap = 1e9, low = 1e9, poke = -1e9, lot = 0, steep = 0;
	for (int i = 0; i < N; ++i)
	{
		const Node& a = c.n[i]; thin = std::min(thin, a.half * 2); low = std::min(low, a.p.z); if (std::fabs(a.k) > 1e-4) turn = std::min(turn, 1 / std::fabs(a.k) - a.half - 7); if (a.half > 24) lot += 4; steep = std::max(steep, std::fabs(a.dir.z));
		for (int j = i + 45; j < N; ++j) gap = std::min(gap, std::hypot(a.p.x - c.n[j].p.x, a.p.y - c.n[j].p.y) - a.half - c.n[j].half - 14);
	}
	const double Cs = 7.5; // the same grid the game builds its terrain on
	auto corner = [&](double x, double y) { const double fx = std::floor(x / Cs), fy = std::floor(y / Cs), u = x / Cs - fx, v = y / Cs - fy; auto h = [&](double i, double j) { return c.Hill(i * Cs, j * Cs); }; return (h(fx, fy) * (1 - u) + h(fx + 1, fy) * u) * (1 - v) + (h(fx, fy + 1) * (1 - u) + h(fx + 1, fy + 1) * u) * v; };
	for (int i = 0; i < N; ++i) for (int q = -4; q <= 4; ++q) { const Node& a = c.n[i]; const double l = q / 4.0 * a.half; const V3 p = a.p + a.right * l; poke = std::max(poke, corner(p.x, p.y) - (a.p.z - Clampd(a.k * 260, -.45, .45) * l * .11)); }
	printf("PASS ROAD %.0f m, narrowest %.1f m, open lots %.0f m, tightest inside radius %.1f m, gap between sections %.1f m, highest ground %.2f m, steepest %.1f%%, lowest %.0f m\n", c.length, thin, lot, turn, gap, poke, steep * 100, low);
	ck(c.length > 3900, "length", c.length); ck(thin > 15, "narrow", thin); ck(lot > 200, "open lots", lot); ck(turn > 4, "inside of a hairpin folds over", turn); ck(gap > 5, "sections touch", gap); ck(poke < -.1, "ground through the asphalt", poke); ck(low > 5, "too low", low); return bad;
}
// The three closed roads: no folds, no sections on top of each other, no ground through the surface
static int LoopShapes()
{
	int bad = 0; const Course cs[4] = { MakeCircuit(), MakeSnow(), MakeAirfield(), MakeBiedronka() }; const char* nm[4] = { "circuit", "snow", "airfield", "biedronka" }; const double need[4] = { 14, 14, 0, 14 };
	for (int m = 0; m < 4; ++m)
	{
		const Course& c = cs[m]; const int N = int(c.n.size()); auto ck = [&](bool ok, const char* w, double v) { if (!ok) { printf("  FAIL %s road: %s (%.2f)\n", nm[m], w, v); ++bad; } }; double r = 1e9, gap = 1e9, steep = 0, step = 0, poke = -1e9, off = 0;
		for (int i = 0; i < N; ++i)
		{
			const Node& a = c.n[i]; if (std::fabs(a.k) > 1e-4) r = std::min(r, 1 / std::fabs(a.k)); steep = std::max(steep, std::fabs(a.dir.z)); step = std::max(step, (c.n[(i + 1) % N].p - a.p).Len());
			for (int j = i + 25; j < N; ++j) if (N - j + i >= 25) gap = std::min(gap, std::hypot(a.p.x - c.n[j].p.x, a.p.y - c.n[j].p.y) - 2 * a.half);
			for (int q = -4; q <= 4; ++q)
			{
				const double l = q / 4.0 * (a.half + 1); const V3 p = a.p + a.right * l;
				if (m == 1) { const double C = 6; const double fx = std::floor(p.x / C), fy = std::floor(p.y / C), u = p.x / C - fx, v = p.y / C - fy; auto h = [&](double x, double y) { return SnowGround(c, x * C, y * C); }; poke = std::max(poke, (h(fx, fy) * (1 - u) + h(fx + 1, fy) * u) * (1 - v) + (h(fx, fy + 1) * (1 - u) + h(fx + 1, fy + 1) * u) * v - a.p.z); }
				if (m == 2) { bool in = false; for (auto& z : AirfieldPaving) in |= p.x >= z.x0 && p.x <= z.x1 && p.y >= z.y0 && p.y <= z.y1; off += !in; }
			}
		}
		printf("LOOP %-9s %.0f m, tightest radius %.0f m, gap between sections %.0f m, steepest %.1f%%, longest step %.1f m, highest ground %.2f m, off the concrete %.0f\n", nm[m], c.length, r, gap, steep * 100, step, poke, off);
		ck(c.length > 1200, "too short", c.length); ck(r > c.n[0].half + 6, "folds over", r); ck(gap > need[m], "sections too close", gap); ck(steep < .12, "too steep", steep); ck(step < 6, "nodes too far apart", step); if (m == 1) ck(poke < -.1, "ground through the snow", poke); ck(off == 0, "leaves the concrete", off);
	}
	return bad;
}
static Lap RunCourse(const Course& c, const CarSpec& s, bool grip, double mu = 1)
{
	Lap r; Vehicle v; v.Setup(s, Stock(s)); SetAssistLevel(v.assists, 2); if (grip) v.assists.feather = 1; DriftAI ai; ai.grip = grip; ai.aggression = (grip ? 0.85 : (c.loop ? 1.0 : 0.95)) * (mu < 1 ? mu * .85 : 1); DriftScore sc; KeyShaper ks;
	v.Reset(c.n[0].p, std::atan2(c.n[0].dir.y, c.n[0].dir.x)); double tm = 0, last = 0, dist = 0, stuck = 0;
	GroundFn g = [&](const V3& f, const V3& d, double len) { Ground q; const int i = c.Nearest(f, ai.hint, 30); const Node& o = c.n[i]; const V3 n = o.dir.Cross(o.right).Unit(); q.grip = mu; q.n = n.z < 0 ? n * -1 : n; const double k = (o.p - f).Dot(q.n) / d.Dot(q.n); q.hit = k >= 0 && k <= len; q.p = f + d * k; return q; };
	for (; tm < 420 && dist < c.length * 0.985; tm += DT)
	{
		Input in = ai.Drive(v, c, DT); if (grip) { ks.Update(DT, in.steer, in.throttle, in.brake, v); in.steer = ks.steer; in.throttle = ks.throttle; in.brake = ks.brake; }
		v.Step(DT, in, g); sc.Update(DT, v, 9); if (v.Speed() > 4) r.slip = std::max(r.slip, std::fabs(Deg(v.RearSlip())));
		const double now = c.n[ai.hint].s; double d = now - last; if (c.loop && d < -c.length / 2) d += c.length; if (c.loop && d > c.length / 2) d -= c.length; dist += d; last = now;
		r.maxLat = std::max(r.maxLat, std::fabs(ai.lateral) - c.n[ai.hint].half); if (std::fabs(ai.lateral) > c.n[ai.hint].half - 0.6) r.off += DT; if (sc.active) r.drift += DT; sc.events.clear();
		if (v.Speed() < 1 && tm > 4) stuck += DT; else stuck = 0; if (stuck > 6) break;
	}
	sc.BankNow(); r.time = tm; r.prog = dist / c.length; r.score = sc.total; r.kmh = dist / tm * 3.6; return r;
}

// One tuning change, one number: average cornering g and rear slip on a fixed manoeuvre
struct Feel { double g, slip, t100, power; };
static Feel Probe(const CarSpec& s, const Tune& t) { Feel f{}; { Rig r(s, t, 80, 0); r.v.assists.steerLimit = 0; r.v.assists.feather = 0; while (r.t < 6) { Input in; in.steer = std::min(1.0, r.t * 0.12); in.throttle = Clampd((22 - r.v.Speed()) * 0.4, 0, 0.7); r.Raw(in); f.g = std::max(f.g, std::fabs(r.v.accelBody.y) / 9.81); } f.slip = Deg(std::fabs(r.v.RearSlip())); } { Rig r(s, t, 0); while (r.t < 25 && Kmh(r.v) < 100) r.Keys(0, 1, 0); f.t100 = r.t; } { Rig r(s, t, 50, 0); r.v.assists.steerLimit = 0; r.v.assists.feather = 0; while (r.t < 3.2) { Input in; in.steer = std::min(0.45, r.t * 0.4); in.throttle = r.t < 1.5 ? 0.2 : 0.62; r.Raw(in); } f.power = r.v.om.z / std::max(1.0, r.v.Speed()) * 100; } return f; }

static void Line(const Vehicle& v, double t, const Input& in) { printf("t%5.2f slip%6.1f v%6.1f g%d rpm%5.0f in%5.2f road%6.1f thr%4.2f eff%4.2f tcs%4.2f mode%4.2f yaw%5.2f clu%4.2f wF%5.1f wR%5.1f satF%5.2f satR%5.2f\n", t, Deg(v.RearSlip()), Kmh(v), v.gear, v.Rpm(), in.steer, Deg(v.steerAngle), in.throttle, v.throttleEff, v.tractionCut, v.driftMode, v.om.z, v.clutchEng, v.w[0].omega, v.w[2].omega, v.w[0].sat, v.w[3].sat); }
static int Trace(const char* id, const char* what)
{
	const CarSpec* s = &Catalogue()[0]; for (auto& c : Catalogue()) if (c.id == id) s = &c; Rig r(*s, Stock(*s), !strcmp(what, "launch") ? 0 : 70); double prev = 0; int i = 0;
	while (r.t < 13)
	{
		if (!strcmp(what, "launch")) { Input in; in.throttle = 1; r.Raw(in); if (r.t > 4) break; }
		else if (!strcmp(what, "ai")) { static Course c = MakeCity(88); static DriftAI ai; r.v.assists.feather = 0; if (i == 0) r.v.Reset(c.n[0].p, std::atan2(c.n[0].dir.y, c.n[0].dir.x)); Input in = ai.Drive(r.v, c, DT); r.Raw(in); if (i++ % 40 == 0) { printf("lat %.1f hb%.0f br%.2f ", ai.lateral, in.handbrake, in.brake); Line(r.v, r.t, in); } if (r.t > 7) break; continue; }
		else if (r.t < 0.75) r.Keys(1, 1, 0, r.t > 0.25); else DriftKeys(r, !strcmp(what, "manji") ? (int(r.t / 4) & 1 ? -30 : 30) : atof(what), prev);
		Input sh; sh.steer = r.k.steer; sh.throttle = r.k.throttle; if (i++ % 18 == 0) Line(r.v, r.t, sh);
	}
	return 0;
}
// ---- Expressway: traffic behaves, hits stay sane, and every car is stable at top speed
static int HighwayTests()
{
	int fail = 0; auto ck = [&](bool ok, const char* w, double v) { if (!ok) { printf("  FAIL highway %s (%.2f)\n", w, v); ++fail; } }; const Course c = MakeHighway(); double kmax = 0, gap = 0; for (auto& q : c.n) kmax = std::max(kmax, std::fabs(q.k)); for (size_t i = 0; i < c.n.size(); ++i) gap = std::max(gap, (c.n[(i + 1) % c.n.size()].p - c.n[i].p).Len());
	printf("EXPRESSWAY %.0f m, tightest radius %.0f m, node gap %.1f\n", c.length, 1 / kmax, gap); ck(1 / kmax > 450, "too tight", 1 / kmax);
	for (int mode = 0; mode < 3; ++mode) // 0 cruise with traffic, 1 weave at 200, 2 stand still in the fast lane
	{
		Traffic t; t.types = { {2.2,.88,1.4,1300},{2.3,.9,1.4,1450},{2.65,1,2.1,2100},{2.1,.86,1.4,1100},{4.1,1.22,3.4,7500,true},{2.25,.9,1.5,1500},{7.6,1.27,3.9,22000,true} }; Player p; p.s = 100; p.lat = mode == 2 ? -5.4 : 5.4; const double cruise = mode == 0 ? 30 : (mode == 1 ? 56 : 0); p.v = cruise; const Node n0 = c.At(p.s); p.pos = n0.p + n0.right * p.lat; t.Start(&c, 74, 50, p);
		double overlap = 0, off = p.lat, sp = cruise, lanes = 0, slow = 0, sum = 0, own = 0, mx = 0; int steps = 0, touch = 0, misses = 0; std::vector<int> last(t.cars.size(), -1);
		for (double T = 0; T < 90; T += DT, ++steps)
		{
			if (mode < 2) { t.Pilot(p, cruise, off, sp); p.v += Clampd(sp - p.v, -9 * DT, 5 * DT); } p.v = std::max(0.0, p.v); p.lat += Clampd(off - p.lat, -3.2 * DT, 3.2 * DT); p.s = std::fmod(p.s + p.v * DT, c.length); const Node n = c.At(p.s); p.pos = n.p + n.right * p.lat; p.yaw = std::atan2(n.dir.y, n.dir.x); p.vel = n.dir * p.v; t.Step(DT, p); misses += int(t.nearMiss.size()); t.nearMiss.clear();
			const Obb me(p.pos.x, p.pos.y, p.yaw, p.hx, p.hy); for (size_t i = 0; i < t.cars.size(); ++i) { auto& a = t.cars[i]; if (!a.on) { last[i] = -1; continue; } Contact o; if (t.Hit(i, me, p.pos.z, o)) ++touch; if (last[i] >= 0 && last[i] != a.lane) ++lanes; last[i] = a.lane; mx = std::max(mx, std::fabs(a.v)); if (a.dir > 0) { sum += a.v; own += 1; } for (size_t j = i + 1; j < t.cars.size(); ++j) { auto& b = t.cars[j]; Contact q; if (b.on && Overlap(t.Box(a), t.Box(b), q)) overlap = std::max(overlap, q.depth); } } slow += p.v;
		}
		printf("   traffic mode %d: %3.0f own cars in view, %3.0f km/h average, %3.0f lane changes, worst overlap %.2f m, bot %3.0f km/h, frames touching %d, near misses %d\n", mode, own / steps, sum / own * 3.6, lanes, overlap, slow / steps * 3.6, touch, misses);
		ck(overlap < .05, "traffic drives through itself", overlap); ck(own / steps > 28, "road is empty", own / steps); ck(mode == 2 || touch < 30, "traffic hits a careful driver", touch); if (mode == 2) ck(touch == 0, "traffic runs into a parked car", touch); if (mode < 2) ck(lanes > 8, "nobody changes lanes", lanes);
	}
	{ // Pile-up: shove a car hard and let the rest cope
		Traffic t; t.types = { {2.2,.88,1.4,1300},{7.6,1.27,3.9,22000,true},{2.3,.9,1.4,1450} }; Player p; p.s = 50; p.lat = 9; p.v = 0; const Node n = c.At(50); p.pos = n.p + n.right * 9; t.Start(&c, 74, 50, p); double far = 0, mv = 0; bool bad = false;
		for (int i = 0; i < 60 * 120; ++i) { if (i % 600 == 0) for (size_t k = i / 600; k < t.cars.size(); k += 9) if (t.cars[k].on) { auto& q = t.cars[k]; const double m = t.types[q.type].mass; t.Push(k, q.pos.x + 1, q.pos.y + .5, m * ((i / 600 + k) % 2 ? 9 : -7), m * 6); } t.Step(DT, p); for (auto& q : t.cars) if (q.on) { bad |= !std::isfinite(q.pos.x + q.pos.y + q.v + q.yaw + q.om); mv = std::max(mv, q.vel.Len()); const double lo = q.dir > 0 ? Highway::Left : Highway::Mirror(Highway::Right), hi = q.dir > 0 ? Highway::Right : Highway::Mirror(Highway::Left); far = std::max(far, std::max(lo - q.lat, q.lat - hi)); } }
		printf("   pile-ups: fastest wreck %.0f m/s, furthest past a barrier %.2f m\n", mv, far); ck(!bad, "traffic exploded", 0); ck(mv < 60, "wreck gains energy", mv); ck(far < .3, "wreck leaves the road", far); }
	{ // Shapes
		Contact o; const Obb a(0, 0, 0, 2, 1); ck(Overlap(a, Obb(3, .2, 0, 1.5, 1), o) && std::fabs(o.depth - .5) < 1e-9 && o.nx < -.9, "box contact", o.depth); ck(!Overlap(a, Obb(4, 0, 0, 1.5, 1), o), "box false hit", 0); ck(OverlapCircle(a, 2.1, 0, .2, o) && o.nx < -.9 && std::fabs(o.depth - .1) < 1e-9, "post contact", o.depth); ck(!OverlapCircle(a, 2.2, 1.2, .2, o), "post false hit", 0);
		SolidSet S; for (int i = 0; i < 4000; ++i) S.Post((i % 100) * 7.0 - 350, (i / 100) * 7.0 - 140, .3, 0, 5); int n = 0; for (int i = 0; i < 100; ++i) { int k = 0; S.Touch(Obb((i % 100) * 7.0 - 350, 0, .3, 2.1, .9), .2, 1, [&](const Contact&) { ++k; }); n += k == 1; } ck(n == 100, "post grid misses things", n); n = 0; S.Touch(Obb(0, 0, 0, 2, 1), 6, 7, [&](const Contact&) { ++n; }); ck(n == 0, "post height ignored", n); }
	printf("   %-12s %8s %8s %8s %8s\n", "HIGH SPEED", "top km/h", "tap slip", "lane chg", "brake");
	for (const CarSpec& s : Catalogue())
	{
		Rig a(s, Stock(s), 150); while (a.t < 40) a.Keys(0, 1, 0); const double top = Kmh(a.v), v = std::min(250.0, top * .95); Rig b(s, Stock(s), v); while (b.t < .15) b.Keys(1, 1, 0); while (b.t < 2) b.Keys(0, 1, 0); const double tap = b.maxSlip;
		Rig d(s, Stock(s), v); while (d.t < .6) d.Keys(1, 1, 0); while (d.t < 1.2) d.Keys(-1, 1, 0); while (d.t < 4) d.Keys(0, 1, 0); const double lc = d.maxSlip, side = d.v.pos.y; Rig e(s, Stock(s), v); while (Kmh(e.v) > 60 && e.t < 12) e.Keys(0, 0, 1); printf("   %-12s %8.0f %8.1f %8.1f %8.1f   (moved %.1f m)\n", s.name.c_str(), top, tap, lc, e.maxSlip, side);
		ck(tap < 4, "unstable tap at speed", tap); ck(lc < 9, "slides in a fast lane change", lc); ck(std::fabs(side) > 1.5, "will not change lane at speed", side); ck(e.maxSlip < 6, "unstable braking from speed", e.maxSlip); ck(top > 170, "too slow for an expressway", top);
	}
	return fail;
}
int main(int argc, char** argv)
{
	if (argc > 2) return Trace(argv[1], argv[2]); if (argc == 2) { const int f = HighwayTests(); printf(f ? "%d highway checks FAILED\n" : "all highway checks passed\n", f); return f; }
	const int passBad = PassShape() + LoopShapes();
	const auto& C = Catalogue(); const int N = int(C.size()); std::vector<Out> out(N); std::vector<std::thread> th; constexpr int NC = 7; const Course cs[NC] = { MakeTouge(), MakeCity(88), MakeDocks(), MakeCircuit(), MakeSnow(), MakeAirfield(), MakeBiedronka() }; const char* nm[NC] = { "touge", "city", "docks", "circuit", "snow", "airfield", "biedronka" }; static Lap lap[2][NC][16]; Feel fl[9]; const char* fn[9] = { "stock", "sport tyres", "hard rear tyres", "+13% weight", "soft springs", "stiff rear bar", "welded diff", "open diff", "engine stage 3" };
	for (int i = 0; i < N; ++i) th.emplace_back([&, i] { out[i] = RunCar(C[i]); for (int m = 0; m < 2; ++m) for (int k = 0; k < NC; ++k) lap[m][k][i] = RunCourse(cs[k], C[i], m == 0, k == 4 ? SnowGrip : 1); });
	th.emplace_back([&] { for (int i = 0; i < 9; ++i) { Tune t = Stock(C[1]); if (i == 1) t.compoundF = t.compoundR = 2; if (i == 2) t.compoundR = 0; if (i == 3) t.weight = 1.10; if (i == 4) t.springF = t.springR = 0.6; if (i == 5) t.arbR = 2.0; if (i == 6) t.diff = DiffType::Welded; if (i == 7) t.diff = DiffType::Open; if (i == 8) t.engineStage = 3; fl[i] = Probe(C[1], t); } });
	for (auto& t : th) t.join();
	int fail = passBad; auto ck = [&](bool ok, const std::string& c, const char* w, double val) { if (!ok) { printf("  FAIL %-13s %s (%.2f)\n", c.c_str(), w, val); ++fail; } };
	for (auto& c : C) { Vehicle v; v.Setup(c, Stock(c)); printf("%-12s %5.0f hp %5.0f Nm\n", c.name.c_str(), v.PeakPowerKw() * 1.341, v.PeakTorque()); }
	printf("NORMAL DRIVING, keyboard, street level. Numbers are the worst rear slip angle in degrees\n%-12s %5s %5s %5s | %-14s | %-14s | %-14s | %5s %5s %5s %5s %5s | %s\n", "car", "0-100", "top", "100-0", "tap steer", "hold W+D", "corner g", "slalm", "chicn", "brake", "lift", "settl", "aids off");
	for (int i = 0; i < N; ++i) { const Out& o = out[i]; printf("%-12s %5.1f %5.0f %5.1f | %4.1f %4.1f %4.1f | %4.1f %4.1f %4.1f | %4.2f %4.2f %4.2f | %5.1f %5.1f %5.1f %5.1f %5.1f | %4.1f | wet %4.1f  drift/grip/angle setups %4.1f %4.1f %4.1f\n", C[i].name.c_str(), o.t100, o.top, o.brake, o.tap[0], o.tap[1], o.tap[2], o.hold[0], o.hold[1], o.hold[2], o.holdG[0], o.holdG[1], o.holdG[2], o.slalom, o.chicane, o.brakeTurn, o.liftOff, o.recover, o.simCruise, o.wet, o.preset[1], o.preset[2], o.preset[3]); }
	printf("DRIFTING ON REQUEST, keyboard\n%-12s %6s %6s %6s %6s | %9s %5s | %6s %6s %6s | %7s %7s %7s\n", "car", "h.brk", "held", "exit s", "overs", "ask18/40", "manji", "clutch", "flick", "pad", "P sim", "P sport", "F-R slip");
	for (int i = 0; i < N; ++i) { const Out& o = out[i]; printf("%-12s %6.0f %5.1fs %6.2f %6.1f | %4.0f/%4.0f %3.0f/6 | %6.0f %6.0f %5.1fs | %7.1f %7.1f %7.1f\n", C[i].name.c_str(), o.hbAngle, o.hbHold, o.hbExit, o.hbOver, o.ctlMin, o.ctlMax, o.manji, o.ckAngle, o.flAngle, o.padHold, o.simPower, o.spPower, o.understeer); }
	for (int m = 0; m < 2; ++m) for (int k = 0; k < NC; ++k) { printf("%s, %s\n", m ? "DRIFT LAP" : "GRIP LAP on keys", nm[k]); for (int i = 0; i < N; ++i) { const Lap& l = lap[m][k][i]; printf("   %-12s %5.1fs %3.0f%% avg %3.0f km/h  off %4.1fs worst %5.1fm  max slip %5.1f  drift %5.1fs\n", C[i].name.c_str(), l.time, l.prog * 100, l.kmh, l.off, l.maxLat, l.slip, l.drift); } }
	printf("TUNING, SYLPH S\n"); for (int i = 0; i < 9; ++i) printf("   %-16s max %.3f g  rear slip %5.1f  0-100 %.2f  turn-in under power %.2f\n", fn[i], fl[i].g, fl[i].slip, fl[i].t100, fl[i].power);
	for (int i = 0; i < N; ++i)
	{
		const Out& o = out[i]; const std::string& n = C[i].name; const Layout L = C[i].layout;
		ck(std::fabs(o.loadErr) < 0.02, n, "wheel loads do not sum to weight", o.loadErr); ck(o.park < 0.02, n, "creeps when parked", o.park); ck(o.t100 > (C[i].guarded ? 2.4 : 3) && o.t100 < (C[i].guarded ? 3.7 : 11), n, "0-100 out of range", o.t100); ck(o.brake > (C[i].guarded ? 25 : 28) && o.brake < 50, n, "braking distance", o.brake); ck(o.launchDev < 0.5, n, "does not launch straight", o.launchDev);
		for (int k = 0; k < 3; ++k) { ck(o.tap[k] < 4, n, "slides from a steering tap", o.tap[k]); ck(o.tapYaw[k] > 0.8, n, "ignores a steering tap", o.tapYaw[k]); ck(o.hold[k] < 9, n, "slides when cornering flat out", o.hold[k]); ck(o.holdG[k] > 0.62, n, "will not corner", o.holdG[k]); }
		ck(o.slalom < 10, n, "slides in a slalom", o.slalom); ck(o.chicane < 10, n, "slides in a chicane", o.chicane); ck(o.brakeTurn < 9, n, "spins when braking in a corner", o.brakeTurn); ck(o.liftOff < 9, n, "spins on lift-off", o.liftOff); ck(o.recover < 6, n, "does not settle after a knock", o.recover); ck(o.simCruise < 6, n, "cannot cruise with aids off", o.simCruise);
		ck(o.wet < 10, n, "slides in the rain", o.wet); for (int p = 1; p < 4; ++p) ck(o.preset[p] < 11, n, "preset cannot drive normally", o.preset[p]);
		ck(o.hbExit < 2.2, n, "slow to regain grip", o.hbExit); ck(o.hbOver < 14, n, "snaps the other way on exit", o.hbOver);
		if (C[i].guarded) { ck(std::max(o.hbPeak, std::max(std::fabs(o.hbAngle), std::max(o.ckAngle, o.flAngle))) < 9, n, "drifts although it must not", o.hbPeak); ck(o.hbHold < 0.1, n, "holds a drift", o.hbHold); ck(o.simPower < 9, n, "systems can be switched off", o.simPower); }
		else if (L != Layout::FWD) { ck(o.hbAngle > 14, n, "handbrake does not start a drift", o.hbAngle); ck(o.hbHold > 7, n, "drift dies", o.hbHold); ck(o.manji >= 5, n, "cannot link drifts", o.manji); ck(o.ckAngle > 14, n, "clutch kick does nothing", o.ckAngle); ck(o.flAngle > 14, n, "flick does nothing", o.flAngle); ck(o.ctlMax - o.ctlMin > 9, n, "player cannot choose the angle", o.ctlMax - o.ctlMin); ck(o.padHold > 7, n, "drift dies on a pad", o.padHold); }
		else { ck(o.hbPeak > 10, n, "handbrake does not rotate it", o.hbAngle); }
		if (L == Layout::RWD) ck(o.simPower > 14, n, "no power oversteer with aids off", o.simPower);
		if (L == Layout::FWD) ck(o.understeer > 2 && o.simPower < 9, n, "FWD should push wide under power", o.understeer);
		for (int k = 0; k < NC; ++k) { ck(lap[0][k][i].prog > 0.97, n, "grip lap not finished", lap[0][k][i].prog); ck(lap[0][k][i].slip < (k == 4 ? 12 : 10), n, "slides on a normal lap", lap[0][k][i].slip); ck(lap[0][k][i].off < 0.5, n, "leaves the road on a normal lap", lap[0][k][i].off); ck(lap[1][k][i].prog > 0.97, n, "drift lap not finished", lap[1][k][i].prog); }
	}
	ck(fl[1].g > fl[0].g * 1.04, "tuning", "sport tyres add no grip", fl[1].g); ck(fl[2].slip > fl[0].slip + 0.4, "tuning", "hard rears do not loosen the rear", fl[2].slip); ck(fl[3].t100 > fl[0].t100 * 1.03, "tuning", "weight does not matter", fl[3].t100); ck(fl[5].slip > fl[0].slip + 0.2, "tuning", "rear bar does not matter", fl[5].slip); ck(fl[8].t100 < fl[0].t100 * 0.97, "tuning", "power does not matter", fl[8].t100);
	ck(std::fabs(fl[6].power - fl[7].power) > 0.1 * std::fabs(fl[0].power), "tuning", "differential does not matter", fl[6].power - fl[7].power);
	printf(fail ? "%d check(s) failed\n" : "all checks passed\n", fail); return fail != 0;
}
