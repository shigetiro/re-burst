// SPDX-License-Identifier: GPL-3.0-or-later
// The forms of the global operator new and delete that C++ has and CodeWarrior's did not, each through the game's own
// (override/operator_new.cpp, operator_delete.cpp, operator_new__.cpp and operator_delete__.cpp). The game's operators
// replace the process's, so every form the host's code calls must reach them: a compiler calls the sized deletes for
// each delete of a complete type, and a library the nothrow forms. The C++ runtime's own sized and nothrow forms call
// the forms the game replaces, but a sanitizer's runtime defines each form itself, and a block would then be taken from
// one heap and given back to another. The aligned forms stay the runtime's: a block of theirs is taken and given back
// by the runtime's pair, whatever the game's operators do.
#include <cstddef>
#include <new>

void operator delete(void* block, std::size_t) noexcept { ::operator delete(block); }

void operator delete[](void* block, std::size_t) noexcept { ::operator delete[](block); }

void operator delete(void* block, const std::nothrow_t&) noexcept { ::operator delete(block); }

void operator delete[](void* block, const std::nothrow_t&) noexcept { ::operator delete[](block); }

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
#if defined(__cpp_exceptions)
    try {
        return ::operator new(size);
    } catch (const std::bad_alloc&) { return nullptr; }
#else
    return ::operator new(size);
#endif
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
#if defined(__cpp_exceptions)
    try {
        return ::operator new[](size);
    } catch (const std::bad_alloc&) { return nullptr; }
#else
    return ::operator new[](size);
#endif
}
