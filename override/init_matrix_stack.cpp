// sonar-override: psov3 .text:0x803DEC98 portability
// The console keeps the matrix stack at 0xE0000000, the start of the locked cache: the 16 KB of the CPU's data cache
// that init_locked_cache_heap's LCEnable locks as scratch memory. A host maps nothing there, so the stack is a block of
// the locked cache's size here, as many matrices as fit. As on the console, buffer goes unused, and identity_matrix,
// an array, is never null.
alignas(32) static GC_Mtx locked_cache_matrices[0x4000 / sizeof(GC_Mtx)];

void init_matrix_stack(void *buffer, s32 depth) {
    (void)buffer;
    matrix_stack_base = locked_cache_matrices;
    current_matrix = locked_cache_matrices;
    matrix_stack_limit = locked_cache_matrices + (depth - 1);
    PSMTXIdentity(identity_matrix);
    move_data(matrix_stack_base, identity_matrix, 0x30);
}
