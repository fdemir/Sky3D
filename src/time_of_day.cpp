// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#include "time_of_day.h"

#include "sky_dome.h"
#include "sky_math.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/timer.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>

namespace godot {

namespace {

constexpr double RADIANS_PER_HOUR = sky3d::PI / 12.0;

int64_t floor_to_int(double p_value) {
	return int64_t(std::floor(p_value));
}

int64_t minute_of(double p_time) {
	return floor_to_int(std::fmod(p_time, 1.0) * 60.0);
}

int64_t second_of(double p_time) {
	return floor_to_int(std::fmod(p_time * 60.0, 1.0) * 60.0);
}

} // namespace

TimeOfDay::TimeOfDay() {
	latitude = Math::deg_to_rad(16.0);
	longitude = Math::deg_to_rad(108.0);
}

void TimeOfDay::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		_initialize();
	}
}

void TimeOfDay::_initialize() {
	set_dome_path(dome_path);

	_previous_minute = minute_of(current_time);
	_previous_hour = floor_to_int(current_time);

	Timer *timer = memnew(Timer);
	timer->set_name("Timer");
	add_child(timer);
	_update_timer_id = ObjectID(timer->get_instance_id());
	timer->connect("timeout", callable_mp(this, &TimeOfDay::_on_timeout));
	timer->set_wait_time(update_interval);
	resume();
}

Timer *TimeOfDay::_get_update_timer() const {
	return _update_timer_id.is_valid() ? Object::cast_to<Timer>(ObjectDB::get_instance(_update_timer_id)) : nullptr;
}

void TimeOfDay::_on_timeout() {
	const uint64_t previous_count = _update_count;
	if (system_sync) {
		_update_time_from_os();
	} else {
		_progress_time(0.001 * double(Time::get_singleton()->get_ticks_msec() - _last_update));
	}
	// The setters update the sky whenever they change something, so don't repeat it here.
	if (_update_count == previous_count) {
		_update_celestial_coords();
	}
	_last_update = Time::get_singleton()->get_ticks_msec();
}

void TimeOfDay::pause() {
	if (Timer *timer = _get_update_timer()) {
		timer->stop();
	}
}

void TimeOfDay::resume() {
	Timer *timer = _get_update_timer();
	if (!timer) {
		return;
	}
	// Assume resuming from a pause, so timer only gets one tick
	_last_update = Time::get_singleton()->get_ticks_msec() - uint64_t(update_interval * 1000.0);
	if (Engine::get_singleton()->is_editor_hint() ? editor_time_enabled : game_time_enabled) {
		timer->start();
	}
}

/////////////////////
// General
/////////////////////

void TimeOfDay::set_editor_time_enabled(bool p_enabled) {
	editor_time_enabled = p_enabled;
	if (Engine::get_singleton()->is_editor_hint()) {
		if (editor_time_enabled) {
			resume();
		} else {
			pause();
		}
	}
}

void TimeOfDay::set_game_time_enabled(bool p_enabled) {
	game_time_enabled = p_enabled;
	if (!Engine::get_singleton()->is_editor_hint()) {
		if (game_time_enabled) {
			resume();
		} else {
			pause();
		}
	}
}

void TimeOfDay::set_dome_path(const NodePath &p_path) {
	dome_path = p_path;
	if (!dome_path.is_empty()) {
		SkyDome *dome = Object::cast_to<SkyDome>(get_node_or_null(dome_path));
		_sky_dome_id = dome ? ObjectID(dome->get_instance_id()) : ObjectID();
	}
	_update_celestial_coords();
}

void TimeOfDay::set_update_interval(double p_interval) {
	update_interval = CLAMP(p_interval, 0.016, 10.0);
	if (Timer *timer = _get_update_timer()) {
		timer->set_wait_time(update_interval);
	}
	resume();
}

/////////////////////
// DateTime
/////////////////////

String TimeOfDay::get_game_date() const {
	return vformat("%04d-%02d-%02d", year, month, day);
}

String TimeOfDay::get_game_time() const {
	return vformat("%02d:%02d:%02d", floor_to_int(current_time), minute_of(current_time), second_of(current_time));
}

