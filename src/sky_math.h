// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#pragma once

#include <godot_cpp/variant/basis.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include <cmath>

// Scalar math is double precision, matching GDScript floats.
namespace sky3d {

constexpr double PI = 3.14159265358979323846;
constexpr double TAU = 2.0 * PI;
constexpr double HALF_PI = PI / 2.0;

constexpr double deg_to_rad(double d) { return d * PI / 180.0; }
constexpr double rad_to_deg(double r) { return r * 180.0 / PI; }

// Wraps degrees to [0, 360).
inline double rev(double v) { return v - std::floor(v / 360.0) * 360.0; }

// Theta is the polar angle from +Y.
godot::Vector3 spherical_to_cartesian(double theta, double azimuth, double radius = 1.0);

// Rotation basis used by the sky shader, ZYX composition.
godot::Basis rotation_matrix(const godot::Vector3 &r);

// Atmospheric scattering (Preetham and Hoffman).
godot::Vector3 compute_beta_ray(const godot::Vector3 &wavelengths_nm); // lambda -> pow4 -> beta, all three steps
godot::Vector3 compute_beta_mie(double mie, double turbidity);
godot::Vector3 partial_mie_phase(double g);

} // namespace sky3d
