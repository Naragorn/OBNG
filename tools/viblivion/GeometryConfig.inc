namespace benchgeo {
static SettingT<INISettingCollection> landscape("bBenchLand:Display", false);
static SettingT<INISettingCollection> blades("bBenchGrass:Display", false);
static SettingT<INISettingCollection> proof("bBenchGeometryProof:Display", false);
bool useLand() { return landscape.uValue.b; }
bool useGrass() { return blades.uValue.b; }
bool proofEnabled() { return proof.uValue.b; }
} // namespace benchgeo