void TimeOfDay::set_current_time(double p_time) {
	if (current_time == p_time) {
		return;
	}
	current_time = p_time;
	while (current_time > 23.9999) {
		current_time -= 24.0;
		set_day(day + 1);
	}
	while (current_time < 0.0) {
		current_time += 24.0;
		set_day(day - 1);
	}
	emit_signal("time_changed", current_time);

	const int64_t new_hour = floor_to_int(current_time);
	const int64_t new_minute = minute_of(current_time);

	if (new_hour != _previous_hour) {
		_previous_hour = new_hour;
		emit_signal("hour_changed", new_hour);
	}
	if (new_minute != _previous_minute) {
		_previous_minute = new_minute;
		emit_signal("minute_changed", new_minute);
	}
	_update_celestial_coords();
}

void TimeOfDay::set_day(int64_t p_day) {
	if (day == p_day) {
		return;
	}
	day = p_day;
	while (day > max_days_per_month()) {
		day -= max_days_per_month();
		set_month(month + 1);
	}
	while (day < 1) {
		set_month(month - 1);
		day += max_days_per_month();
	}
	emit_signal("day_changed", day);
	_update_celestial_coords();
}

void TimeOfDay::set_month(int64_t p_month) {
	if (month == p_month) {
		return;
	}
	month = p_month;
	while (month > 12) {
		month -= 12;
		set_year(year + 1);
	}
	while (month < 1) {
		month += 12;
		set_year(year - 1);
	}
	emit_signal("month_changed", month);
	_update_celestial_coords();
}

void TimeOfDay::set_year(int64_t p_year) {
	if (year == p_year) {
		return;
	}
	year = p_year;
	emit_signal("year_changed", year);
	_update_celestial_coords();
}

bool TimeOfDay::is_leap_year() const {
	return ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
}

int64_t TimeOfDay::max_days_per_month() const {
	switch (month) {
		case 1:
		case 3:
		case 5:
		case 7:
		case 8:
		case 10:
		case 12:
			return 31;
		case 2:
			return is_leap_year() ? 29 : 28;
		default:
			return 30;
	}
}

void TimeOfDay::set_time(int64_t p_hour, int64_t p_minute, int64_t p_second) {
	set_current_time(double(p_hour) + double(p_minute) / 60.0 + double(p_second) / 3600.0);
}

void TimeOfDay::set_from_datetime_dict(const Dictionary &p_datetime) {
	set_year(p_datetime["year"]);
	set_month(p_datetime["month"]);
	set_day(p_datetime["day"]);
	set_time(p_datetime["hour"], p_datetime["minute"], p_datetime["second"]);
}

Dictionary TimeOfDay::get_datetime_dict() const {
	Dictionary datetime;
	datetime["year"] = year;
	datetime["month"] = month;
	datetime["day"] = day;
	// These are floats, as they always have been.
	datetime["hour"] = double(floor_to_int(current_time));
	datetime["minute"] = double(minute_of(current_time));
	datetime["second"] = double(second_of(current_time));
	return datetime;
}

void TimeOfDay::set_from_unix_timestamp(int64_t p_timestamp) {
	set_from_datetime_dict(Time::get_singleton()->get_datetime_dict_from_unix_time(p_timestamp));
}

int64_t TimeOfDay::get_unix_timestamp() const {
	return Time::get_singleton()->get_unix_time_from_datetime_dict(get_datetime_dict());
}

void TimeOfDay::_progress_time(double p_delta) {
	const double hours_per_real_second = Math::is_zero_approx(minutes_per_day) ? 0.0 : HOURS_PER_DAY / (minutes_per_day * 60.0);
	set_current_time(current_time + p_delta * hours_per_real_second);
}

void TimeOfDay::_update_time_from_os() {
	const Dictionary now = Time::get_singleton()->get_datetime_dict_from_system();
	set_time(now["hour"], now["minute"], now["second"]);
	set_day(now["day"]);
	set_month(now["month"]);
	set_year(now["year"]);
}

/////////////////////
// Planetary
/////////////////////

