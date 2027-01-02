namespace rhi::vk::mv {
static SettingT<INISettingCollection> enable("bVulkanMultiview:VR",false);
static SettingT<INISettingCollection> verify("bMultiviewProof:VR",false);
static SettingT<INISettingCollection> trace("bMultiviewTrace:VR",false);
static SettingT<INISettingCollection> eyes("bBenchEyeCost:VR",false);
bool eyeCost() { return eyes.uValue.b && vr::OpenXRConfigured(); }
bool requested() { return enable.uValue.b && vr::OpenXRConfigured(); }
bool proof() { return verify.uValue.b; }
bool tracing() { return trace.uValue.b; }
}
