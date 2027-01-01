// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#include "sky_3d.h"

#include <godot_cpp/classes/camera_attributes_practical.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physical_sky_material.hpp>
#include <godot_cpp/classes/property_tweener.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/shader.hpp>

#include "sky_dome.h"
#include "time_of_day.h"

namespace godot {

static const char *SKY_SHADER = "res://addons/sky_3d/shaders/SkyMaterial.gdshader";
static const char *VERSION = "2.2-dev";

///////////////////////////
// Children
///////////////////////////

DirectionalLight3D *Sky3D::get_sun() const {
	return Object::cast_to<DirectionalLight3D>(ObjectDB::get_instance(sun_id));
}

DirectionalLight3D *Sky3D::get_moon() const {
	return Object::cast_to<DirectionalLight3D>(ObjectDB::get_instance(moon_id));
}

TimeOfDay *Sky3D::get_tod() const {
	return Object::cast_to<TimeOfDay>(ObjectDB::get_instance(tod_id));
}

SkyDome *Sky3D::get_sky() const {
	return Object::cast_to<SkyDome>(ObjectDB::get_instance(sky_id));
}

CameraAttributesPractical *Sky3D::_get_practical_attributes() const {
	return Object::cast_to<CameraAttributesPractical>(get_camera_attributes().ptr());
}

String Sky3D::get_version() const {
	return VERSION;
}

void Sky3D::set_sky3d_enabled(bool p_value) {
	sky3d_enabled = p_value;
	if (p_value) {
		show_sky();
		resume();
	} else {
		hide_sky();
		pause();
	}
}

///////////////////////////
// Visibility
///////////////////////////

void Sky3D::set_sky_enabled(bool p_value) {
	sky_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_sky_enabled(p_value);
	} else if (sky_material.is_valid()) {
		sky_material->set_shader_parameter("sky_enabled", p_value);
	}
}

void Sky3D::set_clouds_enabled(bool p_value) {
	clouds_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_cumulus_enabled(p_value);
		sky->set_cirrus_enabled(p_value);
	}
}

void Sky3D::set_fog_enabled(bool p_value) {
	fog_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_fog_enabled(p_value);
	}
}

void Sky3D::set_sun_enabled(bool p_value) {
	sun_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_sun_enabled(p_value);
	}
}

bool Sky3D::is_sun_enabled() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_sun_enabled() : sun_enabled;
}

void Sky3D::set_moon_enabled(bool p_value) {
	moon_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_moon_enabled(p_value);
	}
}

bool Sky3D::is_moon_enabled() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_moon_enabled() : moon_enabled;
}

void Sky3D::set_stars_enabled(bool p_value) {
	stars_enabled = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_starfield_enabled(p_value);
		sky->set_starmap_enabled(p_value);
	}
}

bool Sky3D::is_stars_enabled() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_starfield_enabled() : stars_enabled;
}

void Sky3D::set_detailed_reflections(bool p_value) {
	detailed_reflections = p_value;
	if (SkyDome *sky = get_sky()) {
		sky->set_detailed_reflections(p_value);
	}
}

bool Sky3D::is_detailed_reflections() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_detailed_reflections() : detailed_reflections;
}

void Sky3D::hide_sky() {
	set_sky_enabled(false);
	set_sun_enabled(false);
	set_moon_enabled(false);
	set_fog_enabled(false);
	set_clouds_enabled(false);
}

void Sky3D::show_sky() {
	set_sky_enabled(true);
	set_sun_enabled(true);
	set_moon_enabled(true);
	set_fog_enabled(true);
	set_clouds_enabled(true);
}

///////////////////////////
// Time
///////////////////////////

String Sky3D::get_game_date() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->get_game_date() : String();
}

String Sky3D::get_game_time() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->get_game_time() : String();
}

bool Sky3D::is_day() const {
	const SkyDome *sky = get_sky();
	return sky && sky->is_day();
}

bool Sky3D::is_night() const {
	const SkyDome *sky = get_sky();
	return sky && !sky->is_day();
}

void Sky3D::pause() {
	if (TimeOfDay *tod = get_tod()) {
		tod->pause();
	}
}

void Sky3D::resume() {
	if (TimeOfDay *tod = get_tod()) {
		tod->resume();
	}
}