TimeOfDay::OrbitalElements TimeOfDay::OrbitalElements::sun(double p_time_scale) {
	OrbitalElements o;
	o.w = 282.9404 + 4.70935e-5 * p_time_scale;
	o.e = 0.016709 - 1.151e-9 * p_time_scale;
	o.M = sky3d::rev(356.0470 + 0.9856002585 * p_time_scale);
	return o;
}

TimeOfDay::OrbitalElements TimeOfDay::OrbitalElements::moon(double p_time_scale) {
	OrbitalElements o;
	o.N = sky3d::rev(125.1228 - 0.0529538083 * p_time_scale);
	o.i = 5.1454;
	o.w = sky3d::rev(318.0634 + 0.1643573223 * p_time_scale);
	o.a = 60.2666;
	o.e = 0.054900;
	o.M = sky3d::rev(115.3654 + 13.0649929509 * p_time_scale);
	return o;
}

void TimeOfDay::set_celestials_calculations(CelestialMode p_mode) {
	celestials_calculations = p_mode;
	_update_celestial_coords();
	notify_property_list_changed();
}

void TimeOfDay::set_latitude(double p_latitude) {
	latitude = p_latitude;
	_update_celestial_coords();
}

void TimeOfDay::set_longitude(double p_longitude) {
	longitude = p_longitude;
	_update_celestial_coords();
}

void TimeOfDay::set_utc(double p_utc) {
	utc = p_utc;
	_update_celestial_coords();
}

void TimeOfDay::set_compute_moon_coords(bool p_enabled) {
	compute_moon_coords = p_enabled;
	_update_celestial_coords();
	notify_property_list_changed();
}

void TimeOfDay::set_compute_deep_space_coords(bool p_enabled) {
	compute_deep_space_coords = p_enabled;
	_update_celestial_coords();
}

void TimeOfDay::set_moon_coords_offset(const Vector2 &p_offset) {
	moon_coords_offset = p_offset;
	_update_celestial_coords();
}

double TimeOfDay::_get_time_scale() const {
	// All divisions must be integer divisions, see: https://stjarnhimlen.se/comp/ppcomp.html#3
	const int64_t leap_term = 7 * (year + (month + 9) / 12) / 4;
	const int64_t century_term = 3 * ((year + (month - 9) / 7) / 100 + 1) / 4;
	const int64_t month_term = 275 * month / 9;
	const int64_t time_scale = 367 * year - leap_term - century_term + month_term + day - 730515;
	return double(time_scale) + current_time / 24.0;
}

void TimeOfDay::_update_celestial_coords() {
	_update_count++;
	SkyDome *dome = _sky_dome_id.is_valid() ? Object::cast_to<SkyDome>(ObjectDB::get_instance(_sky_dome_id)) : nullptr;
	if (!dome) {
		return;
	}

	FrameTerms terms;
	terms.lat_sin = std::sin(latitude);
	terms.lat_cos = std::cos(latitude);

	SkyDome::Celestials c = {};
	c.has_moon = compute_moon_coords;
	c.has_star_tilt = compute_deep_space_coords;

	switch (celestials_calculations) {
		case SIMPLE: {
			_compute_simple_sun_coords();
			c.sun_altitude = _sun_coords.y;
			c.sun_azimuth = _sun_coords.x;
			if (compute_moon_coords) {
				_compute_simple_moon_coords();
				c.moon_altitude = _moon_coords.y;
				c.moon_azimuth = _moon_coords.x;
			}
			// Celestial North Pole (SIMPLE convention: +Z = north)
			c.north_pole = Vector3(0.0, terms.lat_sin, terms.lat_cos);
			c.star_tilt = sky3d::HALF_PI - latitude;
		} break;

		case REALISTIC: {
			terms.time_scale = _get_time_scale();
			// Obliquity of the ecliptic, i.e. the "tilt" of the Earth's axis of rotation
			// (currently 23.4 degrees and slowly decreasing).
			// See: https://stjarnhimlen.se/comp/ppcomp.html#4
			const double oblecl = Math::deg_to_rad(23.4393 - 3.563e-7 * terms.time_scale);
			terms.oblecl_sin = std::sin(oblecl);
			terms.oblecl_cos = std::cos(oblecl);

			_compute_realistic_sun_coords(terms);
			c.sun_altitude = -_sun_coords.y;
			c.sun_azimuth = -_sun_coords.x;
			if (compute_moon_coords) {
				_compute_realistic_moon_coords(terms);
				c.moon_altitude = -_moon_coords.y;
				c.moon_azimuth = -_moon_coords.x;
			}
			// Celestial North Pole (REALISTIC convention: -Z = north)
			c.north_pole = Vector3(0.0, terms.lat_sin, -terms.lat_cos);
			c.star_tilt = latitude - sky3d::HALF_PI;
			c.has_star_rotation = compute_deep_space_coords;
			c.star_rotation = -_sideral_time;
		} break;

		default: // Out of range value set from a script, leave the sky alone
			return;
	}
	dome->set_celestials(c);
}

