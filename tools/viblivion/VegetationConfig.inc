namespace vegetation {
static SettingT<INISettingCollection> maskPass("bBenchSampleCoverage:Display", false);
bool maskCoverage() { return maskPass.uValue.b; }
static SettingT<INISettingCollection> quadBlades("bBenchQuadGrass:Display", false);
static SettingT<INISettingCollection> smallGrass("bBenchWaveGrass:Display", false);
static SettingT<INISettingCollection> smallLeaves("bBenchWaveLeaves:Display", false);
bool waveGrass() { return smallGrass.uValue.b; }
bool waveLeaves() { return smallLeaves.uValue.b; }
bool quad() { return quadBlades.uValue.b; }
static SettingT<INISettingCollection> dualSetting("bBenchDualDepth:Display", false);
bool dualDepth() { return dualSetting.uValue.b; }
static SettingT<INISettingCollection> fogBlades("bBenchFogGrass:Display", false);
static SettingT<INISettingCollection> fogTrees("bBenchFogLeaves:Display", false);
static SettingT<INISettingCollection> fogCompare("bBenchFogProof:Display", false);
static SettingT<INISettingCollection> pairs("iBenchVegetationPairs:Display", 0);
unsigned phase() { return static_cast<unsigned>(pairs.uValue.i); }
bool fogGrass() { return fogBlades.uValue.b; }
bool fogLeaves() { return fogTrees.uValue.b; }
} // namespace vegetation
namespace vegetation {
static SettingT<INISettingCollection> blades("bBenchEarlyGrass:Display", false);
static SettingT<INISettingCollection> trees("bBenchEarlyLeaves:Display", false);
static SettingT<INISettingCollection> compare("bBenchEarlyProof:Display", false);
static SettingT<INISettingCollection> counters("bBenchFragmentProbe:Display", false);
bool grass() { return blades.uValue.b; }
bool leaves() { return trees.uValue.b; }
bool proof() { return compare.uValue.b || fogCompare.uValue.b; }
static SettingT<INISettingCollection> samples("bBenchAlphaCoverage:Display", false);
bool coverage() { return samples.uValue.b; }
bool probe() { return counters.uValue.b; }
} // namespace vegetation

namespace rhi::vk::grassplacement {
static SettingT<INISettingCollection> setting("bBenchGrassPlacement:Display", false);
bool enabled() { return setting.uValue.b; }
}