// Adjusts sky contribution if transitioning to day or night.
void Sky3D::_start_sky_contrib_tween(bool p_daytime) {
	const Ref<Environment> env = get_environment();
	if (!get_sky() || env.is_null() || !is_inside_tree()) {
		return;
	}
	if (contrib_tween.is_valid()) {
		contrib_tween->kill();
	}

	double target = sky_contribution;
	if (!p_daytime && night_ambient_boost) {
		target = MIN(night_sky_contribution, sky_contribution);
	}
	if (Engine::get_singleton()->is_editor_hint() || contribution_tween_time <= 0.0) {
		env->set_ambient_light_sky_contribution(target);
		return;
	}
	contrib_tween = get_tree()->create_tween();
	contrib_tween->set_parallel(true);
	contrib_tween->tween_property(env.ptr(), NodePath("ambient_light_sky_contribution"), target, contribution_tween_time);
}

///////////////////////////
// Lighting
///////////////////////////

void Sky3D::set_camera_exposure(double p_value) {
	if (get_camera_attributes().is_valid()) {
		get_camera_attributes()->set_exposure_multiplier(p_value);
	}
}

double Sky3D::get_camera_exposure() const {
	return get_camera_attributes().is_valid() ? get_camera_attributes()->get_exposure_multiplier() : 1.0;
}

void Sky3D::set_tonemap_exposure(double p_value) {
	if (get_environment().is_valid()) {
		get_environment()->set_tonemap_exposure(p_value);
	}
}

double Sky3D::get_tonemap_exposure() const {
	return get_environment().is_valid() ? get_environment()->get_tonemap_exposure() : 1.0;
}

void Sky3D::set_sky_contribution(double p_value) {
	if (get_environment().is_valid()) {
		sky_contribution = p_value;
		get_environment()->set_ambient_light_sky_contribution(p_value);
		_update_sky_contribution();
	}
}

void Sky3D::set_ambient_energy(double p_value) {
	if (get_environment().is_valid()) {
		get_environment()->set_ambient_light_energy(p_value);
		_update_sky_contribution();
	}
}

double Sky3D::get_ambient_energy() const {
	return get_environment().is_valid() ? get_environment()->get_ambient_light_energy() : 1.0;
}

void Sky3D::set_night_ambient_boost(bool p_value) {
	night_ambient_boost = p_value;
	_update_sky_contribution();
}

void Sky3D::set_night_sky_contribution(double p_value) {
	night_sky_contribution = p_value;
	if (night_ambient_boost) {
		_update_sky_contribution();
	}
}

void Sky3D::set_auto_exposure(bool p_value) {
	if (get_camera_attributes().is_valid()) {
		get_camera_attributes()->set_auto_exposure_enabled(p_value);
	}
}

bool Sky3D::is_auto_exposure() const {
	return get_camera_attributes().is_valid() && get_camera_attributes()->is_auto_exposure_enabled();
}

void Sky3D::set_auto_exposure_scale(double p_value) {
	if (get_camera_attributes().is_valid()) {
		get_camera_attributes()->set_auto_exposure_scale(p_value);
	}
}

double Sky3D::get_auto_exposure_scale() const {
	return get_camera_attributes().is_valid() ? get_camera_attributes()->get_auto_exposure_scale() : 0.4;
}

void Sky3D::set_auto_exposure_speed(double p_value) {
	if (get_camera_attributes().is_valid()) {
		get_camera_attributes()->set_auto_exposure_speed(p_value);
	}
}

double Sky3D::get_auto_exposure_speed() const {
	return get_camera_attributes().is_valid() ? get_camera_attributes()->get_auto_exposure_speed() : 0.5;
}

void Sky3D::set_auto_exposure_min(double p_value) {
	if (CameraAttributesPractical *attributes = _get_practical_attributes()) {
		attributes->set_auto_exposure_min_sensitivity(p_value);
		if (p_value > get_auto_exposure_max()) {
			set_auto_exposure_max(p_value);
		}
	}
}

double Sky3D::get_auto_exposure_min() const {
	const CameraAttributesPractical *attributes = _get_practical_attributes();
	return attributes ? attributes->get_auto_exposure_min_sensitivity() : 0.0;
}

void Sky3D::set_auto_exposure_max(double p_value) {
	if (CameraAttributesPractical *attributes = _get_practical_attributes()) {
		attributes->set_auto_exposure_max_sensitivity(p_value);
		if (p_value < get_auto_exposure_min()) {
			set_auto_exposure_min(p_value);
		}
	}
}

double Sky3D::get_auto_exposure_max() const {
	const CameraAttributesPractical *attributes = _get_practical_attributes();
	return attributes ? attributes->get_auto_exposure_max_sensitivity() : 800.0;
}