void TimeOfDay::_compute_simple_sun_coords() {
	// PI/12.0 radians = 15 degrees => 1 hour is 15 degrees of rotation
	const double altitude = get_current_time_utc0() * RADIANS_PER_HOUR + longitude;
	_sun_coords.y = sky3d::PI - altitude;
	_sun_coords.x = latitude;
}

void TimeOfDay::_compute_simple_moon_coords() {
	_moon_coords.y = (sky3d::PI - double(_sun_coords.y)) + double(moon_coords_offset.y);
	_moon_coords.x = (sky3d::PI + double(_sun_coords.x)) + double(moon_coords_offset.x);
}

void TimeOfDay::_compute_realistic_sun_coords(const FrameTerms &p_terms) {
	const OrbitalElements o = OrbitalElements::sun(p_terms.time_scale);

	// Mean anomaly in radians
	const double m_rad = Math::deg_to_rad(o.M);

	// Eccentric Anomaly
	const double e_rad = Math::deg_to_rad(o.M + Math::rad_to_deg(o.e * std::sin(m_rad) * (1.0 + o.e * std::cos(m_rad))));

	// Rectangular coordinates of the sun in the plane of the ecliptic
	const double xv = std::cos(e_rad) - o.e;
	const double yv = std::sin(e_rad) * std::sqrt(1.0 - o.e * o.e);

	// Distance and true anomaly
	const double r = std::sqrt(xv * xv + yv * yv);
	const double v = std::atan2(yv, xv);

	// True longitude, wrapped to [0, 2PI)
	const double lon_sun = std::fmod(v + Math::deg_to_rad(o.w) + sky3d::TAU, sky3d::TAU);

	// Ecliptic rectangular coords, rotated to equatorial coordinates
	const double xs = r * std::cos(lon_sun);
	const double ys = r * std::sin(lon_sun);
	const double xe = xs;
	const double ye = ys * p_terms.oblecl_cos;
	const double ze = ys * p_terms.oblecl_sin;

	// Right ascension and declination
	const double ra = std::atan2(ye, xe);
	const double decl = std::atan2(ze, std::sqrt(xe * xe + ye * ye));

	// Mean longitude, wrapped to [0, 2PI)
	const double mean_longitude = std::fmod(Math::deg_to_rad(o.w + o.M) + sky3d::TAU, sky3d::TAU);

	// Local Sidereal Time = GMST0 + UT + longitude
	// See: https://stjarnhimlen.se/comp/ppcomp.html#5b
	const double gmst0 = mean_longitude + sky3d::PI;
	_sideral_time = gmst0 + get_current_time_utc0() * RADIANS_PER_HOUR + longitude;

	// Hour Angle = Sidereal Time - Right Ascension
	// See: https://stjarnhimlen.se/comp/ppcomp.html#12b
	const double ha = _sideral_time - ra;

	// Hour angle and declination in rectangular coords
	const double decl_cos = std::cos(decl);
	const double x = std::cos(ha) * decl_cos; // X Axis points to the celestial equator in the south
	const double y = std::sin(ha) * decl_cos; // Y axis points to the horizon in the west
	const double z = std::sin(decl); // Z axis points to the north celestial pole

	// Rotate the rectangular coordinates system along the Y axis
	const double xhor = x * p_terms.lat_sin - z * p_terms.lat_cos;
	const double yhor = y;
	const double zhor = x * p_terms.lat_cos + z * p_terms.lat_sin;

	// Azimuth and altitude
	_sun_coords.x = std::atan2(yhor, xhor) + sky3d::PI;
	_sun_coords.y = sky3d::HALF_PI - Math::asin(zhor);
}

