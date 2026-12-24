// What a steering wheel, its pedals and its shifter mean to the car. Plain C++, so the tests can run it without a wheel.
#pragma once
#include "Sim/DriftSim.h"
#include <cstdlib>

namespace drift
{
// Everything read from up to four devices: the wheel first, then loose shifters, handbrakes or pedals
struct WheelRaw
{
	static constexpr int Axes = 8, Buttons = 128, Devices = 4;
	int ax[Axes * Devices];                      // 0..65535: X, Y, Z, Rx, Ry, Rz, slider 1, slider 2
	bool still[Axes * Devices];                  // has not reported anything yet: such an axis reads half way, which is no pedal
	unsigned char btn[Buttons * Devices] = {};
	int pov = -1, devs = 0; bool asleep = false; // asleep: connected, but another window has it
	WheelRaw() { for (int i = 0; i < Axes * Devices; ++i) { ax[i] = 32767; still[i] = true; } }
};

// A binding is a number: a button, or 1000 + axis, or 2000 + axis for one that falls when pressed
enum WheelBind { wbSteer, wbGas, wbBrake, wbClutch, wbUp, wbDown, wbHand, wbCamera, wbReset, wbBack, wbPause, wbGear1, wbGear6 = wbGear1 + 5, wbReverse, wbHand2, wbCount };
inline const int* G29Binds() { static const int b[wbCount] = { 1000, 2001, 2005, 2006, 4, 5, 0, 3, 8, 1, 9, 12, 13, 14, 15, 16, 17, 18, -1 }; return b; }
inline bool GoodBind(int c) { return c == -1 || (c >= 0 && c < WheelRaw::Buttons * WheelRaw::Devices) || (c >= 1000 && c < 1000 + WheelRaw::Axes * WheelRaw::Devices) || (c >= 2000 && c < 2000 + WheelRaw::Axes * WheelRaw::Devices); }

inline double ReadBind(const WheelRaw& r, int code) // 0..1
{
	if (!GoodBind(code) || code < 0) return 0;
	if (code < 1000) return r.btn[code] ? 1 : 0;
	const int i = code % 1000; if (r.still[i] && std::abs(r.ax[i] - 32767) < 700) return 0;
	const double v = Clampd(r.ax[i] / 65535.0, 0, 1); return code >= 2000 ? 1 - v : v;
}
inline double ReadSteer(const WheelRaw& r, int code) // -1..1
{
	if (code < 1000 || !GoodBind(code)) return 0;
	const double v = Clampd((r.ax[code % 1000] - 32767.5) / 32767.5, -1, 1); return code >= 2000 ? -v : v;
}
inline double ReadPedal(const WheelRaw& r, int code, double strength = 1) { return Clampd((ReadBind(r, code) - 0.03) / 0.94 * strength, 0, 1); }

// One control may have several jobs. A pedal that also is the handbrake pulls it only in the lower part of its travel:
// half way down is a plain clutch and changes gear, all the way down does both.
inline double ReadHand(const WheelRaw& r, const int* b)
{
	double h = 0;
	for (int s : { int(wbHand), int(wbHand2) })
	{
		const int c = b[s]; const bool shared = c >= 1000 && (c == b[wbClutch] || c == b[wbBrake] || c == b[wbGas]);
		h = std::max(h, shared ? Clampd((ReadPedal(r, c) - 0.65) / 0.25, 0, 1) : ReadBind(r, c));
	}
	return h;
}

// The control that was moved or pressed since `from`, or -1
inline int FindBind(const WheelRaw& from, const WheelRaw& now, int slot, int steer)
{
	if (slot != wbSteer) for (int i = 0; i < WheelRaw::Buttons * WheelRaw::Devices; ++i) if (now.btn[i] && !from.btn[i]) return i;
	for (int i = 0; i < WheelRaw::Axes * WheelRaw::Devices; ++i)
	{
		if (slot != wbSteer && i == steer % 1000) continue;
		const int a = from.still[i] && slot != wbSteer && !now.still[i] ? (now.ax[i] > 32767 ? 0 : 65535) : from.ax[i], d = now.ax[i] - a;
		if (std::abs(d) > (slot == wbSteer ? 9000 : 26000) && !now.still[i]) return (d > 0 ? 1000 : 2000) + i;
	}
	return -1;
}

// Hand to front wheels. sens 1: the whole travel of the wheel gives full lock, 2: half of it does. curve above 1 is calmer round the centre
inline double SteerMap(double x, double sens, double curve, double dead)
{
	const double a = Clampd((std::fabs(x) - dead) / (1 - dead), 0, 1); return Sgn(x) * std::min(1.0, sens * std::pow(a, curve));
}
inline double SteerUnmap(double s, double sens, double curve, double dead)
{
	const double a = std::min(1.0, std::pow(std::fabs(s) / sens, 1 / curve)); return a < 1e-9 ? 0 : Sgn(s) * (dead + a * (1 - dead));
}

// What the driver should feel. The tyres pull the wheel towards the way the car is travelling, less so once they slide
struct WheelForce { double centre = 0, spring = 0, damper = 0, rumble = 0; };
inline WheelForce FeelRoad(const Vehicle& v, double sens, double curve, double dead)
{
	WheelForce f; const double sp = v.Speed(), load = (v.w[0].load + v.w[1].load) / std::max(1.0, v.w[0].staticLoad + v.w[1].staticLoad);
	const double slip = 0.5 * (v.w[0].sat + v.w[1].sat), go = v.Forward() > 0 ? Smooth(0.8, 9, sp) : 0;
	f.centre = SteerUnmap(Clampd(v.FrontTravel() * go / v.Lock(), -1, 1), sens, curve, dead);
	f.spring = Clampd((0.10 + 0.55 * go + 0.25 * Smooth(12, 45, sp)) * Clampd(load, 0, 1.4) * (1 - 0.45 * Smooth(1.0, 2.6, slip)), 0, 1);
	f.damper = 0.18 + 0.30 * (1 - Smooth(0, 5, sp));
	return f;
}

// The driver's gear hand: a lever with six gates and reverse, or paddles. With `need` nothing goes in unless the clutch pedal is down.
enum class ShiftSays { Nothing, Done, NeedClutch, NoGear, TooFast };
struct GearHand
{
	bool lever = false;          // the lever was used last, not the paddles
	int gate = 99, set = 1;      // where the lever is, and the gear this hand has put in
	bool waiting = false;        // the lever is in a gate but the gear is not in yet
	static constexpr double Open = 0.55;

