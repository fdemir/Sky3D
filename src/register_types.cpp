// Copyright (c) 2023-2026 Cory Petkovsek and Contributors

#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "sky_3d.h"
#include "sky_dome.h"
#include "time_of_day.h"

using namespace godot;

void initialize_sky3d_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(SkyDome);
	GDREGISTER_CLASS(TimeOfDay);
	GDREGISTER_CLASS(Sky3D);
}

void uninitialize_sky3d_module(ModuleInitializationLevel p_level) {
}

extern "C" {
GDExtensionBool GDE_EXPORT sky3d_library_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);
	init_obj.register_initializer(initialize_sky3d_module);
	init_obj.register_terminator(uninitialize_sky3d_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}
}
