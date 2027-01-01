// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#include "sky_dome.h"

#include "sky_math.h"

#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/immediate_mesh.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/sky.hpp>

using namespace godot;

static constexpr const char *FOG_SHADER = "res://addons/sky_3d/shaders/AtmFog.gdshader";
static constexpr const char *SKY_SHADER_SUBPASS = "res://addons/sky_3d/shaders/SkyMaterial.gdshader";
static constexpr const char *SKY_SHADER_COMPAT = "res://addons/sky_3d/shaders/SkyMaterial-Compat.gdshader";
static constexpr const char *STARFIELD_NOISE = "res://addons/sky_3d/assets/textures/noise.jpg";
static constexpr const char *SUN_MOON_CURVE = "res://addons/sky_3d/assets/resources/SunMoonLightFade.tres";

// Converts the wind speed from m/s to "shader units" to get clouds moving at a "realistic" speed.
static constexpr double WIND_SPEED_FACTOR = 0.01;
// Zero degrees means the wind is coming from the north, but the shader uses the +X axis as zero.
static constexpr double WIND_DIRECTION_OFFSET = -sky3d::HALF_PI;
static constexpr double DAY_NIGHT_TRANSITION_ANGLE = sky3d::HALF_PI; // Horizon

static const Vector3 POLARIS_LASER_ALIGNMENT(89.3707, 48.2213, 0.0); // Real-world azimuth is 311.7787.
static const Vector3 VEGA_LASER_ALIGNMENT(38.8, 281.666, 0.0); // Real-world azimuth is 78.334.

static double clamp01(double p_value) {
	return CLAMP(p_value, 0.0, 1.0);
}

template <typename T>
static T *instance_from_id(uint64_t p_id) {
	return p_id == 0 ? nullptr : Object::cast_to<T>(ObjectDB::get_instance(p_id));
}

template <typename T>
Ref<T> SkyDome::DefaultTexture<T>::get() const {
	if (!overridden && texture.is_null()) {
		texture = ResourceLoader::get_singleton()->load(path);
	}
	return texture;
}

SkyDome::SkyDome() {
	moon_alignment_inv = sky3d::rotation_matrix(moon_texture_alignment).transposed();
	starmap_alignment_basis = sky3d::rotation_matrix(starmap_alignment);
}

DirectionalLight3D *SkyDome::_sun_light() const {
	return instance_from_id<DirectionalLight3D>(sun_light_id);
}

DirectionalLight3D *SkyDome::_moon_light() const {
	return instance_from_id<DirectionalLight3D>(moon_light_id);
}

uint64_t SkyDome::_find_light(const NodePath &p_path) const {
	DirectionalLight3D *light = Object::cast_to<DirectionalLight3D>(get_node_or_null(p_path));
	return light ? light->get_instance_id() : 0;
}

void SkyDome::_set_both(const StringName &p_name, const Variant &p_value) {
	sky_material->set_shader_parameter(p_name, p_value);
	fog_material->set_shader_parameter(p_name, p_value);
}

/////////////////////
// Setup
/////////////////////

void SkyDome::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY:
			_build_scene();
			_update_processing();
			break;
		case NOTIFICATION_PROCESS:
			process_tick(get_process_delta_time());
			break;
		case NOTIFICATION_PHYSICS_PROCESS:
			process_tick(get_physics_process_delta_time());
			break;
	}
}

void SkyDome::set_environment(const Ref<Environment> &p_environment) {
	environment = p_environment;
	_update_ambient_color();
}

void SkyDome::_build_scene() {
	if (scene_built || environment.is_null()) {
		return;
	}
	ERR_FAIL_COND_MSG(environment->get_sky().is_null(), "SkyDome needs an Environment with a Sky.");
	sky_material = environment->get_sky()->get_material();
	ERR_FAIL_COND_MSG(sky_material.is_null(), "SkyDome needs a ShaderMaterial on the Environment's Sky.");

	ResourceLoader *loader = ResourceLoader::get_singleton();
	sky_material->set_shader_parameter("noise_tex", loader->load(STARFIELD_NOISE));

	Ref<QuadMesh> quad;
	quad.instantiate();
	quad->set_size(Vector2(2.0, 2.0));
	fog_material.instantiate();
	fog_material->set_shader(loader->load(FOG_SHADER));
	fog_material->set_render_priority(fog_render_priority);

	fog_mesh = memnew(MeshInstance3D);
	fog_mesh->set_name("_FogMeshI");
	fog_mesh->set_mesh(quad);
	fog_mesh->set_material_override(fog_material);
	fog_mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	// 1e10 is adequately far past the far plane and safe. 1e31 overflows float32 when squaring for calculating distance
	fog_mesh->set_custom_aabb(AABB(Vector3(-1e10, -1e10, -1e10), Vector3(2e10, 2e10, 2e10)));
	add_child(fog_mesh);
	scene_built = true;

	_apply_properties();

	// State that is not a stored property, and may have been set before the scene was built
	sky_material->set_shader_parameter("sky_enabled", sky_enabled);
	p_scintillation_offset.push(sky_material, scint_offset);
	_update_fog_celestial_visibility();
	_apply_sky_shader();
}