// Requires _sideral_time from _compute_realistic_sun_coords().
void TimeOfDay::_compute_realistic_moon_coords(const FrameTerms &p_terms) {
	const OrbitalElements o = OrbitalElements::moon(p_terms.time_scale);

	const double n_rad = Math::deg_to_rad(o.N);
	const double i_rad = Math::deg_to_rad(o.i);
	const double m_rad = Math::deg_to_rad(o.M);

	// Eccentric anomaly
	const double e_rad = Math::deg_to_rad(o.M + Math::rad_to_deg(o.e * std::sin(m_rad) * (1.0 + o.e * std::cos(m_rad))));

	// See: https://stjarnhimlen.se/comp/ppcomp.html#6
	const double xv = o.a * (std::cos(e_rad) - o.e);
	const double yv = o.a * std::sqrt(1.0 - o.e * o.e) * std::sin(e_rad);

	// Distance and true anomaly
	const double r = std::sqrt(xv * xv + yv * yv);
	const double v = std::atan2(yv, xv);
	const double l = v + Math::deg_to_rad(o.w);

	const double l_cos = std::cos(l);
	const double l_sin = std::sin(l);
	const double n_cos = std::cos(n_rad);
	const double n_sin = std::sin(n_rad);
	const double i_cos = std::cos(i_rad);

	const double xeclip = r * (n_cos * l_cos - n_sin * l_sin * i_cos);
	const double yeclip = r * (n_sin * l_cos + n_cos * l_sin * i_cos);
	const double zeclip = r * (l_sin * std::sin(i_rad));

	// Geocentric position on a unit sphere, from the ecliptic longitude and latitude
	// See: https://stjarnhimlen.se/comp/ppcomp.html#7
	const double lonecl = std::atan2(yeclip, xeclip);
	const double latecl = std::atan2(zeclip, std::sqrt(xeclip * xeclip + yeclip * yeclip));
	const double latecl_cos = std::cos(latecl);
	const double xg = std::cos(lonecl) * latecl_cos;
	const double yg = std::sin(lonecl) * latecl_cos;
	const double zg = std::sin(latecl);

	// Equatorial coords
	const double xe = xg;
	const double ye = yg * p_terms.oblecl_cos - zg * p_terms.oblecl_sin;
	const double ze = yg * p_terms.oblecl_sin + zg * p_terms.oblecl_cos;

	// Right ascension and declination
	const double ra = std::atan2(ye, xe);
	const double decl = std::atan2(ze, std::sqrt(xe * xe + ye * ye));

	// Hour angle
	const double ha = _sideral_time - ra;

	// Hour angle and declination in rectangular coordinates
	const double decl_cos = std::cos(decl);
	const double xr = std::cos(ha) * decl_cos;
	const double yr = std::sin(ha) * decl_cos;
	const double zr = std::sin(decl);

	// Rotate the rectangular coordinates system along the Y axis
	const double xhor = xr * p_terms.lat_sin - zr * p_terms.lat_cos;
	const double yhor = yr;
	const double zhor = xr * p_terms.lat_cos + zr * p_terms.lat_sin;

	// Azimuth and altitude
	_moon_coords.x = std::atan2(yhor, xhor) + sky3d::PI;
	_moon_coords.y = sky3d::HALF_PI - std::atan2(zhor, std::sqrt(xhor * xhor + yhor * yhor));
}

/////////////////////
// Bindings
/////////////////////

