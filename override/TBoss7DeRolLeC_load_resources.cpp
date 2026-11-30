// sonar-override: psov3 .text:0x802EE574 portability
// The six load and release pairs of boss7_derolle_c_load_callbacks are run as 0x30 bytes, the console's size of the
// table, two 4-byte pointers a pair; on the host a pair is 16 bytes, so 0x30 ran the first three and left the crawfish,
// the tentacle needles and the laser impacts unloaded, and Barba Ray's first crawfish faulted in get_bml_texlist on
// TBoss7Crawfish's NULL resource (step 16d). The table is run as sizeof(boss7_derolle_c_load_callbacks), as
// override/TBoss7DeRolLeC_run_exit_callbacks.cpp releases it. Retired when pso-decomp passes the table's sizeof
// (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void TBoss7DeRolLeC::load_resources() {
    s32 i;
    boss7_derolle_c_bml_resource = new BmlResource(1, &bm_boss7_de_rol_le_c_resource_descriptor, 0, 0, NULL);
    boss7_derolle_c_node_index = 0;
    boss7_derolle_c_body_point_index = 0;
    boss7_derolle_c_draw_state_flags = 0;
    boss7_derolle_c_body_point_cursor = NULL;
    boss7_derolle_c_part_points = NULL;
    boss7_derolle_c_tentacle_matrix_cursor = NULL;
    boss7_derolle_c_node_matrix_cursor = NULL;
    boss7_joint_state = NULL;
    run_load_callback_table(boss7_derolle_c_load_callbacks, sizeof(boss7_derolle_c_load_callbacks));
    boss7_derolle_c_hideable_node = find_model_node(boss7_derolle_c_bml_resource->models[0].model, 0x4D);
    boss7_derolle_c_hideable_node_child = boss7_derolle_c_hideable_node->child;
    for (i = 0; i < 11; i++) {
        NJS_OBJECT *node = &boss7_derolle_light_pool[i];
        node->evalflags = 0xF;
        node->model = NULL;
        node->pos[0] = 0.0f;
        node->pos[1] = 0.0f;
        node->pos[2] = 0.0f;
        node->ang[0] = 0;
        node->ang[1] = 0;
        node->ang[2] = 0;
        node->scl[0] = 0.0f;
        node->scl[1] = 0.0f;
        node->scl[2] = 0.0f;
        node->child = NULL;
        node->sibling = NULL;
    }
    for (i = 0; i < 10; i++) {
        boss7_derolle_light_pool[i].child = &boss7_derolle_light_pool[i + 1];
    }
    {
        NJS_OBJECT *last = &boss7_derolle_light_pool[10];
        last->evalflags = 0x1F;
        last->child = NULL;
    }
    TWindowCtrl::suppress_all_slots();
}
