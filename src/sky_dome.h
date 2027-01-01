// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#pragma once

#include <godot_cpp/classes/curve.hpp>
#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/texture3d.hpp>
#include <godot_cpp/core/binder_common.hpp>

namespace godot {

// Renders the sky and fog shaders, and drives the sun and moon lights.
//
// Parameters that change over time go through PushedParam, which skips the call to the material when the value is
// the same as the last one pushed. A hot parameter overwritten from outside with set_shader_parameter() therefore
// stays overwritten until the dome computes a different value. Property setters always push. Light nodes and the
// environment are compared with their live state, so external edits to those are reset on the next update.
class SkyDome : public Node {
	GDCLASS(SkyDome, Node)

public:
	enum ProcessMethod {
		PHYSICS_PROCESS,
		PROCESS,
		MANUAL,
	};

	// One set of coordinates from TimeOfDay, in radians. Groups with a false flag are left alone.
	struct Celestials {
		double sun_azimuth = 0.0;
		double sun_altitude = 0.0;
		double moon_azimuth = 0.0;
		double moon_altitude = 0.0;
		double star_tilt = 0.0;
		double star_rotation = 0.0;
		Vector3 north_pole;
		bool has_moon = false;
		bool has_star_tilt = false;
		bool has_star_rotation = false;
	};

	// Applies everything in one update. The end state is the same as calling each setter and update_moon_coords().
	void set_celestials(const Celestials &p_celestials);

	void process_tick(double p_delta);
	bool is_day() const { return day; }
	void update_moon_coords();

#define SKY_DOME_PROP(m_type, m_name, m_default)          \
private:                                                  \
	m_type m_name = m_default;                            \
                                                          \
public:                                                   \
	void set_##m_name(m_type p_value);                    \
	m_type get_##m_name() const { return m_name; }

	// State, not stored in scenes.
	bool get_is_scene_built() const { return scene_built; }
	MeshInstance3D *get_fog_mesh() const { return fog_mesh; }
	Ref<ShaderMaterial> get_sky_material() const { return sky_material; }
	Ref<ShaderMaterial> get_fog_material() const { return fog_material; }
	void set_environment(const Ref<Environment> &p_environment);
	Ref<Environment> get_environment() const { return environment; }
	void set_celestial_north_pole(const Vector3 &p_value) { celestial_north_pole = p_value; }
	Vector3 get_celestial_north_pole() const { return celestial_north_pole; }
	SKY_DOME_PROP(bool, sky_enabled, true)
	SKY_DOME_PROP(double, star_tilt, 0.0)
	SKY_DOME_PROP(double, star_rotation, 0.0)

	// Sky
	SKY_DOME_PROP(bool, detailed_reflections, true)
	SKY_DOME_PROP(double, tonemap_level, 0.0)
	SKY_DOME_PROP(double, exposure, 1.0)
	SKY_DOME_PROP(Color, ground_color, Color(0.3, 0.3, 0.3, 1.0))
	SKY_DOME_PROP(double, horizon_offset, 0.0)

	// Sun
	SKY_DOME_PROP(bool, sun_enabled, true)
	SKY_DOME_PROP(bool, sun_shadows_enabled, true)
	SKY_DOME_PROP(NodePath, sun_light_path, NodePath("../SunLight"))
	SKY_DOME_PROP(Color, sun_light_color, Color(1, 1, 1))
	SKY_DOME_PROP(Color, sun_horizon_light_color, Color(0.98, 0.523, 0.294, 1.0))
	SKY_DOME_PROP(double, sun_light_energy, 1.0)
	SKY_DOME_PROP(double, sun_disk_size, 0.02)
	SKY_DOME_PROP(Color, sun_disk_color, Color(0.996094, 0.541334, 0.140076))
	SKY_DOME_PROP(double, sun_disk_intensity, 30.0)
	SKY_DOME_PROP(double, sun_azimuth, 0.0)
	SKY_DOME_PROP(double, sun_altitude, -27.387 * 3.14159265358979323846 / 180.0)

