#include "Sim/DriftSim.h"

namespace drift
{
const std::vector<Compound>& Compounds()
{
	static const std::vector<Compound> c = {
		{ "HARD",       0.98, 0.90, 10.5, 0.150, 80, 80, 1.35 },
		{ "STREET",     1.08, 0.89, 9.5, 0.135, 75, 75, 1.00 },
		{ "SPORT",      1.18, 0.87, 8.6, 0.120, 82, 62, 0.90 },
		{ "SEMI-SLICK", 1.30, 0.84, 7.8, 0.105, 92, 52, 0.75 },
	};
	return c;
}

Tune PresetTune(const CarSpec& s, int p)
{
	Tune t; t.frontSplit = s.layout == Layout::AWD ? s.frontSplit : 0.3;
	if (p == 1) { t.diff = DiffType::TwoWay; t.diffLock = 0.65; t.diffPreload = 80; t.steerLock = 54; t.camberF = -3.5; t.caster = 7.5; t.compoundR = 0; t.arbR = 1.2; t.engineStage = 2; }
	else if (p == 2) { t.compoundF = t.compoundR = 2; t.camberF = -2.5; t.camberR = -1.8; t.steerLock = 42; t.springF = 1.25; t.springR = 1.2; t.wing = 0.6; t.rideF = -30; t.rideR = -25; }
	else if (p == 3) { t.diff = DiffType::Welded; t.steerLock = 62; t.camberF = -5.5; t.caster = 9; t.compoundF = 2; t.compoundR = 0; t.engineStage = 3; t.arbR = 1.4; t.psiR = 36; }
	return t;
}

Tune FactoryTune(const CarSpec& s)
{
	Tune t = PresetTune(s, 0);
	if (s.id == "kaiser")
	{
		// Fast road car: track-day tyres, factory power, planted rear
		t.engineStage = 0; t.weight = 0.95; t.compoundF = t.compoundR = 3; t.frontSplit = 0.42; t.springF = 1.1; t.springR = 1.0; t.damping = 0.75;
		t.arbF = 1.1; t.arbR = 0.8; t.camberF = -2.2; t.camberR = -1.8; t.toeR = 0.25; t.brakeBias = 0.62; t.brakePower = 1.15; t.steerLock = 40; t.wing = 0.35;
		return t;
	}
	if (s.id != "kaiju") return t;
	// Delivered as a finished drift car: full power, a locked-up rear, lots of steering angle and grip to push against
	t.engineStage = 3; t.boost = 1.0; t.weight = 0.88; t.finalDrive = 1.0;
	t.diff = DiffType::TwoWay; t.diffLock = 0.75; t.diffPreload = 100; t.steerLock = 60;
	t.springF = 1.15; t.springR = 1.0; t.damping = 0.72; t.arbF = 1.1; t.arbR = 1.1; t.rideF = -35; t.rideR = -30;
	t.camberF = -4.0; t.camberR = -1.0; t.toeF = -0.05; t.toeR = 0.15; t.caster = 8.0; t.psiF = 32; t.psiR = 28;
	t.compoundF = 3; t.compoundR = 3; t.brakePower = 1.1; t.handbrake = 1.4; t.wing = 0.6;
	return t;
}

const std::vector<CarSpec>& Catalogue()
{
	static const std::vector<CarSpec> cars = []
	{
		std::vector<CarSpec> v; CarSpec c;

		c = CarSpec(); c.id = "hachi"; c.name = "TOFU 86"; c.jp = "豆腐屋"; c.blurb = "Featherweight coupe. Momentum is everything.";
		c.mass = 940; c.wheelbase = 2.40; c.trackF = 1.40; c.trackR = 1.39; c.cgH = 0.47; c.frontWeight = 0.53;
		c.radiusF = c.radiusR = 0.288; c.widthF = 185; c.widthR = 185;
		c.torque = { {1000,95},{3000,128},{4500,142},{5500,152},{6800,150},{7600,142},{8400,118} }; c.redline = 7800; c.engInertia = 0.10;
		c.gears = { 3.587,2.022,1.384,1.0,0.861 }; c.finalDrive = 4.78; c.springF = 32000; c.springR = 27000; c.arbF = 11000; c.arbR = 6000;
		c.brakeNm = 3900; c.cdA = 0.60; c.cylinders = 4; c.body = 0; v.push_back(c);

		c = CarSpec(); c.id = "sylph"; c.name = "SYLPH S"; c.jp = "風の精"; c.blurb = "The drift classroom. Neutral, forgiving, endlessly tunable.";
		c.mass = 1240; c.wheelbase = 2.525; c.trackF = 1.48; c.trackR = 1.48; c.cgH = 0.47; c.frontWeight = 0.545;
		c.radiusF = c.radiusR = 0.312; c.widthF = 215; c.widthR = 235;
		c.torque = { {1000,125},{2500,160},{4000,185},{5500,182},{6500,165},{7600,135} }; c.boostBar = 0.65; c.turboLag = 0.32; c.spoolRpm = 3000;
		c.redline = 7200; c.engInertia = 0.12; c.gears = { 3.626,2.200,1.541,1.213,1.0,0.767 }; c.finalDrive = 3.69;
		c.springF = 42000; c.springR = 36000; c.brakeNm = 5300; c.cylinders = 4; c.body = 1; v.push_back(c);

		c = CarSpec(); c.id = "rotor"; c.name = "ROTOR 7"; c.jp = "回転魂"; c.blurb = "Low, sharp, screaming rotary. Rewards quick hands.";
		c.mass = 1270; c.wheelbase = 2.425; c.trackF = 1.46; c.trackR = 1.46; c.cgH = 0.43; c.frontWeight = 0.50;
		c.radiusF = c.radiusR = 0.315; c.widthF = 235; c.widthR = 255;
		c.torque = { {1000,95},{3000,150},{4500,185},{6000,192},{7500,175},{8600,140} }; c.boostBar = 0.72; c.turboLag = 0.38; c.spoolRpm = 3600;
		c.redline = 8200; c.engInertia = 0.105; c.gears = { 3.483,2.015,1.391,1.0,0.806 }; c.finalDrive = 4.30;
		c.springF = 46000; c.springR = 42000; c.brakeNm = 5600; c.cdA = 0.54; c.cylinders = 0; c.body = 2; v.push_back(c);

		c = CarSpec(); c.id = "raijin"; c.name = "RAIJIN R"; c.jp = "雷神"; c.blurb = "All-wheel-drive thunder. Huge exits, needs commitment.";
		c.mass = 1530; c.wheelbase = 2.665; c.trackF = 1.52; c.trackR = 1.53; c.cgH = 0.48; c.frontWeight = 0.55;
		c.radiusF = c.radiusR = 0.33; c.widthF = 245; c.widthR = 255; c.layout = Layout::AWD; c.frontSplit = 0.18;
		c.torque = { {1000,170},{2500,220},{4000,262},{5500,265},{6800,245},{8000,205} }; c.boostBar = 0.72; c.turboLag = 0.42; c.spoolRpm = 3700;
		c.redline = 7900; c.engInertia = 0.20; c.gears = { 3.827,2.360,1.685,1.312,1.0,0.793 }; c.finalDrive = 3.545;
		c.springF = 52000; c.springR = 47000; c.arbF = 18000; c.arbR = 13000; c.brakeNm = 6900; c.cdA = 0.70; c.cylinders = 6; c.body = 3; v.push_back(c);

		c = CarSpec(); c.id = "oni"; c.name = "ONI TOURER"; c.jp = "鬼"; c.blurb = "Four doors, straight six, zero manners. Big lazy angle.";
		c.mass = 1480; c.wheelbase = 2.73; c.trackF = 1.49; c.trackR = 1.49; c.cgH = 0.50; c.frontWeight = 0.54;
		c.radiusF = c.radiusR = 0.32; c.widthF = 225; c.widthR = 245;
		c.torque = { {1000,175},{2400,235},{4000,250},{5500,240},{6500,215},{7300,180} }; c.boostBar = 0.68; c.turboLag = 0.40; c.spoolRpm = 2800;
		c.redline = 7100; c.engInertia = 0.21; c.gears = { 3.251,1.955,1.310,1.0,0.753 }; c.finalDrive = 3.91;
		c.springF = 45000; c.springR = 38000; c.brakeNm = 6200; c.cdA = 0.68; c.cylinders = 6; c.body = 4; v.push_back(c);

		c = CarSpec(); c.id = "mame"; c.name = "MAME TYPE-F"; c.jp = "豆"; c.blurb = "Front-drive hatch. Lift, flick, handbrake, grin.";
		c.mass = 1060; c.wheelbase = 2.57; c.trackF = 1.475; c.trackR = 1.475; c.cgH = 0.49; c.frontWeight = 0.62;
		c.radiusF = c.radiusR = 0.298; c.widthF = 205; c.widthR = 195; c.layout = Layout::FWD;
		c.torque = { {1000,110},{3000,150},{5000,165},{6200,178},{7500,172},{8600,155} }; c.redline = 8400; c.engInertia = 0.10;
		c.gears = { 3.230,2.105,1.458,1.107,0.848 }; c.finalDrive = 4.40; c.springF = 38000; c.springR = 44000; c.arbF = 6000; c.arbR = 22000;
		c.brakeNm = 4700; c.cdA = 0.64; c.cylinders = 4; c.body = 5; v.push_back(c);

		c = CarSpec(); c.id = "tengu"; c.name = "TENGU EVO"; c.jp = "天狗"; c.blurb = "Rally-bred turbo sedan. Four-wheel slides at will.";
		c.mass = 1380; c.wheelbase = 2.625; c.trackF = 1.515; c.trackR = 1.515; c.cgH = 0.49; c.frontWeight = 0.58;
		c.radiusF = c.radiusR = 0.32; c.widthF = 235; c.widthR = 235; c.layout = Layout::AWD; c.frontSplit = 0.25;
		c.torque = { {1000,130},{2500,195},{3500,220},{5000,212},{6500,180},{7600,140} }; c.boostBar = 1.0; c.turboLag = 0.45; c.spoolRpm = 3300;
		c.redline = 7300; c.engInertia = 0.16; c.gears = { 2.785,1.950,1.407,1.031,0.761 }; c.finalDrive = 4.53;
		c.springF = 47000; c.springR = 46000; c.arbF = 14000; c.arbR = 17000; c.brakeNm = 6300; c.cdA = 0.70; c.cylinders = 4; c.body = 6; v.push_back(c);

		c = CarSpec(); c.id = "keitora"; c.name = "KEI-TORA GT"; c.jp = "軽トラ"; c.blurb = "A farm truck with a superbike engine. Why not?";
		c.mass = 720; c.wheelbase = 1.95; c.trackF = 1.30; c.trackR = 1.29; c.cgH = 0.52; c.frontWeight = 0.52;
		c.radiusF = c.radiusR = 0.262; c.widthF = 165; c.widthR = 175;
		c.torque = { {1000,55},{4000,92},{7000,122},{9500,132},{11000,118},{12000,95} }; c.redline = 11000; c.idle = 1300; c.engInertia = 0.045;
		c.gears = { 3.10,2.10,1.60,1.28,1.08,0.94 }; c.finalDrive = 6.40; c.springF = 27000; c.springR = 25000; c.arbF = 12000; c.arbR = 6000;
		c.brakeNm = 2900; c.cdA = 0.78; c.cylinders = 4; c.body = 7; v.push_back(c);

		c = CarSpec(); c.id = "kaiju"; c.name = "KAIJU 2000"; c.jp = "怪獣"; c.blurb = "Big single turbo, 2000 horsepower, set up to go sideways.";
		c.mass = 1470; c.wheelbase = 2.55; c.trackF = 1.58; c.trackR = 1.59; c.cgH = 0.46; c.frontWeight = 0.53;
		c.radiusF = 0.325; c.radiusR = 0.335; c.widthF = 265; c.widthR = 315;
		c.torque = { {1000,168},{2500,232},{4000,286},{5500,308},{6800,308},{7700,298},{8600,252} }; c.boostBar = 2.4; c.turboLag = 0.36; c.spoolRpm = 3800;
		c.redline = 7800; c.engInertia = 0.17; c.gears = { 2.70,1.86,1.40,1.10,0.89,0.73 }; c.finalDrive = 3.60;
		c.springF = 52000; c.springR = 46000; c.arbF = 17000; c.arbR = 11000; c.brakeNm = 7600; c.cdA = 0.62; c.cylinders = 6; c.body = 8; v.push_back(c);

		c = CarSpec(); c.id = "kaiser"; c.name = "KAISER M4 COMP"; c.jp = "皇帝"; c.blurb = "Twin turbo, all-wheel drive. Grips, launches, never lets go.";
		c.mass = 1775; c.wheelbase = 2.857; c.trackF = 1.595; c.trackR = 1.585; c.cgH = 0.48; c.frontWeight = 0.54;
		c.radiusF = 0.3375; c.radiusR = 0.3395; c.widthF = 275; c.widthR = 285; c.layout = Layout::AWD; c.frontSplit = 0.42; c.guarded = true;
		c.torque = { {1000,235},{2000,305},{2750,336},{5730,336},{6250,311},{7200,268},{7600,235} }; c.boostBar = 1.2; c.turboLag = 0.09; c.spoolRpm = 2600;
		c.redline = 7200; c.engInertia = 0.12; c.gears = { 5.000,3.200,2.143,1.720,1.313,1.000,0.823,0.640 }; c.finalDrive = 3.15;
		c.springF = 60000; c.springR = 56000; c.arbF = 20000; c.arbR = 14000; c.brakeNm = 9000; c.cdA = 0.74; c.cylinders = 6; c.body = 9; v.push_back(c);
		return v;
	}();
	return cars;
}
}