void TimeOfDay::_bind_methods() {
	BIND_ENUM_CONSTANT(SIMPLE);
	BIND_ENUM_CONSTANT(REALISTIC);
	BIND_CONSTANT(HOURS_PER_DAY);

	ADD_SIGNAL(MethodInfo("time_changed", PropertyInfo(Variant::FLOAT, "value")));
	ADD_SIGNAL(MethodInfo("minute_changed", PropertyInfo(Variant::INT, "value")));
	ADD_SIGNAL(MethodInfo("hour_changed", PropertyInfo(Variant::INT, "value")));
	ADD_SIGNAL(MethodInfo("day_changed", PropertyInfo(Variant::INT, "value")));
	ADD_SIGNAL(MethodInfo("month_changed", PropertyInfo(Variant::INT, "value")));
	ADD_SIGNAL(MethodInfo("year_changed", PropertyInfo(Variant::INT, "value")));

	ClassDB::bind_method(D_METHOD("pause"), &TimeOfDay::pause);
	ClassDB::bind_method(D_METHOD("resume"), &TimeOfDay::resume);
	ClassDB::bind_method(D_METHOD("is_leap_year"), &TimeOfDay::is_leap_year);
	ClassDB::bind_method(D_METHOD("max_days_per_month"), &TimeOfDay::max_days_per_month);
	ClassDB::bind_method(D_METHOD("set_time", "hour", "minute", "second"), &TimeOfDay::set_time);
	ClassDB::bind_method(D_METHOD("set_from_datetime_dict", "datetime_dict"), &TimeOfDay::set_from_datetime_dict);
	ClassDB::bind_method(D_METHOD("get_datetime_dict"), &TimeOfDay::get_datetime_dict);
	ClassDB::bind_method(D_METHOD("set_from_unix_timestamp", "timestamp"), &TimeOfDay::set_from_unix_timestamp);
	ClassDB::bind_method(D_METHOD("get_unix_timestamp"), &TimeOfDay::get_unix_timestamp);
	ClassDB::bind_method(D_METHOD("get_current_time_utc0"), &TimeOfDay::get_current_time_utc0);

	ClassDB::bind_method(D_METHOD("set_editor_time_enabled", "enabled"), &TimeOfDay::set_editor_time_enabled);
	ClassDB::bind_method(D_METHOD("is_editor_time_enabled"), &TimeOfDay::is_editor_time_enabled);
	ClassDB::bind_method(D_METHOD("set_game_time_enabled", "enabled"), &TimeOfDay::set_game_time_enabled);
	ClassDB::bind_method(D_METHOD("is_game_time_enabled"), &TimeOfDay::is_game_time_enabled);
	ClassDB::bind_method(D_METHOD("set_dome_path", "path"), &TimeOfDay::set_dome_path);
	ClassDB::bind_method(D_METHOD("get_dome_path"), &TimeOfDay::get_dome_path);
	ClassDB::bind_method(D_METHOD("set_minutes_per_day", "minutes"), &TimeOfDay::set_minutes_per_day);
	ClassDB::bind_method(D_METHOD("get_minutes_per_day"), &TimeOfDay::get_minutes_per_day);
	ClassDB::bind_method(D_METHOD("set_update_interval", "interval"), &TimeOfDay::set_update_interval);
	ClassDB::bind_method(D_METHOD("get_update_interval"), &TimeOfDay::get_update_interval);

	ClassDB::bind_method(D_METHOD("set_system_sync", "enabled"), &TimeOfDay::set_system_sync);
	ClassDB::bind_method(D_METHOD("is_system_sync"), &TimeOfDay::is_system_sync);
	ClassDB::bind_method(D_METHOD("get_game_date"), &TimeOfDay::get_game_date);
	ClassDB::bind_method(D_METHOD("get_game_time"), &TimeOfDay::get_game_time);
	ClassDB::bind_method(D_METHOD("set_current_time", "time"), &TimeOfDay::set_current_time);
	ClassDB::bind_method(D_METHOD("get_current_time"), &TimeOfDay::get_current_time);
	ClassDB::bind_method(D_METHOD("set_day", "day"), &TimeOfDay::set_day);
	ClassDB::bind_method(D_METHOD("get_day"), &TimeOfDay::get_day);
	ClassDB::bind_method(D_METHOD("set_month", "month"), &TimeOfDay::set_month);
	ClassDB::bind_method(D_METHOD("get_month"), &TimeOfDay::get_month);
	ClassDB::bind_method(D_METHOD("set_year", "year"), &TimeOfDay::set_year);
	ClassDB::bind_method(D_METHOD("get_year"), &TimeOfDay::get_year);

	ClassDB::bind_method(D_METHOD("set_celestials_calculations", "mode"), &TimeOfDay::set_celestials_calculations);
	ClassDB::bind_method(D_METHOD("get_celestials_calculations"), &TimeOfDay::get_celestials_calculations);
	ClassDB::bind_method(D_METHOD("set_latitude", "latitude"), &TimeOfDay::set_latitude);
	ClassDB::bind_method(D_METHOD("get_latitude"), &TimeOfDay::get_latitude);
	ClassDB::bind_method(D_METHOD("set_longitude", "longitude"), &TimeOfDay::set_longitude);
	ClassDB::bind_method(D_METHOD("get_longitude"), &TimeOfDay::get_longitude);
	ClassDB::bind_method(D_METHOD("set_utc", "utc"), &TimeOfDay::set_utc);
	ClassDB::bind_method(D_METHOD("get_utc"), &TimeOfDay::get_utc);
	ClassDB::bind_method(D_METHOD("set_compute_moon_coords", "enabled"), &TimeOfDay::set_compute_moon_coords);
	ClassDB::bind_method(D_METHOD("is_compute_moon_coords"), &TimeOfDay::is_compute_moon_coords);
	ClassDB::bind_method(D_METHOD("set_compute_deep_space_coords", "enabled"), &TimeOfDay::set_compute_deep_space_coords);
	ClassDB::bind_method(D_METHOD("is_compute_deep_space_coords"), &TimeOfDay::is_compute_deep_space_coords);
	ClassDB::bind_method(D_METHOD("set_moon_coords_offset", "offset"), &TimeOfDay::set_moon_coords_offset);
	ClassDB::bind_method(D_METHOD("get_moon_coords_offset"), &TimeOfDay::get_moon_coords_offset);

	const uint32_t display_only = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY;

	ADD_GROUP("General", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editor_time_enabled"), "set_editor_time_enabled", "is_editor_time_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "game_time_enabled"), "set_game_time_enabled", "is_game_time_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "dome_path"), "set_dome_path", "get_dome_path");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "minutes_per_day"), "set_minutes_per_day", "get_minutes_per_day");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0.016,10"), "set_update_interval", "get_update_interval");

	ADD_GROUP("Current Time", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "system_sync"), "set_system_sync", "is_system_sync");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "game_date", PROPERTY_HINT_NONE, "", display_only), "", "get_game_date");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "game_time", PROPERTY_HINT_NONE, "", display_only), "", "get_game_time");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "current_time", PROPERTY_HINT_RANGE, "0.0,23.9998"), "set_current_time", "get_current_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "day", PROPERTY_HINT_RANGE, "0,31"), "set_day", "get_day");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "month", PROPERTY_HINT_RANGE, "0,12"), "set_month", "get_month");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "year", PROPERTY_HINT_RANGE, "-9999,9999"), "set_year", "get_year");

	ADD_GROUP("Planetary And Location", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "celestials_calculations", PROPERTY_HINT_ENUM, "Simple:0,Realistic:1"), "set_celestials_calculations", "get_celestials_calculations");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "latitude", PROPERTY_HINT_RANGE, "-90,90,0.00001,radians_as_degrees"), "set_latitude", "get_latitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "longitude", PROPERTY_HINT_RANGE, "-180,180,0.00001,radians_as_degrees"), "set_longitude", "get_longitude");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "utc", PROPERTY_HINT_RANGE, "-12,14,0.25"), "set_utc", "get_utc");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "compute_moon_coords"), "set_compute_moon_coords", "is_compute_moon_coords");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "compute_deep_space_coords"), "set_compute_deep_space_coords", "is_compute_deep_space_coords");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "moon_coords_offset"), "set_moon_coords_offset", "get_moon_coords_offset");
}

} // namespace godot
