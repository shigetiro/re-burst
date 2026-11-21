// sonar-shadow: portability
// The SDK's libc/ctype.h on the host: the host's <ctype.h>, and MSL's class masks and C-locale class table, which
// pso-decomp's CsnQuery.cpp reads directly (get_csn_group_flags is MSL's isalpha written out). MSL is left out of
// the port, where the host's C library stands in, so the table is here: MSL's __ctype_map, as MSL_Common/Src/ctype.c
// in the decompilation defines it. Each unit that includes this header has its own copy, read only.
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

/* C locale: characters 0x80-0xFF have no class. */
static const unsigned char __ctype_map[256] = {
#define ctrl __control_char
#define motn __motion_char
#define spac __space_char
#define punc __punctuation
#define dhex (__hex_digit | __digit)
#define uhex (__hex_digit | __upper_case)
#define lhex (__hex_digit | __lower_case)
#define uppc __upper_case
#define lowc __lower_case
    ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, motn, motn, motn, motn, motn, ctrl, ctrl,
    ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl, ctrl,
    spac, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc, punc,
    dhex, dhex, dhex, dhex, dhex, dhex, dhex, dhex, dhex, dhex, punc, punc, punc, punc, punc, punc,
    punc, uhex, uhex, uhex, uhex, uhex, uhex, uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc,
    uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc, uppc, punc, punc, punc, punc, punc,
    punc, lhex, lhex, lhex, lhex, lhex, lhex, lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc,
    lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc, lowc, punc, punc, punc, punc, ctrl
#undef ctrl
#undef motn
#undef spac
#undef punc
#undef dhex
#undef uhex
#undef lhex
#undef uppc
#undef lowc
};

#endif