///////////////////////////
// Reflections
///////////////////////////

void Sky3D::set_sky_process_mode(Sky::ProcessMode p_value) {
	sky_process_mode = p_value;
	if (get_environment().is_valid() && get_environment()->get_sky().is_valid()) {
		get_environment()->get_sky()->set_process_mode(p_value);
	}
}

void Sky3D::set_sky_radiance_size(Sky::RadianceSize p_value) {
	sky_radiance_size = p_value;
	if (get_environment().is_valid() && get_environment()->get_sky().is_valid()) {
		get_environment()->get_sky()->set_radiance_size(p_value);
	}
}

///////////////////////////
// Aliases of child properties
///////////////////////////

void Sky3D::set_current_time(double p_value) {
	if (TimeOfDay *tod = get_tod()) {
		tod->set_current_time(p_value);
	}
}

double Sky3D::get_current_time() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->get_current_time() : 8.0;
}

void Sky3D::set_minutes_per_day(double p_value) {
	if (TimeOfDay *tod = get_tod()) {
		tod->set_minutes_per_day(p_value);
	}
}

double Sky3D::get_minutes_per_day() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->get_minutes_per_day() : 15.0;
}

void Sky3D::set_update_interval(double p_value) {
	if (TimeOfDay *tod = get_tod()) {
		tod->set_update_interval(p_value);
	}
}

double Sky3D::get_update_interval() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->get_update_interval() : 0.016;
}

void Sky3D::set_skydome_energy(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_exposure(p_value);
	}
}

double Sky3D::get_skydome_energy() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_exposure() : 1.0;
}

void Sky3D::set_cloud_intensity(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_cumulus_intensity(p_value);
	}
}

double Sky3D::get_cloud_intensity() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_cumulus_intensity() : 0.6;
}

void Sky3D::set_sun_energy(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_sun_light_energy(p_value);
	}
}

double Sky3D::get_sun_energy() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_sun_light_energy() : 1.0;
}

void Sky3D::set_sun_shadow_opacity(double p_value) {
	if (DirectionalLight3D *sun = get_sun()) {
		sun->set_param(Light3D::PARAM_SHADOW_OPACITY, p_value);
	}
}

double Sky3D::get_sun_shadow_opacity() const {
	const DirectionalLight3D *sun = get_sun();
	return sun ? sun->get_param(Light3D::PARAM_SHADOW_OPACITY) : 1.0;
}

void Sky3D::set_moon_energy(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_moon_light_energy(p_value);
	}
}

double Sky3D::get_moon_energy() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_moon_light_energy() : 0.3;
}

void Sky3D::set_moon_shadow_opacity(double p_value) {
	if (DirectionalLight3D *moon = get_moon()) {
		moon->set_param(Light3D::PARAM_SHADOW_OPACITY, p_value);
	}
}

double Sky3D::get_moon_shadow_opacity() const {
	const DirectionalLight3D *moon = get_moon();
	return moon ? moon->get_param(Light3D::PARAM_SHADOW_OPACITY) : 1.0;
}

void Sky3D::set_wind_speed(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_wind_speed(p_value);
	}
}

double Sky3D::get_wind_speed() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_wind_speed() : 1.0;
}

void Sky3D::set_wind_direction(double p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_wind_direction(p_value);
	}
}

double Sky3D::get_wind_direction() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_wind_direction() : 0.0;
}

void Sky3D::set_editor_time_enabled(bool p_value) {
	if (TimeOfDay *tod = get_tod()) {
		tod->set_editor_time_enabled(p_value);
	}
}

bool Sky3D::is_editor_time_enabled() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->is_editor_time_enabled() : true;
}

void Sky3D::set_game_time_enabled(bool p_value) {
	if (TimeOfDay *tod = get_tod()) {
		tod->set_game_time_enabled(p_value);
	}
}

bool Sky3D::is_game_time_enabled() const {
	const TimeOfDay *tod = get_tod();
	return tod ? tod->is_game_time_enabled() : true;
}

void Sky3D::set_show_azimuthal_grid(bool p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_show_azimuthal_grid(p_value);
	}
}

bool Sky3D::is_show_azimuthal_grid() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_show_azimuthal_grid() : false;
}

void Sky3D::set_show_equatorial_grid(bool p_value) {
	if (SkyDome *sky = get_sky()) {
		sky->set_show_equatorial_grid(p_value);
	}
}

