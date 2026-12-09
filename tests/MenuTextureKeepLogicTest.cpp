// Which menu textures are held (src/engine/interface/MenuTextureKeepLogic.h).
#include "Check.h"
#include "engine/interface/MenuTextureKeepLogic.h"

using namespace obng::engine::interface::menu_texture_keep;

int main() {
	Section("A tile's texture is held when the main thread read it slowly in play");
	list::List kept;
	const char* edge = "Data\\Textures\\Menus\\GenericBackground\\edge_horizontal.dds";
	Check(Keeps(kept, true, 5.2, edge), "the message box's edge, 5.2 ms");
	Check(!Keeps(kept, true, 1.9, edge), "not a fast one");
	Check(!Keeps(kept, false, 5.2, edge), "not on another thread");
	Check(!Keeps(kept, true, 5.2, nullptr) && !Keeps(kept, true, 5.2, ""), "not without a path");
	Check(kept.Add(edge, false, 0, false) && !Keeps(kept, true, 5.2, "data/textures/menus/genericbackground/EDGE_HORIZONTAL.DDS"), "not one held already");

	Section("The loading screens' pictures are left out");
	Check(IsLoadingPicture("Data\\Textures\\Menus\\Loading\\load_in_game_default.dds"), "a loading picture");
	Check(IsLoadingPicture("data/textures/menus/LOADING/loading_background.dds"), "in any case, with either slash");
	Check(!IsLoadingPicture(edge) && !IsLoadingPicture("") && !IsLoadingPicture(nullptr) && !IsLoadingPicture("oading"), "others are not");
	Check(!Keeps(kept, true, 25.0, "Data\\Textures\\Menus\\Loading\\load_in_game_default.dds"), "and not held however slow");
	return Failures();
}
