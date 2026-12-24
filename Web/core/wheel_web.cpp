// Steering wheels need the Windows game. Here there never is one.
#include "Input/WheelDevice.h"
FWheelDevice& FWheelDevice::Get() { static FWheelDevice d; return d; } void FWheelDevice::Start() {} void FWheelDevice::Close() {} uint32 FWheelDevice::Run() { return 0; } drift::WheelRaw FWheelDevice::Read(FString*, bool*) const { return Raw; } void FWheelDevice::Fake(TFunctionRef<void(drift::WheelRaw&)>) {}
