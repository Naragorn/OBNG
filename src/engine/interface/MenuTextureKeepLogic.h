#pragma once
// [Route] MenuTextureKeep: the menu textures the main thread had to read in the middle of play are held, and from
// the next session on made before the first frame (the plugin's MenuTextureKeep.cpp).
//
// Read 2026-12-09 (tes4decomp TileImage.cpp:96, Oblivion.exe 1.2.416): TileImage::AddToTesTextures 0x00591360 asks
// the texture palette [0x00B35300] for a tile's file and on a miss makes it on the calling thread -
// NiSourceTexture::Create 0x00701E00, __cdecl(path, prefs 0x00B256D0, true) -> texture, the call at 0x0059147C -
// and puts it into the palette unless its name holds "oading\load_". TES::CreateTextureImage 0x00442890 asks the
// same palette under the same name (TES.cpp:1629), so a texture made through it beforehand is found by the tile.
// Measured ([Probe] SlowCalls, the flight round the Imperial City, every flight of 2026-12-09): the session's first
// message box at 52.5 s makes `Data\Textures\Menus\GenericBackground\edge_horizontal.dds`, `edge_vertical.dds` and
// `center_background.dds` on the main thread, 4.1 - 5.3 ms each, 14.5 ms in the one frame.
//
// What the route does (class B: the same textures, made at another time and held): a tile's texture that took
// kSlowMs or more on the main thread in play (PlayGateLogic.h; the menus' own textures are made at the start and at
// a load, 23 of them, and are not it) gets one more reference and a line in the list; at a session's first update
// step the list's textures are made through TES::CreateTextureImage and held. The loading screens' pictures are
// left out (they are large, shown once, and the game keeps them out of the palette itself). The list is the equip
// models' (EquipModelKeepLogic.h: at most 24, the oldest line dropped first), its three numbers unused here.
//
// Since 2026-12-10 the plugin keeps a second list the same way (`MenuTextureKeepPlay`, OBNG-textures.txt): any
// texture the main thread makes in play through TES::CreateTextureImage 0x00442890 in kSlowMs or more. On a miss
// that function pauses the loader - waiting for its running task - and reads the file on the calling thread.
// Caught on the flight (run obng-profile-ic-flight-quiet/20261210-100207, 11.8 s): MagicShaderHitEffect::Init
// asked for a texture, and the main thread stood 36 ms in the pause behind a head's synthesis on the loader's
// thread - a frame of 69 ms; 56 ms in a flight without a probe (-091354). First flights with the list (-102553,
// -102946): `Textures\Magic\frostVapors.dds` (4.3 ms) and `Data\Textures\Trees\CanopyShadow.dds` (2.0 ms)
// learned in the first, both made at the start of the second in 1.3 ms.
#include <cstddef>

#include "engine/loading/EquipModelKeepLogic.h"

namespace obng::engine::interface::menu_texture_keep {

namespace list = obng::engine::loading::equip_model_keep;

constexpr double kSlowMs = 2.0;

// Whether the path holds "oading\" in any case and with either slash (a loading screen's picture).
inline bool IsLoadingPicture(const char* path) {
	constexpr char kPart[] = "oading\\";
	for (; path != nullptr && *path != '\0'; ++path) {
		std::size_t i = 0;
		for (; kPart[i] != '\0'; ++i) {
			char c = path[i];
			c = c == '/' ? '\\' : (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
			if (c != kPart[i]) {
				break;
			}
		}
		if (kPart[i] == '\0') {
			return true;
		}
	}
	return false;
}

inline bool Keeps(const list::List& kept, bool mainThread, double ms, const char* path) {
	return mainThread && ms >= kSlowMs && path != nullptr && path[0] != '\0' && !IsLoadingPicture(path) && !kept.Has(path);
}

}  // namespace obng::engine::interface::menu_texture_keep
