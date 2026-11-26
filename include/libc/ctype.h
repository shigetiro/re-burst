// sonar-shadow: portability
// The SDK's libc/ctype.h on the host: the host's <ctype.h>, MSL's class masks, and declarations of MSL's C-locale
// class table and upper-case map, which pso-decomp's units read directly: CsnQuery.cpp and TAdEndText.cpp the table
// (MSL's isalpha and its kin written out), ChallengeModeQuest.cpp the map (to_upper_char is MSL's toupper).
// seam/msl_ctype.c, which replaces MSL's ctype unit, defines the two tables once, as MSL_Common/Src/ctype.c in the
// decompilation does; the host's C library stands in for the unit's functions.
#ifndef _DOLPHIN_LIBC_CTYPE_H_
#define _DOLPHIN_LIBC_CTYPE_H_

#include <ctype.h>

#define __control_char 0x01
#define __motion_char  0x02
#define __space_char   0x04
#define __punctuation  0x08
#define __digit        0x10
#define __hex_digit    0x20
#define __lower_case   0x40
#define __upper_case   0x80

#define __letter       (__lower_case | __upper_case)
#define __alphanumeric (__letter | __digit)
#define __graphic      (__alphanumeric | __punctuation)
#define __printable    (__graphic | __space_char)
#define __whitespace   (__motion_char | __space_char)
#define __control      (__motion_char | __control_char)

#ifdef __cplusplus
extern "C" {
#endif

/* C locale: characters 0x80-0xFF have no class. */
extern unsigned char __ctype_map[256];
/* C locale: each character itself, but 'a' to 'z' as 'A' to 'Z'. */
extern unsigned char __upper_map[256];

#ifdef __cplusplus
}
#endif

#endif
