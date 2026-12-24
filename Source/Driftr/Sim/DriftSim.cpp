#include "Sim/DriftSim.h"

namespace drift
{
void Q4::Integrate(const V3& o, double dt)
{
	const double hx = o.x * dt * 0.5, hy = o.y * dt * 0.5, hz = o.z * dt * 0.5;
	Q4 r;
	r.x = x + hx * w + hy * z - hz * y;
	r.y = y - hx * z + hy * w + hz * x;
	r.z = z + hx * y - hy * x + hz * w;
	r.w = w - hx * x - hy * y - hz * z;
	const double n = 1.0 / std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
	x = r.x * n; y = r.y * n; z = r.z * n; w = r.w * n;
}

double Vehicle::Ratio(int g) const
{
	const double fd = spec.finalDrive * tune.finalDrive;
	if (g == 0) return 0;
	if (g < 0) return -spec.gears[0] * 1.02 * fd;
	return spec.gears[std::min<size_t>(g - 1, spec.gears.size() - 1)] * fd;
}

void Vehicle::Setup(const CarSpec& s, const Tune& t)
{
	spec = s; tune = t;
	layout = t.layout < 0 ? s.layout : Layout(t.layout);
	mass = s.mass * t.weight + 75; // driver
	cgH = s.cgH + (t.rideF + t.rideR) * 0.0005;
	const double fw = s.frontWeight, a = s.wheelbase * (1 - fw), b = s.wheelbase * fw;
	inertia = V3(mass * 0.165 * s.trackF * s.trackF, mass * a * b * 0.98, mass * a * b * 1.02);

	static const double stage[4] = { 1.0, 1.18, 1.42, 1.75 };
	const int st = std::max(0, std::min(3, t.engineStage));
	torqueMul = stage[st];
	redline = s.redline + st * 180;
	boostMax = s.boostBar * t.boost * (1 + 0.12 * st);
	lockRad = Rad(t.steerLock);
	clF = s.clF - 0.10 * t.wing; clR = s.clR - 0.75 * t.wing;

	const double axF = mass * 9.81 * fw / 2, axR = mass * 9.81 * (1 - fw) / 2;
	for (int i = 0; i < 4; ++i)
	{
		Wheel& q = w[i]; const bool f = i < 2; const double side = (i & 1) ? 1 : -1;
		q.radius = f ? s.radiusF : s.radiusR; q.width = f ? s.widthF : s.widthR;
		q.mount = V3(f ? a : -b, side * 0.5 * (f ? s.trackF : s.trackR), q.radius - cgH);
		q.staticLoad = f ? axF : axR;
		q.inertia = 0.55 * (9 + q.width * 0.045) * q.radius * q.radius * 1.5;
		const double psi = f ? t.psiF : t.psiR;
		q.kt = 190000 * (0.55 + 0.45 * psi / 32);
		q.k = f ? s.springF * t.springF : s.springR * t.springR;
		const double cc = 2 * std::sqrt(q.k * q.staticLoad / 9.81) * t.damping;
		q.cb = cc * 2 / (1 + t.reboundBias); q.cr = q.cb * t.reboundBias;
		q.arb = f ? s.arbF * t.arbF : s.arbR * t.arbR;
		comp[i] = &Compounds()[f ? t.compoundF : t.compoundR];
		// Pick C from the sliding ratio, then B so that the curve peaks at normalised slip 1.
		curveC[i] = 2 - 2 / PI_D * std::asin(comp[i]->slideMu);
		curveB[i] = std::tan(PI_D / (2 * curveC[i]));
	}
	brakeF = s.brakeNm * t.brakePower * t.brakeBias / 2;
	brakeR = s.brakeNm * t.brakePower * (1 - t.brakeBias) / 2;
	handNm = 2700 * t.handbrake;
	double pk = 0;
	for (double r = 1000; r < redline; r += 250) pk = std::max(pk, EngineTorqueAt(r, boostMax));
	clutchCap = pk * 2.1;
	alphaF = Rad(comp[0]->peakAngleDeg); muF = comp[0]->mu * (1 + (s.widthF - 215) * 0.0007);
}

void SetAssistLevel(Assists& a, int level)
{
	static const double cs[3] = { 0.55, 0.85, 0.90 }, yd[3] = { 0, 0.30, 0.60 }, st[3] = { 0, 0.30, 1 }, tc[3] = { 0, 0.40, 1 }, sl[3] = { 0.35, 0.9, 1 };
	const int l = std::max(0, std::min(2, level));
	a.counterSteer = cs[l]; a.yawDamp = yd[l]; a.stability = st[l]; a.traction = tc[l]; a.steerLimit = sl[l]; a.abs = l > 0;
}

void KeyShaper::Update(double dt, double ks, double kt, double kb, const Vehicle& v)
{
	auto go = [dt](double& x, double t, double up, double dn) { const double r = (std::fabs(t) < std::fabs(x) || t * x < 0 ? dn : up) * dt; x += Clampd(t - x, -r, r); };
	// Hands move quickly in town and during a slide, and calmly at speed.
	const double fast = Smooth(12, 42, v.Speed()) * (1 - v.driftMode);
	go(steer, ks, Lerpd(4.6, 2.2, fast), Lerpd(7.0, 5.0, fast));
	go(throttle, kt, 4.0, 8.0); go(brake, kb, 4.5, 9.0);
}

double Vehicle::EngineTorqueAt(double rpm, double boost) const
{
	const auto& c = spec.torque; double nm = c.back().nm;
	if (rpm <= c.front().rpm) nm = c.front().nm * Clampd(rpm / c.front().rpm, 0.4, 1);
	else for (size_t i = 1; i < c.size(); ++i)
		if (rpm <= c[i].rpm) { nm = Lerpd(c[i - 1].nm, c[i].nm, (rpm - c[i - 1].rpm) / (c[i].rpm - c[i - 1].rpm)); break; }
	return nm * torqueMul * (1 + 0.78 * boost);
}
double Vehicle::PeakTorque() const
{
	double p = 0; for (double r = 1000; r <= redline; r += 100) p = std::max(p, EngineTorqueAt(r, boostMax * Smooth(spec.spoolRpm * 0.45, spec.spoolRpm, r))); return p;
}
double Vehicle::PeakPowerKw() const
{
	double p = 0; for (double r = 1000; r <= redline; r += 100) p = std::max(p, r * 2 * PI_D / 60 * EngineTorqueAt(r, boostMax * Smooth(spec.spoolRpm * 0.45, spec.spoolRpm, r))); return p / 1000;
}

void Vehicle::Reset(const V3& gp, double yaw)
{
	pos = gp + V3(0, 0, cgH + 0.02); rot = Q4::Yaw(yaw); vel = om = accelBody = V3();
	engOmega = spec.idle * 2 * PI_D / 60; boostNow = 0; gear = 1; clutchEng = 0; steerAngle = 0;
	shiftTimer = cutTimer = autoHold = backfire = blowoff = acc = 0; driftMode = intent = betaRate = lastBeta = tractionCut = stabilityWork = 0; tcs = featherT = 1; loadedT[0] = loadedT[1] = brakeT = 9; sinceProbe = 0;
	for (auto& q : w) { q.s = q.hubV = q.omega = q.ux = q.uy = q.load = q.fx = q.fy = 0; q.temp = 55; q.g = Ground(); }
}

double Vehicle::DriftAngle() const
{
	const V3 l = rot.Inv(vel);
	return std::hypot(l.x, l.y) < 2.0 ? 0 : -std::atan2(l.y, l.x);
}

double Vehicle::FrontTravel() const
{
	const V3 l = rot.Inv(vel), o = rot.Inv(om); return std::atan2(l.y + o.z * w[0].mount.x, std::max(std::fabs(l.x), 0.6));
}

double Vehicle::RearSlip() const
{
	const V3 l = rot.Inv(vel), o = rot.Inv(om); const double vy = l.y + o.z * w[2].mount.x;
	return std::hypot(l.x, vy) < 2.0 ? 0 : -std::atan2(vy, l.x);
}

// Decides whether the driver is asking for a drift. Steering and throttle alone never count when the
// stability aid is fully on: it takes a handbrake pull, a clutch kick or a braked weight-transfer flick.
void Vehicle::ReadIntent(const Input& in, double dt)
{
	const double sp = Speed(), ar = std::fabs(RearSlip()), lat = accelBody.y / 9.81;
	if (spec.guarded) { SetAssistLevel(assists, 2); intent = driftMode = 0; return; }
	intent = std::max(0.0, intent - dt / 1.1);
	if (sp > 4.5 && gear > 0)
	{
		if (in.handbrake > 0.3) intent = 1;
		if (in.clutch > 0.4 && in.throttle > 0.4 && std::fabs(in.steer) > 0.25) intent = 1;
		// Already drifting: power plus a firm hand either pushes for more angle or throws the car into the next slide
		if (driftMode > 0.3 && in.throttle > 0.6 && std::fabs(in.steer) > 0.6) intent = std::max(intent, 0.7);
		// Flick: load the car hard one way, brake, then throw it the other way
		for (int s = 0; s < 2; ++s) loadedT[s] = lat * (s ? 1 : -1) > 0.45 ? 0 : loadedT[s] + dt;
		brakeT = in.brake > 0.35 ? 0 : brakeT + dt;
		const int now = in.steer > 0.75 ? 1 : (in.steer < -0.75 ? 0 : -1);
		if (now >= 0 && loadedT[1 - now] < 0.55 && brakeT < 0.5 && sp > 11) intent = 1;
	}
	// A slide that was asked for carries on for as long as it is fed. Lifting off hands grip back.
	const double sliding = Smooth(Rad(6), Rad(13), ar) * Smooth(3, 6, sp), fed = in.throttle > 0.15 || in.handbrake > 0.3 ? 1 : 0.35;
	const double loose = 1 - Smooth(0.5, 0.95, assists.stability); // looser levels accept any slide
	const double want = std::max(intent, sliding * std::max(loose, Smooth(0.15, 0.5, driftMode)) * fed);
	driftMode += Clampd(want - driftMode, -dt * 1.7, dt * 9);
}

double Vehicle::InvMassAt(const V3& p, const V3& d) const
{
	const V3 rn = rot.Inv((p - pos).Cross(d));
	return 1 / mass + rn.x * rn.x / inertia.x + rn.y * rn.y / inertia.y + rn.z * rn.z / inertia.z;
}
void Vehicle::ApplyImpulse(const V3& p, const V3& j)
{
	vel += j * (1 / mass);
	const V3 l = rot.Inv((p - pos).Cross(j));
	om += rot.Rot(V3(l.x / inertia.x, l.y / inertia.y, l.z / inertia.z));
}

// Transient combined-slip magic formula. The carcass deflection (ux, uy) is a relaxation-length
// spring, which removes the classic zero-speed singularity and lets a parked car hold a slope.
void Vehicle::TireForce(Wheel& t, const Compound& c, double psi, double vx, double vy, double dt)
{
	const int i = int(&t - w);
	if (t.load < 1) { t.fx = t.fy = t.slipSpeed = t.sat = 0; t.ux = t.uy = 0; return; }
	const double lr = t.load / 3400.0, wr = t.omega * t.radius;
	const double pk = Rad(c.peakAngleDeg) * (0.86 + 0.14 * lr) * (0.75 + 0.25 * 32 / psi);
	const double pkx = c.peakRatio * (0.86 + 0.14 * lr);
	const double sigX = 0.18 + 0.05 * lr, sigY = 0.32 + 0.10 * lr;
	const double vr = std::max(std::fabs(vx), std::fabs(wr));

	const double vsx = wr - vx, vsy = -vy + 0.09 * t.tilt * std::fabs(vx);
	t.ux = (t.ux + vsx * dt) / (1 + vr * dt / sigX);
	t.uy = (t.uy + vsy * dt) / (1 + vr * dt / sigY);
	double nx = t.ux / sigX / pkx, ny = t.uy / sigY / pk;
	double rho = std::hypot(nx, ny);
	const double lim = 12.0; // stops the carcass winding up when the wheel barely rolls
	if (rho > lim) { const double k = lim / rho; t.ux *= k; t.uy *= k; nx *= k; ny *= k; rho = lim; }

	const double tf = 0.80 + 0.20 * std::exp(-std::pow((t.temp - c.optTemp) / c.tempWidth, 2));
	const double wide = 1 + (t.width - 215) * 0.0007;
	const double pf = 1 - 0.00045 * std::pow(psi - 29, 2);
	const double mu = c.mu * tf * wide * pf * t.g.grip * Clampd(1 - 0.085 * (lr - 1), 0.6, 1.15) * (1 - 0.15 * t.wear);

	double f = std::sin(curveC[i] * std::atan(curveB[i] * rho)) * mu * t.load;
	double dx = rho > 1e-6 ? nx / rho : 0, dy = rho > 1e-6 ? ny / rho : 0;
	// Past the peak the contact patch slides, so force opposes the true sliding direction.
	const double sl = std::hypot(vsx, vsy);
	if (sl > 0.05)
	{
		const double b = Smooth(0.9, 3.2, rho);
		dx = Lerpd(dx, vsx / sl, b); dy = Lerpd(dy, vsy / sl, b);
		const double n = std::hypot(dx, dy); if (n > 1e-6) { dx /= n; dy /= n; }
	}
	const double cam = t.tilt * Sgn(dy) - 0.05;
	t.fx = f * dx * (1 - 1.1 * t.tilt * t.tilt * 4);
	t.fy = f * dy * Clampd(1 - 5 * cam * cam, 0.75, 1);

	// Carcass damping, only matters close to standstill.
	const double low = 1 - Smooth(0.5, 3.0, vr);
	if (low > 0) { t.fx += low * Clampd(vsx * 900, -0.3 * t.load, 0.3 * t.load); t.fy += low * Clampd(-vy * 900, -0.3 * t.load, 0.3 * t.load); }

	t.sat = rho; t.slipSpeed = sl;
	t.slipRatio = vr > 0.5 ? vsx / vr : 0; t.slipAngle = vr > 0.5 ? std::atan2(vy, std::max(std::fabs(vx), 0.5)) : 0;
	const double heat = std::fabs(t.fx * vsx) + std::fabs(t.fy * vy);
	t.temp += (heat * 0.00052 + t.load * vr * 0.0000075 - (t.temp - 25) * (0.035 + 0.0035 * vr)) * dt;
	t.temp = Clampd(t.temp, 10, 220);
	t.wear = std::min(1.0, t.wear + heat * 2.2e-9 * dt);
}

void Vehicle::AutoShift(const Input& in, double dt)
{
	const int n = int(spec.gears.size()); const double fwd = Forward();
	if (gear == 0) gear = 1;
	if (gear < 0) { if (in.throttle > 0.1 && fwd > -1.0) gear = 1; return; }
	if (in.brake > 0.5 && fwd < 0.6 && in.throttle < 0.1) { gear = -1; return; }
	const bool slide = std::fabs(DriftAngle()) > Rad(12) && Speed() > 5;
	autoHold = std::max(0.0, autoHold - dt);
	if (shiftTimer > 0 || autoHold > 0 || in.handbrake > 0.3 || in.clutch > 0.3) return;
	// Judge upshifts by road speed so wheelspin on its own does not grab a taller gear.
	const double roadRpm = Speed() / w[2].radius * Ratio(gear) * 60 / (2 * PI_D);
	const double up = slide ? 0.92 : 0.86;
	// On snow the careful throttle can balance out below the shift point and stay in first for good, so do not wait for ever
	highT = gear < 3 && roadRpm > redline * 0.66 && in.throttle > 0.5 && !slide ? highT + dt : 0;
	if (gear < n && (highT > 2.5 || (Rpm() > redline * 0.965 && roadRpm > redline * (slide ? 0.74 : 0.55)))) { ++gear; shiftTimer = spec.guarded ? 0.05 : 0.16; autoHold = slide ? 1.1 : 0.5; }
	else if (gear > 1 && !(gear == 2 && Speed() > 5.5)) // first gear is for launches, not for corners
	{
		const double lower = roadRpm * Ratio(gear - 1) / Ratio(gear);
		if (lower < redline * (slide ? 0.50 : (in.throttle > 0.8 ? 0.70 : 0.52)) && up > 0) { --gear; shiftTimer = 0.14; autoHold = slide ? 0.9 : 0.4; }
	}
}

void Vehicle::Step(double dt, const Input& raw, const GroundFn& ground)
{
	Input in = raw; ReadIntent(raw, dt);
	if (assists.feather > 0 && gear > 0)
	{
		// Digital keys: ease the throttle as the angle builds, and damp the slide's rotation the way a
		// driver's wrists do. The keys then nudge the angle up or down instead of slamming lock to lock.
		const double b = RearSlip(), ab = std::fabs(b), slide = Smooth(Rad(7), Rad(18), ab) * Smooth(4, 8, Speed()) * driftMode;
		betaRate += (Clampd((b - lastBeta) / dt, -4, 4) - betaRate) * std::min(1.0, dt * 30); lastBeta = b;
		const double slip = layout == Layout::RWD ? Smooth(0.3, 0.7, 0.5 * (w[2].slipRatio + w[3].slipRatio)) : 0;
		const double want = 1 - assists.feather * slide * std::max(0.8 * Smooth(Rad(34), Rad(62), ab + 0.25 * betaRate * Sgn(b)), 0.35 * slip);
		featherT += (want - featherT) * std::min(1.0, dt * 12);
		in.throttle *= featherT;
		const double key = Clampd(raw.steer, -1, 1);
		const double eased = Clampd(key * 0.42 - Deg(betaRate) * 0.012, -1, 1);
		in.steer = Lerpd(key, eased, slide * assists.feather);
	}
	if (in.shiftUp && gear < int(spec.gears.size())) { ++gear; shiftTimer = 0.13; }
	if (in.shiftDown && gear > -1 && !(gear == 1 && Forward() > 3)) { --gear; shiftTimer = 0.12; }
	if (assists.autoGears) AutoShift(in, dt);
	const V3 v0 = vel;
	const double h = 0.001; acc += std::min(dt, 0.1);
	double done = 0;
	while (acc >= h) { Sub(h, in, sinceProbe <= 0, ground); if (--sinceProbe < 0) sinceProbe = 3; acc -= h; done += h; }
	if (done > 0) { const V3 al = rot.Inv((vel - v0) * (1 / done)); accelBody += (al - accelBody) * std::min(1.0, dt * 9); }
	backfire = std::max(0.0, backfire - dt * 6); blowoff = std::max(0.0, blowoff - dt * 2.2);
}

void Vehicle::Sub(double dt, const Input& in, bool probe, const GroundFn& ground)
{
	const V3 X = rot.Rot(V3(1, 0, 0)), Y = rot.Rot(V3(0, 1, 0)), Z = rot.Rot(V3(0, 0, 1));
	const V3 vl = rot.Inv(vel), ol = rot.Inv(om);
	const double speed = vel.Len();

	// ---- Steering: player input rides on top of caster self-steer
	{
		const double a = w[0].mount.x; const double fvy = vl.y + ol.z * a;
		const double travel = std::atan2(fvy, std::max(std::fabs(vl.x), 0.6));
		const double gate = vl.x > 0 ? Smooth(3, 8, speed) : 0;
		// Gripping: full lock asks for the tightest turn the tyres can make at this speed, no more.
		const double v2 = std::max(vl.x * vl.x, 9.0), tight = spec.wheelbase * muF * 9.81 / v2 + alphaF * 0.70;
		const double range = Lerpd(std::min(lockRad, Rad(30)), std::min(lockRad, tight), assists.steerLimit);
		// Sliding: the wheels follow the direction of travel and the driver steers around that.
		const double rs = std::atan2(vl.y + ol.z * w[2].mount.x, std::max(std::fabs(vl.x), 0.6));
		const double slide = gate * Smooth(Rad(5), Rad(13), std::fabs(rs));
		const double hold = travel * assists.counterSteer + in.steer * std::min(lockRad, Rad(17) + (lockRad - Rad(17)) * 0.35 * Smooth(Rad(12), Rad(40), std::fabs(travel)));
		double target = Lerpd(in.steer * range, hold, slide);
		// The limiter holds the front tyres near their peak instead of dragging them past it.
		const double lim = alphaF * Lerpd(1.05, 2.0, driftMode), held = Clampd(target, travel - lim, travel + lim);
		target = Clampd(Lerpd(target, held, gate * assists.steerLimit), -lockRad, lockRad);
		if (assists.direct) target = Clampd(in.steer, -1, 1) * lockRad;
		const double rate = Rad(assists.direct ? 420 : 125 + 14 * tune.caster) * dt;
		steerAngle += Clampd(target - steerAngle, -rate, rate);
	}

	V3 F(0, 0, -9.81 * mass), T; // T in world space
	const bool rev = gear < 0 && assists.autoGears;
	const double pedalT = Clampd(rev ? in.brake : in.throttle, 0, 1), pedalB = Clampd(rev ? in.throttle : in.brake, 0, 1);

	// ---- Suspension and tyres
	for (int i = 0; i < 4; ++i)
	{
		Wheel& q = w[i]; const bool f = i < 2; const double side = (i & 1) ? 1 : -1;
		const V3 lp(q.mount.x, q.mount.y, q.mount.z + q.s);
		q.hubPos = pos + rot.Rot(lp);
		if (probe) q.g = ground(q.hubPos + Z * 0.45, Z * -1.0, 0.45 + q.radius + 0.25);

		double camber = f ? tune.camberF : tune.camberR;
		camber = Rad(camber) - 0.38 * q.s;
		double st = 0;
		if (f)
		{
			// Partial Ackermann, as found on angle kits
			const double inner = (steerAngle * side > 0) ? 1.05 : 0.95; st = steerAngle * inner;
		}
		st += Rad(f ? tune.toeF : tune.toeR) * -side;
		q.steer = st;
		q.tilt = camber * side + Y.Dot(q.g.n) * -1.0 + (f ? std::sin(Rad(tune.caster)) * std::sin(st) : 0);

		const V3 bodyV = vel + om.Cross(q.hubPos - pos);
		const double sdot = q.hubV - bodyV.Dot(Z);
		const Wheel& o = w[i ^ 1];
		double Fs = q.staticLoad + q.k * q.s + (sdot > 0 ? q.cb : q.cr) * Clampd(sdot, -2.5, 2.5) + q.arb * (q.s - o.s);
		if (q.s > 0.065) Fs += (q.s - 0.065) * 380000;
		Fs = std::max(0.0, Fs);

		q.load = 0; V3 tf; double jack = 0;
		if (q.g.hit)
		{
			const V3 n = q.g.n; const double dist = (q.hubPos - q.g.p).Dot(n);
			const double defl = q.radius - dist + q.staticLoad / q.kt;
			const V3 hv = bodyV + Z * sdot;
			if (defl > 0) q.load = std::max(0.0, q.kt * defl - 900 * hv.Dot(n));
			q.load = std::min(q.load, q.staticLoad * 6);
			q.contact = q.hubPos - n * dist;
			const V3 fdir = X * std::cos(st) + Y * std::sin(st);
			const V3 r = n.Cross(fdir).Unit(), fw = r.Cross(n);
			const V3 cv = vel + om.Cross(q.contact - pos);
			TireForce(q, *comp[i], f ? tune.psiF : tune.psiR, cv.Dot(fw), cv.Dot(r), dt);
			tf = fw * q.fx + r * q.fy;
			// Geometric load transfer through the links (roll centres, anti-squat)
			const double latB = tf.Dot(Y), lonB = tf.Dot(X);
			jack = -latB * side * (f ? hrcF : hrcR) * 2 / (f ? spec.trackF : spec.trackR) + (f ? -0.05 : 0.10) * lonB * (f ? 1 : 1);
			T += (q.contact - pos).Cross(tf); F += tf;
			if (q.g.drag > 0) F += vel * (-q.g.drag * q.load * 0.02);
		}
		else { q.fx = q.fy = q.slipSpeed = q.sat = 0; }

		const V3 up = Z * (Fs + jack);
		F += up; T += (q.hubPos - pos).Cross(up);
		q.hubV += (q.load - Fs - jack) / unsprung * dt;
		q.s += (q.hubV - bodyV.Dot(Z)) * dt;
		if (q.s < -0.085) { q.s = -0.085; q.hubV = std::max(q.hubV, bodyV.Dot(Z)); }
		if (q.s > 0.11) { q.s = 0.11; q.hubV = std::min(q.hubV, bodyV.Dot(Z)); }
	}

	// ---- Engine
	const double rpm = Rpm();
	shiftTimer = std::max(0.0, shiftTimer - dt);
	double thr = pedalT, gripNm = 1e9; const double launchK = 0.90;
	{ // Traction control: trims the throttle as the driven tyres near their limit
		double sat = 0; for (int i = 0; i < 4; ++i) if ((i < 2 && layout != Layout::RWD) || (i > 1 && layout != Layout::FWD)) { const double dr = w[i].slipRatio * (gear < 0 ? -1 : 1); const double sx = dr / comp[i]->peakRatio * Smooth(0.4, 1.8, w[i].slipSpeed), sy = w[i].sat * Smooth(4, 9, speed); if (dr > 0) sat = std::max(sat, std::max(sx, std::max(sx, sy) * Smooth(0.0, 0.03, dr))); }
		const double str = Clampd(assists.traction, 0, 1) * (1 - driftMode), s0 = Lerpd(1.7, 0.75, str), s1 = Lerpd(3.2, 1.35, str);
		const double keep = str > 0.01 && speed > 0.5 ? 1 - std::min(1.0, str * 1.2) * 0.96 * Smooth(s0, s1, sat) * Lerpd(0.8, 1.0, Smooth(2, 8, speed)) : 1;
		tcs += (keep - tcs) * std::min(1.0, dt * (keep < tcs ? 60 : 9)); thr *= tcs; tractionCut = 1 - tcs;
		// Very powerful cars: never ask for much more torque than the driven tyres can carry on top of their cornering work, and keep some grip in hand at speed
		if (str > 0.01 && gear != 0)
		{
			double room = 0; for (int i = 0; i < 4; ++i) if ((i < 2 && layout != Layout::RWD) || (i > 1 && layout != Layout::FWD)) { const double c = comp[i]->mu * w[i].g.grip * w[i].load, y = Clampd(std::fabs(w[i].fy) / std::max(1.0, c), 0, 1); room += c * w[i].radius * std::sqrt(std::max(0.04, 1 - y * y)); }
			const double nm = room * (spec.guarded ? launchK : Lerpd(1.35, 0.80, Smooth(18, 50, speed))) / (std::fabs(Ratio(gear)) * 0.92), cap = nm / std::max(1.0, EngineTorqueAt(rpm, boostNow));
			thr = std::min(thr, Lerpd(1.0, cap, spec.guarded ? 1.0 : str * Smooth(4, 10, speed))); if (spec.guarded) gripNm = std::max(60.0, nm);
		}
	}
	if (shiftTimer > 0) thr *= 0.15;
	if (rpm > redline && cutTimer <= 0) { cutTimer = 0.045; backfire = 1; }
	limiterHit = cutTimer > 0;
	if (cutTimer > 0) { cutTimer -= dt; thr = 0; }
	if (throttleEff > 0.7 && pedalT < 0.2) { if (rpm > redline * 0.6) backfire = 1; if (boostNow > 0.25) blowoff = 1; }
	throttleEff += (pedalT - throttleEff) * std::min(1.0, dt * 28);
	const double bt = thr * boostMax * Smooth(spec.spoolRpm * 0.45, spec.spoolRpm, rpm);
	boostNow += (bt - boostNow) * std::min(1.0, dt / (bt > boostNow ? spec.turboLag : 0.12));
	const double fric = 9 + spec.engInertia * 110 + rpm * 0.0052;
	double te = thr * EngineTorqueAt(rpm, boostNow) - (1 - thr) * fric;
	if (rpm < spec.idle) te += (spec.idle - rpm) * 0.35 + fric;

	// ---- Clutch, gearbox, differentials
	const double ratio = Ratio(gear);
	const double fs = layout == Layout::RWD ? 0 : (layout == Layout::FWD ? 1 : tune.frontSplit);
	const double wf = 0.5 * (w[0].omega + w[1].omega), wr = 0.5 * (w[2].omega + w[3].omega);
	const double win = (fs * wf + (1 - fs) * wr) * ratio;
	double want = 1;
	if (gear == 0 || (shiftTimer > 0 && !spec.guarded) || in.handbrake > 0.3) want = 0;
	want = std::min(want, 1 - Clampd(in.clutch, 0, 1));
	if (win * Sgn(ratio) * 60 / (2 * PI_D) < spec.idle * 1.25) want = std::min(want, thr > 0.03 ? Smooth(spec.idle * 1.05, spec.idle * 3.0, rpm) * 0.8 : 0.0);
	// Launch control: hold the engine where it makes torque until the wheels have caught up
	if (spec.guarded && gear == 1 && thr > 0.5 && win * 60 / (2 * PI_D) < 3400) want = std::min(want, Smooth(2300, 4200, rpm));
	clutchEng += Clampd(want - clutchEng, -dt * 25, dt * 14);
	double tc = 0;
	if (gear != 0)
	{
		const double Iw = (fs > 0 ? w[0].inertia * 2 : 0) + (fs < 1 ? w[2].inertia * 2 : 0);
		const double Is = Iw / (ratio * ratio) + 0.012;
		tc = Clampd((engOmega - win) / dt / (1 / spec.engInertia + 1 / Is) * 0.35, -clutchCap * clutchEng, clutchCap * clutchEng);
	}
	if (spec.guarded && tc > gripNm) tc = gripNm; // the clutch slips instead of the tyres, off the line and on every shift
	engOmega = std::max(10.0, engOmega + (te - tc) / spec.engInertia * dt);

	const double axle = tc * ratio * 0.92;
	double tw[4] = { 0, 0, 0, 0 };
	double tF = axle * fs, tR = axle * (1 - fs);
	if (layout == Layout::AWD)
	{
		const double cap = 60 + 700 * tune.frontSplit;
		const double cc = Clampd((wr - wf) / dt * w[0].inertia * 0.25, -cap, cap); tF += cc; tR -= cc;
	}
	auto split = [&](int l, double tq, bool driven)
	{
		if (!driven) return;
		DiffType d = tune.diff; double cap = 15;
		if (l == 0 && layout == Layout::AWD) d = DiffType::OneWay;
		const bool drive = tq * Sgn(ratio) > 0;
		const double ramp = std::fabs(tq) * tune.diffLock;
		if (d == DiffType::Welded) cap = 1e5;
		else if (d == DiffType::TwoWay) cap = tune.diffPreload + ramp;
		else if (d == DiffType::OneHalfWay) cap = tune.diffPreload + ramp * (drive ? 1 : 0.45);
		else if (d == DiffType::OneWay) cap = tune.diffPreload * 0.6 + (drive ? ramp : 0);
		const double lk = Clampd((w[l].omega - w[l + 1].omega) / dt * w[l].inertia * 0.2, -cap, cap);
		tw[l] = tq * 0.5 - lk; tw[l + 1] = tq * 0.5 + lk;
	};
	split(0, tF, fs > 0); split(2, tR, fs < 1);

	absWork = std::max(0.0, absWork - dt * 5);
	for (int i = 0; i < 4; ++i)
	{
		Wheel& q = w[i]; const bool f = i < 2;
		q.omega += (tw[i] - q.fx * q.radius) / q.inertia * dt;
		double tb = pedalB * (f ? brakeF : brakeR);
		if (!f && spec.guarded) tb += Clampd(in.handbrake, 0, 1) * handNm * 0.4; // electronic handbrake, so the ABS looks after it too
		if (assists.abs && q.slipRatio < -0.13 && speed > 3) { tb *= 0.12; if (tb > 1) absWork = 1; }
		if (!f && !spec.guarded) tb += Clampd(in.handbrake, 0, 1) * handNm;
		tb += q.load * q.radius * (0.012 + 0.02 * q.g.drag);
		const double dw = tb / q.inertia * dt;
		q.omega = std::fabs(q.omega) <= dw ? 0 : q.omega - Sgn(q.omega) * dw;
		q.angle = std::fmod(q.angle + q.omega * dt, 2 * PI_D);
	}

	// ---- Aero, with extra frontal area when the car travels sideways
	const double sinB = speed > 1 ? std::fabs(vl.y) / speed : 0;
	F += vel * (-0.5 * 1.2 * spec.cdA * (1 + 1.3 * sinB) * speed);
	const double q2 = 0.5 * 1.2 * vl.x * vl.x;
	const V3 lf = Z * (q2 * clF), lr = Z * (q2 * clR);
	F += lf + lr; T += (X * w[0].mount.x).Cross(lf) + (X * w[2].mount.x).Cross(lr);

	// Firm on the turn-in and lenient after it: a nose that swings round too fast costs turning a moment later, when it has to be caught.
	// ---- Stability aid: brakes individual wheels, in effect a yaw moment limited to what brakes could do
	stabilityWork = 0;
	if (assists.stability > 0 && vl.x > 4)
	{
		const double on = assists.stability * (1 - driftMode) * Smooth(4, 8, vl.x);
		const double rs = std::atan2(vl.y + ol.z * w[2].mount.x, vl.x), over = std::max(0.0, std::fabs(rs) - Rad(6.5)) * Sgn(rs);
		const double rMax = 0.92 * muF * 9.81 / vl.x, rWant = Clampd(vl.x * std::tan(steerAngle) / spec.wheelbase, -rMax, rMax);
		double e = over * 16; // tail out: rotate the car back in line with its travel
		if (ol.z * rWant >= 0 && std::fabs(ol.z) > std::fabs(rWant)) e += (rWant - ol.z) * 30; else if (ol.z * rWant < 0) e += -ol.z * 3;
		const double cap = 0.45 * mass * 9.81 * spec.trackF * 0.5, m = Clampd(e * inertia.z, -cap, cap) * on;
		T += Z * m; stabilityWork = std::fabs(m) / cap;
	}

	// ---- Optional spin protection, fades in only for very large angles
	if (assists.yawDamp > 0 && speed > 4)
	{
		const double beta = std::fabs(std::atan2(vl.y, vl.x));
		// Slip grows when the nose keeps rotating away from the direction of travel.
		const bool worse = ol.z * vl.y < 0;
		const double k = assists.yawDamp * (0.25 + (worse ? 2.6 * Smooth(Rad(32), Rad(62), beta) : 0));
		T += Z * (-ol.z * inertia.z * k * 1.6);
	}

	// ---- Integrate
	vel += F * (dt / mass);
	V3 tl = rot.Inv(T);
	const V3 L(ol.x * inertia.x, ol.y * inertia.y, ol.z * inertia.z);
	tl = tl - ol.Cross(L);
	om += rot.Rot(V3(tl.x / inertia.x, tl.y / inertia.y, tl.z / inertia.z)) * dt;
	pos += vel * dt; rot.Integrate(om, dt);
}
}
