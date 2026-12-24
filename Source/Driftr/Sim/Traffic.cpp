#include "Sim/Traffic.h"

namespace drift
{
bool Overlap(const Obb& a, const Obb& b, Contact& o)
{
	const double dx = a.x - b.x, dy = a.y - b.y, ax[4][2] = { {a.c,a.s},{-a.s,a.c},{b.c,b.s},{-b.s,b.c} }; double best = 1e9;
	for (auto& n : ax)
	{
		const double ra = a.hx * std::fabs(a.c * n[0] + a.s * n[1]) + a.hy * std::fabs(-a.s * n[0] + a.c * n[1]), rb = b.hx * std::fabs(b.c * n[0] + b.s * n[1]) + b.hy * std::fabs(-b.s * n[0] + b.c * n[1]);
		const double d = dx * n[0] + dy * n[1], q = ra + rb - std::fabs(d); if (q <= 0) return false;
		if (q < best) { best = q; const double g = d < 0 ? -1 : 1; o.nx = n[0] * g; o.ny = n[1] * g; }
	}
	o.depth = best; double sx = 0, sy = 0; int k = 0;
	auto in = [&](const Obb& p, const Obb& q) { for (int i = 0; i < 4; ++i) { const double lx = i & 1 ? p.hx : -p.hx, ly = i & 2 ? p.hy : -p.hy, x = p.x + p.c * lx - p.s * ly, y = p.y + p.s * lx + p.c * ly, ux = x - q.x, uy = y - q.y; if (std::fabs(ux * q.c + uy * q.s) <= q.hx + .02 && std::fabs(-ux * q.s + uy * q.c) <= q.hy + .02) { sx += x; sy += y; ++k; } } };
	in(a, b); in(b, a);
	if (k) { o.px = sx / k; o.py = sy / k; } else { const double r = a.hx * std::fabs(a.c * o.nx + a.s * o.ny) + a.hy * std::fabs(-a.s * o.nx + a.c * o.ny); o.px = a.x - o.nx * r; o.py = a.y - o.ny * r; }
	return true;
}
bool OverlapCircle(const Obb& a, double x, double y, double r, Contact& o)
{
	const double ux = x - a.x, uy = y - a.y, lx = ux * a.c + uy * a.s, ly = -ux * a.s + uy * a.c, qx = Clampd(lx, -a.hx, a.hx), qy = Clampd(ly, -a.hy, a.hy), dx = lx - qx, dy = ly - qy, d2 = dx * dx + dy * dy;
	if (d2 >= r * r) return false; double nx, ny;
	if (d2 > 1e-10) { const double d = std::sqrt(d2); nx = -dx / d; ny = -dy / d; o.depth = r - d; }
	else { const double px = a.hx - std::fabs(lx), py = a.hy - std::fabs(ly); if (px < py) { nx = lx > 0 ? -1 : 1; ny = 0; o.depth = px + r; } else { nx = 0; ny = ly > 0 ? -1 : 1; o.depth = py + r; } }
	o.nx = nx * a.c - ny * a.s; o.ny = nx * a.s + ny * a.c; o.px = a.x + qx * a.c - qy * a.s; o.py = a.y + qx * a.s + qy * a.c; return true;
}

static const double Cell = 12;
void SolidSet::Put(int id, double ex, double ey)
{
	if (cells.empty()) cells.resize(8192); const Obb& b = all[id].b;
	for (int i = int(std::floor((b.x - ex) / Cell)); i <= int(std::floor((b.x + ex) / Cell)); ++i) for (int j = int(std::floor((b.y - ey) / Cell)); j <= int(std::floor((b.y + ey) / Cell)); ++j) cells[Key(i, j)].push_back(id);
}
void SolidSet::Box(double x, double y, double yaw, double hx, double hy, double z0, double z1)
{
	Solid q; q.b = Obb(x, y, yaw, hx, hy); q.r = 0; q.z0 = z0; q.z1 = z1; all.push_back(q); Put(int(all.size()) - 1, hx * std::fabs(q.b.c) + hy * std::fabs(q.b.s), hx * std::fabs(q.b.s) + hy * std::fabs(q.b.c));
}
void SolidSet::Post(double x, double y, double r, double z0, double z1) { Solid q; q.b = Obb(x, y, 0, r, r); q.r = r; q.z0 = z0; q.z1 = z1; all.push_back(q); Put(int(all.size()) - 1, r, r); }
void SolidSet::Touch(const Obb& a, double z0, double z1, const std::function<void(const Contact&)>& fn) const
{
	if (cells.empty()) return; seen.resize(all.size(), 0); ++stamp; const double e = std::hypot(a.hx, a.hy);
	for (int i = int(std::floor((a.x - e) / Cell)); i <= int(std::floor((a.x + e) / Cell)); ++i) for (int j = int(std::floor((a.y - e) / Cell)); j <= int(std::floor((a.y + e) / Cell)); ++j) for (int id : cells[Key(i, j)])
	{
		if (seen[id] == stamp) continue; seen[id] = stamp; const Solid& q = all[id]; if (q.z0 > z1 || q.z1 < z0) continue; Contact c;
		if (q.r > 0 ? OverlapCircle(a, q.b.x, q.b.y, q.r, c) : Overlap(a, q.b, c)) fn(c);
	}
}

Course MakeHighway()
{
	// An orbital road round the bay: long sweepers of 600 m radius and more, gentle rises, no straight longer than a kilometre
	Course c; c.loop = true; const int N = 1000;
	for (int i = 0; i < N; ++i) { const double t = 2 * PI_D * i / N, r = 1250 + 180 * std::sin(2 * t + .6) + 90 * std::sin(3 * t); Node q; q.p = V3(std::cos(t) * r, std::sin(t) * r, 12 + 4.5 * std::sin(3 * t + 1) + 3.5 * std::sin(5 * t)); c.n.push_back(q); }
	c.Finish(8); return c;
}

bool Traffic::Free(const TrafficCar& c, double s, double lat, double front, double back) const
{
	const TrafficType& t = types[c.type];
	for (const TrafficCar& o : cars)
	{
		if (&o == &c || !o.on || (o.dir != c.dir && !o.loose)) continue; const TrafficType& u = types[o.type]; const double tl = o.lat; if (std::fabs(tl - lat) > t.hy + u.hy + .5 && !(o.dir == c.dir && !o.loose && std::fabs((o.dir > 0 ? Highway::Lane[o.lane] : Highway::Mirror(Highway::Lane[o.lane])) - lat) < 1)) continue;
		const double d = Wrap(o.s - s) * c.dir, g = std::fabs(d) - t.hx - u.hx; if (d > 0 ? g < front + std::max(0.0, c.v - o.v) * 2.5 : g < back + std::max(0.0, o.v - c.v) * 2.5) return false;
	}
	return true;
}
void Traffic::Pose(TrafficCar& c, double dt)
{
	const Node n = course->At(c.s); const V3 p = n.p + n.right * c.lat, d = n.dir * c.dir; c.vel = d * c.v + n.right * c.latV; c.yaw = std::atan2(d.y, d.x) + std::atan2(c.latV * c.dir, std::max(4.0, c.v)); c.pos = p; c.om = 0; (void)dt;
}
bool Traffic::Spawn(TrafficCar& c, double ds, const Player& p)
{
	const bool heavy = types[c.type].heavy; const int lane = heavy ? 2 + int(Rnd() * 2) : int(Rnd() * 4); static const double Sp[4] = { 38, 34, 29, 25 };
	c.lane = lane; c.want = (heavy ? 23.5 : Sp[lane]) + (Rnd() - .5) * 4; c.v = c.want; const double lat = c.dir > 0 ? Highway::Lane[lane] : Highway::Mirror(Highway::Lane[lane]); double s = std::fmod(p.s + ds + course->length * 2, course->length);
	c.on = false; if (!Free(c, s, lat, 16, 16)) return false;
	c.on = true; c.loose = c.brake = false; c.s = s; c.lat = lat; c.latV = c.acc = 0; c.blink = 0; c.blinkT = c.looseT = c.hitT = 0; c.cool = 2 + Rnd() * 8; c.lastDs = ds; Pose(c, 0); return true;
}
void Traffic::Start(const Course* c, int own, int opp, const Player& p)
{
	course = c; cars.clear(); nearMiss.clear();
	for (int i = 0; i < own + opp; ++i) { TrafficCar q; q.type = i % int(types.size()); q.dir = i < own ? 1 : -1; if ((i / int(types.size())) % 2) for (size_t k = 0; k < types.size() && types[q.type].heavy; ++k) q.type = (q.type + 4) % int(types.size()); cars.push_back(q); }
	for (TrafficCar& q : cars) for (int k = 0; k < 30 && !q.on; ++k) { const double ds = -Behind + 20 + Rnd() * (Ahead + Behind - 40); if (q.dir > 0 && ds > -130 && ds < 70) continue; Spawn(q, ds, p); }
}
void Traffic::Clear(double s, double lat, double ahead, double behind)
{
	for (TrafficCar& c : cars) if (c.on && std::fabs(c.lat - lat) < 3.4) { const double d = Wrap(c.s - s); if (d < ahead && d > -behind) c.on = false; }
}
bool Traffic::Hit(size_t i, const Obb& a, double z, Contact& o) const
{
	const TrafficCar& c = cars[i]; if (!c.on) return false; const double dx = c.pos.x - a.x, dy = c.pos.y - a.y; if (dx * dx + dy * dy > 144 || std::fabs(z - c.pos.z) > types[c.type].h + 1) return false; return Overlap(a, Box(c), o);
}
double Traffic::InvMass(size_t i, double x, double y, double nx, double ny) const
{
	const TrafficCar& c = cars[i]; const TrafficType& t = types[c.type]; const double I = t.mass * (t.hx * t.hx + t.hy * t.hy) / 3, r = (x - c.pos.x) * ny - (y - c.pos.y) * nx; return 1 / t.mass + r * r / I;
}
void Traffic::Push(size_t i, double x, double y, double jx, double jy)
{
	TrafficCar& c = cars[i]; const TrafficType& t = types[c.type]; const double I = t.mass * (t.hx * t.hx + t.hy * t.hy) / 3; c.vel.x += jx / t.mass; c.vel.y += jy / t.mass; c.om += ((x - c.pos.x) * jy - (y - c.pos.y) * jx) / I; c.om = Clampd(c.om, -5, 5);
	if (!c.loose) c.looseT = 0; c.loose = true; c.hitT = 1; c.blink = 0;
}
void Traffic::Loose(TrafficCar& c, double dt)
{
	// Knocked off its line: rolls and scrubs to a halt, or gathers itself up if it was only a nudge
	const TrafficType& t = types[c.type]; c.looseT += dt; const double fx = std::cos(c.yaw), fy = std::sin(c.yaw); double vf = c.vel.x * fx + c.vel.y * fy, vl = -c.vel.x * fy + c.vel.y * fx;
	const double a = std::hypot(vf, vl); if (a > .01) { vf -= vf / a * std::min(std::fabs(vf), (std::fabs(vl) > 2 ? 5.0 : 3.5) * dt); vl -= vl / a * std::min(std::fabs(vl), 7.5 * dt); if (std::fabs(vl) < 2.5) vl *= std::exp(-3 * dt); }
	c.om += (-c.om * .9 - vl * vf * (t.heavy ? .010 : .02)) * dt; if (std::fabs(c.om) > .001) c.om -= Sgn(c.om) * std::min(std::fabs(c.om), .9 * dt); c.vel.x = vf * fx - vl * fy; c.vel.y = vf * fy + vl * fx; c.yaw += c.om * dt; c.pos += V3(c.vel.x, c.vel.y, 0) * dt;
	int h = int(std::fmod(c.s / course->length * course->n.size() + course->n.size(), double(course->n.size()))); h = course->Nearest(c.pos, h, 8); const Node& n = course->n[h]; const V3 r = c.pos - n.p; const double ds = r.x * n.dir.x + r.y * n.dir.y; c.s = std::fmod(n.s + ds + course->length, course->length); const Node m = course->At(c.s); c.lat = (c.pos - m.p).Dot(m.right); c.pos.z = m.p.z;
	const double cy = std::atan2(m.dir.y, m.dir.x), e = std::fabs(std::sin(c.yaw - cy)), ey = t.hy * std::sqrt(std::max(0.0, 1 - e * e)) + t.hx * e; double lo = Highway::Left, hi = Highway::Right; if (c.dir < 0) { lo = Highway::Mirror(Highway::Right); hi = Highway::Mirror(Highway::Left); }
	const double out = c.lat - ey < lo ? lo - (c.lat - ey) : (c.lat + ey > hi ? hi - (c.lat + ey) : 0);
	if (out) { c.pos += m.right * out; c.lat += out; const double vn = c.vel.Dot(m.right); if (vn * out < 0) { c.vel += m.right * (-1.25 * vn); c.vel = c.vel * .97; c.om *= .5; } }
	c.v = (c.vel.x * m.dir.x + c.vel.y * m.dir.y) * c.dir; c.latV = c.vel.Dot(m.right); c.brake = true;
	double dy = std::fmod(c.yaw - cy - (c.dir < 0 ? PI_D : 0) + 9 * PI_D, 2 * PI_D) - PI_D;
	if (c.looseT > .8 && c.v > 9 && std::fabs(dy) < .14 && std::fabs(c.om) < .25 && std::fabs(c.latV) < 1.5) { c.loose = false; const double q = c.dir > 0 ? c.lat : Highway::Mirror(c.lat); int b = 0; for (int i = 1; i < 4; ++i) if (std::fabs(Highway::Lane[i] - q) < std::fabs(Highway::Lane[b] - q)) b = i; c.lane = b; c.cool = 3; }
}
void Traffic::Step(double dt, const Player& p)
{
	if (!course) return; const size_t N = cars.size(); const double kLook = 190;
	for (size_t i = 0; i < N; ++i)
	{
		TrafficCar& c = cars[i]; const TrafficType& t = types[c.type];
		if (!c.on) { const bool front = c.dir < 0 || p.v > 25 || Rnd() < .5; if (Rnd() < dt * 6) Spawn(c, front ? Ahead - 20 - Rnd() * 90 : -Behind + 15 + Rnd() * 40, p); continue; }
		c.hitT = std::max(0.0, c.hitT - dt); if (c.loose) { Loose(c, dt); continue; }
		// Follow whoever is in front, the player included
		const double goal = c.dir > 0 ? Highway::Lane[c.lane] : Highway::Mirror(Highway::Lane[c.lane]); double gap = 1e9, lead = 0; auto see = [&](double s, double lat, double to, double hx, double hy, double v) { const double d = Wrap(s - c.s) * c.dir, w = hy + t.hy + .25; if (d <= 0 || d > kLook || (std::fabs(lat - c.lat) > w && std::fabs(lat - goal) > w && std::fabs(to - c.lat) > w)) return; const double g = d - hx - t.hx; if (g < gap) { gap = g; lead = v; } };
		for (size_t j = 0; j < N; ++j) { const TrafficCar& o = cars[j]; if (j == i || !o.on || (o.dir != c.dir && !o.loose)) continue; const TrafficType& u = types[o.type]; double ex = u.hx, ey = u.hy; if (o.loose) { const double e = std::fabs(std::sin(o.yaw - c.yaw)); ey = u.hy + (u.hx - u.hy) * e; ex = u.hx; } see(o.s, o.lat, o.loose ? o.lat : (o.dir > 0 ? Highway::Lane[o.lane] : Highway::Mirror(Highway::Lane[o.lane])), ex, ey, std::max(0.0, o.v)); }
		if (c.dir > 0 && p.solid) see(p.s, p.lat, p.lat, p.hx, p.hy, std::max(0.0, p.v));
		const double vw = std::max(1.0, c.want); double a = (t.heavy ? .8 : 1.6) * (1 - std::pow(c.v / vw, 4));
		if (gap < 1e8) { const double ss = 3 + c.v * 1.0 + c.v * (c.v - lead) / (2 * std::sqrt(1.6 * 3.0)), q = std::max(0.0, ss) / std::max(.5, gap); a -= 1.6 * q * q; }
		a = Clampd(a, t.heavy ? -6.5 : -8.5, 2); c.acc += (a - c.acc) * std::min(1.0, dt * 8); c.v = std::max(0.0, c.v + c.acc * dt); c.brake = c.acc < -1.0 || c.v < .5;
		// Change lanes: signal first, then drift across
		c.cool -= dt; const double home = c.dir > 0 ? Highway::Lane[c.lane] : Highway::Mirror(Highway::Lane[c.lane]);
		if (c.blinkT > 0) { c.blinkT -= dt; if (c.blinkT <= 0) { const int L = c.lane + c.blink; const double y = c.dir > 0 ? Highway::Lane[L] : Highway::Mirror(Highway::Lane[L]); const double d = Wrap(p.s - c.s), g = std::fabs(d) - t.hx - p.hx; const bool pOk = c.dir < 0 || !p.solid || std::fabs(p.lat - y) > 2.6 || (d > 0 ? g > 12 + std::max(0.0, c.v - p.v) * 3.0 : g > 8 + std::max(0.0, p.v - c.v) * 2.0); if (pOk && Free(c, c.s, y, 8, 8)) c.lane = L; else { c.blink = 0; c.cool = 2; } } }
		else if (c.blink && c.dir > 0 && p.solid && std::fabs(goal - c.lat) > 1.2 && std::fabs(p.lat - goal) < 2.7 && std::fabs(Wrap(p.s - c.s)) < t.hx + p.hx + 6 + std::max(0.0, p.v - c.v) * .8 && Free(c, c.s, Highway::Lane[c.lane - c.blink], 3, 3)) { c.lane -= c.blink; c.blink = 0; c.cool = 5; } // somebody is there after all: back out
		else if (c.blink == 0 && c.cool <= 0 && c.v > 6)
		{
			const bool slow = gap < 55 && lead < c.want - 2; int L = -1; if (slow && c.lane > (t.heavy ? 2 : 0)) L = c.lane - 1; else if ((slow || Rnd() < .15) && c.lane < 3) L = c.lane + 1;
			if (L >= 0) { c.blink = L - c.lane; c.blinkT = 1.1; } c.cool = 6 + Rnd() * 12;
		}
		const double e = home - c.lat, target = Clampd(e * 1.1, -1.5, 1.5) * std::min(1.0, c.v / 8); c.latV += (target - c.latV) * std::min(1.0, dt * 3); c.lat += c.latV * dt; if (c.blink && c.blinkT <= 0 && std::fabs(e) < .25) c.blink = 0;
		c.s = std::fmod(c.s + c.dir * c.v * dt + course->length, course->length); Pose(c, dt);
	}
	// A car that is out of control can take others with it
	for (size_t i = 0; i < N; ++i) if (cars[i].on && cars[i].loose) for (size_t j = 0; j < N; ++j)
	{
		if (j == i || !cars[j].on || (cars[j].loose && j < i)) continue; TrafficCar &a = cars[i], &b = cars[j]; const double dx = a.pos.x - b.pos.x, dy = a.pos.y - b.pos.y; Contact o; if (dx * dx + dy * dy > 220 || !Overlap(Box(a), Box(b), o)) continue;
		const double ma = 1 / types[a.type].mass, mb = 1 / types[b.type].mass, k = ma / (ma + mb); a.pos += V3(o.nx, o.ny, 0) * (o.depth * k); b.pos += V3(o.nx, o.ny, 0) * (-o.depth * (1 - k));
		const V3 r = VelAt(i, o.px, o.py) - VelAt(j, o.px, o.py); const double vn = r.x * o.nx + r.y * o.ny; if (vn >= 0) { if (!b.loose && o.depth > .05) Push(j, o.px, o.py, 0, 0); continue; } const double J = -1.2 * vn / (InvMass(i, o.px, o.py, o.nx, o.ny) + InvMass(j, o.px, o.py, o.nx, o.ny)); Push(i, o.px, o.py, o.nx * J, o.ny * J); Push(j, o.px, o.py, -o.nx * J, -o.ny * J);
	}
	Misses(p); for (TrafficCar& c : cars) if (c.on) { const double d = Wrap(c.s - p.s); if (d > Ahead || d < -Behind) c.on = false; }
}
void Traffic::Misses(const Player& p)
{
	for (TrafficCar& c : cars) if (c.on)
	{
		const double d = Wrap(c.s - p.s), g = std::fabs(c.lat - p.lat) - types[c.type].hy - p.hy;
		if (c.dir > 0 && !c.loose && c.hitT <= 0 && c.lastDs > 0 && d <= 0 && d > -30 && p.v - c.v > 10 && g < 1.35 && g > 0) nearMiss.push_back(g);
		c.lastDs = d;
	}
}
double Turn(double a) { a = std::fmod(a + PI_D, 2 * PI_D); return a < 0 ? a + PI_D : a - PI_D; }
// News from the server, age seconds old
void Traffic::Remote(size_t i, const TrafficCar& in, double age)
{
	if (!course || in.type < 0 || in.type >= int(types.size()) || i > 1024) return; if (i >= cars.size()) cars.resize(i + 1); TrafficCar& c = cars[i]; c.quiet = 0; if (c.on && c.mine > 0 && c.type == in.type) return;
	const double a = Clampd(age, 0, .4), s = std::fmod(in.s + in.dir * in.v * a + course->length, course->length), lat = in.lat + in.latV * a, yaw = in.yaw + in.om * a; const bool snap = !c.on || c.type != in.type || c.dir != in.dir || std::fabs(Wrap(s - c.s)) > 30;
	const double es = snap ? 0 : Wrap(c.s - s), el = snap ? 0 : c.lat - lat, ey = snap ? 0 : Turn(c.yaw - yaw); const double hit = c.hitT, was = snap ? 0 : c.lastDs; c = in; c.on = true; c.hitT = hit; c.lastDs = was; c.es = es; c.el = el; c.ey = ey; c.s = std::fmod(s + es + course->length, course->length); c.lat = lat + el; c.yaw = yaw + ey;
	const Node n = course->At(c.s); c.pos = n.p + n.right * c.lat; c.vel = n.dir * (c.dir * c.v) + n.right * c.latV;
}
void Traffic::Follow(double dt, const Player& p)
{
	if (!course) return;
	for (TrafficCar& c : cars) if (c.on)
	{
		c.quiet += dt; c.hitT = std::max(0.0, c.hitT - dt); if (c.quiet > 1.2) { c.on = false; c.mine = 0; continue; } if (c.mine > 0) { c.mine -= dt; if (!c.loose) c.mine = 0; else { Loose(c, dt); c.es = c.el = c.ey = 0; continue; } }
		const double k = std::min(1.0, dt * 6), a = c.es * k, b = c.el * k, y = c.ey * k; c.es -= a; c.el -= b; c.ey -= y; c.s = std::fmod(c.s + c.dir * c.v * dt - a + course->length, course->length); c.lat += c.latV * dt - b; const double om = c.om, yaw = c.yaw;
		Pose(c, dt); if (c.loose) { c.yaw = yaw + om * dt - y; c.om = om; } // a car that spins points wherever the server says
	}
	Misses(p);
}
std::vector<TrafficType> TrafficTypes() { return {  {2.223,.875,1.46,1240}, {2.252,.895,1.64,1380}, {2.38,.885,1.45,1480}, {2.055,.86,1.49,1060}, {2.09,.82,1.57,940}, {2.298,.91,1.74,1530}, {2.38,.885,1.47,1480}, {2.143,.89,1.21,1270}, {2.252,.895,1.46,1380}, {2.66,.98,2.12,2100}, {4.12,1.27,3.5,7500,true}, {2.66,.98,2.12,2100}, {7.82,1.27,3.85,21000,true}, {5.95,1.27,3.3,12500,true}, {7.82,1.27,3.85,21000,true}  }; }
void Traffic::Pilot(const Player& p, double cruise, double& offset, double& speed) const
{
	// Lateral distance to where a car is, or to where its indicator says it is going
	auto off = [](const TrafficCar& c, double y) { double q = std::fabs(c.lat - y); if (!c.loose) { q = std::min(q, std::fabs(Highway::Lane[c.lane] - y)); if (c.blink && c.blinkT > 0) q = std::min(q, std::fabs(Highway::Lane[c.lane + c.blink] - y)); } return q; };
	double best = -1e9, near = 1e9, lead = 0; int bl = 2;
	for (int l = 0; l < 4; ++l)
	{
		double g = 260, v = cruise; bool side = false; for (const TrafficCar& c : cars) if (c.on && c.dir > 0) { const TrafficType& t = types[c.type]; const double d = Wrap(c.s - p.s), y = off(c, Highway::Lane[l]), e = std::fabs(d) - t.hx - p.hx; if (y > t.hy + p.hy + .35) continue; if (d > 0 && e < g) { g = e; v = c.v; } if (e < 5 || (d < 0 && e < (c.v - p.v) * 2.5)) side = true; }
		const double here = std::fabs(Highway::Lane[l] - p.lat); double q = g + v * 1.5 - here * 9; if (side && here > 1.5) q -= 900; if (here > 4.2) q -= 900; const double rv = std::max(0.0, p.v - v); if (here > 1.5 && g < rv * rv / 9 + 8) q -= 400; if (q > best) { best = q; bl = l; }
	}
	for (const TrafficCar& c : cars) if (c.on && (c.dir > 0 || c.loose)) { const TrafficType& t = types[c.type]; const double d = Wrap(c.s - p.s), e = d - t.hx - p.hx; const double wide = c.loose ? t.hx : t.hy; if (d > 0 && off(c, p.lat) < wide + p.hy + .35 && e < near) { near = e; lead = std::max(0.0, c.v); } }
	const double y = Highway::Lane[bl], step = 2.6; offset = p.lat + Clampd(y - p.lat, -step, step); speed = near < 1e8 ? std::min(cruise, lead + std::sqrt(std::max(0.0, 2 * 4.5 * (near - 9)))) : cruise;
}
}
