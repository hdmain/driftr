// The part of the engine's maths that DRIFTR uses, with the engine's own conventions (left-handed, centimetres, degrees).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <initializer_list>
typedef int32_t int32; typedef uint32_t uint32; typedef int64_t int64; typedef uint64_t uint64; typedef uint8_t uint8; typedef int8_t int8; typedef uint16_t uint16; typedef int16_t int16; typedef wchar_t TCHAR;
#define TEXT(x) L##x
#define PI 3.1415926535897932
#define UE_ARRAY_COUNT(a) int32(sizeof(a) / sizeof((a)[0]))
#define PLATFORM_WINDOWS 0
#define UPROPERTY(...)
#define UFUNCTION(...)
#define UCLASS(...)
#define USTRUCT(...)
#define UE_FORCEINLINE_HINT inline
#define check(x)
#define ensure(x) (x)
template<class T> constexpr std::remove_reference_t<T>&& MoveTemp(T&& t) { return static_cast<std::remove_reference_t<T>&&>(t); }

template<class T> void Swap(T& a, T& b) { T t = std::move(a); a = std::move(b); b = std::move(t); }
struct FVector; struct FQuat; struct FRotator; struct FLinearColor;
struct FMath
{
	template<class A, class B> using CT = std::common_type_t<A, B>;
	template<class T> static T Abs(T a) { return a < 0 ? -a : a; }
	template<class A, class B> static constexpr CT<A, B> Max(A a, B b) { return CT<A, B>(a) >= CT<A, B>(b) ? CT<A, B>(a) : CT<A, B>(b); }
	template<class A, class B> static constexpr CT<A, B> Min(A a, B b) { return CT<A, B>(a) <= CT<A, B>(b) ? CT<A, B>(a) : CT<A, B>(b); }
	template<class A, class B, class C> static auto Max3(A a, B b, C c) { return Max(Max(a, b), c); } template<class A, class B, class C> static auto Min3(A a, B b, C c) { return Min(Min(a, b), c); }
	template<class A, class B, class C> static constexpr CT<A, CT<B, C>> Clamp(A x, B lo, C hi) { using T = CT<A, CT<B, C>>; return T(x) < T(lo) ? T(lo) : (T(x) < T(hi) ? T(x) : T(hi)); }
	template<class T> static T Square(T a) { return a * a; } template<class T> static T Sign(T a) { return a > 0 ? T(1) : (a < 0 ? T(-1) : T(0)); }
#define F1(N, f) static float N(float a) { return f(a); } static double N(double a) { return f(a); } static double N(int32 a) { return f(double(a)); }
	F1(Sin, std::sin) F1(Cos, std::cos) F1(Tan, std::tan) F1(Atan, std::atan) F1(Asin, std::asin) F1(Acos, std::acos) F1(Exp, std::exp) F1(Sqrt, std::sqrt) F1(Tanh, std::tanh) F1(Loge, std::log)
#undef F1
	template<class T> static T Frac(T a) { return a - std::floor(a); }
	template<class A, class B> static auto Pow(A a, B b) { return std::pow(CT<CT<A, B>, float>(a), CT<CT<A, B>, float>(b)); } template<class A, class B> static auto Fmod(A a, B b) { return std::fmod(a, b); } template<class A, class B> static auto Atan2(A a, B b) { return std::atan2(CT<CT<A, B>, float>(a), CT<CT<A, B>, float>(b)); }
	static double DegreesToRadians(double a) { return a * (PI / 180); } static double RadiansToDegrees(double a) { return a * (180 / PI); } static float DegreesToRadians(float a) { return float(a * (PI / 180)); } static float RadiansToDegrees(float a) { return float(a * (180 / PI)); } static double DegreesToRadians(int32 a) { return a * (PI / 180); }
	template<class A, class B, class U, std::enable_if_t<std::is_arithmetic_v<A>, int> = 0> static auto Lerp(A a, B b, U t) { return a + t * (b - a); }
	template<class A, class U, std::enable_if_t<!std::is_arithmetic_v<A>, int> = 0> static A Lerp(const A& a, const A& b, U t) { return a + (b - a) * t; }
	static int32 RoundToInt(double a) { return int32(std::floor(a + .5)); } static int32 FloorToInt(double a) { return int32(std::floor(a)); } static int32 CeilToInt(double a) { return int32(std::ceil(a)); } static int32 CeilToInt32(double a) { return int32(std::ceil(a)); } static int32 TruncToInt(double a) { return int32(a); }
	static double RoundToDouble(double a) { return std::floor(a + .5); } static float RoundToFloat(double a) { return float(std::floor(a + .5)); } static double FloorToDouble(double a) { return std::floor(a); }
	static bool IsFinite(double a) { return std::isfinite(a); } static bool IsNearlyEqual(double a, double b, double e = 1e-8) { return std::fabs(a - b) <= e; }
	static uint32& Seed() { static uint32 s = 0x1234567; return s; } static int32 Rand() { Seed() = Seed() * 214013u + 2531011u; return int32((Seed() >> 16) & 0x7fff); } static float FRand() { return Rand() / 32767.f; }
	static double FRandRange(double a, double b) { return a + (b - a) * FRand(); } static float FRandRange(float a, float b) { return a + (b - a) * FRand(); } static int32 RandRange(int32 a, int32 b) { return a + Rand() % (b - a + 1); } static inline FVector VRand();
	static double UnwindRadians(double a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; } static double UnwindDegrees(double a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
	static double FindDeltaAngleDegrees(double a, double b) { return UnwindDegrees(b - a); }
	static float FInterpConstantTo(float c, float t, float dt, float s) { const float d = t - c; if (d * d < 1e-8f) return t; const float st = s * dt; return c + Clamp(d, -st, st); }
	static float FInterpTo(float c, float t, float dt, float s) { if (s <= 0) return t; const float d = t - c; return d * d < 1e-8f ? t : c + d * Clamp(dt * s, 0.f, 1.f); }
	static inline FVector VInterpTo(const FVector& C, const FVector& T, float Dt, float S);
	static float InterpEaseOut(float a, float b, float t, float e) { return a + (b - a) * (1 - std::pow(1 - t, e)); }
	static float PerlinNoise1D(float x)
	{
		auto G = [](int32 i) { uint32 h = uint32(i) * 374761393u; h = (h ^ (h >> 13)) * 1274126177u; return float((h ^ (h >> 16)) & 0xffff) / 32767.5f - 1; }; const float f = std::floor(x), t = x - f; const int32 i = int32(f); const float a = G(i) * t, b = G(i + 1) * (t - 1); return 2 * (a + (b - a) * t * t * t * (t * (t * 6 - 15) + 10));
	}
};
struct FVector2f { float X = 0, Y = 0; FVector2f() {} FVector2f(float x, float y) : X(x), Y(y) {} inline explicit FVector2f(const struct FVector2D& v); };
struct FVector2D
{
	double X, Y; FVector2D() : X(0), Y(0) {} explicit FVector2D(double a) : X(a), Y(a) {} FVector2D(double x, double y) : X(x), Y(y) {} FVector2D(const FVector2f& v) : X(v.X), Y(v.Y) {} static const FVector2D ZeroVector;
	FVector2D operator+(const FVector2D& o) const { return { X + o.X, Y + o.Y }; } FVector2D operator-(const FVector2D& o) const { return { X - o.X, Y - o.Y }; } FVector2D operator*(double s) const { return { X * s, Y * s }; } FVector2D operator*(const FVector2D& o) const { return { X * o.X, Y * o.Y }; } FVector2D operator/(double s) const { return { X / s, Y / s }; } FVector2D operator-() const { return { -X, -Y }; }
	FVector2D& operator+=(const FVector2D& o) { X += o.X; Y += o.Y; return *this; } FVector2D& operator-=(const FVector2D& o) { X -= o.X; Y -= o.Y; return *this; } FVector2D& operator*=(double s) { X *= s; Y *= s; return *this; }
	double Size() const { return std::sqrt(X * X + Y * Y); } double SizeSquared() const { return X * X + Y * Y; } FVector2D GetSafeNormal() const { const double s = SizeSquared(); if (s < 1e-8) return {}; return *this * (1 / std::sqrt(s)); } bool Equals(const FVector2D& o, double e = 1e-4) const { return std::fabs(X - o.X) <= e && std::fabs(Y - o.Y) <= e; } double Dot(const FVector2D& o) const { return X * o.X + Y * o.Y; }
};
inline FVector2D operator*(double s, const FVector2D& v) { return v * s; } inline FVector2f::FVector2f(const FVector2D& v) : X(float(v.X)), Y(float(v.Y)) {}
struct FString;
struct FVector
{
	FString ToCompactString() const;
	double X, Y, Z; FVector() : X(0), Y(0), Z(0) {} explicit FVector(double a) : X(a), Y(a), Z(a) {} FVector(double x, double y, double z) : X(x), Y(y), Z(z) {}
	static const FVector ZeroVector, UpVector, ForwardVector, RightVector, OneVector;
	FVector operator+(const FVector& o) const { return { X + o.X, Y + o.Y, Z + o.Z }; } FVector operator-(const FVector& o) const { return { X - o.X, Y - o.Y, Z - o.Z }; } FVector operator*(double s) const { return { X * s, Y * s, Z * s }; } FVector operator*(const FVector& o) const { return { X * o.X, Y * o.Y, Z * o.Z }; } FVector operator/(double s) const { const double r = 1 / s; return { X * r, Y * r, Z * r }; } FVector operator/(const FVector& o) const { return { X / o.X, Y / o.Y, Z / o.Z }; } FVector operator-() const { return { -X, -Y, -Z }; }
	FVector& operator+=(const FVector& o) { X += o.X; Y += o.Y; Z += o.Z; return *this; } FVector& operator-=(const FVector& o) { X -= o.X; Y -= o.Y; Z -= o.Z; return *this; } FVector& operator*=(double s) { X *= s; Y *= s; Z *= s; return *this; } FVector& operator/=(double s) { return *this *= 1 / s; } FVector& operator*=(const FVector& o) { X *= o.X; Y *= o.Y; Z *= o.Z; return *this; }
	FVector operator^(const FVector& o) const { return { Y * o.Z - Z * o.Y, Z * o.X - X * o.Z, X * o.Y - Y * o.X }; } double operator|(const FVector& o) const { return X * o.X + Y * o.Y + Z * o.Z; } bool operator==(const FVector& o) const { return X == o.X && Y == o.Y && Z == o.Z; } bool operator!=(const FVector& o) const { return !(*this == o); } double& operator[](int32 i) { return (&X)[i]; } double operator[](int32 i) const { return (&X)[i]; }
	double Dot(const FVector& o) const { return *this | o; } FVector Cross(const FVector& o) const { return *this ^ o; } static double DotProduct(const FVector& a, const FVector& b) { return a | b; } static FVector CrossProduct(const FVector& a, const FVector& b) { return a ^ b; }
	double SizeSquared() const { return *this | *this; } double Size() const { return std::sqrt(SizeSquared()); } double Length() const { return Size(); } double Size2D() const { return std::sqrt(X * X + Y * Y); } double SizeSquared2D() const { return X * X + Y * Y; }
	static double Dist(const FVector& a, const FVector& b) { return (a - b).Size(); } static double DistSquared(const FVector& a, const FVector& b) { return (a - b).SizeSquared(); } static double DistSquared2D(const FVector& a, const FVector& b) { return (a - b).SizeSquared2D(); } static double Dist2D(const FVector& a, const FVector& b) { return (a - b).Size2D(); }
	bool Normalize(double e = 1e-8) { const double s = SizeSquared(); if (s > e) { *this *= 1 / std::sqrt(s); return true; } return false; } FVector GetSafeNormal(double e = 1e-8, const FVector& R = FVector()) const { const double s = SizeSquared(); if (s == 1) return *this; if (s < e) return R; return *this * (1 / std::sqrt(s)); } FVector GetSafeNormal2D(double e = 1e-8) const { const double s = X * X + Y * Y; if (s < e) return {}; const double k = 1 / std::sqrt(s); return { X * k, Y * k, 0 }; }
	FVector GetAbs() const { return { std::fabs(X), std::fabs(Y), std::fabs(Z) }; } double GetAbsMax() const { return FMath::Max(FMath::Max(std::fabs(X), std::fabs(Y)), std::fabs(Z)); } double GetMax() const { return FMath::Max(FMath::Max(X, Y), Z); } double GetMin() const { return FMath::Min(FMath::Min(X, Y), Z); } FVector Reciprocal() const { auto r = [](double a) { return a != 0 ? 1 / a : 3.4e38; }; return { r(X), r(Y), r(Z) }; }
	bool IsZero() const { return X == 0 && Y == 0 && Z == 0; } bool IsNearlyZero(double e = 1e-4) const { return std::fabs(X) <= e && std::fabs(Y) <= e && std::fabs(Z) <= e; } bool Equals(const FVector& o, double e = 1e-4) const { return (*this - o).IsNearlyZero(e); } bool ContainsNaN() const { return !std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(Z); }
	void FindBestAxisVectors(FVector& A, FVector& B) const { const double x = std::fabs(X), y = std::fabs(Y), z = std::fabs(Z); A = z > x && z > y ? FVector(1, 0, 0) : FVector(0, 0, 1); A = (A - *this * (A | *this)).GetSafeNormal(); B = A ^ *this; }
	inline FRotator Rotation() const; inline FQuat ToOrientationQuat() const; inline FRotator ToOrientationRotator() const; FVector GetSignVector() const { return { X >= 0 ? 1. : -1., Y >= 0 ? 1. : -1., Z >= 0 ? 1. : -1. }; }
};
inline FVector operator*(double s, const FVector& v) { return v * s; }
struct FVector3f { float X = 0, Y = 0, Z = 0; FVector3f() {} FVector3f(float x, float y, float z) : X(x), Y(y), Z(z) {} explicit FVector3f(const FVector& v) : X(float(v.X)), Y(float(v.Y)), Z(float(v.Z)) {} };
struct FVector4f { float X = 0, Y = 0, Z = 0, W = 0; FVector4f() {} FVector4f(float x, float y, float z, float w) : X(x), Y(y), Z(z), W(w) {} FVector4f(FVector2f a, FVector2f b) : X(a.X), Y(a.Y), Z(b.X), W(b.Y) {} };
struct FVector4 { double X = 0, Y = 0, Z = 0, W = 0; FVector4() {} FVector4(double x, double y, double z, double w = 1) : X(x), Y(y), Z(z), W(w) {} };
struct FIntVector { int32 X = 0, Y = 0, Z = 0; FIntVector() {} FIntVector(int32 x, int32 y, int32 z) : X(x), Y(y), Z(z) {} bool operator==(const FIntVector& o) const { return X == o.X && Y == o.Y && Z == o.Z; } };
inline FVector FMath::VRand() { for (;;) { const FVector v(FRand() * 2 - 1, FRand() * 2 - 1, FRand() * 2 - 1); const double s = v.SizeSquared(); if (s <= 1 && s >= 1e-4) return v * (1 / std::sqrt(s)); } }
inline FVector FMath::VInterpTo(const FVector& C, const FVector& T, float Dt, float S) { if (S <= 0) return T; const FVector D = T - C; return D.SizeSquared() < 1e-4 ? T : C + D * double(Clamp(Dt * S, 0.f, 1.f)); }

struct FQuat
{
	double X = 0, Y = 0, Z = 0, W = 1; FQuat() {} FQuat(double x, double y, double z, double w) : X(x), Y(y), Z(z), W(w) {} FQuat(const FVector& A, double r) { const double s = std::sin(r / 2); X = A.X * s; Y = A.Y * s; Z = A.Z * s; W = std::cos(r / 2); } inline explicit FQuat(const FRotator& R); static const FQuat Identity;
	FQuat operator*(const FQuat& q) const { return { W * q.X + X * q.W + Y * q.Z - Z * q.Y, W * q.Y - X * q.Z + Y * q.W + Z * q.X, W * q.Z + X * q.Y - Y * q.X + Z * q.W, W * q.W - X * q.X - Y * q.Y - Z * q.Z }; }
	FVector RotateVector(const FVector& V) const { const FVector Q(X, Y, Z), T = (Q ^ V) * 2; return V + T * W + (Q ^ T); } FVector operator*(const FVector& V) const { return RotateVector(V); } FVector UnrotateVector(const FVector& V) const { return Inverse().RotateVector(V); } FQuat Inverse() const { return { -X, -Y, -Z, W }; }
	FVector GetAxisX() const { return RotateVector({ 1, 0, 0 }); } FVector GetAxisY() const { return RotateVector({ 0, 1, 0 }); } FVector GetAxisZ() const { return RotateVector({ 0, 0, 1 }); } FVector GetForwardVector() const { return GetAxisX(); } FVector GetRightVector() const { return GetAxisY(); } FVector GetUpVector() const { return GetAxisZ(); }
	inline FRotator Rotator() const; FQuat GetNormalized() const { const double s = X * X + Y * Y + Z * Z + W * W; if (s < 1e-8) return {}; const double k = 1 / std::sqrt(s); return { X * k, Y * k, Z * k, W * k }; } void Normalize() { *this = GetNormalized(); }
	static FQuat Slerp(const FQuat& a, const FQuat& b, double t) { const double c0 = a.X * b.X + a.Y * b.Y + a.Z * b.Z + a.W * b.W, c = std::fabs(c0); double s0 = 1 - t, s1 = t; if (c < .9999) { const double o = std::acos(c), i = 1 / std::sin(o); s0 = std::sin((1 - t) * o) * i; s1 = std::sin(t * o) * i; } if (c0 < 0) s1 = -s1; return FQuat(s0 * a.X + s1 * b.X, s0 * a.Y + s1 * b.Y, s0 * a.Z + s1 * b.Z, s0 * a.W + s1 * b.W).GetNormalized(); }
};
struct FRotator
{
	double Pitch = 0, Yaw = 0, Roll = 0; FRotator() {} explicit FRotator(double a) : Pitch(a), Yaw(a), Roll(a) {} FRotator(double p, double y, double r) : Pitch(p), Yaw(y), Roll(r) {} explicit FRotator(const FQuat& q) { *this = q.Rotator(); } static const FRotator ZeroRotator;
	FRotator operator+(const FRotator& o) const { return { Pitch + o.Pitch, Yaw + o.Yaw, Roll + o.Roll }; } FRotator operator*(double s) const { return { Pitch * s, Yaw * s, Roll * s }; } FRotator& operator+=(const FRotator& o) { return *this = *this + o; } FRotator& operator*=(double s) { return *this = *this * s; }
	FQuat Quaternion() const { const double k = PI / 360, p = std::fmod(Pitch, 360) * k, y = std::fmod(Yaw, 360) * k, r = std::fmod(Roll, 360) * k, SP = std::sin(p), CP = std::cos(p), SY = std::sin(y), CY = std::cos(y), SR = std::sin(r), CR = std::cos(r); return { CR * SP * SY - SR * CP * CY, -CR * SP * CY - SR * CP * SY, CR * CP * SY - SR * SP * CY, CR * CP * CY + SR * SP * SY }; }
	FVector Vector() const { const double p = std::fmod(Pitch, 360) * PI / 180, y = std::fmod(Yaw, 360) * PI / 180; return { std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p) }; } FVector RotateVector(const FVector& V) const { return Quaternion().RotateVector(V); }
};
inline FQuat::FQuat(const FRotator& R) { *this = R.Quaternion(); }
inline FRotator FQuat::Rotator() const
{
	const double S = Z * X - W * Y, YY = 2 * (W * Z + X * Y), YX = 1 - 2 * (Y * Y + Z * Z), D = 180 / PI; if (S < -.4999995) return { -90, FMath::UnwindDegrees(-2 * std::atan2(X, W) * D), 0 }; if (S > .4999995) return { 90, FMath::UnwindDegrees(2 * std::atan2(X, W) * D), 0 };
	return { std::asin(FMath::Clamp(2 * S, -1., 1.)) * D, std::atan2(YY, YX) * D, std::atan2(-2 * (W * X + Y * Z), 1 - 2 * (X * X + Y * Y)) * D };
}
inline FRotator FVector::Rotation() const { return { std::atan2(Z, std::sqrt(X * X + Y * Y)) * 180 / PI, std::atan2(Y, X) * 180 / PI, 0 }; } inline FRotator FVector::ToOrientationRotator() const { return Rotation(); } inline FQuat FVector::ToOrientationQuat() const { return Rotation().Quaternion(); }
struct FMatrix
{
	FVector A[3]; // rows: where the axes go
	FQuat ToQuat() const
	{
		const double M[3][3] = { { A[0].X, A[0].Y, A[0].Z }, { A[1].X, A[1].Y, A[1].Z }, { A[2].X, A[2].Y, A[2].Z } }; for (const FVector& v : A) if (v.IsNearlyZero()) return {}; const double t = M[0][0] + M[1][1] + M[2][2]; FQuat q;
		if (t > 0) { const double i = 1 / std::sqrt(t + 1), s = .5 * i; q.W = .5 / i; q.X = (M[1][2] - M[2][1]) * s; q.Y = (M[2][0] - M[0][2]) * s; q.Z = (M[0][1] - M[1][0]) * s; return q; }
		int i = 0; if (M[1][1] > M[0][0]) i = 1; if (M[2][2] > M[i][i]) i = 2; const int n[3] = { 1, 2, 0 }, j = n[i], k = n[j]; const double r = 1 / std::sqrt(M[i][i] - M[j][j] - M[k][k] + 1), s = .5 * r; double o[4]; o[i] = .5 / r; o[3] = (M[j][k] - M[k][j]) * s; o[j] = (M[i][j] + M[j][i]) * s; o[k] = (M[i][k] + M[k][i]) * s; return { o[0], o[1], o[2], o[3] };
	}
	FRotator Rotator() const { return ToQuat().Rotator(); }
};
struct FRotationMatrix
{
	static FVector Up(const FVector& n) { return std::fabs(n.Z) < 1 - 1e-4 ? FVector(0, 0, 1) : FVector(1, 0, 0); }
	static FMatrix MakeFromX(const FVector& V) { const FVector x = V.GetSafeNormal(), y = (Up(x) ^ x).GetSafeNormal(); return { { x, y, x ^ y } }; } static FMatrix MakeFromY(const FVector& V) { const FVector y = V.GetSafeNormal(), z = (Up(y) ^ y).GetSafeNormal(); return { { y ^ z, y, z } }; } static FMatrix MakeFromZ(const FVector& V) { const FVector z = V.GetSafeNormal(), x = (Up(z) ^ z).GetSafeNormal(); return { { x, z ^ x, z } }; }
	static FMatrix MakeFromXZ(const FVector& X, const FVector& Z) { const FVector x = X.GetSafeNormal(); FVector n = Z.GetSafeNormal(); if (std::fabs(std::fabs(x | n) - 1) <= 1e-8) n = Up(x); const FVector y = (n ^ x).GetSafeNormal(); return { { x, y, x ^ y } }; }
	static FMatrix MakeFromXY(const FVector& X, const FVector& Y) { const FVector x = X.GetSafeNormal(); FVector n = Y.GetSafeNormal(); if (std::fabs(std::fabs(x | n) - 1) <= 1e-8) n = Up(x); const FVector z = (x ^ n).GetSafeNormal(); return { { x, z ^ x, z } }; }
};
struct FTransform
{
	FQuat R; FVector T, S = FVector(1); FTransform() {} explicit FTransform(const FVector& t) : T(t) {} explicit FTransform(const FQuat& r) : R(r) {} explicit FTransform(const FRotator& r) : R(r.Quaternion()) {} FTransform(const FQuat& r, const FVector& t, const FVector& s = FVector(1)) : R(r), T(t), S(s) {} FTransform(const FRotator& r, const FVector& t, const FVector& s = FVector(1)) : R(r.Quaternion()), T(t), S(s) {} static const FTransform Identity;
	FVector TransformPosition(const FVector& p) const { return R.RotateVector(S * p) + T; } FVector TransformVector(const FVector& p) const { return R.RotateVector(S * p); } FVector TransformVectorNoScale(const FVector& p) const { return R.RotateVector(p); } FVector InverseTransformPosition(const FVector& p) const { return R.Inverse().RotateVector(p - T) / S; } FVector InverseTransformVectorNoScale(const FVector& p) const { return R.Inverse().RotateVector(p); }
	double GetDeterminant() const { return S.X * S.Y * S.Z; } FVector GetScale3D() const { return S; } FQuat GetRotation() const { return R; } FVector GetLocation() const { return T; } FVector GetTranslation() const { return T; } void SetScale3D(const FVector& s) { S = s; } void SetLocation(const FVector& t) { T = t; } void SetRotation(const FQuat& r) { R = r; }
	FTransform operator*(const FTransform& P) const { return FTransform(P.R * R, P.TransformPosition(T), S * P.S); } // this first, then P
};
struct FColor
{
	uint8 B = 0, G = 0, R = 0, A = 255; FColor() {} FColor(uint8 r, uint8 g, uint8 b, uint8 a = 255) : B(b), G(g), R(r), A(a) {}
};
struct FLinearColor
{
	float R = 0, G = 0, B = 0, A = 0; FLinearColor() {} constexpr FLinearColor(float r, float g, float b, float a = 1) : R(r), G(g), B(b), A(a) {} explicit FLinearColor(const FVector& v) : R(float(v.X)), G(float(v.Y)), B(float(v.Z)), A(1) {} explicit FLinearColor(const FColor& c) : R(Lin(c.R)), G(Lin(c.G)), B(Lin(c.B)), A(c.A / 255.f) {} static const FLinearColor White, Black, Transparent;
	static float Lin(uint8 v) { const float x = v / 255.f; return x > .04045f ? std::pow(x / 1.055f + .0521327f, 2.4f) : x / 12.92f; } static float Srgb(float x) { return x <= .0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - .055f; }
	FLinearColor operator+(const FLinearColor& o) const { return { R + o.R, G + o.G, B + o.B, A + o.A }; } FLinearColor operator-(const FLinearColor& o) const { return { R - o.R, G - o.G, B - o.B, A - o.A }; } FLinearColor operator*(float s) const { return { R * s, G * s, B * s, A * s }; } FLinearColor operator*(const FLinearColor& o) const { return { R * o.R, G * o.G, B * o.B, A * o.A }; } FLinearColor& operator+=(const FLinearColor& o) { return *this = *this + o; } FLinearColor& operator*=(float s) { return *this = *this * s; } FLinearColor operator/(float s) const { return *this * (1 / s); } bool operator==(const FLinearColor& o) const { return R == o.R && G == o.G && B == o.B && A == o.A; }
	FLinearColor GetClamped(float a = 0, float b = 1) const { return { FMath::Clamp(R, a, b), FMath::Clamp(G, a, b), FMath::Clamp(B, a, b), FMath::Clamp(A, a, b) }; } FColor ToFColor(bool s) const { const FLinearColor c = GetClamped(); auto q = [&](float v) { return uint8(std::floor((s ? Srgb(v) : v) * 255.999f)); }; return FColor(q(c.R), q(c.G), q(c.B), uint8(std::floor(c.A * 255.999f))); }
	float GetLuminance() const { return R * .3f + G * .59f + B * .11f; } FLinearColor Desaturate(float d) const { const float l = GetLuminance(); return FMath::Lerp(*this, FLinearColor(l, l, l, 0), d); }
};
inline FLinearColor operator*(float s, const FLinearColor& c) { return c * s; }
struct FRandomStream
{
	mutable uint32 Seed; int32 Initial; FRandomStream(int32 s = 0) : Seed(uint32(s)), Initial(s) {} float GetFraction() const { Seed = Seed * 196314165u + 907633515u; const uint32 u = 0x3F800000u | (Seed >> 9); float f; std::memcpy(&f, &u, 4); return f - 1; } float FRand() const { return GetFraction(); } int32 RandHelper(int32 n) const { return n > 0 ? int32(GetFraction() * float(n)) : 0; } int32 RandRange(int32 a, int32 b) const { return a + RandHelper(b - a + 1); }
	double FRandRange(double a, double b) const { return a + (b - a) * FRand(); } FVector VRand() const { for (;;) { FVector v; v.X = GetFraction() * 2 - 1; v.Y = GetFraction() * 2 - 1; v.Z = GetFraction() * 2 - 1; const double s = v.SizeSquared(); if (s <= 1 && s >= 1e-4) return v * (1 / std::sqrt(s)); } }
};
struct FBox2f { FVector2f Min, Max; FBox2f() {} FBox2f(FVector2f a, FVector2f b) : Min(a), Max(b) {} };
