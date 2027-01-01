# Copyright (c) 2023-2026 Cory Petkovsek and Contributors

## Converts text scenes made with the GDScript version of Sky3D to the native nodes.
##
## Run it from Project > Tools > Sky3D: Migrate Scenes, or from the command line:
## [code]godot --headless --path <project> -s res://addons/sky_3d/tools/migrate_scenes.gd[/code]
## Converted scenes get a [code].bak[/code] copy beside them. Running it again changes nothing.

@tool
extends SceneTree

const SCRIPT_PATHS: Dictionary = {
	"res://addons/sky_3d/src/Sky3D.gd": "Sky3D",
	"res://addons/sky_3d/src/TimeOfDay.gd": "TimeOfDay",
	"res://addons/sky_3d/src/SkyDome.gd": "SkyDome",
}
const SCRIPT_UIDS: Dictionary = {
	"uid://deo0gxkmk2ahd": "Sky3D",
	"uid://cjmkcj8hwm7ts": "TimeOfDay",
	"uid://b4tkplvh7fq40": "SkyDome",
}


func _initialize() -> void:
	migrate_project()
	quit()


## Converts every .tscn in the project. Returns the paths of the changed scenes.
static func migrate_project() -> PackedStringArray:
	var changed: PackedStringArray = []
	_migrate_dir("res://", changed)
	print("Sky3D: migrated %d scene(s)." % changed.size())
	return changed


static func _migrate_dir(dir_path: String, changed: PackedStringArray) -> void:
	if FileAccess.file_exists(dir_path.path_join(".gdignore")):
		return
	for file: String in DirAccess.get_files_at(dir_path):
		var path: String = dir_path.path_join(file)
		if file.get_extension() == "tscn" and migrate_scene(path):
			changed.append(path)
	for dir: String in DirAccess.get_directories_at(dir_path):
		if not dir.begins_with("."):
			_migrate_dir(dir_path.path_join(dir), changed)


## Converts one scene. Returns true if the file changed.
static func migrate_scene(path: String) -> bool:
	var source: String = FileAccess.get_file_as_string(path)
	var result: String = convert_text(source, path)
	if result == source:
		return false

	var backup: String = path + ".bak"
	var index: int = 1
	while FileAccess.file_exists(backup):
		backup = "%s.bak%d" % [path, index]
		index += 1
	if DirAccess.copy_absolute(path, backup) != OK:
		push_error("Sky3D: cannot write %s, skipped %s." % [backup, path])
		return false

	var file: FileAccess = FileAccess.open(path, FileAccess.WRITE)
	if not file:
		push_error("Sky3D: cannot write %s." % path)
		return false
	file.store_string(result)
	file.close()
	print("Sky3D: migrated %s (backup: %s)" % [path, backup])
	return true


## Returns the converted scene text, or the same text if there is nothing to convert.
static func convert_text(source: String, path: String = "") -> String:
	var lines: PackedStringArray = source.split("\n")
	var native_ids: Dictionary = {}  # ext_resource id -> native class. These references are removed.
	var derived_ids: Dictionary = {}  # Same, for user scripts that extend a Sky3D class. These are kept.

	# A tag or property only starts on a line that is outside of any multiline string, eg. a built-in script.
	var is_code: Array[bool] = []
	var in_string: bool = false
	for line: String in lines:
		is_code.append(not in_string)
		in_string = _ends_in_string(line, in_string)

	for i: int in lines.size():
		if is_code[i] and lines[i].begins_with("[ext_resource") and _attribute(lines[i], "type") == "Script":
			var script_path: String = _attribute(lines[i], "path")
			var id: String = _attribute(lines[i], "id")
			var native: String = SCRIPT_PATHS.get(script_path, SCRIPT_UIDS.get(_attribute(lines[i], "uid"), ""))
			if native:
				native_ids[id] = native
			else:
				var base: String = _sky_base(script_path)
				if base:
					derived_ids[id] = base
	if native_ids.is_empty() and derived_ids.is_empty():
		return source

	# Convert the nodes
	var remove: Dictionary = {}
	var header: int = -1
	for i: int in lines.size():
		if not is_code[i]:
			continue
		if lines[i].begins_with("["):
			header = i if lines[i].begins_with("[node ") else -1
		elif header >= 0 and lines[i].begins_with("script = ExtResource("):
			var id: String = lines[i].get_slice("\"", 1)
			var native: String = native_ids.get(id, derived_ids.get(id, ""))
			if not native:
				continue
			var old_type: String = _attribute(lines[header], "type")
			if not old_type:
				push_warning("Sky3D: %s: node '%s' overrides the script of an inherited node. Convert it by hand." \
						% [path, _attribute(lines[header], "name")])
				continue
			lines[header] = lines[header].replace(" type=\"%s\"" % old_type, " type=\"%s\"" % native)
			if native_ids.has(id):
				remove[i] = true
				var j: int = i + 1
				while j < lines.size() and not (is_code[j] and lines[j].begins_with("[")):
					if is_code[j] and lines[j].begins_with("metadata/_custom_type_script"):
						remove[j] = true
					j += 1

	# Drop the script resources that nothing refers to any more
	var dropped: int = 0
	for id: String in native_ids:
		var tag: int = -1
		var used: bool = false
		for i: int in lines.size():
			if remove.has(i) or not is_code[i]:
				continue
			if lines[i].begins_with("[ext_resource") and _attribute(lines[i], "id") == id:
				tag = i
			elif lines[i].contains("ExtResource(\"%s\")" % id):
				used = true
		if tag >= 0 and not used:
			remove[tag] = true
			dropped += 1

	if dropped and lines[0].contains(" load_steps="):
		var steps: int = lines[0].get_slice(" load_steps=", 1).get_slice(" ", 0).to_int()
		var new_steps: String = " load_steps=%d" % (steps - dropped) if steps - dropped > 1 else ""
		lines[0] = lines[0].replace(" load_steps=%d" % steps, new_steps)

	var output: PackedStringArray = []
	for i: int in lines.size():
		if not remove.has(i):
			output.append(lines[i])
	return "\n".join(output)


static func _attribute(tag: String, name: String) -> String:
	var key: String = " %s=\"" % name
	return tag.get_slice(key, 1).get_slice("\"", 0) if tag.contains(key) else ""


static func _ends_in_string(line: String, in_string: bool) -> bool:
	var i: int = 0
	while i < line.length():
		if line[i] == "\\" and in_string:
			i += 1
		elif line[i] == "\"":
			in_string = not in_string
		i += 1
	return in_string


# Returns the Sky3D class that the script directly extends, if any.
static func _sky_base(script_path: String) -> String:
	if script_path.get_extension() != "gd" or not FileAccess.file_exists(script_path):
		return ""
	for line: String in FileAccess.get_file_as_string(script_path).split("\n"):
		var code: String = line.strip_edges()
		if code.begins_with("class_name ") and code.contains(" extends "):
			code = "extends " + code.get_slice(" extends ", 1)
		if code.begins_with("extends "):
			var base: String = code.trim_prefix("extends ").get_slice("#", 0).strip_edges()
			base = SCRIPT_PATHS.get(base.trim_prefix("\"").trim_suffix("\""), base)
			return base if base in SCRIPT_PATHS.values() else ""
	return ""
