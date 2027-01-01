// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#pragma once

#include <godot_cpp/classes/directional_light3d.hpp>
#include <godot_cpp/classes/environment.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/classes/sky.hpp>
#include <godot_cpp/classes/tween.hpp>
#include <godot_cpp/classes/world_environment.hpp>
#include <godot_cpp/core/object.hpp>

namespace godot {

class CameraAttributesPractical;
class SkyDome;
class TimeOfDay;

// Atmospheric day/night cycle. Consolidates SkyDome, TimeOfDay, both lights and the environment.
class Sky3D : public WorldEnvironment {
	GDCLASS(Sky3D, WorldEnvironment)

	// Children may be freed by the user at any time, so only their ids are kept.
	ObjectID sun_id;
	ObjectID moon_id;
	ObjectID tod_id;
	ObjectID sky_id;
	Ref<ShaderMaterial> sky_material;
	Ref<Tween> contrib_tween;

	bool sky3d_enabled = true;
	bool sky_enabled = true;
	bool clouds_enabled = true;
	bool fog_enabled = true;
	bool sun_enabled = true;
	bool moon_enabled = true;
	bool stars_enabled = true;
	bool detailed_reflections = true;
	bool night_ambient_boost = true;
	double sky_contribution = 1.0;
	double night_sky_contribution = 0.7;
	double contribution_tween_time = 3.0;
	Sky::ProcessMode sky_process_mode = Sky::PROCESS_MODE_AUTOMATIC;
	Sky::RadianceSize sky_radiance_size = Sky::RADIANCE_SIZE_128;

	void _initialize_nodes();
	void _start_sky_contrib_tween(bool p_daytime);
	void _update_sky_contribution() { _start_sky_contrib_tween(is_day()); }
	DirectionalLight3D *_setup_light(const String &p_name);
	CameraAttributesPractical *_get_practical_attributes() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;
	bool _set(const StringName &p_name, const Variant &p_value);

public:
	DirectionalLight3D *get_sun() const;
	DirectionalLight3D *get_moon() const;
	TimeOfDay *get_tod() const;
	SkyDome *get_sky() const;
	Ref<ShaderMaterial> get_sky_material() const { return sky_material; }
	String get_version() const;

	void set_sky3d_enabled(bool p_value);
	bool is_sky3d_enabled() const { return sky3d_enabled; }

	// Visibility
	void set_sky_enabled(bool p_value);
	bool is_sky_enabled() const { return sky_enabled; }
	void set_clouds_enabled(bool p_value);
	bool is_clouds_enabled() const { return clouds_enabled; }
	void set_fog_enabled(bool p_value);
	bool is_fog_enabled() const { return fog_enabled; }
	void set_sun_enabled(bool p_value);
	bool is_sun_enabled() const;
	void set_moon_enabled(bool p_value);
	bool is_moon_enabled() const;
	void set_stars_enabled(bool p_value);
	bool is_stars_enabled() const;
	void hide_sky();
	void show_sky();

	// Time
	void set_editor_time_enabled(bool p_value);
	bool is_editor_time_enabled() const;
	void set_game_time_enabled(bool p_value);
	bool is_game_time_enabled() const;
	String get_game_date() const;
	String get_game_time() const;
	void set_current_time(double p_value);
	double get_current_time() const;
	void set_minutes_per_day(double p_value);
	double get_minutes_per_day() const;
	void set_update_interval(double p_value);
	double get_update_interval() const;
	bool is_day() const;
	bool is_night() const;
	void pause();
	void resume();

	// Lighting
	void set_camera_exposure(double p_value);
	double get_camera_exposure() const;
	void set_tonemap_exposure(double p_value);
	double get_tonemap_exposure() const;
	void set_skydome_energy(double p_value);
	double get_skydome_energy() const;
	void set_cloud_intensity(double p_value);
	double get_cloud_intensity() const;
	void set_sun_energy(double p_value);
	double get_sun_energy() const;
	void set_sun_shadow_opacity(double p_value);
	double get_sun_shadow_opacity() const;
	void set_sky_contribution(double p_value);
	double get_sky_contribution() const { return sky_contribution; }
	void set_ambient_energy(double p_value);
	double get_ambient_energy() const;
	void set_moon_energy(double p_value);
	double get_moon_energy() const;
	void set_moon_shadow_opacity(double p_value);
	double get_moon_shadow_opacity() const;
	void set_night_ambient_boost(bool p_value);
	bool is_night_ambient_boost() const { return night_ambient_boost; }
	void set_night_sky_contribution(double p_value);
	double get_night_sky_contribution() const { return night_sky_contribution; }
	void set_contribution_tween_time(double p_value) { contribution_tween_time = p_value; }
	double get_contribution_tween_time() const { return contribution_tween_time; }
	void set_auto_exposure(bool p_value);
	bool is_auto_exposure() const;
	void set_auto_exposure_scale(double p_value);
	double get_auto_exposure_scale() const;
	void set_auto_exposure_min(double p_value);
	double get_auto_exposure_min() const;
	void set_auto_exposure_max(double p_value);
	double get_auto_exposure_max() const;
	void set_auto_exposure_speed(double p_value);
	double get_auto_exposure_speed() const;

	// Weather
	void set_wind_speed(double p_value);
	double get_wind_speed() const;
	void set_wind_direction(double p_value);
	double get_wind_direction() const;

	// Reflections
	void set_sky_process_mode(Sky::ProcessMode p_value);
	Sky::ProcessMode get_sky_process_mode() const { return sky_process_mode; }
	void set_sky_radiance_size(Sky::RadianceSize p_value);
	Sky::RadianceSize get_sky_radiance_size() const { return sky_radiance_size; }
	void set_detailed_reflections(bool p_value);
	bool is_detailed_reflections() const;

	// Overlays
	void set_show_azimuthal_grid(bool p_value);
	bool is_show_azimuthal_grid() const;
	void set_show_equatorial_grid(bool p_value);
	bool is_show_equatorial_grid() const;
};

} // namespace godot