// Runs every setter with its current value, in property order. Setters have side effects on later properties.
void SkyDome::_apply_properties() {
#define APPLY(m_name) set_##m_name(get_##m_name())
	// Sky
	APPLY(detailed_reflections);
	_update_color_correction();
	APPLY(ground_color);
	APPLY(horizon_offset);

	// Sun
	APPLY(sun_enabled);
	APPLY(sun_light_path);
	APPLY(sun_disk_size);
	APPLY(sun_disk_color);
	APPLY(sun_disk_intensity);

	// Moon
	APPLY(moon_enabled);
	APPLY(moon_light_path);
	APPLY(moon_color);
	APPLY(moon_size);
	_update_moon_texture();

	// Atmosphere
	APPLY(atm_wavelengths);
	APPLY(atm_darkness);
	APPLY(atm_sun_intensity);
	APPLY(atm_day_tint);
	APPLY(atm_horizon_light_tint);
	APPLY(atm_thickness);
	_update_beta_mie();
	APPLY(atm_sun_mie_tint);
	APPLY(atm_sun_mie_intensity);
	APPLY(atm_sun_mie_anisotropy);
	APPLY(atm_moon_mie_tint);
	APPLY(atm_moon_mie_intensity);
	APPLY(atm_moon_mie_anisotropy);
	APPLY(atm_level_params);

	// Fog
	APPLY(fog_enabled);
	APPLY(fog_density);
	APPLY(fog_start);
	APPLY(fog_end);
	APPLY(fog_sea_level);
	APPLY(fog_falloff);
	APPLY(fog_rayleigh_depth);
	APPLY(fog_mie_depth);
	APPLY(fog_layers);

	// Clouds
	APPLY(clouds_night_color);
	APPLY(wind_direction);
	APPLY(cirrus_enabled);
	APPLY(cirrus_coverage);
	APPLY(cirrus_thickness);
	APPLY(cirrus_size);
	APPLY(cirrus_uv);
	APPLY(cirrus_texture);
	APPLY(cirrus_intensity);
	APPLY(cirrus_absorption);
	APPLY(cirrus_sky_tint_fade);
	APPLY(cumulus_enabled);
	APPLY(cumulus_hq_noise); // Resets the steps and textures
	APPLY(cumulus_steps_zenith);
	APPLY(cumulus_steps_horizon);
	APPLY(cumulus_coverage);
	APPLY(cumulus_thickness);
	APPLY(cumulus_noise_freq);
	APPLY(cumulus_noise_scale);
	APPLY(cumulus_size);
	APPLY(cumulus_texture_2d);
	APPLY(cumulus_texture_3d);
	APPLY(cumulus_intensity);
	APPLY(cumulus_absorption);
	APPLY(cumulus_mie_intensity);
	APPLY(cumulus_mie_anisotropy);
	APPLY(cumulus_sky_tint_fade);

	// Stars
	APPLY(starmap_enabled);
	APPLY(starfield_enabled);
	_update_starmap();
	APPLY(starmap_flip_u);
	APPLY(starmap_flip_v);
	APPLY(starmap_color);
	APPLY(starmap_texture);
	APPLY(star_field_color);
	APPLY(star_field_texture);
	APPLY(star_scintillation);
	APPLY(star_scintillation_speed);

	// Overlays
	APPLY(show_azimuthal_grid);
	APPLY(azimuthal_grid_color);
	APPLY(azimuthal_grid_rotation_offset);
	APPLY(show_equatorial_grid);
	APPLY(equatorial_grid_color);
	APPLY(equatorial_grid_rotation_offset);
	APPLY(show_alignment_lasers);
#undef APPLY
}

// Only Forward+ and Mobile run the quarter-res sky subpass. Compatibility fills the quarter-res
// buffer with opaque black, which causes blending issues in the shader.
void SkyDome::_apply_sky_shader() {
	if (!scene_built) {
		return;
	}
	// Called by name, as it is missing from the 4.3 API this extension is built against
	RenderingServer *rs = RenderingServer::get_singleton();
	const StringName method_name("get_current_rendering_method");
	const String method = rs->has_method(method_name) ? String(rs->call(method_name)) : String();
	const bool subpass = method == "forward_plus" || method == "mobile";
	const Ref<Shader> shader = ResourceLoader::get_singleton()->load(subpass ? SKY_SHADER_SUBPASS : SKY_SHADER_COMPAT);
	if (sky_material->get_shader() != shader) {
		sky_material->set_shader(shader);
	}
	sky_material->set_shader_parameter("cumulus_quarter_res", cumulus_quarter_res);
}

/////////////////////
// Processing
/////////////////////

void SkyDome::_update_processing() {
	// Only run when there are clouds or star scintillation
	const bool enable = scene_built &&
			(((cirrus_enabled || cumulus_enabled) && wind_speed != 0.0) ||
					(star_scintillation != 0.0 && star_scintillation_speed != 0.0));
	cloud_velocity = cloud_direction * cloud_speed;
	set_physics_process(enable && process_method == PHYSICS_PROCESS);
	set_process(enable && process_method == PROCESS);
}

void SkyDome::process_tick(double p_delta) {
	if (!scene_built) {
		return;
	}
	_advance_scintillation(p_delta);
	if (!cirrus_enabled && !cumulus_enabled) {
		return;
	}
	Vector2 position_delta = cloud_velocity * p_delta;
	if (cumulus_enabled) {
		cumulus_position += position_delta;
		p_cumulus_position.push(sky_material, cumulus_position);
	}
	if (cirrus_enabled) {
		position_delta *= cirrus_speed_reduction;
		cirrus_position1 = (cirrus_position1 + position_delta).posmod(1.0);
		cirrus_position2 = (cirrus_position2 + position_delta).posmod(1.0);
		p_cirrus_position1.push(sky_material, cirrus_position1);
		p_cirrus_position2.push(sky_material, cirrus_position2);
	}
}

// Skipped during the day
void SkyDome::_advance_scintillation(double p_delta) {
	if (day || Math::is_zero_approx(star_scintillation) || Math::is_zero_approx(star_scintillation_speed)) {
		return;
	}
	scint_offset = std::fmod(scint_offset + p_delta * star_scintillation_speed, 1.0);
	p_scintillation_offset.push(sky_material, scint_offset);
}

void SkyDome::set_celestials(const Celestials &p_celestials) {
	sun_altitude = p_celestials.sun_altitude;
	sun_azimuth = p_celestials.sun_azimuth;
	if (p_celestials.has_moon) {
		moon_altitude = p_celestials.moon_altitude;
		moon_azimuth = p_celestials.moon_azimuth;
	}
	celestial_north_pole = p_celestials.north_pole;
	if (p_celestials.has_star_tilt && star_tilt != p_celestials.star_tilt) {
		star_tilt = p_celestials.star_tilt;
		star_tilt_basis = sky3d::rotation_matrix(Vector3(star_tilt, 0.0, 0.0));
	}
	if (p_celestials.has_star_rotation) {
		star_rotation = p_celestials.star_rotation;
	}
	if (!scene_built) {
		return;
	}

	// Position both bodies before deriving anything from them, so that nothing is computed twice
	_place_sun();
	_place_moon();
	_update_starmap();
	_set_day_state(sun_altitude);
	_update_night_intensity();
	_update_sun_light_color();
	_update_sun_light_energy();
	_update_moon_light_color();
	_update_moon_light_energy();
	_update_ambient_color();
}

/////////////////////
// Simple parameters
/////////////////////

#define SKY_SETTER(m_type, m_name)                                \
	void SkyDome::set_##m_name(m_type p_value) {                  \
		m_name = p_value;                                         \
		if (scene_built) {                                        \
			sky_material->set_shader_parameter(#m_name, p_value); \
		}                                                         \
	}