bool Sky3D::is_show_equatorial_grid() const {
	const SkyDome *sky = get_sky();
	return sky ? sky->get_show_equatorial_grid() : false;
}

///////////////////////////
// Setup
///////////////////////////

void Sky3D::_notification(int p_what) {
	switch (p_what) {
		// Must run before the children are ready, so that the aliases reach them.
		case NOTIFICATION_SCENE_INSTANTIATED:
			_initialize_nodes();
			break;
		case NOTIFICATION_ENTER_TREE:
			_initialize_nodes();
			_update_sky_contribution();
			break;
	}
}

DirectionalLight3D *Sky3D::_setup_light(const String &p_name) {
	if (has_node(p_name)) {
		return Object::cast_to<DirectionalLight3D>(get_node_or_null(p_name));
	}
	if (!is_inside_tree()) {
		return nullptr;
	}
	DirectionalLight3D *light = memnew(DirectionalLight3D);
	light->set_name(p_name);
	add_child(light, true);
	light->set_owner(get_tree()->get_edited_scene_root());
	light->set_shadow(true);
	return light;
}

void Sky3D::_initialize_nodes() {
	// Create default environment
	Ref<Environment> env = get_environment();
	if (env.is_null()) {
		env.instantiate();
		env->set_background(Environment::BG_SKY);
		env->set_ambient_source(Environment::AMBIENT_SOURCE_SKY);
		env->set_ambient_light_sky_contribution(0.7);
		env->set_ambient_light_energy(1.0);
		env->set_reflection_source(Environment::REFLECTION_SOURCE_SKY);
		env->set_tonemapper(Environment::TONE_MAPPER_ACES);
		env->set_tonemap_white(6.0);
		set_environment(env);
		emit_signal("environment_changed", env);
	}

	// Setup Sky material & Upgrade old
	Ref<Sky> sky_resource = env->get_sky();
	if (sky_resource.is_null() || Object::cast_to<PhysicalSkyMaterial>(sky_resource->get_material().ptr())) {
		sky_resource.instantiate();
		Ref<ShaderMaterial> material;
		material.instantiate();
		material->set_shader(ResourceLoader::get_singleton()->load(SKY_SHADER));
		sky_resource->set_material(material);
		env->set_sky(sky_resource);
	}
	sky_material = sky_resource->get_material();

	// How Godot regenerates the radiance cubemap
	sky_resource->set_process_mode(sky_process_mode);
	sky_resource->set_radiance_size(sky_radiance_size);

	// Create default camera attributes
	if (get_camera_attributes().is_null()) {
		Ref<CameraAttributesPractical> attributes;
		attributes.instantiate();
		set_camera_attributes(attributes);
	}

	// Assign children nodes, creating the missing ones once inside the tree.
	if (DirectionalLight3D *light = _setup_light("SunLight")) {
		sun_id = ObjectID(light->get_instance_id());
	}
	if (DirectionalLight3D *light = _setup_light("MoonLight")) {
		moon_id = ObjectID(light->get_instance_id());
	}

	if (has_node(NodePath("SkyDome"))) {
		if (SkyDome *sky = Object::cast_to<SkyDome>(get_node_or_null(NodePath("SkyDome")))) {
			sky_id = ObjectID(sky->get_instance_id());
			sky->set_environment(env);
		} else {
			ERR_PRINT("Sky3D: the SkyDome child is not a native SkyDome. Run Project > Tools > Sky3D: Migrate Scenes.");
		}
	} else if (is_inside_tree()) {
		SkyDome *sky = memnew(SkyDome);
		sky_id = ObjectID(sky->get_instance_id());
		sky->set_name("SkyDome");
		add_child(sky, true);
		sky->set_owner(get_tree()->get_edited_scene_root());
		sky->set_sun_light_path(NodePath("../SunLight"));
		sky->set_moon_light_path(NodePath("../MoonLight"));
		sky->set_environment(env);
	}

	if (has_node(NodePath("TimeOfDay"))) {
		if (TimeOfDay *tod = Object::cast_to<TimeOfDay>(get_node_or_null(NodePath("TimeOfDay")))) {
			tod_id = ObjectID(tod->get_instance_id());
		} else {
			ERR_PRINT("Sky3D: the TimeOfDay child is not a native TimeOfDay. Run Project > Tools > Sky3D: Migrate Scenes.");
		}
	} else if (is_inside_tree()) {
		TimeOfDay *tod = memnew(TimeOfDay);
		tod_id = ObjectID(tod->get_instance_id());
		tod->set_name("TimeOfDay");
		add_child(tod, true);
		tod->set_owner(get_tree()->get_edited_scene_root());
		tod->set_dome_path(NodePath("../SkyDome"));
	}

	if (SkyDome *sky = get_sky()) {
		const Callable callable(this, "_start_sky_contrib_tween");
		if (!sky->is_connected("day_night_changed", callable)) {
			sky->connect("day_night_changed", callable);
		}
	}

	// Re-apply only the state that the dome does not persist
	set_sky_enabled(sky_enabled);
	set_sun_enabled(is_sun_enabled());
	set_moon_enabled(is_moon_enabled());
	set_stars_enabled(is_stars_enabled());
	set_detailed_reflections(is_detailed_reflections());
}

