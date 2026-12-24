#include "Sim/Course.h"

namespace drift
{
void Course::Finish(double half)
{
	const int N = int(n.size()); double s = 0;
	for (int i = 0; i < N; ++i)
	{
		const V3 a = n[loop ? (i + N - 1) % N : std::max(0, i - 1)].p, b = n[loop ? (i + 1) % N : std::min(N - 1, i + 1)].p;
		n[i].dir = (b - a).Unit(); V3 f(n[i].dir.x, n[i].dir.y, 0); f = f.Unit(); n[i].right = V3(-f.y, f.x, 0);
		if (i) s += (n[i].p - n[i - 1].p).Len();
		n[i].s = s; if (half > 0) n[i].half = half;
	}
	length = s + (loop ? (n[0].p - n[N - 1].p).Len() : 0);
	std::vector<double> k(N, 0);
	for (int i = 0; i < N; ++i)
	{
		const int a = loop ? (i + N - 1) % N : std::max(0, i - 1), b = loop ? (i + 1) % N : std::min(N - 1, i + 1);
		const V3 d0 = n[a].dir, d1 = n[b].dir; double t = std::atan2(d0.x * d1.y - d0.y * d1.x, d0.x * d1.x + d0.y * d1.y);
		k[i] = t / std::max(0.5, (n[b].p - n[a].p).Len());
	}
	for (int i = 0; i < N; ++i) { double q = 0; for (int j = -2; j <= 2; ++j) q += k[loop ? (i + j + N) % N : std::max(0, std::min(N - 1, i + j))]; n[i].k = q / 5; }
}
int Course::Nearest(const V3& p, int hint, int win) const
{
	const int N = int(n.size()); int best = 0; double bd = 1e18;
	const int a = hint < 0 ? 0 : hint - win, b = hint < 0 ? N - 1 : hint + win;
	for (int j = a; j <= b; ++j)
	{
		int i = j; if (loop) i = (j % N + N) % N; else if (j < 0 || j >= N) continue;
		const V3 d = n[i].p - p; const double q = d.x * d.x + d.y * d.y + d.z * d.z * 4; if (q < bd) { bd = q; best = i; }
	}
	return best;
}
Node Course::At(double s) const
{
	const int N = int(n.size()); if (loop) { s = std::fmod(s, length); if (s < 0) s += length; } else s = Clampd(s, 0, length);
	int lo = 0, hi = N - 1; while (lo < hi) { const int m = (lo + hi + 1) / 2; if (n[m].s <= s) lo = m; else hi = m - 1; }
	const Node& a = n[lo]; const Node& b = n[loop ? (lo + 1) % N : std::min(N - 1, lo + 1)];
	const double len = (b.p - a.p).Len(), t = len > 1e-6 ? Clampd((s - a.s) / len, 0, 1) : 0;
	Node r = a; r.p = a.p + (b.p - a.p) * t; r.dir = (a.dir + (b.dir - a.dir) * t).Unit(); r.right = (a.right + (b.right - a.right) * t).Unit(); r.k = Lerpd(a.k, b.k, t); r.s = s; return r;
}

Course MakeTouge()
{
	// {length m, turn deg (+ right), grade %, half width m}. Kurokami Pass, summit to valley: a wide road with an open lot at the top, half way and at the bottom.
	static const double S[][4] = { {110,0,-1,28},{50,0,-3,10},{120,55,-5,9},{110,-75,-5,9.5},{130,0,-5,8.5},{130,170,-4,12},{130,0,-5,8.5},{110,-55,-5,9},{110,55,-5,9},{135,-172,-4,12.5},{120,20,-5,8.5},{170,95,-5,10.5},{150,-105,-5,10.5},{110,0,-4,9},
		{120,0,-1.5,28},{60,0,-3,10},{130,90,-5,10},{110,-60,-5,9.5},{140,0,-5,8.5},{135,172,-4,12.5},{140,0,-5,8.5},{140,-168,-4,12.5},{130,-15,-5,8.5},{200,120,-5,11},{120,-60,-5,9.5},{110,60,-5,9.5},{190,-130,-4.5,11},{160,0,-5,9},{130,80,-4,10},{130,-80,-4,10},{110,0,-3,9},{140,0,-1,28} };
	Course c; double x = 0, y = 0, z = 190, h = 0, gr = 0; c.n.push_back({}); c.n[0].p = V3(x, y, z); std::vector<double> w(1, S[0][3]);
	for (auto& q : S)
	{
		const int m = std::max(1, int(std::lround(q[0] / 4))); const double d = q[0] / m;
		for (int i = 0; i < m; ++i)
		{
			h += Rad(q[1]) / m * (std::sin(PI_D * (i + .5) / m) * PI_D / 4 + .5); gr += (q[2] / 100 - gr) * 0.12; x += std::cos(h) * d; y += std::sin(h) * d; z += gr * d;
			Node nd; nd.p = V3(x, y, z); c.n.push_back(nd); w.push_back(q[3]);
		}
	}
	const int N = int(w.size()); // the width changes over some 50 m, never in a step
	for (int k = 0; k < 3; ++k) { const std::vector<double> o = w; for (int i = 0; i < N; ++i) { double t = 0; for (int j = -4; j <= 4; ++j) t += o[std::max(0, std::min(N - 1, i + j))]; w[i] = t / 9; } }
	for (int i = 0; i < N; ++i) c.n[i].half = w[i];
	c.Finish(0); return c;
}
double Course::Hill(double x, double y, double* edge) const
{
	// Inverse-distance weighting keeps the ground just under the road; hills rise to one side and a valley drops to the other
	double sw = 0, sz = 0, ss = 0, bd = 1e18; int bi = 0; const int N = int(n.size());
	for (int i = 0; i < N; ++i)
	{
		// Every stretch of road has its say about the slope, so two of them side by side meet in a dip or a ridge and not in a cliff
		const V3& p = n[i].p; const double dx = x - p.x, dy = y - p.y, d2 = dx * dx + dy * dy, w = 1 / (d2 * d2 + 40), d = std::sqrt(d2), dd = std::max(0.0, d - n[i].half - 6.2), side = dy / std::max(1.0, d);
		sw += w; sz += w * p.z; ss += w * (side < 0 ? -side * std::min(dd * .85, 40 + dd * .28) : -side * std::min(dd * .62, 120.0)); if (d2 < bd) { bd = d2; bi = i; }
	}
	const double d = std::sqrt(bd), dd = std::max(0.0, d - n[bi].half - 6.2); if (edge) *edge = d - n[bi].half;
	const double u = std::sin(x * .021 + 1.3) * std::cos(y * .027) + .5 * std::sin(x * .063 + y * .041) + .25 * std::sin(x * .13 - y * .11);
	return sz / sw - .95 + ss / sw * Smooth(0, 14, dd) + u * 7 * Smooth(0, 45, dd);
}
static void Corner(Course& c, V3 a, V3 b, V3 d, double r)
{
	// Straight from the current end to the corner at b, then an arc towards d.
	const V3 u = (b - a).Unit(), v = (d - b).Unit(); const V3 p0 = b - u * r, p1 = b + v * r;
	V3 s = c.n.empty() ? a : c.n.back().p; const double L = (p0 - s).Len(); const int m = std::max(1, int(L / 4));
	for (int i = c.n.empty() ? 0 : 1; i <= m; ++i) { Node q; q.p = s + (p0 - s) * (double(i) / m); c.n.push_back(q); }
	const int k = std::max(4, int(r * 1.5 / 3)); const V3 o = p0 + v * r;
	for (int i = 1; i <= k; ++i) { const double t = PI_D / 2 * i / k; Node q; q.p = o - v * (r * std::cos(t)) + u * (r * std::sin(t)); c.n.push_back(q); }
	(void)p1;
}
Course MakeCity(double P)
{
	// Street-grid loop with corners in both directions
	const double g[][2] = { {-2,-2},{0,-2},{0,-1},{2,-1},{2,1},{1,1},{1,2},{-1,2},{-1,0},{-2,0} };
	const int N = 10; Course c; c.loop = true; auto at = [&](int i) { i = (i + N) % N; return V3(g[i][0] * P, g[i][1] * P, 0); };
	c.n.push_back({}); c.n[0].p = (at(0) + at(1)) * 0.5;
	for (int i = 1; i <= N; ++i) Corner(c, at(i - 1), at(i), at(i + 1), 15);
	const V3 a = c.n.back().p, b = c.n[0].p; const int m = int((b - a).Len() / 4); for (int i = 1; i < m; ++i) { Node q; q.p = a + (b - a) * (double(i) / m); c.n.push_back(q); }
	c.Finish(8.5); return c;
}
Course MakeDocks()
{
	// Flowing closed course across the lot: sweeper, hairpin, chicane, long entry
	const double g[][2] = { {-95,-52},{-40,-60},{20,-58},{78,-48},{104,-14},{84,18},{48,14},{22,-12},{-8,-18},{-30,8},{-10,38},{34,48},{40,66},{0,76},{-60,70},{-104,48},{-112,0} };
	const int N = 17; Course c; c.loop = true;
	for (int i = 0; i < N; ++i)
	{
		auto q = [&](int j) { j = (j + N) % N; return V3(g[j][0], g[j][1], 0); }; const V3 a = q(i - 1), b = q(i), d = q(i + 1), e = q(i + 2);
		const int m = std::max(3, int((d - b).Len() / 4));
		for (int j = 0; j < m; ++j) { const double t = double(j) / m, t2 = t * t, t3 = t2 * t; Node nd; nd.p = (b * 2 + (d - a) * t + (a * 2 - b * 5 + d * 4 - e) * t2 + (b * 3 - a - d * 3 + e) * t3) * 0.5; c.n.push_back(nd); }
	}
	c.Finish(8); return c;
}

// A closed road through the given points {x, y, z}, with nodes every four metres
static Course Loop(const double (*g)[3], int N, double half)
{
	Course c; c.loop = true; std::vector<V3> f; auto q = [&](int j) { j = (j + N) % N; return V3(g[j][0], g[j][1], g[j][2]); };
	for (int i = 0; i < N; ++i)
	{
		const V3 a = q(i - 1), b = q(i), d = q(i + 1), e = q(i + 2); // centripetal, so uneven points give no loops or bulges
		const double t1 = std::sqrt((b - a).Len()), t2 = t1 + std::sqrt((d - b).Len()), t3 = t2 + std::sqrt((e - d).Len());
		for (int j = 0; j < 60; ++j) { const double t = t1 + (t2 - t1) * j / 60; const V3 A = a * ((t1 - t) / t1) + b * (t / t1), B = b * ((t2 - t) / (t2 - t1)) + d * ((t - t1) / (t2 - t1)), C = d * ((t3 - t) / (t3 - t2)) + e * ((t - t2) / (t3 - t2)), D = A * ((t2 - t) / t2) + B * (t / t2), E = B * ((t3 - t) / (t3 - t1)) + C * ((t - t1) / (t3 - t1)); f.push_back(D * ((t2 - t) / (t2 - t1)) + E * ((t - t1) / (t2 - t1))); }
	}
	const int F = int(f.size()); for (int k = 0; k < 60; ++k) { const std::vector<V3> o = f; for (int i = 0; i < F; ++i) f[i] = (o[(i + F - 1) % F] + o[i] * 2 + o[(i + 1) % F]) * .25; } // rounds off the joints
	double L = 0; for (int i = 0; i < F; ++i) L += (f[(i + 1) % F] - f[i]).Len(); const int M = int(L / 4); const double st = L / M; double at = 0, next = 0;
	for (int i = 0; i < F && int(c.n.size()) < M; ++i) { const V3 d = f[(i + 1) % F] - f[i]; const double l = d.Len(); while (next <= at + l && int(c.n.size()) < M) { Node nd; nd.p = f[i] + d * ((next - at) / std::max(1e-9, l)); c.n.push_back(nd); next += st; } at += l; }
	c.Finish(half); return c;
}
Course MakeCircuit()
{
	// Hoshino Circuit: a long pit straight, a fast first bend, a hairpin, esses through the infield and a sweeper back
	static const double g[][3] = { {-190,-210,0},{-60,-210,0},{80,-210,0},{220,-208,0},{320,-185,0},{366,-120,0},{340,-50,0},{260,-22,0},{190,10,0},{182,75,0},{240,118,0},{322,150,0},{350,215,0},{300,268,0},{200,268,0},{95,248,0},{25,195,0},{0,115,0},{14,35,0},{-28,-52,0},{-108,-58,0},{-142,15,0},{-150,105,0},{-190,190,0},{-280,222,0},{-362,180,0},{-385,90,0},{-385,-20,0},{-378,-125,0},{-320,-192,0} };
	return Loop(g, int(sizeof(g) / sizeof(g[0])), 7.5);
}
Course MakeSnow()
{
	// Shirayuki: up and down through the snow, round a frozen lake
	static const double g[][3] = { {0,-235,4},{110,-232,6},{205,-190,10},{262,-105,13},{345,-60,17},{385,25,21},{340,110,23},{252,130,19},{215,205,14},{250,290,12},{200,370,13},{95,372,10},{25,300,7},{-70,268,5},{-150,320,8},{-250,318,13},{-305,240,17},{-262,150,16},{-285,60,11},{-355,-15,8},{-340,-110,6},{-245,-140,4},{-165,-205,3} };
	return Loop(g, int(sizeof(g) / sizeof(g[0])), 6.5);
}
double SnowGround(const Course& c, double x, double y, double* edge)
{
	double sw = 0, sz = 0, bd = 1e18; for (const Node& q : c.n) { const double dx = x - q.p.x, dy = y - q.p.y, d2 = dx * dx + dy * dy, w = 1 / (d2 * d2 + 40); sw += w; sz += w * q.p.z; bd = std::min(bd, d2); }
	const double d = std::sqrt(bd) - 6.5, far = std::max(0.0, d - 5.5); if (edge) *edge = d;
	const double u = std::sin(x * .019 + .7) * std::cos(y * .023 + .4) + .45 * std::sin(x * .051 - y * .037) + .2 * std::sin(x * .12 + y * .09), rim = std::hypot(x * .9, y - 60);
	double z = sz / sw - .7 + (u * 4.5 + 2.5) * Smooth(0, 40, far) + 60 * Smooth(380, 760, rim) * Smooth(10, 120, far);
	const double lake = std::hypot((x + 20) / 150, (y - 30) / 125); return Lerpd(std::min(z, SnowIce - .6), z, Smooth(.93, 1.35, lake) + 0.0);
}
Course MakeAirfield()
{
	// Tsubame Airfield: down the runway, back along the taxiway and across the apron
	static const double g[][3] = { {-520,0,0},{-300,0,0},{-80,0,0},{140,0,0},{360,0,0},{560,2,0},{690,22,0},{738,95,0},{690,172,0},{570,196,0},{400,200,0},{285,246,0},{170,292,0},{50,280,0},{-60,226,0},{-190,196,0},{-380,196,0},{-580,192,0},{-698,168,0},{-738,95,0},{-690,22,0} };
	return Loop(g, int(sizeof(g) / sizeof(g[0])), 9);
}
Course MakeBiedronka()
{
	// Across the car park, out by the east gate, past the blocks of flats and home through the village
	static const double g[][3] = { {-70,-10,0},{0,-10,0},{70,-10,0},{135,-8,0},{205,14,0},{245,75,0},{238,150,0},{180,196,0},{80,205,0},{-40,205,0},{-160,205,0},{-260,196,0},{-325,145,0},{-335,60,0},{-320,-30,0},{-275,-85,0},{-215,-88,0},{-170,-50,0},{-128,-14,0} };
	return Loop(g, int(sizeof(g) / sizeof(g[0])), 4.75);
}
const Paving AirfieldPaving[8] = { {-820,-26,820,26}, {-790,26,-660,172}, {660,26,790,172}, {-790,172,790,222}, {-200,222,400,345}, {-60,26,-20,172}, {300,26,340,172}, {-460,222,-420,300} };

int DriftScore::TierOf(double c) { return c < 1500 ? 0 : c < 5000 ? 1 : c < 14000 ? 2 : c < 35000 ? 3 : 4; }
void DriftScore::BankNow()
{
	if (chain > 50) { const double v = chain * mult; total += v; best = std::max(best, v); events.push_back({ ScoreEvent::Bank, v }); }
	chain = 0; mult = 1; grace = 0; tier = 0; side = 0; driftTime = 0;
}
void DriftScore::Clip() { if (active) { mult = std::min(8.0, mult + 0.5); chain += 400; events.push_back({ ScoreEvent::Clip, 400 }); } }
void DriftScore::Near(double gap) { ++nearMisses; const double v = 250 + 500 * Clampd(1.35 - gap, 0, 1.35); chain += v; mult = std::min(8.0, mult + 0.25); grace = std::max(grace, 1.7); events.push_back({ ScoreEvent::Near, v }); }
void DriftScore::Crash(double impact)
{
	if (impact < 2.2 || chain <= 0) return;
	events.push_back({ ScoreEvent::Lost, chain * mult }); chain = 0; mult = 1; grace = 0; tier = 0; active = false; side = 0; driftTime = 0;
}
void DriftScore::Update(double dt, const Vehicle& v, double wall)
{
	const double b = Deg(v.DriftAngle()), ab = std::fabs(b), kmh = v.Speed() * 3.6; int gr = 0; for (auto& q : v.w) gr += q.load > 50;
	angle = b; const bool on = ab > (active ? 9 : 13) && ab < 115 && kmh > 22 && gr >= 2 && v.Forward() > -4;
	if (ab >= 130 && kmh > 15 && chain > 0) { events.push_back({ ScoreEvent::Lost, chain * mult }); chain = 0; mult = 1; grace = 0; tier = 0; active = false; side = 0; driftTime = 0; return; }
	active = on; topSpeed = std::max(topSpeed, kmh);
	if (highway && kmh > 140 && !on) { chain += (kmh - 120) * 0.55 * dt; mult = std::min(8.0, mult + dt * 0.02 * (kmh - 140) / 60); grace = 1.7; const int t = TierOf(chain * mult); if (t > tier) { tier = t; events.push_back({ ScoreEvent::Tier, double(t) }); } return; }
	if (!on) { if (chain > 0 && (grace -= dt) <= 0) BankNow(); return; }
	grace = 1.7; driftTime += dt; longest = std::max(longest, driftTime); maxAngle = std::max(maxAngle, std::min(ab, 110.0));
	const double close = wall < 1.4 ? 1 + (1.4 - wall) * 0.9 : 1;
	chain += std::min(ab, 70.0) * kmh * 0.075 * close * dt;
	mult = std::min(8.0, mult + dt * 0.07 * std::min(1.5, ab / 30));
	const int s = b > 0 ? 1 : -1; sideT = s == side ? sideT + dt : 0;
	if (side == 0) side = s; else if (s != side && ab > 13) { side = s; ++transitions; mult = std::min(8.0, mult + 0.35); chain += 150; events.push_back({ ScoreEvent::Transition, 150 }); }
	wallHold = wall < 0.7 ? wallHold + dt : 0; if (wallHold > 0.45) { wallHold = -1.2; chain += 300; mult = std::min(8.0, mult + 0.25); events.push_back({ ScoreEvent::Wall, 300 }); }
	const int t = TierOf(chain * mult); if (t > tier) { tier = t; events.push_back({ ScoreEvent::Tier, double(t) }); }
}

Input DriftAI::Drive(const Vehicle& v, const Course& c, double dt)
{
	Input in; hint = c.Nearest(v.pos, hint, 24); const Node& o = c.n[hint]; const double sp = v.Speed();
	const V3 rel = v.pos - o.p; lateral = rel.Dot(o.right);
	const double s0 = o.s + rel.Dot(o.dir);
	if (grip)
	{
		double vt = vmax; for (double d = 0; d < 110; d += 4) { const double k = std::max(0.0008, std::fabs(c.At(s0 + d).k)), vc = std::sqrt(8.2 * aggression / k); vt = std::min(vt, std::sqrt(vc * vc + 2 * 6.0 * std::max(0.0, d - 5))); }
		const Node t = c.At(s0 + 4 + sp * 0.50); const V3 to = t.p + t.right * offset - v.pos, lt = v.rot.Inv(to); const double L = std::max(3.0, std::hypot(lt.x, lt.y)), k = 2 * lt.y / (L * L);
		const double yaw = v.rot.Inv(v.om).z, want = k * sp, e = want - yaw; // pulse the keys like a person would
		in.steer = e > 0.05 ? 1 : (e < -0.05 ? -1 : 0); in.throttle = sp < vt - 0.4; in.brake = sp > vt + 1.2; return in;
	}
	// Corner speed over the braking horizon
	double vt = 31; double kPeak = 0, kNear = 0;
	for (double d = 0; d < 70; d += 4)
	{
		const double k = c.At(s0 + d).k; const double vc = std::sqrt(8.6 * aggression / std::max(0.004, std::fabs(k)));
		vt = std::min(vt, std::sqrt(vc * vc + 2 * 6.2 * std::max(0.0, d - 6)));
		if (d < 8 + sp * 0.75 && std::fabs(k) > std::fabs(kPeak)) kPeak = k;
		if (d < 4 + sp * 0.40) kNear += k * 4 / (4 + sp * 0.40);
	}
	const Node t = c.At(s0 + 5 + sp * 0.55); const double inside = Clampd(kPeak * 26, -1, 1) * std::min(1.6, t.half * 0.25);
	const V3 to = (t.p + t.right * inside) - v.pos; const V3 vd = sp > 1 ? v.vel : v.rot.Rot(V3(1, 0, 0));
	const double err = std::atan2(vd.x * to.y - vd.y * to.x, vd.x * to.x + vd.y * to.y);
	const double b = v.DriftAngle(), db = (b - prevB) / std::max(1e-3, dt); prevB = b;
	const bool corner = std::fabs(kPeak) > 0.013 && sp > 9; const double sd = Sgn(kPeak);
	double bt = 0; if (corner) bt = sd * Rad(Clampd(12 + std::fabs(kPeak) * 480, 16, 40)) * Smooth(0.004, 0.02, std::fabs(kNear) + (std::fabs(b) > 0.2 ? 0.01 : 0));
	bt += err * (corner ? 1.5 : 2.2); bt = Clampd(bt, -Rad(52), Rad(52));
	in.steer = Clampd((bt - b) * 2.1 - db * 0.55 + (std::fabs(b) < 0.12 ? err * 1.6 : 0), -1, 1);
	if (sp < 7) in.steer = Clampd(err * 1.8, -1, 1);
	in.throttle = Clampd((vt - sp) * 0.35 + (std::fabs(b) > 0.2 ? 0.55 : 0.1), 0, 1);
	if (std::fabs(b) > Rad(46)) in.throttle *= 0.5;
	if (sp > vt + 1.5 && std::fabs(b) < 0.5) { in.brake = Clampd((sp - vt) * 0.16, 0, 0.85); in.throttle = 0; }
	cool -= dt; hb -= dt;
	if (corner && std::fabs(kNear) > 0.013 && b * sd < Rad(10) && cool <= 0 && sp > 10) { hb = 0.26; cool = 1.6; }
	if (hb > 0) { in.handbrake = 1; in.steer = sd; in.brake = 0; in.throttle = 0.6; }
	return in;
}
}
