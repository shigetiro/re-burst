// sonar-shadow: portability
// pso-decomp's clib/stdlib.h, which <stdlib.h> reaches on the console through CodeWarrior's -i include/clib: the host's
// <stdlib.h>, and MSL's ansi_fp_abs, which TAdLdQuestPrtGC.cpp calls and seam/msl_ansi_fp.c defines.
#include_next <stdlib.h>

#ifndef PREBURST_SHADOW_STDLIB_H
#define PREBURST_SHADOW_STDLIB_H

#ifdef __cplusplus
extern "C" {
#endif

int ansi_fp_abs(int x);

#ifdef __cplusplus
}
#endif

#endif
