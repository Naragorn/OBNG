namespace vegetation {
static SettingT<INISettingCollection> blades("bBenchEarlyGrass:Display", false);
static SettingT<INISettingCollection> trees("bBenchEarlyLeaves:Display", false);
static SettingT<INISettingCollection> compare("bBenchEarlyProof:Display", false);
static SettingT<INISettingCollection> counters("bBenchFragmentProbe:Display", false);
bool grass() { return blades.uValue.b; }
bool leaves() { return trees.uValue.b; }
bool proof() { return compare.uValue.b; }
bool probe() { return counters.uValue.b; }
} // namespace vegetation