	// Moon
	SKY_DOME_PROP(bool, moon_enabled, true)
	SKY_DOME_PROP(bool, moon_shadows_enabled, true)
	SKY_DOME_PROP(NodePath, moon_light_path, NodePath("../MoonLight"))
	SKY_DOME_PROP(Color, moon_light_color, Color(0.572549, 0.776471, 0.956863, 1.0))
	SKY_DOME_PROP(double, moon_light_energy, 0.3)
	SKY_DOME_PROP(Color, moon_color, Color(1, 1, 1))
	SKY_DOME_PROP(double, moon_size, 0.07)
	SKY_DOME_PROP(Vector3, moon_texture_alignment, Vector3(7.0, 1.4, 4.8))
	SKY_DOME_PROP(bool, flip_moon_texture_u, false)
	SKY_DOME_PROP(bool, flip_moon_texture_v, false)
	SKY_DOME_PROP(double, moon_azimuth, 5.0 * 3.14159265358979323846 / 180.0)
	SKY_DOME_PROP(double, moon_altitude, -80.0 * 3.14159265358979323846 / 180.0)

	// Atmosphere
	SKY_DOME_PROP(Vector3, atm_wavelengths, Vector3(680.0, 550.0, 440.0))
	SKY_DOME_PROP(double, atm_darkness, 0.5)
	SKY_DOME_PROP(double, atm_sun_intensity, 18.0)
	SKY_DOME_PROP(Color, atm_day_tint, Color(0.807843, 0.909804, 1.0))
	SKY_DOME_PROP(Color, atm_horizon_light_tint, Color(0.980392, 0.635294, 0.462745, 1.0))
	SKY_DOME_PROP(bool, atm_enable_moon_scatter_mode, false)
	SKY_DOME_PROP(Color, atm_night_tint, Color(0.168627, 0.2, 0.25098, 1.0))
	SKY_DOME_PROP(double, atm_thickness, 0.7)
	SKY_DOME_PROP(double, atm_mie, 0.07)
	SKY_DOME_PROP(double, atm_turbidity, 0.001)
	SKY_DOME_PROP(Color, atm_sun_mie_tint, Color(1, 1, 1, 1))
	SKY_DOME_PROP(double, atm_sun_mie_intensity, 1.0)
	SKY_DOME_PROP(double, atm_sun_mie_anisotropy, 0.8)
	SKY_DOME_PROP(Color, atm_moon_mie_tint, Color(0.137255, 0.184314, 0.292196))
	SKY_DOME_PROP(double, atm_moon_mie_intensity, 0.7)
	SKY_DOME_PROP(double, atm_moon_mie_anisotropy, 0.8)
	SKY_DOME_PROP(Vector3, atm_level_params, Vector3(1.0, 0.0, 0.0))

	// Fog
	SKY_DOME_PROP(bool, fog_enabled, true)
	SKY_DOME_PROP(double, fog_density, 0.0007)
	SKY_DOME_PROP(double, fog_start, 0.0)
	SKY_DOME_PROP(double, fog_end, 1000.0)
	SKY_DOME_PROP(double, fog_sea_level, 0.0)
	SKY_DOME_PROP(double, fog_falloff, 3.0)
	SKY_DOME_PROP(double, fog_rayleigh_depth, 0.115)
	SKY_DOME_PROP(double, fog_mie_depth, 0.0001)
	SKY_DOME_PROP(Vector3, fog_atm_level_params_offset, Vector3(0.0, 0.0, -1.0))
	SKY_DOME_PROP(uint32_t, fog_layers, 524288)
	SKY_DOME_PROP(int32_t, fog_render_priority, 100)

	// Clouds
	SKY_DOME_PROP(Color, clouds_night_color, Color(0.090196, 0.094118, 0.129412, 1.0))
	SKY_DOME_PROP(double, wind_speed, 1.0)
	SKY_DOME_PROP(double, cirrus_speed_reduction, 0.2)
	SKY_DOME_PROP(int32_t, process_method, PHYSICS_PROCESS)

	// Cirrus
	SKY_DOME_PROP(bool, cirrus_enabled, true)
	SKY_DOME_PROP(double, cirrus_coverage, 0.5)
	SKY_DOME_PROP(double, cirrus_thickness, 1.7)
	SKY_DOME_PROP(double, cirrus_size, 1.0)
	SKY_DOME_PROP(Vector2, cirrus_uv, Vector2(0.16, 0.11))
	SKY_DOME_PROP(double, cirrus_intensity, 2.25)
	SKY_DOME_PROP(double, cirrus_absorption, 2.0)
	SKY_DOME_PROP(double, cirrus_sky_tint_fade, 0.0)

