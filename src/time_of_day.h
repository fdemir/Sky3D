// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#pragma once

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/binder_common.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace godot {

class SkyDome;
class Timer;

// Tracks the progress of time and computes the positions of the sun, moon and stars.
class TimeOfDay : public Node {
	GDCLASS(TimeOfDay, Node)

public:
	enum CelestialMode {
		SIMPLE,
		REALISTIC,
	};

	static constexpr int HOURS_PER_DAY = 24;

private:
	// Orbital elements in degrees, except the semi-major axis and the eccentricity.
	// See: https://stjarnhimlen.se/comp/ppcomp.html#4
	struct OrbitalElements {
		double N = 0.0; // Longitude of the ascending node.
		double i = 0.0; // Inclination to the ecliptic.
		double w = 0.0; // Argument of perihelion.
		double a = 0.0; // Semi-major axis, or mean distance from sun.
		double e = 0.0; // Eccentricity.
		double M = 0.0; // Mean anomaly.

		static OrbitalElements sun(double p_time_scale);
		static OrbitalElements moon(double p_time_scale);
	};

	// Terms shared by the sun and moon calculations, evaluated once per update.
	struct FrameTerms {
		double time_scale = 0.0;
		double oblecl_sin = 0.0;
		double oblecl_cos = 0.0;
		double lat_sin = 0.0;
		double lat_cos = 0.0;
	};

	ObjectID _update_timer_id;
	ObjectID _sky_dome_id;
	uint64_t _last_update = 0;
	uint64_t _update_count = 0;
	int64_t _previous_minute = -1;
	int64_t _previous_hour = -1;

	bool editor_time_enabled = true;
	bool game_time_enabled = true;
	NodePath dome_path;
	double minutes_per_day = 15.0;
	double update_interval = 0.016;

	bool system_sync = false;
	double current_time = 8.0;
	int64_t day = 1;
	int64_t month = 1;
	int64_t year = 2026;

	CelestialMode celestials_calculations = REALISTIC;
	double latitude;
	double longitude;
	double utc = 7.0;
	bool compute_moon_coords = true;
	bool compute_deep_space_coords = true;
	Vector2 moon_coords_offset;

	// x is the azimuth, y the altitude.
	Vector2 _sun_coords;
	Vector2 _moon_coords;
	double _sideral_time = 0.0;

	Timer *_get_update_timer() const;
	void _initialize();
	void _on_timeout();
	void _progress_time(double p_delta);
	void _update_time_from_os();

	double _get_time_scale() const;
	void _update_celestial_coords();
	void _compute_simple_sun_coords();
	void _compute_simple_moon_coords();
	void _compute_realistic_sun_coords(const FrameTerms &p_terms);
	void _compute_realistic_moon_coords(const FrameTerms &p_terms);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	TimeOfDay();

	void pause();
	void resume();

	void set_editor_time_enabled(bool p_enabled);
	bool is_editor_time_enabled() const { return editor_time_enabled; }
	void set_game_time_enabled(bool p_enabled);
	bool is_game_time_enabled() const { return game_time_enabled; }
	void set_dome_path(const NodePath &p_path);
	NodePath get_dome_path() const { return dome_path; }
	void set_minutes_per_day(double p_minutes) { minutes_per_day = p_minutes; }
	double get_minutes_per_day() const { return minutes_per_day; }
	void set_update_interval(double p_interval);
	double get_update_interval() const { return update_interval; }

	void set_system_sync(bool p_enabled) { system_sync = p_enabled; }
	bool is_system_sync() const { return system_sync; }
	String get_game_date() const;
	String get_game_time() const;
	void set_current_time(double p_time);
	double get_current_time() const { return current_time; }
	void set_day(int64_t p_day);
	int64_t get_day() const { return day; }
	void set_month(int64_t p_month);
	int64_t get_month() const { return month; }
	void set_year(int64_t p_year);
	int64_t get_year() const { return year; }

	bool is_leap_year() const;
	int64_t max_days_per_month() const;
	void set_time(int64_t p_hour, int64_t p_minute, int64_t p_second);
	void set_from_datetime_dict(const Dictionary &p_datetime);
	Dictionary get_datetime_dict() const;
	void set_from_unix_timestamp(int64_t p_timestamp);
	int64_t get_unix_timestamp() const;

	void set_celestials_calculations(CelestialMode p_mode);
	CelestialMode get_celestials_calculations() const { return celestials_calculations; }
	void set_latitude(double p_latitude);
	double get_latitude() const { return latitude; }
	void set_longitude(double p_longitude);
	double get_longitude() const { return longitude; }
	void set_utc(double p_utc);
	double get_utc() const { return utc; }
	void set_compute_moon_coords(bool p_enabled);
	bool is_compute_moon_coords() const { return compute_moon_coords; }
	void set_compute_deep_space_coords(bool p_enabled);
	bool is_compute_deep_space_coords() const { return compute_deep_space_coords; }
	void set_moon_coords_offset(const Vector2 &p_offset);
	Vector2 get_moon_coords_offset() const { return moon_coords_offset; }
	double get_current_time_utc0() const { return current_time - utc; }
};

} // namespace godot

VARIANT_ENUM_CAST(TimeOfDay::CelestialMode);