void Sky3D::_validate_property(PropertyInfo &p_property) const {
	// Godot 4.8+ assigns a blank Environment to new nodes, which prevents _initialize_nodes() from creating ours
	if (p_property.name == StringName("environment")) {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT;
	}
}

// Object::set() asks the extension before the inherited property, so this intercepts WorldEnvironment.environment.
bool Sky3D::_set(const StringName &p_name, const Variant &p_value) {
	if (p_name != StringName("environment")) {
		return false;
	}
	const Ref<Environment> env = p_value;
	// May run before _initialize_nodes() finds the SkyDome, which then picks up the environment
	if (SkyDome *sky = get_sky()) {
		sky->set_environment(env);
	}
	set_environment(env);
	emit_signal("environment_changed", env);
	return true;
}

///////////////////////////
// Bindings
///////////////////////////

void Sky3D::_bind_methods() {
	ADD_SIGNAL(MethodInfo("environment_changed", PropertyInfo(Variant::OBJECT, "environment", PROPERTY_HINT_RESOURCE_TYPE, "Environment")));

	ClassDB::bind_method(D_METHOD("_start_sky_contrib_tween", "daytime"), &Sky3D::_start_sky_contrib_tween);
	ClassDB::bind_method(D_METHOD("hide_sky"), &Sky3D::hide_sky);
	ClassDB::bind_method(D_METHOD("show_sky"), &Sky3D::show_sky);
	ClassDB::bind_method(D_METHOD("is_day"), &Sky3D::is_day);
	ClassDB::bind_method(D_METHOD("is_night"), &Sky3D::is_night);
	ClassDB::bind_method(D_METHOD("pause"), &Sky3D::pause);
	ClassDB::bind_method(D_METHOD("resume"), &Sky3D::resume);

	ClassDB::bind_method(D_METHOD("get_sun"), &Sky3D::get_sun);
	ClassDB::bind_method(D_METHOD("get_moon"), &Sky3D::get_moon);
	ClassDB::bind_method(D_METHOD("get_tod"), &Sky3D::get_tod);
	ClassDB::bind_method(D_METHOD("get_sky"), &Sky3D::get_sky);
	ClassDB::bind_method(D_METHOD("get_sky_material"), &Sky3D::get_sky_material);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sun", PROPERTY_HINT_NODE_TYPE, "DirectionalLight3D", PROPERTY_USAGE_NONE), "", "get_sun");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "moon", PROPERTY_HINT_NODE_TYPE, "DirectionalLight3D", PROPERTY_USAGE_NONE), "", "get_moon");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "tod", PROPERTY_HINT_NODE_TYPE, "TimeOfDay", PROPERTY_USAGE_NONE), "", "get_tod");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sky", PROPERTY_HINT_NODE_TYPE, "SkyDome", PROPERTY_USAGE_NONE), "", "get_sky");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "sky_material", PROPERTY_HINT_RESOURCE_TYPE, "ShaderMaterial", PROPERTY_USAGE_NONE), "", "get_sky_material");

	const uint32_t read_only = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;

	ClassDB::bind_method(D_METHOD("get_version"), &Sky3D::get_version);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "version", PROPERTY_HINT_NONE, "", read_only), "", "get_version");
	ClassDB::bind_method(D_METHOD("set_sky3d_enabled", "value"), &Sky3D::set_sky3d_enabled);
	ClassDB::bind_method(D_METHOD("is_sky3d_enabled"), &Sky3D::is_sky3d_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sky3d_enabled"), "set_sky3d_enabled", "is_sky3d_enabled");

	ADD_GROUP("Visibility", "");
	ClassDB::bind_method(D_METHOD("set_sky_enabled", "value"), &Sky3D::set_sky_enabled);
	ClassDB::bind_method(D_METHOD("is_sky_enabled"), &Sky3D::is_sky_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sky_enabled"), "set_sky_enabled", "is_sky_enabled");
	ClassDB::bind_method(D_METHOD("set_clouds_enabled", "value"), &Sky3D::set_clouds_enabled);
	ClassDB::bind_method(D_METHOD("is_clouds_enabled"), &Sky3D::is_clouds_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clouds_enabled"), "set_clouds_enabled", "is_clouds_enabled");
	ClassDB::bind_method(D_METHOD("set_fog_enabled", "value"), &Sky3D::set_fog_enabled);
	ClassDB::bind_method(D_METHOD("is_fog_enabled"), &Sky3D::is_fog_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fog_enabled"), "set_fog_enabled", "is_fog_enabled");
	ClassDB::bind_method(D_METHOD("set_sun_enabled", "value"), &Sky3D::set_sun_enabled);
	ClassDB::bind_method(D_METHOD("is_sun_enabled"), &Sky3D::is_sun_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sun_enabled"), "set_sun_enabled", "is_sun_enabled");
	ClassDB::bind_method(D_METHOD("set_moon_enabled", "value"), &Sky3D::set_moon_enabled);
	ClassDB::bind_method(D_METHOD("is_moon_enabled"), &Sky3D::is_moon_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "moon_enabled"), "set_moon_enabled", "is_moon_enabled");
	ClassDB::bind_method(D_METHOD("set_stars_enabled", "value"), &Sky3D::set_stars_enabled);
	ClassDB::bind_method(D_METHOD("is_stars_enabled"), &Sky3D::is_stars_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stars_enabled"), "set_stars_enabled", "is_stars_enabled");

	ADD_GROUP("Time", "");
	ClassDB::bind_method(D_METHOD("set_editor_time_enabled", "value"), &Sky3D::set_editor_time_enabled);
	ClassDB::bind_method(D_METHOD("is_editor_time_enabled"), &Sky3D::is_editor_time_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_time_enabled"), "set_editor_time_enabled", "is_editor_time_enabled");
	ClassDB::bind_method(D_METHOD("set_game_time_enabled", "value"), &Sky3D::set_game_time_enabled);
	ClassDB::bind_method(D_METHOD("is_game_time_enabled"), &Sky3D::is_game_time_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "game_time_enabled"), "set_game_time_enabled", "is_game_time_enabled");
	ClassDB::bind_method(D_METHOD("get_game_date"), &Sky3D::get_game_date);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "game_date", PROPERTY_HINT_NONE, "", read_only), "", "get_game_date");
	ClassDB::bind_method(D_METHOD("get_game_time"), &Sky3D::get_game_time);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "game_time", PROPERTY_HINT_NONE, "", read_only), "", "get_game_time");
	ClassDB::bind_method(D_METHOD("set_current_time", "value"), &Sky3D::set_current_time);
	ClassDB::bind_method(D_METHOD("get_current_time"), &Sky3D::get_current_time);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "current_time", PROPERTY_HINT_RANGE, "0.0,23.9998,0.01"), "set_current_time", "get_current_time");
	ClassDB::bind_method(D_METHOD("set_minutes_per_day", "value"), &Sky3D::set_minutes_per_day);
	ClassDB::bind_method(D_METHOD("get_minutes_per_day"), &Sky3D::get_minutes_per_day);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "minutes_per_day", PROPERTY_HINT_RANGE, "-1440,1440,0.1"), "set_minutes_per_day", "get_minutes_per_day");
	ClassDB::bind_method(D_METHOD("set_update_interval", "value"), &Sky3D::set_update_interval);
	ClassDB::bind_method(D_METHOD("get_update_interval"), &Sky3D::get_update_interval);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0.016,10.0"), "set_update_interval", "get_update_interval");

	ADD_GROUP("Lighting", "");
	ClassDB::bind_method(D_METHOD("set_camera_exposure", "value"), &Sky3D::set_camera_exposure);
	ClassDB::bind_method(D_METHOD("get_camera_exposure"), &Sky3D::get_camera_exposure);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "camera_exposure", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_camera_exposure", "get_camera_exposure");
	ClassDB::bind_method(D_METHOD("set_tonemap_exposure", "value"), &Sky3D::set_tonemap_exposure);
	ClassDB::bind_method(D_METHOD("get_tonemap_exposure"), &Sky3D::get_tonemap_exposure);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tonemap_exposure", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_tonemap_exposure", "get_tonemap_exposure");
	ClassDB::bind_method(D_METHOD("set_skydome_energy", "value"), &Sky3D::set_skydome_energy);
	ClassDB::bind_method(D_METHOD("get_skydome_energy"), &Sky3D::get_skydome_energy);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "skydome_energy", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_skydome_energy", "get_skydome_energy");
	ClassDB::bind_method(D_METHOD("set_cloud_intensity", "value"), &Sky3D::set_cloud_intensity);
	ClassDB::bind_method(D_METHOD("get_cloud_intensity"), &Sky3D::get_cloud_intensity);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cloud_intensity", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_cloud_intensity", "get_cloud_intensity");
	ClassDB::bind_method(D_METHOD("set_sun_energy", "value"), &Sky3D::set_sun_energy);
	ClassDB::bind_method(D_METHOD("get_sun_energy"), &Sky3D::get_sun_energy);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_energy", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_sun_energy", "get_sun_energy");
	ClassDB::bind_method(D_METHOD("set_sun_shadow_opacity", "value"), &Sky3D::set_sun_shadow_opacity);
	ClassDB::bind_method(D_METHOD("get_sun_shadow_opacity"), &Sky3D::get_sun_shadow_opacity);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sun_shadow_opacity", PROPERTY_HINT_RANGE, "0,1,0.005"), "set_sun_shadow_opacity", "get_sun_shadow_opacity");
	ClassDB::bind_method(D_METHOD("set_sky_contribution", "value"), &Sky3D::set_sky_contribution);
	ClassDB::bind_method(D_METHOD("get_sky_contribution"), &Sky3D::get_sky_contribution);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sky_contribution", PROPERTY_HINT_RANGE, "0,1,0.005"), "set_sky_contribution", "get_sky_contribution");
	ClassDB::bind_method(D_METHOD("set_ambient_energy", "value"), &Sky3D::set_ambient_energy);
	ClassDB::bind_method(D_METHOD("get_ambient_energy"), &Sky3D::get_ambient_energy);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient_energy", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_ambient_energy", "get_ambient_energy");

	ADD_SUBGROUP("Night", "");
	ClassDB::bind_method(D_METHOD("set_moon_energy", "value"), &Sky3D::set_moon_energy);
	ClassDB::bind_method(D_METHOD("get_moon_energy"), &Sky3D::get_moon_energy);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_energy", PROPERTY_HINT_RANGE, "0,16,0.005"), "set_moon_energy", "get_moon_energy");
	ClassDB::bind_method(D_METHOD("set_moon_shadow_opacity", "value"), &Sky3D::set_moon_shadow_opacity);
	ClassDB::bind_method(D_METHOD("get_moon_shadow_opacity"), &Sky3D::get_moon_shadow_opacity);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moon_shadow_opacity", PROPERTY_HINT_RANGE, "0,1,0.005"), "set_moon_shadow_opacity", "get_moon_shadow_opacity");
	ClassDB::bind_method(D_METHOD("set_night_ambient_boost", "value"), &Sky3D::set_night_ambient_boost);
	ClassDB::bind_method(D_METHOD("is_night_ambient_boost"), &Sky3D::is_night_ambient_boost);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "night_ambient_boost"), "set_night_ambient_boost", "is_night_ambient_boost");
	ClassDB::bind_method(D_METHOD("set_night_sky_contribution", "value"), &Sky3D::set_night_sky_contribution);
	ClassDB::bind_method(D_METHOD("get_night_sky_contribution"), &Sky3D::get_night_sky_contribution);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "night_sky_contribution", PROPERTY_HINT_RANGE, "0,1,0.005"), "set_night_sky_contribution", "get_night_sky_contribution");
	ClassDB::bind_method(D_METHOD("set_contribution_tween_time", "value"), &Sky3D::set_contribution_tween_time);
	ClassDB::bind_method(D_METHOD("get_contribution_tween_time"), &Sky3D::get_contribution_tween_time);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "contribution_tween_time", PROPERTY_HINT_RANGE, "0,30,0.05"), "set_contribution_tween_time", "get_contribution_tween_time");

	ADD_SUBGROUP("Auto Exposure", "");
	ClassDB::bind_method(D_METHOD("set_auto_exposure", "value"), &Sky3D::set_auto_exposure);
	ClassDB::bind_method(D_METHOD("is_auto_exposure"), &Sky3D::is_auto_exposure);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_exposure"), "set_auto_exposure", "is_auto_exposure");
	ClassDB::bind_method(D_METHOD("set_auto_exposure_scale", "value"), &Sky3D::set_auto_exposure_scale);
	ClassDB::bind_method(D_METHOD("get_auto_exposure_scale"), &Sky3D::get_auto_exposure_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_exposure_scale", PROPERTY_HINT_RANGE, "0.01,16,0.005"), "set_auto_exposure_scale", "get_auto_exposure_scale");
	ClassDB::bind_method(D_METHOD("set_auto_exposure_min", "value"), &Sky3D::set_auto_exposure_min);
	ClassDB::bind_method(D_METHOD("get_auto_exposure_min"), &Sky3D::get_auto_exposure_min);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_exposure_min", PROPERTY_HINT_RANGE, "0,1600,0.5"), "set_auto_exposure_min", "get_auto_exposure_min");
	ClassDB::bind_method(D_METHOD("set_auto_exposure_max", "value"), &Sky3D::set_auto_exposure_max);
	ClassDB::bind_method(D_METHOD("get_auto_exposure_max"), &Sky3D::get_auto_exposure_max);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_exposure_max", PROPERTY_HINT_RANGE, "30,64000,0.5"), "set_auto_exposure_max", "get_auto_exposure_max");
	ClassDB::bind_method(D_METHOD("set_auto_exposure_speed", "value"), &Sky3D::set_auto_exposure_speed);
	ClassDB::bind_method(D_METHOD("get_auto_exposure_speed"), &Sky3D::get_auto_exposure_speed);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "auto_exposure_speed", PROPERTY_HINT_RANGE, "0.1,64,0.1"), "set_auto_exposure_speed", "get_auto_exposure_speed");

	ADD_GROUP("Weather", "");
	ClassDB::bind_method(D_METHOD("set_wind_speed", "value"), &Sky3D::set_wind_speed);
	ClassDB::bind_method(D_METHOD("get_wind_speed"), &Sky3D::get_wind_speed);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_speed", PROPERTY_HINT_RANGE, "0,120,0.1,or_greater,or_less,suffix:m/s"), "set_wind_speed", "get_wind_speed");
	ClassDB::bind_method(D_METHOD("set_wind_direction", "value"), &Sky3D::set_wind_direction);
	ClassDB::bind_method(D_METHOD("get_wind_direction"), &Sky3D::get_wind_direction);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_direction", PROPERTY_HINT_RANGE, "-180,180,0.1,radians_as_degrees"), "set_wind_direction", "get_wind_direction");

	ADD_GROUP("Reflections", "");
	ClassDB::bind_method(D_METHOD("set_sky_process_mode", "value"), &Sky3D::set_sky_process_mode);
	ClassDB::bind_method(D_METHOD("get_sky_process_mode"), &Sky3D::get_sky_process_mode);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sky_process_mode", PROPERTY_HINT_ENUM, "Automatic,Quality,Incremental,Realtime"), "set_sky_process_mode", "get_sky_process_mode");
	ClassDB::bind_method(D_METHOD("set_sky_radiance_size", "value"), &Sky3D::set_sky_radiance_size);
	ClassDB::bind_method(D_METHOD("get_sky_radiance_size"), &Sky3D::get_sky_radiance_size);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sky_radiance_size", PROPERTY_HINT_ENUM, "32,64,128,256,512,1024,2048"), "set_sky_radiance_size", "get_sky_radiance_size");
	ClassDB::bind_method(D_METHOD("set_detailed_reflections", "value"), &Sky3D::set_detailed_reflections);
	ClassDB::bind_method(D_METHOD("is_detailed_reflections"), &Sky3D::is_detailed_reflections);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "detailed_reflections"), "set_detailed_reflections", "is_detailed_reflections");

	ADD_GROUP("Overlays", "");
	ClassDB::bind_method(D_METHOD("set_show_azimuthal_grid", "value"), &Sky3D::set_show_azimuthal_grid);
	ClassDB::bind_method(D_METHOD("is_show_azimuthal_grid"), &Sky3D::is_show_azimuthal_grid);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_azimuthal_grid"), "set_show_azimuthal_grid", "is_show_azimuthal_grid");
	ClassDB::bind_method(D_METHOD("set_show_equatorial_grid", "value"), &Sky3D::set_show_equatorial_grid);
	ClassDB::bind_method(D_METHOD("is_show_equatorial_grid"), &Sky3D::is_show_equatorial_grid);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_equatorial_grid"), "set_show_equatorial_grid", "is_show_equatorial_grid");
}

} // namespace godot