#define FOG_SETTER(m_type, m_name, m_param)                       \
	void SkyDome::set_##m_name(m_type p_value) {                  \
		m_name = p_value;                                         \
		if (scene_built) {                                        \
			fog_material->set_shader_parameter(m_param, p_value); \
		}                                                         \
	}

#define BOTH_SETTER(m_type, m_name)          \
	void SkyDome::set_##m_name(m_type p_value) { \
		m_name = p_value;                    \
		if (scene_built) {                   \
			_set_both(#m_name, p_value);     \
		}                                    \
	}

#define TEXTURE_SETTER(m_type, m_name)                            \
	void SkyDome::set_##m_name(const Ref<m_type> &p_value) {      \
		m_name.set(p_value);                                      \
		if (scene_built) {                                        \
			sky_material->set_shader_parameter(#m_name, p_value); \
		}                                                         \
	}

SKY_SETTER(bool, detailed_reflections)
SKY_SETTER(Color, ground_color)
SKY_SETTER(double, horizon_offset)
SKY_SETTER(Color, sun_disk_color)
SKY_SETTER(double, sun_disk_intensity)
SKY_SETTER(Color, moon_color)
SKY_SETTER(double, moon_size)

BOTH_SETTER(double, atm_darkness)
BOTH_SETTER(double, atm_sun_intensity)
BOTH_SETTER(Color, atm_day_tint)
BOTH_SETTER(Color, atm_horizon_light_tint)
BOTH_SETTER(double, atm_thickness)
BOTH_SETTER(Color, atm_sun_mie_tint)
BOTH_SETTER(double, atm_sun_mie_intensity)
BOTH_SETTER(Color, atm_moon_mie_tint)

FOG_SETTER(double, fog_density, "fog_density")
FOG_SETTER(double, fog_start, "fog_start")
FOG_SETTER(double, fog_end, "fog_end")
FOG_SETTER(double, fog_sea_level, "sea_level")
FOG_SETTER(double, fog_falloff, "fog_falloff")
FOG_SETTER(double, fog_rayleigh_depth, "fog_rayleigh_depth")
FOG_SETTER(double, fog_mie_depth, "fog_mie_depth")

SKY_SETTER(Color, clouds_night_color)
SKY_SETTER(double, cirrus_coverage)
SKY_SETTER(double, cirrus_thickness)
SKY_SETTER(double, cirrus_size)
SKY_SETTER(Vector2, cirrus_uv)
TEXTURE_SETTER(Texture2D, cirrus_texture)
SKY_SETTER(double, cirrus_intensity)
SKY_SETTER(double, cirrus_absorption)
SKY_SETTER(double, cirrus_sky_tint_fade)
SKY_SETTER(int32_t, cumulus_steps_zenith)
SKY_SETTER(int32_t, cumulus_steps_horizon)
SKY_SETTER(double, cumulus_coverage)
SKY_SETTER(double, cumulus_thickness)
SKY_SETTER(double, cumulus_noise_freq)
SKY_SETTER(double, cumulus_noise_scale)
SKY_SETTER(double, cumulus_size)
TEXTURE_SETTER(Texture2D, cumulus_texture_2d)
TEXTURE_SETTER(Texture3D, cumulus_texture_3d)
SKY_SETTER(double, cumulus_intensity)
SKY_SETTER(double, cumulus_absorption)
SKY_SETTER(double, cumulus_mie_intensity)
SKY_SETTER(double, cumulus_sky_tint_fade)

SKY_SETTER(bool, starmap_enabled)
SKY_SETTER(bool, starfield_enabled)
SKY_SETTER(bool, starmap_flip_u)
SKY_SETTER(bool, starmap_flip_v)
SKY_SETTER(Color, starmap_color)
TEXTURE_SETTER(Texture2D, starmap_texture)
SKY_SETTER(Color, star_field_color)
TEXTURE_SETTER(Texture2D, star_field_texture)

SKY_SETTER(bool, show_azimuthal_grid)
SKY_SETTER(Color, azimuthal_grid_color)
SKY_SETTER(double, azimuthal_grid_rotation_offset)
SKY_SETTER(bool, show_equatorial_grid)
SKY_SETTER(Color, equatorial_grid_color)
SKY_SETTER(double, equatorial_grid_rotation_offset)

#undef SKY_SETTER
#undef FOG_SETTER
#undef BOTH_SETTER
#undef TEXTURE_SETTER

/////////////////////
// Sky
/////////////////////

void SkyDome::set_sky_enabled(bool p_value) {
	sky_enabled = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("sky_enabled", p_value);
		_update_fog_celestial_visibility();
	}
}

void SkyDome::set_tonemap_level(double p_value) {
	tonemap_level = p_value;
	_update_color_correction();
}

void SkyDome::set_exposure(double p_value) {
	exposure = p_value;
	_update_color_correction();
}

void SkyDome::_update_color_correction() {
	if (scene_built) {
		_set_both("color_correction", Vector2(tonemap_level, exposure));
	}
}

void SkyDome::_update_ambient_color() {
	DirectionalLight3D *sun = _sun_light();
	if (environment.is_null() || !sun) {
		return;
	}
	const double factor = clamp01(-sun_transform.origin.y + 0.60);
	Color col = sun->get_color().lerp(atm_night_tint * _atm_night_intensity(), factor);
	col.a = 1.0;
	col.set_v(CLAMP(double(col.get_v()), 0.35, 1.0));
	if (environment->get_ambient_light_color() != col) {
		environment->set_ambient_light_color(col);
	}
}

/////////////////////
// Sun
/////////////////////

void SkyDome::set_sun_enabled(bool p_value) {
	sun_enabled = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("sun_enabled", p_value);
		_update_fog_celestial_visibility();
	}
	if (p_value) {
		_update_sun_coords();
	} else if (DirectionalLight3D *sun = _sun_light()) {
		sun->set_param(Light3D::PARAM_ENERGY, 0.0);
		sun->set_shadow(false);
	}
}

void SkyDome::set_sun_shadows_enabled(bool p_value) {
	sun_shadows_enabled = p_value;
	if (scene_built) {
		_update_sun_light_energy();
	}
}

void SkyDome::set_sun_light_path(NodePath p_value) {
	sun_light_path = p_value;
	if (!sun_light_path.is_empty()) {
		sun_light_id = _find_light(sun_light_path);
	}
	_update_sun_coords();
}