	ShiftSays Try(Vehicle& v, int g, double clutch, bool need)
	{
		if (g > int(v.spec.gears.size())) return ShiftSays::NoGear;
		if (need && clutch < Open) return ShiftSays::NeedClutch;
		if ((g < 0 && v.Forward() > 2.5) || (g > 0 && (v.Forward() < -4 || v.RpmIn(g) > v.Redline() * 1.2))) return ShiftSays::TooFast;
		v.gear = set = g; v.shiftTimer = 0.05; return ShiftSays::Done;
	}
	ShiftSays Update(Vehicle& v, int now, bool up, bool down, double clutch, bool need)
	{
		if (now != gate) { if (gate != 99 || now != 0) lever = true; gate = now; if (lever) { waiting = now != 0; v.gear = set = 0; } }
		else if (lever && v.gear != set) { waiting = false; v.gear = set = gate <= int(v.spec.gears.size()) ? gate : 0; } // put back on the road: the lever is still where it was
		if (up || down)
		{
			lever = waiting = false; const int g = v.gear + (up ? 1 : -1); if (g < -1) return ShiftSays::Nothing;
			if (g == 0) { v.gear = set = 0; return ShiftSays::Done; } // neutral needs no clutch
			return Try(v, g, clutch, need);
		}
		if (!waiting) { if (!lever) set = v.gear; return ShiftSays::Nothing; }
		const ShiftSays s = Try(v, gate, clutch, need); if (s == ShiftSays::Done || s == ShiftSays::NoGear) waiting = false; return s;
	}
};
}
