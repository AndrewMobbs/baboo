#include <gdextension_interface.h>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/compressed_texture2d.hpp>
#include <godot_cpp/classes/font_file.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/tile_data.hpp>

#include "baboon.h"
#include "baboon_rig.h"
#include "cheetah.h"
#include "cheetah_rig.h"
#include "leopard.h"
#include "water.h"
#include "crocodile.h"
#include "python_rig.h"
#include "rock_art.h"
#include "rock_python.h"
#include "croc_rig.h"
#include "leopard_rig.h"
#include "big_cat.h"
#include "cat_rig.h"
#include "spotted_cat_rig.h"
#include "follow_camera.h"
#include "fruit.h"
#include "fruit_tree.h"
#include "game.h"
#include "level.h"
#include "lion.h"
#include "lion_rig.h"

using namespace godot;

static void initialize_baboo(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	// godot-cpp registers engine-class bindings through inline static helpers that
	// the compiler only emits when a class is used directly. Export templates do not
	// resolve an unregistered class to its registered parent, so register the engine
	// classes Godot hands us that our code never names.
	internal::register_engine_class(CompressedTexture2D::get_class_static(), &CompressedTexture2D::_gde_binding_callbacks);
	internal::register_engine_class(FontFile::get_class_static(), &FontFile::_gde_binding_callbacks); // HUD fallback font
	internal::register_engine_class(Image::get_class_static(), &Image::_gde_binding_callbacks); // the cats' spots
	internal::register_engine_class(ImageTexture::get_class_static(), &ImageTexture::_gde_binding_callbacks);
	internal::register_engine_class(TileData::get_class_static(), &TileData::_gde_binding_callbacks);
	internal::register_engine_class(SceneTree::get_class_static(), &SceneTree::_gde_binding_callbacks); // level change

	GDREGISTER_CLASS(DustFx);
	GDREGISTER_CLASS(BaboonRig);
	GDREGISTER_CLASS(Baboon);
	GDREGISTER_CLASS(FollowCamera);
	GDREGISTER_CLASS(FruitTree);
	GDREGISTER_CLASS(FruitSet);
	GDREGISTER_CLASS(Hud);
	GDREGISTER_CLASS(Level);
	GDREGISTER_CLASS(CatRig);
	GDREGISTER_CLASS(LionRig);
	GDREGISTER_CLASS(BigCat);
	GDREGISTER_CLASS(Lion);
	GDREGISTER_CLASS(SpottedCatRig);
	GDREGISTER_CLASS(CheetahRig);
	GDREGISTER_CLASS(Cheetah);
	GDREGISTER_CLASS(LeopardRig);
	GDREGISTER_CLASS(Leopard);
	GDREGISTER_CLASS(WaterFx);
	GDREGISTER_CLASS(CrocRig);
	GDREGISTER_CLASS(Crocodile);
	GDREGISTER_CLASS(PythonRig);
	GDREGISTER_CLASS(RockPython);
	GDREGISTER_CLASS(RockArt);
	GDREGISTER_CLASS(Game);
}

static void uninitialize_baboo(ModuleInitializationLevel p_level) {
	(void)p_level;
}

extern "C" {
GDExtensionBool GDE_EXPORT baboo_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address,
		GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);
	init_obj.register_initializer(initialize_baboo);
	init_obj.register_terminator(uninitialize_baboo);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}
}