void SkyDome::set_sun_light_color(Color p_value) {
	sun_light_color = p_value;
	_update_sun_light_color();
}

void SkyDome::set_sun_horizon_light_color(Color p_value) {
	sun_horizon_light_color = p_value;
	_update_sun_light_color();
}

void SkyDome::set_sun_light_energy(double p_value) {
	sun_light_energy = p_value;
	_update_sun_light_energy();
}

void SkyDome::set_sun_disk_size(double p_value) {
	sun_disk_size = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("sun_disk_size", p_value);
	}
}

void SkyDome::set_sun_azimuth(double p_value) {
	sun_azimuth = p_value;
	_update_sun_coords();
}

void SkyDome::set_sun_altitude(double p_value) {
	sun_altitude = p_value;
	_update_sun_coords();
}

void SkyDome::_update_sun_light_color() {
	DirectionalLight3D *sun = _sun_light();
	if (!sun) {
		return;
	}
	const Color color = sun_horizon_light_color.lerp(sun_light_color, clamp01(sun_transform.origin.y * 2.0));
	if (sun->get_color() != color) {
		sun->set_color(color);
	}
	if (scene_built) {
		p_sun_light_color.push(sky_material, color);
	}
}

static void apply_light(DirectionalLight3D *p_light, double p_energy, bool p_shadows_wanted) {
	// The light stores single precision
	const float energy = p_energy;
	if (float(p_light->get_param(Light3D::PARAM_ENERGY)) != energy) {
		p_light->set_param(Light3D::PARAM_ENERGY, energy);
	}
	// Cast shadows only when the user has asked for them and the light actually contributes.
	const bool cast_shadows = p_shadows_wanted && !Math::is_equal_approx(double(energy), 0.0);
	if (p_light->has_shadow() != cast_shadows) {
		p_light->set_shadow(cast_shadows);
	}
}

void SkyDome::_update_sun_light_energy() {
	DirectionalLight3D *sun = _sun_light();
	if (!sun || !sun_enabled) {
		return;
	}
	// Light energy should depend on how much of the sun disk is visible.
	const double factor = clamp01((sun_transform.origin.y + sun_disk_size) / (2.0 * sun_disk_size));
	apply_light(sun, sun_light_energy * factor, sun_shadows_enabled);
}

static void place_light(DirectionalLight3D *p_light, const Transform3D &p_transform) {
	if (!p_light) {
		return;
	}
	if (!p_light->is_visible()) {
		p_light->set_visible(true);
	}
	if (p_light->get_transform() != p_transform) {
		p_light->set_transform(p_transform);
	}
}

// Positions the sun on a unit sphere, orienting the light to the origin, mimicking a star orbiting a planet.
void SkyDome::_place_sun() {
	sun_transform.origin = sky3d::spherical_to_cartesian(sun_altitude, sun_azimuth);
	// Transform with Vector3.UP to ensure Z-rotation is 0, otherwise shadows will flicker more
	sun_transform = sun_transform.looking_at(Vector3(), Vector3(0, 1, 0));
	p_fog_sun_direction.push(fog_material, sun_transform.origin);
	place_light(_sun_light(), sun_transform);
}

void SkyDome::_update_sun_coords() {
	if (!scene_built) {
		return;
	}
	_place_sun();
	_set_day_state(sun_altitude);
	_update_night_intensity();
	_update_sun_light_color();
	_update_sun_light_energy();
	_update_moon_light_energy();
	_update_ambient_color();
}

void SkyDome::_set_day_state(double p_altitude) {
	const bool is_day_now = std::abs(p_altitude) <= DAY_NIGHT_TRANSITION_ANGLE;
	if (day != is_day_now) {
		day = is_day_now;
		emit_signal("day_night_changed", day);
	}
}

/////////////////////
// Moon
/////////////////////

void SkyDome::set_moon_enabled(bool p_value) {
	moon_enabled = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("moon_enabled", p_value);
		_update_fog_celestial_visibility();
	}
	if (p_value) {
		update_moon_coords();
	} else if (DirectionalLight3D *moon = _moon_light()) {
		moon->set_param(Light3D::PARAM_ENERGY, 0.0);
		moon->set_shadow(false);
	}
}

void SkyDome::set_moon_shadows_enabled(bool p_value) {
	moon_shadows_enabled = p_value;
	if (scene_built) {
		_update_moon_light_energy();
	}
}

void SkyDome::set_moon_light_path(NodePath p_value) {
	moon_light_path = p_value;
	if (!moon_light_path.is_empty()) {
		moon_light_id = _find_light(moon_light_path);
	}
	update_moon_coords();
}

void SkyDome::set_moon_light_color(Color p_value) {
	moon_light_color = p_value;
	_update_moon_light_color();
}

void SkyDome::set_moon_light_energy(double p_value) {
	moon_light_energy = p_value;
	_update_moon_light_energy();
}

void SkyDome::set_moon_texture(const Ref<Texture2D> &p_value) {
	moon_texture.set(p_value);
	_update_moon_texture();
}

void SkyDome::set_moon_texture_alignment(Vector3 p_value) {
	if (moon_texture_alignment == p_value) {
		return;
	}
	moon_texture_alignment = p_value;
	moon_alignment_inv = sky3d::rotation_matrix(p_value).transposed();
	update_moon_coords();
}

void SkyDome::set_flip_moon_texture_u(bool p_value) {
	flip_moon_texture_u = p_value;
	_update_moon_texture();
}

void SkyDome::set_flip_moon_texture_v(bool p_value) {
	flip_moon_texture_v = p_value;
	_update_moon_texture();
}

void SkyDome::_update_moon_texture() {
	if (scene_built) {
		sky_material->set_shader_parameter("moon_texture", moon_texture.get());
		sky_material->set_shader_parameter("moon_texture_flip_u", flip_moon_texture_u);
		sky_material->set_shader_parameter("moon_texture_flip_v", flip_moon_texture_v);
	}
}

void SkyDome::set_moon_azimuth(double p_value) {
	moon_azimuth = p_value;
	update_moon_coords();
}

void SkyDome::set_moon_altitude(double p_value) {
	moon_altitude = p_value;
	update_moon_coords();
}

void SkyDome::_update_moon_light_color() {
	DirectionalLight3D *moon = _moon_light();
	if (moon && moon->get_color() != moon_light_color) {
		moon->set_color(moon_light_color);
	}
}