	// Cumulus
	SKY_DOME_PROP(bool, cumulus_enabled, true)
	SKY_DOME_PROP(bool, cumulus_quarter_res, true)
	SKY_DOME_PROP(bool, cumulus_hq_noise, false)
	SKY_DOME_PROP(int32_t, cumulus_steps_zenith, 10)
	SKY_DOME_PROP(int32_t, cumulus_steps_horizon, 10)
	SKY_DOME_PROP(double, cumulus_coverage, 0.55)
	SKY_DOME_PROP(double, cumulus_thickness, 0.0243)
	SKY_DOME_PROP(double, cumulus_noise_freq, 2.7)
	SKY_DOME_PROP(double, cumulus_noise_scale, 0.35)
	SKY_DOME_PROP(double, cumulus_size, 0.5)
	SKY_DOME_PROP(double, cumulus_intensity, 0.6)
	SKY_DOME_PROP(double, cumulus_absorption, 2.0)
	SKY_DOME_PROP(double, cumulus_mie_intensity, 1.0)
	SKY_DOME_PROP(double, cumulus_mie_anisotropy, 0.206)
	SKY_DOME_PROP(double, cumulus_sky_tint_fade, 0.0)

	// Stars
	SKY_DOME_PROP(bool, starmap_enabled, true)
	SKY_DOME_PROP(bool, starfield_enabled, true)
	SKY_DOME_PROP(Vector3, starmap_alignment, Vector3(2.68288, -0.25891, 0.40101))
	SKY_DOME_PROP(double, star_rotation_offset, 9.38899)
	SKY_DOME_PROP(bool, starmap_flip_u, false)
	SKY_DOME_PROP(bool, starmap_flip_v, false)
	SKY_DOME_PROP(Color, starmap_color, Color(0.709804, 0.709804, 0.709804, 0.854902))
	SKY_DOME_PROP(Color, star_field_color, Color(1, 1, 1))
	SKY_DOME_PROP(double, star_scintillation, 0.75)
	SKY_DOME_PROP(double, star_scintillation_speed, 0.01)

	// Overlays
	SKY_DOME_PROP(bool, show_azimuthal_grid, false)
	SKY_DOME_PROP(Color, azimuthal_grid_color, Color::hex(0xDEB887FF)) // Burlywood
	SKY_DOME_PROP(double, azimuthal_grid_rotation_offset, 0.03)
	SKY_DOME_PROP(bool, show_equatorial_grid, false)
	SKY_DOME_PROP(Color, equatorial_grid_color, Color(0.0, 0.75, 1.0))
	SKY_DOME_PROP(double, equatorial_grid_rotation_offset, 0.03)
	SKY_DOME_PROP(bool, show_alignment_lasers, false)
#undef SKY_DOME_PROP

	void set_wind_direction(double p_value);
	double get_wind_direction() const;

