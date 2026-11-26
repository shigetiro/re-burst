// SPDX-License-Identifier: GPL-3.0-or-later
// MSL's floating-point formatting unit (MSL_Common/Src/ansi_fp.c), replaced (port.toml, [units] replace): its
// ansi_fp_abs alone, which TAdLdQuestPrtGC.cpp calls. The unit's other functions serve MSL's printf, for which the
// host's C library stands in. The unit includes MSL's own headers, which a port never compiles against.

int ansi_fp_abs(int x);

/* |x| in two's complement, as MSL computes it: ansi_fp_abs(INT_MIN) is INT_MIN. */
int ansi_fp_abs(int x) {
    const unsigned int u = (unsigned int)x;
    return (int)(x < 0 ? 0u - u : u);
}