void SkyDome::_update_moon_light_energy() {
	DirectionalLight3D *moon = _moon_light();
	if (!moon || !moon_enabled) {
		return;
	}
	if (sun_moon_curve.is_null()) {
		sun_moon_curve = ResourceLoader::get_singleton()->load(SUN_MOON_CURVE);
		ERR_FAIL_COND(sun_moon_curve.is_null());
	}
	const double energy = moon_light_energy * moon_light_altitude_mult * _atm_moon_phases_mult();
	const double fade = (1.0 - sun_transform.origin.y) * 0.5;
	apply_light(moon, energy * sun_moon_curve->sample_baked(fade), moon_shadows_enabled);
}

void SkyDome::_place_moon() {
	moon_transform.origin = sky3d::spherical_to_cartesian(moon_altitude, moon_azimuth);
	// Transform with Vector3.LEFT which puts the slight gimbal lock on the horizon. UP puts it at the zenith.
	moon_transform = moon_transform.looking_at(Vector3(), Vector3(-1, 0, 0));
	moon_light_altitude_mult = clamp01(moon_transform.origin.y);

	// Moon texture basis: up axis aligns with the Celestial North Pole (parallactic angle).
	// The texture alignment is folded into the basis so the shader uses a single mat3 multiply.
	const Vector3 moon_dir = moon_transform.origin.normalized();
	const Vector3 up = (celestial_north_pole - moon_dir * celestial_north_pole.dot(moon_dir)).normalized();
	const Vector3 right = up.cross(moon_dir);
	p_moon_matrix.push(sky_material, moon_alignment_inv * Basis(right, up, moon_dir).inverse());
	p_fog_moon_direction.push(fog_material, moon_transform.origin);
	place_light(_moon_light(), moon_transform);
}

void SkyDome::update_moon_coords() {
	if (!scene_built) {
		return;
	}
	_place_moon();
	_update_night_intensity();
	_update_moon_light_color();
	_update_moon_light_energy();
	_update_ambient_color();
}

/////////////////////
// Atmosphere
/////////////////////

void SkyDome::set_atm_wavelengths(Vector3 p_value) {
	atm_wavelengths = p_value;
	if (scene_built) {
		_set_both("atm_beta_ray", sky3d::compute_beta_ray(p_value));
	}
}

void SkyDome::set_atm_enable_moon_scatter_mode(bool p_value) {
	atm_enable_moon_scatter_mode = p_value;
	_update_night_intensity();
}

void SkyDome::set_atm_night_tint(Color p_value) {
	atm_night_tint = p_value;
	_update_night_intensity();
}

void SkyDome::set_atm_mie(double p_value) {
	atm_mie = p_value;
	_update_beta_mie();
}

void SkyDome::set_atm_turbidity(double p_value) {
	atm_turbidity = p_value;
	_update_beta_mie();
}

void SkyDome::_update_beta_mie() {
	if (scene_built) {
		_set_both("atm_beta_mie", sky3d::compute_beta_mie(atm_mie, atm_turbidity));
	}
}

void SkyDome::set_atm_sun_mie_anisotropy(double p_value) {
	atm_sun_mie_anisotropy = p_value;
	if (scene_built) {
		_set_both("atm_sun_partial_mie_phase", sky3d::partial_mie_phase(p_value));
	}
}

void SkyDome::set_atm_moon_mie_intensity(double p_value) {
	atm_moon_mie_intensity = p_value;
	if (scene_built) {
		_set_both("atm_moon_mie_intensity", p_value * _atm_moon_phases_mult());
	}
}

void SkyDome::set_atm_moon_mie_anisotropy(double p_value) {
	atm_moon_mie_anisotropy = p_value;
	if (scene_built) {
		_set_both("atm_moon_partial_mie_phase", sky3d::partial_mie_phase(p_value));
	}
}

void SkyDome::set_atm_level_params(Vector3 p_value) {
	atm_level_params = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("atm_level_params", atm_level_params);
		fog_material->set_shader_parameter("atm_level_params", atm_level_params + fog_atm_level_params_offset);
	}
}

double SkyDome::_atm_moon_phases_mult() const {
	if (!atm_enable_moon_scatter_mode) {
		return _atm_night_intensity();
	}
	return clamp01(-sun_transform.origin.dot(moon_transform.origin) + 0.60);
}

double SkyDome::_atm_night_intensity() const {
	if (!atm_enable_moon_scatter_mode) {
		return clamp01(-sun_transform.origin.y + 0.30);
	}
	return clamp01(moon_transform.origin.y) * _atm_moon_phases_mult();
}

double SkyDome::_fog_atm_night_intensity() const {
	if (!atm_enable_moon_scatter_mode) {
		return clamp01(-sun_transform.origin.y + 0.70);
	}
	return clamp01(-sun_transform.origin.y) * _atm_moon_phases_mult();
}

void SkyDome::_update_night_intensity() {
	if (scene_built) {
		p_sky_night_tint.push(sky_material, atm_night_tint * _atm_night_intensity());
		p_fog_night_tint.push(fog_material, atm_night_tint * _fog_atm_night_intensity());
	}
}

/////////////////////
// Fog
/////////////////////

void SkyDome::set_fog_enabled(bool p_value) {
	fog_enabled = p_value;
	if (scene_built) {
		fog_mesh->set_visible(p_value);
	}
}

void SkyDome::_update_fog_celestial_visibility() {
	if (scene_built) {
		fog_material->set_shader_parameter("sun_enabled", sun_enabled && sky_enabled);
		fog_material->set_shader_parameter("moon_enabled", moon_enabled && sky_enabled);
	}
}

void SkyDome::set_fog_atm_level_params_offset(Vector3 p_value) {
	fog_atm_level_params_offset = p_value;
	if (scene_built) {
		fog_material->set_shader_parameter("atm_level_params", atm_level_params + fog_atm_level_params_offset);
	}
}

void SkyDome::set_fog_layers(uint32_t p_value) {
	fog_layers = p_value;
	if (scene_built) {
		fog_mesh->set_layer_mask(p_value);
	}
}

void SkyDome::set_fog_render_priority(int32_t p_value) {
	fog_render_priority = p_value;
	if (scene_built) {
		fog_material->set_render_priority(p_value);
	}
}

/////////////////////
// Clouds
/////////////////////

