// Copyright (c) 2023-2026 Cory Petkovsek and Contributors
// Copyright (c) 2021 J. Cuellar

#include "sky_math.h"

using namespace godot;

// Vector components are single precision and are rounded at the same points as in GDScript.
namespace sky3d {

Vector3 spherical_to_cartesian(double theta, double azimuth, double radius) {
	const double sin_theta = std::sin(theta);
	const Vector3 ret(sin_theta * std::sin(azimuth), std::cos(theta), sin_theta * std::cos(azimuth));
	return ret * radius;
}

Basis rotation_matrix(const Vector3 &r) {
	const double c1 = std::cos(double(r.x)), s1 = std::sin(double(r.x));
	const double c2 = std::cos(double(r.y)), s2 = std::sin(double(r.y));
	const double c3 = std::cos(double(r.z)), s3 = std::sin(double(r.z));

	const Basis rot_x(Vector3(1, 0, 0), Vector3(0, c1, -s1), Vector3(0, s1, c1));
	const Basis rot_y(Vector3(c2, 0, s2), Vector3(0, 1, 0), Vector3(-s2, 0, c2));
	const Basis rot_z(Vector3(c3, -s3, 0), Vector3(s3, c3, 0), Vector3(0, 0, 1));
	return rot_z * rot_y * rot_x;
}

Vector3 compute_beta_ray(const Vector3 &wavelengths_nm) {
	constexpr double n2 = 1.00060009; // Index of the air refraction ^ 2
	constexpr double N = 2.545e25; // Molecular density
	constexpr double pn = 0.035; // Depolarization factor for standard air

	const Vector3 lambda = wavelengths_nm * 1e-9;
	const Vector3 pow4(std::pow(double(lambda.x), 4.0), std::pow(double(lambda.y), 4.0), std::pow(double(lambda.z), 4.0));
	const double kr = 8.0 * std::pow(PI, 3.0) * std::pow(n2 - 1.0, 2.0) * (6.0 + 3.0 * pn);
	const Vector3 d = pow4 * (3.0 * N) * (6.0 - 7.0 * pn);
	return Vector3(kr / d.x, kr / d.y, kr / d.z);
}

Vector3 compute_beta_mie(double mie, double turbidity) {
	return Vector3(1, 1, 1) * mie * turbidity * 434e-6;
}

Vector3 partial_mie_phase(double g) {
	const double g2 = g * g;
	return Vector3(1.0 - g2, 1.0 + g2, 2.0 * g);
}

} // namespace sky3d
