// DRIFTR vehicle simulation. Plain C++ (no Unreal types) so it can be tested standalone.
// Units are SI. Axes match Unreal: X forward, Y right, Z up. Positive yaw turns right.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

namespace drift
{
constexpr double PI_D = 3.14159265358979323846;
inline double Deg(double r) { return r * 180.0 / PI_D; }
inline double Rad(double d) { return d * PI_D / 180.0; }
inline double Clampd(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
inline double Lerpd(double a, double b, double t) { return a + (b - a) * t; }
inline double Smooth(double a, double b, double v) { double t = Clampd((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
inline double Sgn(double v) { return v < 0 ? -1.0 : 1.0; }

struct V3
{
	double x = 0, y = 0, z = 0;
	V3() {}
	V3(double X, double Y, double Z) : x(X), y(Y), z(Z) {}
	V3 operator+(const V3& o) const { return V3(x + o.x, y + o.y, z + o.z); }
	V3 operator-(const V3& o) const { return V3(x - o.x, y - o.y, z - o.z); }
	V3 operator*(double s) const { return V3(x * s, y * s, z * s); }
	V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	double Dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
	V3 Cross(const V3& o) const { return V3(y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x); }
	double Len() const { return std::sqrt(Dot(*this)); }
	V3 Unit() const { double l = Len(); return l > 1e-9 ? *this * (1.0 / l) : V3(1, 0, 0); }
};

struct Q4
{
	double x = 0, y = 0, z = 0, w = 1;
	V3 Rot(const V3& v) const { V3 q(x, y, z); V3 t = q.Cross(v) * 2.0; return v + t * w + q.Cross(t); }
	V3 Inv(const V3& v) const { Q4 c; c.x = -x; c.y = -y; c.z = -z; c.w = w; return c.Rot(v); }
	void Integrate(const V3& om, double dt); // om in world space
	static Q4 Yaw(double a) { Q4 q; q.z = std::sin(a / 2); q.w = std::cos(a / 2); return q; }
};

enum class Layout { RWD, AWD, FWD };
enum class DiffType { Open, OneWay, OneHalfWay, TwoWay, Welded };

struct Compound
{
	const char* name;
	double mu, slideMu;      // peak friction, sliding fraction of peak
	double peakAngleDeg;     // slip angle at peak lateral force
	double peakRatio;        // slip ratio at peak longitudinal force
	double optTemp, tempWidth;
	double smoke;            // smoke output multiplier
};
const std::vector<Compound>& Compounds();

struct TorquePoint { double rpm, nm; };

struct CarSpec
{
	std::string id, name, jp, blurb;
	double mass = 1200, wheelbase = 2.5, trackF = 1.48, trackR = 1.48, cgH = 0.48, frontWeight = 0.54;
	double radiusF = 0.31, radiusR = 0.31, widthF = 215, widthR = 225; // tyre width in mm
	Layout layout = Layout::RWD;
	double frontSplit = 0.0;                // torque share to the front axle for AWD
	std::vector<TorquePoint> torque;        // net torque off boost
	double boostBar = 0, turboLag = 0.4, spoolRpm = 3000;
	double idle = 900, redline = 7200, engInertia = 0.16;
	std::vector<double> gears{ 3.3, 2.05, 1.4, 1.05, 0.83 };
	double finalDrive = 4.1;
	double cdA = 0.62, clF = 0.0, clR = 0.05; // cl* is lift area, negative is downforce
	double springF = 42000, springR = 38000;  // wheel rate N/m
	double arbF = 16000, arbR = 9000;
	double brakeNm = 5200;
	double steerLock = 40;
	int cylinders = 4;                        // 0 = rotary, drives the engine sound
	int body = 0;                             // body style used by the mesh builder
	bool guarded = false;                     // ABS, traction and stability control always on: it refuses to drift
};
const std::vector<CarSpec>& Catalogue();

struct Tune
{
	int engineStage = 1;          // 0..3
	double boost = 1.0;           // multiplier on stock boost
	double finalDrive = 1.0;      // multiplier on stock final drive
	double springF = 1.0, springR = 1.0;
	double damping = 0.62;        // fraction of critical
	double reboundBias = 1.35;
	double arbF = 1.0, arbR = 1.0;
	double rideF = -20, rideR = -15; // mm
	double camberF = -1.8, camberR = -1.4;
	double toeF = 0.0, toeR = 0.15; // deg per wheel, positive is toe-in
	double caster = 6.0;
	double psiF = 31, psiR = 30;
	int compoundF = 1, compoundR = 1;
	double brakeBias = 0.66, brakePower = 1.0, handbrake = 1.0;
	DiffType diff = DiffType::OneHalfWay;
	double diffLock = 0.40, diffPreload = 40;
	int layout = -1;              // -1 keeps the stock layout, otherwise a drivetrain swap
	double frontSplit = 0.4;
	double steerLock = 48;
	double weight = 0.97;         // multiplier on stock mass
	double wing = 0.3;            // 0..1 rear downforce
};

// 0 street (the balanced default), 1 drift, 2 touge grip, 3 big angle
Tune PresetTune(const CarSpec& s, int preset);
Tune FactoryTune(const CarSpec& s); // how the car is delivered: the street setup, or its own if it has one

struct Assists
{
	double counterSteer = 0.8;    // how strongly the front wheels self-align into a slide
	double yawDamp = 0.25;        // gentle spin protection at very large angles
	double stability = 1.0;       // keeps the car planted until the driver asks for a drift
	double traction = 1.0;        // trims the throttle to what the driven tyres can use
	double steerLimit = 1.0;      // full lock stops at peak front grip. 0 gives the raw steering rack
	double feather = 0.0;         // eases on/off (keyboard) inputs while sliding, 0 for analogue devices
	bool autoGears = true;
	bool abs = true;
	bool direct = false;          // a real steering wheel: the front wheels point exactly where it does
};

struct Input
{
	double throttle = 0, brake = 0, steer = 0, handbrake = 0, clutch = 0; // clutch 1 = pedal down
	bool shiftUp = false, shiftDown = false;
};

class Vehicle;
// Turns on/off keys into hand and foot movements. The game and the tests share it.
struct KeyShaper
{
	double steer = 0, throttle = 0, brake = 0;
	void Update(double dt, double keySteer, double keyThrottle, double keyBrake, const Vehicle& v);
};

// What each assist level does: 0 simulation (no aids), 1 sport (loose, power-over works), 2 street
void SetAssistLevel(Assists& a, int level);

struct Ground { bool hit = false; V3 p, n{ 0, 0, 1 }; double grip = 1, drag = 0; int surface = 0; };
using GroundFn = std::function<Ground(const V3& from, const V3& down, double len)>;

struct Wheel
{
	V3 mount;                 // hub position in body space at static ride height
	double radius = 0.31, width = 215, inertia = 1.1, kt = 230000, staticLoad = 3000;
	double k = 40000, cb = 3000, cr = 4000, arb = 10000;
	double s = 0, hubV = 0;   // suspension compression, absolute hub velocity along body up
	double omega = 0, angle = 0, steer = 0;
	double ux = 0, uy = 0;    // tyre carcass deflection
	double temp = 45, wear = 0;
	Ground g;
	// Telemetry
	double load = 0, fx = 0, fy = 0, slipRatio = 0, slipAngle = 0, slipSpeed = 0, sat = 0, tilt = 0;
	V3 contact, hubPos;
};

class Vehicle
{
public:
	void Setup(const CarSpec& s, const Tune& t);
	void Reset(const V3& groundPos, double yaw);
	void Step(double dt, const Input& raw, const GroundFn& ground);
	void ApplyImpulse(const V3& worldPoint, const V3& impulse);
	double InvMassAt(const V3& worldPoint, const V3& dir) const;
	V3 PointVel(const V3& p) const { return vel + om.Cross(p - pos); }

	// Rigid body state
	V3 pos, vel, om; Q4 rot;
	Wheel w[4];
	CarSpec spec; Tune tune; Assists assists;
	Layout layout = Layout::RWD;

	// Powertrain state
	double engOmega = 100, boostNow = 0, clutchEng = 1, throttleEff = 0;
	int gear = 1;             // -1 reverse, 0 neutral, 1..n
	double shiftTimer = 0, cutTimer = 0, featherT = 1, lastBeta = 0, betaRate = 0, backfire = 0, blowoff = 0;
	bool limiterHit = false;
	double steerAngle = 0, mass = 1200, cgH = 0.45;

	double Rpm() const { return engOmega * 60 / (2 * PI_D); }
	double Speed() const { return vel.Len(); }
	double Forward() const { return vel.Dot(rot.Rot(V3(1, 0, 0))); }
	double DriftAngle() const; // rad, positive when the nose points right of travel
	double RearSlip() const;   // same sign, measured at the rear axle so tight grip turns read as zero
	double driftMode = 0;      // 0 = grip driving, 1 = the driver has asked for a drift
	double absWork = 0, tractionCut = 0, stabilityWork = 0; // dashboard lights
	double PeakPowerKw() const; double PeakTorque() const;
	double EngineTorqueAt(double rpm, double boost) const;
	double Redline() const { return redline; }
	double Lock() const { return lockRad; }
	double FrontTravel() const;  // which way the front axle is moving, measured from straight ahead, rad
	double RpmIn(int g) const { return std::fabs(Forward() / w[2].radius * Ratio(g)) * 60 / (2 * PI_D); } // engine speed gear g would ask for
	double BoostMax() const { return boostMax; }
	V3 accelBody; // smoothed, m/s^2

private:
	void Sub(double dt, const Input& in, bool probe, const GroundFn& ground);
	void ReadIntent(const Input& in, double dt);
	void AutoShift(const Input& in, double dt);
	void TireForce(Wheel& t, const Compound& c, double psi, double vx, double vy, double dt);
	double Ratio(int g) const;
	V3 inertia; double redline = 7000, boostMax = 0, torqueMul = 1, unsprung = 34;
	double brakeF = 1500, brakeR = 900, handNm = 2600, clutchCap = 500, lockRad = 0.7;
	double hrcF = 0.05, hrcR = 0.09, autoHold = 0, highT = 0, clF = 0, clR = 0, acc = 0;
	double intent = 0, loadedT[2] = { 9, 9 }, brakeT = 9, tcs = 1, alphaF = 0.12, muF = 1; // driver-intent timers and front grip limits
	int sinceProbe = 0;
	const Compound* comp[4] = {};
	double curveB[4] = {}, curveC[4] = {};
};
}
