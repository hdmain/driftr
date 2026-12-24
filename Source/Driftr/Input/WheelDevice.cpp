#include "Input/WheelDevice.h"
#include "HAL/PlatformProcess.h"
#include "HAL/RunnableThread.h"
#include "Misc/ScopeLock.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include "Windows/HideWindowsPlatformTypes.h"

using drift::WheelRaw; using drift::WheelForce;

struct FWheelDevice::FImpl
{
	struct FFound { GUID Id; FString Name; bool bWheel; };
	struct FDev { IDirectInputDevice8W* D = nullptr; bool bMotor = false, bHeld = false; };
	IDirectInput8W* Di = nullptr; TArray<FDev> Devs; IDirectInputEffect* Fx[3] = {}; // spring, damper, rumble
	WheelForce Sent; bool bResend = true; int32 First[WheelRaw::Axes * WheelRaw::Devices]; bool bFirst[WheelRaw::Devices] = {};

	static bool KnownWheel(DWORD Product)
	{
		if (LOWORD(Product) != 0x046D) return false; // Logitech: G25, DFGT, G27, G29 (both switch positions), G920, G923
		switch (HIWORD(Product)) { case 0xC299: case 0xC29A: case 0xC29B: case 0xC24F: case 0xC260: case 0xC262: case 0xC266: case 0xC267: case 0xC26D: case 0xC26E: return true; } return false;
	}
	static BOOL CALLBACK Enum(const DIDEVICEINSTANCEW* I, void* P)
	{
		const BYTE T = GET_DIDEVICE_TYPE(I->dwDevType); const bool Wh = T == DI8DEVTYPE_DRIVING || KnownWheel(I->guidProduct.Data1);
		if (Wh || T != DI8DEVTYPE_GAMEPAD) static_cast<TArray<FFound>*>(P)->Add({ I->guidInstance, FString(I->tszProductName), Wh }); // pads are the engine's business
		return DIENUM_CONTINUE;
	}
	// Cheap look at what is plugged in. Zero when there is no joystick-like device, so nobody else pays for the search
	static uint32 Plugged()
	{
		UINT N = 0; if (GetRawInputDeviceList(nullptr, &N, sizeof(RAWINPUTDEVICELIST)) != 0 || !N) return 0; TArray<RAWINPUTDEVICELIST> L; L.SetNumZeroed(N + 4); N = L.Num(); const UINT Got = GetRawInputDeviceList(L.GetData(), &N, sizeof(RAWINPUTDEVICELIST)); if (Got == UINT(-1)) return 0; uint32 H = 0;
		for (UINT i = 0; i < Got; ++i) if (L[i].dwType == RIM_TYPEHID) { RID_DEVICE_INFO D; D.cbSize = sizeof(D); UINT Z = sizeof(D); if (GetRawInputDeviceInfoW(L[i].hDevice, RIDI_DEVICEINFO, &D, &Z) != UINT(-1) && D.hid.usUsagePage == 1 && D.hid.usUsage == 4) H += HashCombine(HashCombine(D.hid.dwVendorId, D.hid.dwProductId), GetTypeHash(PTRINT(L[i].hDevice))) | 1; }
		return H;
	}
	void Drop()
	{
		for (auto& E : Fx) if (E) { E->Stop(); E->Release(); E = nullptr; } for (FDev& D : Devs) { D.D->Unacquire(); D.D->Release(); } Devs.Reset(); if (Di) { Di->Release(); Di = nullptr; } FMemory::Memzero(bFirst);
	}
	static DIEFFECT Shape(DWORD* Axis, LONG* Dir, void* Par, DWORD Size) { DIEFFECT E; FMemory::Memzero(E); E.dwSize = sizeof(E); E.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS; E.dwDuration = INFINITE; E.dwGain = DI_FFNOMINALMAX; E.dwTriggerButton = DIEB_NOTRIGGER; E.cAxes = 1; E.rgdwAxes = Axis; E.rglDirection = Dir; E.cbTypeSpecificParams = Size; E.lpvTypeSpecificParams = Par; return E; }
	bool Open(HWND W, FString& Name, bool& bMotor)
	{
		Drop(); Name.Reset(); bMotor = false; if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&Di), nullptr))) { Di = nullptr; return false; }
		TArray<FFound> F; Di->EnumDevices(DI8DEVCLASS_GAMECTRL, Enum, &F, DIEDFL_ATTACHEDONLY); F.StableSort([](const FFound& A, const FFound& B) { return A.bWheel > B.bWheel; }); if (!F.Num() || !F[0].bWheel) { Drop(); return false; }
		for (const FFound& Q : F)
		{
			if (Devs.Num() == WheelRaw::Devices) break; FDev D; if (FAILED(Di->CreateDevice(Q.Id, &D.D, nullptr))) { if (!Devs.Num()) { Drop(); return false; } continue; }
			if (FAILED(D.D->SetDataFormat(&c_dfDIJoystick2))) { D.D->Release(); if (!Devs.Num()) { Drop(); return false; } continue; }
			DIDEVCAPS C; FMemory::Memzero(C); C.dwSize = sizeof(C); const bool Ff = !Devs.Num() && SUCCEEDED(D.D->GetCapabilities(&C)) && (C.dwFlags & DIDC_FORCEFEEDBACK);
			// The motor can only be had for ourselves alone. If another program holds it, the wheel still steers
			D.bMotor = Ff && SUCCEEDED(D.D->SetCooperativeLevel(W, DISCL_EXCLUSIVE | DISCL_FOREGROUND)); if (!D.bMotor) D.D->SetCooperativeLevel(W, DISCL_NONEXCLUSIVE | DISCL_FOREGROUND);
			DIPROPRANGE R; R.diph.dwSize = sizeof(R); R.diph.dwHeaderSize = sizeof(DIPROPHEADER); R.diph.dwObj = 0; R.diph.dwHow = DIPH_DEVICE; R.lMin = 0; R.lMax = 65535; D.D->SetProperty(DIPROP_RANGE, &R.diph);
			if (D.bMotor) { DIPROPDWORD P; P.diph.dwSize = sizeof(P); P.diph.dwHeaderSize = sizeof(DIPROPHEADER); P.diph.dwObj = 0; P.diph.dwHow = DIPH_DEVICE; P.dwData = DIPROPAUTOCENTER_OFF; D.D->SetProperty(DIPROP_AUTOCENTER, &P.diph); P.dwData = DI_FFNOMINALMAX; D.D->SetProperty(DIPROP_FFGAIN, &P.diph); }
			if (!Devs.Num()) { Name = Q.Name; bMotor = D.bMotor; } UE_LOG(LogTemp, Display, TEXT("DRIFTR wheel %d: %s, motor %d"), Devs.Num(), *Q.Name, D.bMotor); Devs.Add(D);
		}
		bResend = true; return true;
	}
	void Motors()
	{
		DWORD Ax = DIJOFS_X; LONG Dir = 0; DICONDITION C[2]; FMemory::Memzero(C); DIPERIODIC P; FMemory::Memzero(P); P.dwPeriod = 45000; const GUID* Id[3] = { &GUID_Spring, &GUID_Damper, &GUID_Sine };
		for (int32 i = 0; i < 3; ++i) if (!Fx[i]) { DIEFFECT E = i < 2 ? Shape(&Ax, &Dir, &C[i], sizeof(DICONDITION)) : Shape(&Ax, &Dir, &P, sizeof(P)); const HRESULT H = Devs[0].D->CreateEffect(*Id[i], &E, &Fx[i], nullptr); if (FAILED(H)) { Fx[i] = nullptr; UE_LOG(LogTemp, Display, TEXT("DRIFTR wheel effect %d is not available: %08x"), i, uint32(H)); } }
	}
	void Push(const WheelForce& W)
	{
		auto Far = [](double A, double B, double By) { return FMath::Abs(A - B) > By || ((A == 0) != (B == 0)); }; DWORD Ax = DIJOFS_X; LONG Dir = 0; auto K = [](double V) { return LONG(FMath::Clamp(V, 0., 1.) * 10000); };
		auto Send = [&](IDirectInputEffect* E, DIEFFECT& D) { if (!E) return; const HRESULT H = E->SetParameters(&D, DIEP_TYPESPECIFICPARAMS | DIEP_START); if (H == DIERR_INPUTLOST || H == DIERR_NOTEXCLUSIVEACQUIRED) bResend = true; };
		const bool All = bResend; bResend = false;
		if (All || Far(W.spring, Sent.spring, .01) || Far(W.centre, Sent.centre, .002)) { DICONDITION C; FMemory::Memzero(C); C.lOffset = LONG(FMath::Clamp(W.centre, -1., 1.) * 10000); C.lPositiveCoefficient = C.lNegativeCoefficient = K(W.spring); C.dwPositiveSaturation = C.dwNegativeSaturation = DWORD(K(W.spring)); DIEFFECT E = Shape(&Ax, &Dir, &C, sizeof(C)); Send(Fx[0], E); Sent.spring = W.spring; Sent.centre = W.centre; }
		if (All || Far(W.damper, Sent.damper, .02)) { DICONDITION C; FMemory::Memzero(C); C.lPositiveCoefficient = C.lNegativeCoefficient = K(W.damper); C.dwPositiveSaturation = C.dwNegativeSaturation = DWORD(K(W.damper)); DIEFFECT E = Shape(&Ax, &Dir, &C, sizeof(C)); Send(Fx[1], E); Sent.damper = W.damper; }
		if (All || Far(W.rumble, Sent.rumble, .03)) { DIPERIODIC P; FMemory::Memzero(P); P.dwMagnitude = DWORD(K(W.rumble)); P.dwPeriod = 45000; DIEFFECT E = Shape(&Ax, &Dir, &P, sizeof(P)); Send(Fx[2], E); Sent.rumble = W.rumble; }
	}
	void Poll(WheelRaw& Raw)
	{
		Raw.devs = Devs.Num();
		for (int32 d = 0; d < Devs.Num(); ++d)
		{
			FDev& D = Devs[d]; const int32 A0 = d * WheelRaw::Axes, B0 = d * WheelRaw::Buttons; DIJOYSTATE2 J; FMemory::Memzero(J); bool Ok = false;
			if (!D.bHeld && SUCCEEDED(D.D->Acquire())) { D.bHeld = true; if (!d) bResend = true; } if (D.bHeld) { D.D->Poll(); Ok = SUCCEEDED(D.D->GetDeviceState(sizeof(J), &J)); if (!Ok) D.bHeld = false; }
			if (!Ok) { for (int32 i = 0; i < WheelRaw::Axes; ++i) if (d || i) { Raw.still[A0 + i] = true; Raw.ax[A0 + i] = 32767; } FMemory::Memzero(Raw.btn + B0, WheelRaw::Buttons); if (!d) { Raw.asleep = true; Raw.pov = -1; } bFirst[d] = false; continue; } // no pedal stays down while the player is elsewhere
			const LONG V[WheelRaw::Axes] = { J.lX, J.lY, J.lZ, J.lRx, J.lRy, J.lRz, J.rglSlider[0], J.rglSlider[1] };
			for (int32 i = 0; i < WheelRaw::Axes; ++i) { if (!bFirst[d]) { First[A0 + i] = V[i]; Raw.still[A0 + i] = true; } if (FMath::Abs(V[i] - First[A0 + i]) > 300) Raw.still[A0 + i] = false; Raw.ax[A0 + i] = FMath::Clamp(int32(V[i]), 0, 65535); } bFirst[d] = true;
			for (int32 i = 0; i < WheelRaw::Buttons; ++i) Raw.btn[B0 + i] = (J.rgbButtons[i] & 0x80) != 0; if (!d) { Raw.asleep = false; Raw.pov = LOWORD(J.rgdwPOV[0]) == 0xFFFF ? -1 : int32(J.rgdwPOV[0]); }
		}
	}
};