void SkyDome::set_wind_speed(double p_value) {
	if (Math::is_equal_approx(wind_speed, p_value)) {
		return;
	}
	wind_speed = p_value;
	cloud_speed = p_value * WIND_SPEED_FACTOR;
	_update_processing();
}

void SkyDome::set_wind_direction(double p_value) {
	// Kept as given, so that the value does not wrap around at either end of the slider. See get_wind_direction().
	wind_direction = p_value;
	cloud_direction = Vector2(1, 0).rotated(p_value + WIND_DIRECTION_OFFSET);
	_update_processing();
}

double SkyDome::get_wind_direction() const {
	// Return the stored angle unless the cloud direction really differs from it
	const double real_wind_direction = cloud_direction.angle() - WIND_DIRECTION_OFFSET;
	return Math::is_zero_approx(Math::wrapf(wind_direction - real_wind_direction, 0.0, sky3d::TAU)) ? wind_direction : real_wind_direction;
}

void SkyDome::set_cirrus_speed_reduction(double p_value) {
	cirrus_speed_reduction = p_value;
}

void SkyDome::set_process_method(int32_t p_value) {
	process_method = p_value;
	_update_processing();
}

void SkyDome::set_cirrus_enabled(bool p_value) {
	cirrus_enabled = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("cirrus_enabled", p_value);
		_update_processing();
	}
}

void SkyDome::set_cumulus_enabled(bool p_value) {
	cumulus_enabled = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("cumulus_enabled", p_value);
		_update_processing();
	}
}

void SkyDome::set_cumulus_quarter_res(bool p_value) {
	cumulus_quarter_res = p_value;
	_apply_sky_shader();
}

void SkyDome::set_cumulus_hq_noise(bool p_value) {
	cumulus_hq_noise = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("cumulus_hq_noise", p_value);
	}
	set_cumulus_steps_zenith(p_value ? 20 : 10);
	set_cumulus_steps_horizon(p_value ? 25 : 10);

	// Keep only the texture in use
	if (p_value) {
		set_cumulus_texture_2d(Ref<Texture2D>());
		if (cumulus_texture_3d.get().is_null()) {
			set_cumulus_texture_3d(ResourceLoader::get_singleton()->load(cumulus_texture_3d.path));
		}
	} else {
		set_cumulus_texture_3d(Ref<Texture3D>());
		if (cumulus_texture_2d.get().is_null()) {
			set_cumulus_texture_2d(ResourceLoader::get_singleton()->load(cumulus_texture_2d.path));
		}
	}
}

void SkyDome::set_cumulus_mie_anisotropy(double p_value) {
	cumulus_mie_anisotropy = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("cumulus_partial_mie_phase", sky3d::partial_mie_phase(p_value));
	}
}

/////////////////////
// Stars
/////////////////////

void SkyDome::set_star_tilt(double p_value) {
	star_tilt = p_value;
	star_tilt_basis = sky3d::rotation_matrix(Vector3(star_tilt, 0.0, 0.0));
	_update_starmap();
}

void SkyDome::set_star_rotation(double p_value) {
	star_rotation = p_value;
	_update_starmap();
}

void SkyDome::set_starmap_alignment(Vector3 p_value) {
	starmap_alignment = p_value;
	starmap_alignment_basis = sky3d::rotation_matrix(p_value);
	_update_starmap();
}

void SkyDome::set_star_rotation_offset(double p_value) {
	star_rotation_offset = p_value;
	_update_starmap();
}

// Composes the star map matrix and updates the equatorial grid uniforms.
void SkyDome::_update_starmap() {
	if (!scene_built) {
		return;
	}
	const double angle = star_rotation + star_rotation_offset;
	const Basis rotation = sky3d::rotation_matrix(Vector3(0.0, angle, 0.0));
	p_starmap_matrix.push(sky_material, starmap_alignment_basis * rotation * star_tilt_basis);

	// Only consumed by the equatorial grid, which is off by default.
	p_grid_pole.push(sky_material, star_tilt_basis.xform(Vector3(0, 1, 0)));
	p_grid_angle.push(sky_material, angle);
}

void SkyDome::set_star_scintillation(double p_value) {
	star_scintillation = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("star_scintillation", p_value);
		_update_processing();
	}
}

void SkyDome::set_star_scintillation_speed(double p_value) {
	star_scintillation_speed = p_value;
	if (scene_built) {
		sky_material->set_shader_parameter("star_scintillation_speed", p_value);
		_update_processing();
	}
}

/////////////////////
// Overlays
/////////////////////

void SkyDome::set_show_alignment_lasers(bool p_value) {
	show_alignment_lasers = p_value;
	if (!p_value) {
		_free_laser(polaris_laser_id);
		_free_laser(vega_laser_id);
		laser_material.unref();
		return;
	}
	if (laser_material.is_null()) {
		laser_material.instantiate();
		laser_material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
		laser_material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	}
	if (!instance_from_id<MeshInstance3D>(polaris_laser_id)) {
		polaris_laser_id = _create_alignment_laser("__polaris_laser", POLARIS_LASER_ALIGNMENT);
	}
	if (!instance_from_id<MeshInstance3D>(vega_laser_id)) {
		vega_laser_id = _create_alignment_laser("__vega_laser", VEGA_LASER_ALIGNMENT);
	}
}

void SkyDome::_free_laser(uint64_t &r_id) {
	if (MeshInstance3D *laser = instance_from_id<MeshInstance3D>(r_id)) {
		laser->queue_free();
	}
	r_id = 0;
}

uint64_t SkyDome::_create_alignment_laser(const String &p_name, const Vector3 &p_rotation_degrees) {
	const Color red(1.0, 0.0, 0.0, 1.0);
	Ref<ImmediateMesh> mesh;
	mesh.instantiate();
	mesh->surface_begin(Mesh::PRIMITIVE_LINES);
	mesh->surface_set_color(red);
	mesh->surface_add_vertex(Vector3());
	mesh->surface_set_color(red);
	mesh->surface_add_vertex(Vector3(0, 0, -1000000));
	mesh->surface_end();

	MeshInstance3D *laser = memnew(MeshInstance3D);
	laser->set_name(p_name);
	laser->set_mesh(mesh);
	laser->set_material_override(laser_material);
	laser->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	laser->set_rotation_degrees(p_rotation_degrees);
	add_child(laser, true);
	return laser->get_instance_id();
}

/////////////////////
// Bindings
/////////////////////

