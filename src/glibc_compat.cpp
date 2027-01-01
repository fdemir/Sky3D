// Lets libraries built on a recent Linux distribution load on older ones.
//
// glibc 2.38 added new versions of these functions, and linking against it would require it at runtime. SConstruct
// redirects calls here with the linker's --wrap option, and these call the original versions.

#include <cstdlib> // Defines __GLIBC__

#if defined(__linux__) && defined(__GLIBC__) && defined(__x86_64__)

extern "C" {

double fmod_compat(double p_x, double p_y);
float fmodf_compat(float p_x, float p_y);
unsigned long strtoul_compat(const char *p_str, char **r_end, int p_base);
__asm__(".symver fmod_compat, fmod@GLIBC_2.2.5");
__asm__(".symver fmodf_compat, fmodf@GLIBC_2.2.5");
__asm__(".symver strtoul_compat, strtoul@GLIBC_2.2.5");

double __wrap_fmod(double p_x, double p_y) {
	return fmod_compat(p_x, p_y);
}

float __wrap_fmodf(float p_x, float p_y) {
	return fmodf_compat(p_x, p_y);
}

unsigned long __wrap___isoc23_strtoul(const char *p_str, char **r_end, int p_base) {
	return strtoul_compat(p_str, r_end, p_base);
}
}

#endif
