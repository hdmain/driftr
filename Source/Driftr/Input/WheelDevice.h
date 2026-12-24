#pragma once
#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "Sim/WheelMap.h"
#include <atomic>

/** Reads steering wheels such as the Logitech G29 and moves their motors, on a thread of its own so a slow driver never costs a frame. */
class FWheelDevice : public FRunnable
{
public:
	static FWheelDevice& Get();
	void Start(); void Close(); // with the game instance
	void SetWindow(void* W) { Window = W; } // the devices belong to the window that has the focus
	drift::WheelRaw Read(FString* Name = nullptr, bool* bForce = nullptr) const;
	void Force(const drift::WheelForce& F) { FScopeLock L(&Lock); Want = F; }
	void Fake(TFunctionRef<void(drift::WheelRaw&)> Set); // tests: pretend a wheel is there
	virtual uint32 Run() override; virtual void Stop() override { bQuit = true; }
private:
	struct FImpl; mutable FCriticalSection Lock; drift::WheelRaw Raw; FString Title; bool bMotor = false, bFake = false; drift::WheelForce Want; std::atomic<bool> bQuit{ false }; std::atomic<void*> Window{ nullptr }; FRunnableThread* Thread = nullptr;
};
