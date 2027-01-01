# Loads the native classes and checks a few values taken from the original GDScript implementation.
# Run with: godot --headless --path . -s tests/smoke.gd
extends SceneTree


func _initialize() -> void:
	if not ClassDB.class_exists(&"Sky3D"):
		_fail("the native library did not load")
		return
	var sky: Node = ClassDB.instantiate(&"Sky3D")
	root.add_child(sky)
	await process_frame
	var tod: Node = sky.get_node("TimeOfDay")
	var dome: Node = sky.get_node("SkyDome")
	tod.pause()
	for c: Array in CASES:
		tod.current_time = c[0]
		var dir: Vector3 = dome.fog_material.get_shader_parameter("sun_direction")
		var moon_dir: Vector3 = dome.fog_material.get_shader_parameter("moon_direction")
		if not dir.is_equal_approx(c[1]) or not moon_dir.is_equal_approx(c[2]) or sky.is_day() != c[3]:
			_fail("hour %s: sun %s, moon %s, day %s" % [c[0], dir, moon_dir, sky.is_day()])
			return
	sky.free()
	print("Sky3D smoke test passed")
	quit(0)


func _fail(message: String) -> void:
	printerr("Sky3D smoke test FAILED: ", message)
	quit(1)


# [hour, sun direction, moon direction, is day], on the default date and location
const CASES: Array = [
	[0.5, Vector3(0.15450983, -0.9799626, 0.1256983), Vector3(-0.6277114, 0.7337812, -0.25989136), false],
	[6.0, Vector3(0.9199025, -0.07468004, 0.38497043), Vector3(-0.7386449, -0.34697604, -0.5779372), false],
	[12.0, Vector3(-0.03385777, 0.776838, 0.6287896), Vector3(0.4401818, -0.60879874, -0.6600031), true],
	[18.5, Vector3(-0.90801287, -0.254729, 0.3326045), Vector3(0.73834276, 0.5933462, -0.32060927), false],
]
