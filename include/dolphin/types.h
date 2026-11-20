// sonar-shadow: portability
#ifndef _DOLPHIN_TYPES_H_
#define _DOLPHIN_TYPES_H_

// Project OSP: the same typedefs as <types.h>, this port's shadow of the game's (sonarlib's porting-model.md, Types
// and compiler rules), and the host's C library in place of the SDK's stand-ins.
#include <types.h>

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef char *Ptr;
typedef unsigned int uint;

#include <libc/math.h>

#endif