void SkyDome::_bind_methods() {
	BIND_ENUM_CONSTANT(PHYSICS_PROCESS);
	BIND_ENUM_CONSTANT(PROCESS);
	BIND_ENUM_CONSTANT(MANUAL);

	ADD_SIGNAL(MethodInfo("day_night_changed", PropertyInfo(Variant::BOOL, "value")));

	ClassDB::bind_method(D_METHOD("process_tick", "delta"), &SkyDome::process_tick);
	ClassDB::bind_method(D_METHOD("is_day"), &SkyDome::is_day);
	ClassDB::bind_method(D_METHOD("update_moon_coords"), &SkyDome::update_moon_coords);

#define BIND_FULL(m_type, m_name, m_hint, m_hint_string, m_usage)                                \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &SkyDome::set_##m_name);             \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &SkyDome::get_##m_name);                      \
	ADD_PROPERTY(PropertyInfo(m_type, #m_name, m_hint, m_hint_string, m_usage), "set_" #m_name, "get_" #m_name)
#define BIND(m_type, m_name) BIND_FULL(m_type, m_name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT)
#define BIND_HINT(m_type, m_name, m_hint, m_hint_string) BIND_FULL(m_type, m_name, m_hint, m_hint_string, PROPERTY_USAGE_DEFAULT)
#define BIND_RANGE(m_type, m_name, m_range) BIND_FULL(m_type, m_name, PROPERTY_HINT_RANGE, m_range, PROPERTY_USAGE_DEFAULT)
#define BIND_TEXTURE(m_name, m_class) BIND_FULL(Variant::OBJECT, m_name, PROPERTY_HINT_RESOURCE_TYPE, m_class, PROPERTY_USAGE_DEFAULT)
#define BIND_STATE(m_type, m_name) BIND_FULL(m_type, m_name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE)
#define BIND_READ_ONLY(m_type, m_name, m_hint, m_class, m_getter) \
	ADD_PROPERTY(PropertyInfo(m_type, m_name, m_hint, m_class, PROPERTY_USAGE_NONE), "", m_getter)

	// State for scripts. Not stored or shown in the inspector.
	ClassDB::bind_method(D_METHOD("get_is_scene_built"), &SkyDome::get_is_scene_built);
	ClassDB::bind_method(D_METHOD("get_fog_mesh"), &SkyDome::get_fog_mesh);
	ClassDB::bind_method(D_METHOD("get_sky_material"), &SkyDome::get_sky_material);
	ClassDB::bind_method(D_METHOD("get_fog_material"), &SkyDome::get_fog_material);
	BIND_READ_ONLY(Variant::BOOL, "is_scene_built", PROPERTY_HINT_NONE, "", "get_is_scene_built");
	BIND_READ_ONLY(Variant::OBJECT, "fog_mesh", PROPERTY_HINT_NODE_TYPE, "MeshInstance3D", "get_fog_mesh");
	BIND_READ_ONLY(Variant::OBJECT, "sky_material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial", "get_sky_material");
	BIND_READ_ONLY(Variant::OBJECT, "cumulus_material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial", "get_sky_material");
	BIND_READ_ONLY(Variant::OBJECT, "fog_material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial", "get_fog_material");
	BIND_FULL(Variant::OBJECT, environment, PROPERTY_HINT_RESOURCE_TYPE, "Environment", PROPERTY_USAGE_NONE);
	BIND_STATE(Variant::BOOL, sky_enabled);
	BIND_STATE(Variant::VECTOR3, celestial_north_pole);
	BIND_STATE(Variant::FLOAT, star_tilt);
	BIND_STATE(Variant::FLOAT, star_rotation);

	static const char *ANGLE = "-180.0,180.0,0.00001,radians_as_degrees";
	static const char *ANISOTROPY = "0.0,0.9999999,0.0000001";
	static const char *UNIT = "0.0,1.0,0.001";

	ADD_GROUP("Sky", "");
	BIND(Variant::BOOL, detailed_reflections);
	BIND_RANGE(Variant::FLOAT, tonemap_level, UNIT);
	BIND(Variant::FLOAT, exposure);
	BIND(Variant::COLOR, ground_color);
	BIND(Variant::FLOAT, horizon_offset);

	ADD_GROUP("Sun", "");
	BIND(Variant::BOOL, sun_enabled);
	BIND(Variant::BOOL, sun_shadows_enabled);
	BIND_HINT(Variant::NODE_PATH, sun_light_path, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "DirectionalLight3D");
	BIND(Variant::COLOR, sun_light_color);
	BIND(Variant::COLOR, sun_horizon_light_color);
	BIND(Variant::FLOAT, sun_light_energy);
	BIND_RANGE(Variant::FLOAT, sun_disk_size, "0.0,0.5,0.001");
	BIND(Variant::COLOR, sun_disk_color);
	BIND_RANGE(Variant::FLOAT, sun_disk_intensity, "0.0,100.0");
	BIND_RANGE(Variant::FLOAT, sun_azimuth, ANGLE);
	BIND_RANGE(Variant::FLOAT, sun_altitude, ANGLE);

	ADD_GROUP("Moon", "");
	BIND(Variant::BOOL, moon_enabled);
	BIND(Variant::BOOL, moon_shadows_enabled);
	BIND_HINT(Variant::NODE_PATH, moon_light_path, PROPERTY_HINT_NODE_PATH_VALID_TYPES, "DirectionalLight3D");
	BIND(Variant::COLOR, moon_light_color);
	BIND(Variant::FLOAT, moon_light_energy);
	BIND(Variant::COLOR, moon_color);
	BIND_RANGE(Variant::FLOAT, moon_size, "0.0,0.999");
	BIND_TEXTURE(moon_texture, "Texture2D");
	BIND_RANGE(Variant::VECTOR3, moon_texture_alignment, "-180,180,0.1,radians_as_degrees");
	BIND(Variant::BOOL, flip_moon_texture_u);
	BIND(Variant::BOOL, flip_moon_texture_v);
	BIND_RANGE(Variant::FLOAT, moon_azimuth, ANGLE);
	BIND_RANGE(Variant::FLOAT, moon_altitude, ANGLE);

	ADD_GROUP("Atmosphere", "");
	BIND(Variant::VECTOR3, atm_wavelengths);
	BIND_RANGE(Variant::FLOAT, atm_darkness, "0.0,1.0,0.01");
	BIND(Variant::FLOAT, atm_sun_intensity);
	BIND(Variant::COLOR, atm_day_tint);
	BIND(Variant::COLOR, atm_horizon_light_tint);
	BIND(Variant::BOOL, atm_enable_moon_scatter_mode);
	BIND(Variant::COLOR, atm_night_tint);
	BIND_RANGE(Variant::FLOAT, atm_thickness, "0.0,100.0,0.01");
	BIND(Variant::FLOAT, atm_mie);
	BIND(Variant::FLOAT, atm_turbidity);
	BIND(Variant::COLOR, atm_sun_mie_tint);
	BIND(Variant::FLOAT, atm_sun_mie_intensity);
	BIND_RANGE(Variant::FLOAT, atm_sun_mie_anisotropy, ANISOTROPY);
	BIND(Variant::COLOR, atm_moon_mie_tint);
	BIND(Variant::FLOAT, atm_moon_mie_intensity);
	BIND_RANGE(Variant::FLOAT, atm_moon_mie_anisotropy, ANISOTROPY);
	BIND(Variant::VECTOR3, atm_level_params);

	ADD_GROUP("Fog", "");
	BIND(Variant::BOOL, fog_enabled);
	BIND_HINT(Variant::FLOAT, fog_density, PROPERTY_HINT_EXP_EASING, "");
	BIND_RANGE(Variant::FLOAT, fog_start, "0.0,5000.0");
	BIND_RANGE(Variant::FLOAT, fog_end, "0.0,5000.0");
	BIND_RANGE(Variant::FLOAT, fog_sea_level, "-2048.0,2048.0");
	BIND_RANGE(Variant::FLOAT, fog_falloff, "0.0,50.0,0.01,or_greater");
	BIND_HINT(Variant::FLOAT, fog_rayleigh_depth, PROPERTY_HINT_EXP_EASING, "");
	BIND_HINT(Variant::FLOAT, fog_mie_depth, PROPERTY_HINT_EXP_EASING, "");
	BIND(Variant::VECTOR3, fog_atm_level_params_offset);
	BIND_HINT(Variant::INT, fog_layers, PROPERTY_HINT_LAYERS_3D_RENDER, "");
	BIND(Variant::INT, fog_render_priority);

	ADD_GROUP("Clouds", "");
	BIND(Variant::COLOR, clouds_night_color);
	ADD_SUBGROUP("Wind", "");
	BIND_RANGE(Variant::FLOAT, wind_speed, "0,120,0.1,or_greater,or_less,suffix:m/s");
	BIND_RANGE(Variant::FLOAT, wind_direction, "-180,180,0.1,radians_as_degrees");
	BIND_RANGE(Variant::FLOAT, cirrus_speed_reduction, "0.0,1.0,0.01,or_greater,or_less");
	BIND_HINT(Variant::INT, process_method, PROPERTY_HINT_ENUM, "Physics Process,Process,Manual");
	ADD_SUBGROUP("Cirrus", "");
	BIND(Variant::BOOL, cirrus_enabled);
	BIND_RANGE(Variant::FLOAT, cirrus_coverage, "0.0,3.0,0.001");
	BIND(Variant::FLOAT, cirrus_thickness);
	BIND(Variant::FLOAT, cirrus_size);
	BIND(Variant::VECTOR2, cirrus_uv);
	BIND_TEXTURE(cirrus_texture, "Texture2D");
	BIND_RANGE(Variant::FLOAT, cirrus_intensity, "0.0,16.0,0.005");
	BIND(Variant::FLOAT, cirrus_absorption);
	BIND_RANGE(Variant::FLOAT, cirrus_sky_tint_fade, UNIT);
	ADD_SUBGROUP("Cumulus", "");
	BIND(Variant::BOOL, cumulus_enabled);
	BIND(Variant::BOOL, cumulus_quarter_res);
	BIND(Variant::BOOL, cumulus_hq_noise);
	BIND_RANGE(Variant::INT, cumulus_steps_zenith, "4,64");
	BIND_RANGE(Variant::INT, cumulus_steps_horizon, "4,128");
	BIND_RANGE(Variant::FLOAT, cumulus_coverage, UNIT);
	BIND(Variant::FLOAT, cumulus_thickness);
	BIND_RANGE(Variant::FLOAT, cumulus_noise_freq, "0.0,3.0,0.001");
	BIND_RANGE(Variant::FLOAT, cumulus_noise_scale, "0.05,1.0,0.05");
	BIND(Variant::FLOAT, cumulus_size);
	BIND_TEXTURE(cumulus_texture_2d, "Texture2D");
	BIND_TEXTURE(cumulus_texture_3d, "Texture3D");
	BIND_RANGE(Variant::FLOAT, cumulus_intensity, "0,16,0.005");
	BIND(Variant::FLOAT, cumulus_absorption);
	BIND(Variant::FLOAT, cumulus_mie_intensity);
	BIND_RANGE(Variant::FLOAT, cumulus_mie_anisotropy, ANISOTROPY);
	BIND_RANGE(Variant::FLOAT, cumulus_sky_tint_fade, UNIT);

	ADD_GROUP("Stars", "");
	BIND(Variant::BOOL, starmap_enabled);
	BIND(Variant::BOOL, starfield_enabled);
	BIND(Variant::VECTOR3, starmap_alignment);
	BIND(Variant::FLOAT, star_rotation_offset);
	BIND(Variant::BOOL, starmap_flip_u);
	BIND(Variant::BOOL, starmap_flip_v);
	BIND(Variant::COLOR, starmap_color);
	BIND_TEXTURE(starmap_texture, "Texture2D");
	BIND(Variant::COLOR, star_field_color);
	BIND_TEXTURE(star_field_texture, "Texture2D");
	BIND_RANGE(Variant::FLOAT, star_scintillation, UNIT);
	BIND(Variant::FLOAT, star_scintillation_speed);

	ADD_GROUP("Overlays", "");
	BIND(Variant::BOOL, show_azimuthal_grid);
	BIND(Variant::COLOR, azimuthal_grid_color);
	BIND_RANGE(Variant::FLOAT, azimuthal_grid_rotation_offset, UNIT);
	BIND(Variant::BOOL, show_equatorial_grid);
	BIND(Variant::COLOR, equatorial_grid_color);
	BIND_RANGE(Variant::FLOAT, equatorial_grid_rotation_offset, UNIT);
	BIND(Variant::BOOL, show_alignment_lasers);
}
