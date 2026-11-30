// sonar-override: psov3 .text:0x802EE4E0 portability
// boss7_derolle_c_load_callbacks is released as 0x30 bytes, the console's size of its six pairs of 4-byte pointers; on
// the host that is three pairs of 16 bytes, so the last three releases were skipped. It is released as its sizeof, as
// override/TBoss7DeRolLeC_load_resources.cpp loads it (step 16d). Retired when pso-decomp passes the table's sizeof
// (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void TBoss7DeRolLeC::run_exit_callbacks() {
    call_funcs_reverse(boss7_derolle_c_load_callbacks, (unsigned int)sizeof(boss7_derolle_c_load_callbacks));
    if (boss7_derolle_c_bml_resource != NULL) {
        delete boss7_derolle_c_bml_resource;
        boss7_derolle_c_bml_resource = NULL;
    }
}
