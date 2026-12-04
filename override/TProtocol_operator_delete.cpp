// sonar-override: psov3 .text:0x801E08CC portability
// TProtocol's operator delete, which TLobby's constructor also needs: a host's new-expression calls the class's
// operator delete when the constructor throws. The decompilation defines it inline in TProtocolLateHelpers.h, which
// only TProtocol.cpp includes, so TLobby.cpp has no definition, and C++ asks one of every unit that uses an inline
// function. Marked used, it is emitted from TProtocol.cpp, where TLobby's reference finds it; the body is the game's.
// pso-decomp could define it out of line in TProtocol.cpp, as the console's symbol is
// (pso-decomp-host-link-5edc8786.md, 2), which retires this override.
__attribute__((used)) inline void TProtocol::operator delete(void *ptr) {
    obj_heap->heap_free(ptr);
}