FWheelDevice& FWheelDevice::Get() { static FWheelDevice D; return D; }
void FWheelDevice::Start() { if (Thread) return; bQuit = false; Thread = FRunnableThread::Create(this, TEXT("DriftrWheel"), 0, TPri_AboveNormal); }
void FWheelDevice::Close() { if (!Thread) return; Thread->Kill(true); delete Thread; Thread = nullptr; Window = nullptr; }
WheelRaw FWheelDevice::Read(FString* Name, bool* bForce) const { FScopeLock L(&Lock); if (Name) *Name = Title; if (bForce) *bForce = bMotor; return Raw; }
void FWheelDevice::Fake(TFunctionRef<void(WheelRaw&)> Set)
{
	FScopeLock L(&Lock); if (!bFake) { bFake = true; Raw = WheelRaw(); Raw.devs = 1; Title = TEXT("TEST WHEEL"); for (int32 i : { 1, 5, 6 }) { Raw.ax[i] = 65535; Raw.still[i] = false; } } Set(Raw);
}
uint32 FWheelDevice::Run()
{
	FImpl I; uint32 Was = 0; double Look = 0, Moved = 0; int32 Tries = 0; WheelRaw R;
	while (!bQuit)
	{
		const double T = FPlatformTime::Seconds(); const HWND W = HWND(Window.load()); bool Pretend; { FScopeLock L(&Lock); Pretend = bFake; } if (Pretend) { FPlatformProcess::Sleep(.05f); continue; }
		if (W && T > Look)
		{
			Look = T + 1; const uint32 Now = FImpl::Plugged(); if (Now != Was) { Was = Now; Tries = Now ? 5 : 0; if (!Now) { I.Drop(); R = WheelRaw(); FScopeLock L(&Lock); Raw = R; Title.Reset(); bMotor = false; } }
			if (Tries > 0) { --Tries; FString N; bool M = false; R = WheelRaw(); if (I.Open(W, N, M)) Tries = 0; FScopeLock L(&Lock); Raw = R; Title = N; bMotor = M; } // a wheel needs a moment after it has been plugged in
		}
		if (!I.Devs.Num()) { FPlatformProcess::Sleep(.1f); continue; }
		I.Poll(R); WheelForce F; { FScopeLock L(&Lock); if (!bFake) Raw = R; F = Want; }
		if (I.Devs[0].bMotor && I.Devs[0].bHeld && T - Moved > .016) { Moved = T; if (!I.Fx[0]) { static double Again = 0; if (T > Again) { Again = T + 3; I.Motors(); } } I.Push(F); }
		FPlatformProcess::Sleep(.004f);
	}
	I.Drop(); return 0;
}
