#pragma once
// [Probe] DeviceCallCensus=1 (DeviceCallCensusLogic.h): every call into the Direct3D 9 device and its resources'
// locks, counted by what a device thread of its own would have to do with it (the performance backlog's lever a1).
// The device's vtable and the resources' Lock / GetData slots are wrapped at the first eye pass
// (OcclusionCullDepthTrace.cpp's begin; needs [Route] OcclusionCull); a line a summary. A measurement: never on in play.

#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

void InstallDeviceCallCensus(const char* iniPath, LogFn log);
void LogDeviceCallCensusSummary();

// The render thread, at an eye pass's begin: wraps the device once.
void DeviceCallCensusAttach(void* device);

}  // namespace obng::plugin
