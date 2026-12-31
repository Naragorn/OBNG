namespace benchalpha {
static SettingT<INISettingCollection> route("bBenchAlpha:Display", false);
static SettingT<INISettingCollection> compare("bBenchAlphaProof:Display", false);
bool enabled() { return route.uValue.b; }
bool proof() { return compare.uValue.b; }
} // namespace benchalpha
