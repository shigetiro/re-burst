// sonar-shadow: portability
#ifndef TYPES_H
#define TYPES_H

// pre:burst: the console's widths on every host, so u32 is 32 bits (sonarlib's porting-model.md, Types and
// compiler rules), and size_t and NULL from the host.
#include <sonar/legacy/types.h>

#include <stddef.h>

// An integer that holds an address, a pointer's width on the host.
typedef uintptr_t uaddr;
typedef intptr_t saddr;

typedef int BOOL;
#define TRUE  1
#define FALSE 0

#if !defined(__cplusplus) || __cplusplus < 201103L
#ifndef nullptr
#define nullptr NULL
#endif
#ifndef override
#define override
#endif
#endif

// The host places data where it likes, and C++17 removed register. The SDK headers define their fixed-address
// globals in every unit that includes them; weak, the host keeps one copy of each.
#define AT_ADDRESS(addr) __attribute__((weak))
// The console's alignment, never below the 16 bytes x86-64's ABI gives a global array of 16 bytes or more: a unit that
// sees only the array's extern stores to it as if it were so aligned, and Clang lets a smaller attribute drop it. Every
// use in the decomp is on a variable, so the padding moves no field (tests/game_main.cpp).
#define ATTRIBUTE_ALIGN(num) __attribute__((aligned((num) > 16 ? (num) : 16)))
// A parameter's alignment, which the console's frame needs and C has no meaning for.
#define ATTRIBUTE_ALIGN_PARAM(num)
#define DECL_WEAK __declspec(weak)
/* An inline that other units call through a plain declaration. CodeWarrior emits it as a weak copy at the end of
   its unit, after __sinit, and those calls link to that copy; elsewhere it is the plain definition they link to. */
#ifdef __MWERKS__
#define SHARED_INLINE inline
#else
#define SHARED_INLINE
#endif
#define __REGISTER

// The console's layouts, which the host's differ from (porting-model.md, Types and compiler rules).
#define LAYOUT_ASSERT(name, cond)

#endif
