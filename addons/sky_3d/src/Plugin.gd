# Copyright (c) 2023-2026 Cory Petkovsek and Contributors
# Copyright (c) 2021 J. Cuellar

@tool
extends EditorPlugin

# The Sky3D, SkyDome and TimeOfDay nodes are registered by sky_3d.gdextension.
# This plugin only adds the editor tools.

const MIGRATE_SCRIPT: String = "res://addons/sky_3d/tools/migrate_scenes.gd"
const MIGRATE_MENU: String = "Sky3D: Migrate Scenes"


func _enter_tree() -> void:
	if not ClassDB.class_exists(&"Sky3D"):
		push_error("Sky3D: the native library is not loaded. Check that addons/sky_3d/bin has a build for this platform, then restart the editor.")
	add_tool_menu_item(MIGRATE_MENU, _migrate_scenes)


func _exit_tree() -> void:
	remove_tool_menu_item(MIGRATE_MENU)


func _migrate_scenes() -> void:
	var migrator: GDScript = load(MIGRATE_SCRIPT)
	var changed: PackedStringArray = migrator.call("migrate_project")
	if not changed.is_empty():
		EditorInterface.get_resource_filesystem().scan()
