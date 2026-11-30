// sonar-override: psov3 .text:0x8015C680 portability
// The loader, as the game's own, with each of its three archives' records named where it takes its descriptor. The
// original reaches the VS2 and Episode II records as the base record's neighbors, one and two records of 0x20 bytes
// past bm_o_container_ancient_resource_bundle, where the console's linker placed fe_obj_o_vs2container_resource_bundle
// and fe_obj_ex_box1_resource_bundle. The host places them apart, so in VR Temple, VR Spaceship and the two battle
// areas the read past the base record took another variable's bytes for the archive's descriptor, its name NULL, and
// find_gsl_entry faulted on it (step 16d). Retired when pso-decomp names each record where the loader uses it
// (reports/pso-decomp-16d-e8000a1d.md).
void load_ancient_container_resources(void) {
    s32 area = get_current_floor_area();
    BmlResource *p;
    if (enable_v2_features == 1 &&
        (area == AREA_BATTLE1 || area == AREA_VR_SPACESHIP_ALPHA || area == AREA_VR_SPACESHIP_BETA || area == AREA_GOL_DRAGON)) {
        p = new BmlResource(1, &fe_obj_ex_box1_resource_bundle.descriptor, 0, 0, NULL);
        ancient_container_resource_bundle = p;
        ancient_container_fragment_texture_lists = new NJS_TEXLIST *[3];
        ancient_container_fragment_texture_lists[0] = LoadPvmFileTls(fs_obj_ex_box2_texture);
        ancient_container_fragment_texture_lists[1] = LoadPvmFileTls(fe_obj_ex_box2_hahen01_texture);
        ancient_container_fragment_texture_lists[2] = LoadPvmFileTls(fe_obj_ex_box2_hahen02_texture);
    } else if (enable_v2_features == 1 &&
               (area == AREA_BATTLE2 || area == AREA_VR_TEMPLE_ALPHA || area == AREA_VR_TEMPLE_BETA || area == AREA_BARBA_RAY)) {
        p = new BmlResource(1, &fe_obj_o_vs2container_resource_bundle.descriptor, 0, 0, NULL);
        ancient_container_resource_bundle = p;
        ancient_container_fragment_texture_lists = new NJS_TEXLIST *[3];
        ancient_container_fragment_texture_lists[0] = LoadPvmFileTls(fs_obj_o_vs2container_r_texture);
        ancient_container_fragment_texture_lists[1] = LoadPvmFileTls(fe_obj_o_vs2cont_hahen1_r_texture);
        ancient_container_fragment_texture_lists[2] = LoadPvmFileTls(fe_obj_o_vs2cont_hahen2_r_texture);
    } else {
        p = new BmlResource(1, &bm_o_container_ancient_resource_bundle.descriptor, 0, 0, NULL);
        ancient_container_resource_bundle = p;
        ancient_container_fragment_texture_lists = new NJS_TEXLIST *[3];
        ancient_container_fragment_texture_lists[0] = LoadPvmFileTls(fe_obj_o_container_r_texture);
        ancient_container_fragment_texture_lists[1] = LoadPvmFileTls(fe_obj_o_container_hahen01r_texture);
        ancient_container_fragment_texture_lists[2] = LoadPvmFileTls(fe_obj_o_container_hahen02r_texture);
    }
}
