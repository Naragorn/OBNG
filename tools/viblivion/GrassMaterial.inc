// The fourth sampler is unused by GRASS2004. Version two uses its eight
// report words for fingerprints of the bound diffuse BC2 mip levels.
// Ignore row padding. Never change a texture, a filter or a LOD.
struct Material {
    SurveyTexture* texture{};
    Wide levels[4]{};
};

static Material materials[32];
static U materialCount;

static void clearMaterials() {
    for (U i=0; i<materialCount; ++i) materials[i].texture->Release();
    materialCount = 0;
}

static Wide mip(SurveyTexture& texture,U level) {
    D3DSURFACE_DESC info{};
    D3DLOCKED_RECT rect{};
    if (texture.GetLevelDesc(level,&info) != S_OK || info.Format != D3DFMT_DXT3 ||
        !info.Width || !info.Height || info.Width > 4096 || info.Height > 4096 ||
        texture.LockRect(level,&rect,nullptr,D3DLOCK_READONLY) != S_OK) return 0;
    Wide digest = ::grassbench::blocks(rect.pBits,rect.Pitch,info.Width,info.Height);
    return texture.UnlockRect(level) == S_OK ? digest : 0;
}

static bool material(SurveyTexture& texture,U (&words)[8]) {
    const U count = texture.GetLevelCount();
    if (count < 9 || count > 10) return false;
    for (U i=0; i<materialCount; ++i) {
        if (materials[i].texture == &texture) {
            std::memcpy(words,materials[i].levels,sizeof(words));
            return true;
        }
    }
    if (materialCount == 32) return false;
    Material& entry = materials[materialCount];
    entry = {};
    for (U level=0; level<count; ++level) {
        Wide digest = mip(texture,level);
        if (!digest) return false;
        U i = level == 0 ? 0 : level < 8 ? 1 : level-6;
        entry.levels[i] = entry.levels[i]*1099511628211ull ^ digest;
    }
    texture.AddRef();
    entry.texture = &texture;
    ++materialCount;
    std::memcpy(words,entry.levels,sizeof(words));
    return true;
}
