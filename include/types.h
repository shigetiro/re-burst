// sonar-shadow: portability
#ifndef TYPES_H
#define TYPES_H

// Project OSP: the console's widths on every host, so u32 is 32 bits (sonarlib's porting-model.md, Types and
// compiler rules), and size_t and NULL from the host.
#include <sonar/legacy/types.h>

#include <stddef.h>

// An integer that holds an address, a pointer's width on the host.
typedef uintptr_t uaddr;
typedef intptr_t saddr;

typedef int BOOL;
#define TRUE 1
#define FALSE 0

#ifndef __cplusplus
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
#define ATTRIBUTE_ALIGN(num) __attribute__((aligned(num)))
// A parameter's alignment, which the console's frame needs and C has no meaning for.
#define ATTRIBUTE_ALIGN_PARAM(num)
#define DECL_WEAK __declspec(weak)
#define __REGISTER

// The console's layouts, which the host's differ from (porting-model.md, Types and compiler rules).
#define LAYOUT_ASSERT(name, cond)

#endif
