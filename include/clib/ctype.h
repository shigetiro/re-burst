// sonar-shadow: portability
// pso-decomp's clib/ctype.h on the host: the host's <ctype.h>, and a declaration of MSL's C-locale upper-case map,
// which StringCharTable.cpp reads directly. seam/msl_ctype.c defines the map, as libc/ctype.h's shadow says; the host's
// C library stands in for MSL's islower, tolower and toupper.
#ifndef PREBURST_SHADOW_CLIB_CTYPE_H
#define PREBURST_SHADOW_CLIB_CTYPE_H

#include <ctype.h>

#ifdef __cplusplus
extern "C" {
#endif

/* C locale: each character itself, but 'a' to 'z' as 'A' to 'Z'. */
extern unsigned char __upper_map[256];

#ifdef __cplusplus
}
#endif

#endif
