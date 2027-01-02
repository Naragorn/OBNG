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
namespace grassdepth {
static SettingT<INISettingCollection> depth("bBenchDepthGrass:Display",false);
static SettingT<INISettingCollection> exact("bBenchEqualGrass:Display",false);
static SettingT<INISettingCollection> limited("bBenchNearGrass:Display",false);
bool equal() { return exact.uValue.b; }
bool enabled() { return depth.uValue.b; }
bool nearOnly() { return enabled() && equal() && limited.uValue.b; }
}
