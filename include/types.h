// sonar-shadow: portability
#ifndef TYPES_H
#define TYPES_H

// Project OSP: the console's widths on every host, so u32 is 32 bits (sonarlib's porting-model.md, Types and
// compiler rules), and size_t and NULL from the host.
#include <sonar/legacy_types.h>

#include <stddef.h>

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

// The host places data where it likes, and C++17 removed register.
#define AT_ADDRESS(addr)
#define ATTRIBUTE_ALIGN(num) __attribute__((aligned(num)))
#define DECL_WEAK __declspec(weak)
#define __REGISTER

#endif