	// Textures start as "default" and are loaded from the addon on first use. Setting one, even to null, overrides it.
	void set_moon_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_moon_texture() const { return moon_texture.get(); }
	void set_cirrus_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_cirrus_texture() const { return cirrus_texture.get(); }
	void set_cumulus_texture_2d(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_cumulus_texture_2d() const { return cumulus_texture_2d.get(); }
	void set_cumulus_texture_3d(const Ref<Texture3D> &p_value);
	Ref<Texture3D> get_cumulus_texture_3d() const { return cumulus_texture_3d.get(); }
	void set_starmap_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_starmap_texture() const { return starmap_texture.get(); }
	void set_star_field_texture(const Ref<Texture2D> &p_value);
	Ref<Texture2D> get_star_field_texture() const { return star_field_texture.get(); }

	SkyDome();

protected:
	static void _bind_methods();
	void _notification(int p_what);

private:
	template <typename T>
	struct PushedParam {
		StringName name;
		T last{};
		bool valid = false;

		PushedParam(const char *p_name) :
				name(p_name) {}

		void push(const Ref<ShaderMaterial> &p_material, const T &p_value) {
			if (valid && last == p_value) {
				return;
			}
			last = p_value;
			valid = true;
			p_material->set_shader_parameter(name, p_value);
		}
	};

	template <typename T>
	struct DefaultTexture {
		const char *path;
		mutable Ref<T> texture;
		bool overridden = false;

		DefaultTexture(const char *p_path) :
				path(p_path) {}

		Ref<T> get() const;
		void set(const Ref<T> &p_texture) {
			texture = p_texture;
			overridden = true;
		}
	};

	DefaultTexture<Texture2D> moon_texture{ "res://addons/sky_3d/assets/thirdparty/textures/moon/MoonMap.png" };
	DefaultTexture<Texture2D> starmap_texture{ "res://addons/sky_3d/assets/thirdparty/textures/milkyway/Milkyway.jpg" };
	DefaultTexture<Texture2D> star_field_texture{ "res://addons/sky_3d/assets/thirdparty/textures/milkyway/StarField.jpg" };
	DefaultTexture<Texture2D> cirrus_texture{ "res://addons/sky_3d/assets/resources/SNoise.tres" };
	DefaultTexture<Texture2D> cumulus_texture_2d{ "res://addons/sky_3d/assets/textures/noiseClouds.png" };
	DefaultTexture<Texture3D> cumulus_texture_3d{ "res://addons/sky_3d/assets/resources/cumulus_noise_3d.tres" };

	// Parameters updated over time
	PushedParam<Vector2> p_cumulus_position{ "cumulus_position" };
	PushedParam<Vector2> p_cirrus_position1{ "cirrus_position1" };
	PushedParam<Vector2> p_cirrus_position2{ "cirrus_position2" };
	PushedParam<double> p_scintillation_offset{ "star_scintillation_offset" };
	PushedParam<Color> p_sun_light_color{ "sun_light_color" };
	PushedParam<Basis> p_moon_matrix{ "moon_matrix" };
	PushedParam<Basis> p_starmap_matrix{ "starmap_matrix" };
	PushedParam<Vector3> p_grid_pole{ "grid_north_celestial_pole" };
	PushedParam<double> p_grid_angle{ "grid_rotation_angle" };
	PushedParam<Color> p_sky_night_tint{ "atm_night_tint" };
	PushedParam<Color> p_fog_night_tint{ "atm_night_tint" };
	PushedParam<Vector3> p_fog_sun_direction{ "sun_direction" };
	PushedParam<Vector3> p_fog_moon_direction{ "moon_direction" };

	bool scene_built = false;
	bool day = true;
	MeshInstance3D *fog_mesh = nullptr;
	Ref<ShaderMaterial> sky_material;
	Ref<ShaderMaterial> fog_material;
	Ref<Environment> environment;
	mutable Ref<Curve> sun_moon_curve;

	// Lights belong to the scene and may be freed at any time, so only their ids are kept.
	uint64_t sun_light_id = 0;
	uint64_t moon_light_id = 0;
	Transform3D sun_transform;
	Transform3D moon_transform;
	double moon_light_altitude_mult = 0.0;
	Vector3 celestial_north_pole = Vector3(-1, 0, 0);

	// Cached rotations, rebuilt only when their angles change
	Basis moon_alignment_inv;
	Basis starmap_alignment_basis;
	Basis star_tilt_basis;

	double wind_direction = 0.0;
	double cloud_speed = 0.01;
	Vector2 cloud_direction = Vector2(0.25, 0.25);
	Vector2 cloud_velocity;
	Vector2 cirrus_position1;
	Vector2 cirrus_position2;
	Vector2 cumulus_position;
	double scint_offset = 0.0;

	uint64_t polaris_laser_id = 0;
	uint64_t vega_laser_id = 0;
	Ref<StandardMaterial3D> laser_material;

	DirectionalLight3D *_sun_light() const;
	DirectionalLight3D *_moon_light() const;
	uint64_t _find_light(const NodePath &p_path) const;

	void _build_scene();
	void _apply_properties();
	void _apply_sky_shader();
	void _update_processing();
	void _advance_scintillation(double p_delta);

	// Both materials share many atmosphere parameters
	void _set_both(const StringName &p_name, const Variant &p_value);

	void _place_sun();
	void _place_moon();
	void _update_sun_coords();
	void _set_day_state(double p_altitude);
	void _update_sun_light_color();
	void _update_sun_light_energy();
	void _update_moon_light_color();
	void _update_moon_light_energy();
	void _update_ambient_color();
	void _update_night_intensity();
	void _update_color_correction();
	void _update_fog_celestial_visibility();
	void _update_moon_texture();
	void _update_beta_mie();
	void _update_starmap();

	double _atm_moon_phases_mult() const;
	double _atm_night_intensity() const;
	double _fog_atm_night_intensity() const;

	void _free_laser(uint64_t &r_id);
	uint64_t _create_alignment_laser(const String &p_name, const Vector3 &p_rotation_degrees);
};

} // namespace godot

VARIANT_ENUM_CAST(SkyDome::ProcessMethod);
