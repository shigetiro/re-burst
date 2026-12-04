// sonar-override: psov3 .text:0x80184DF4 seam
// The game clears a texture chunk's clamp bit in the season's and the board's chunk polygon lists as it
// loads them, in lists no draw on the kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void load_city_season_resources() {
    s32 i;
    BmlResource *resource;
    BmlResource *board;
    NJS_OBJECT *object;

    clear_city_season_flags();
    if (get_main_phase() == MAIN_PHASE_ONLINE) {
        enable_city_season_for_event_theme();
    } else {
        disable_city_seasons();
    }
    city_season_index = -1;
    for (i = 0; i < 6; i++) {
        if (is_city_season_enabled(i)) {
            city_season_index = i;
            break;
        }
    }
    if (city_season_index != -1) {
        for (s32 j = 0; j < ARRAY_COUNT(city_season_resources); j++) {
            city_season_resources[j] = NULL;
            city_season_texlists[j] = NULL;
        }
        resource = new BmlResource(1, city_season_resource_descriptors[city_season_index], 0, 0, NULL);
        city_season_resources[city_season_index] = resource;
        for (i = 0; i < resource->model_count; i++) {
            if (resource->models[i].texlist != NULL) {
                city_season_texlists[city_season_index] = resource->models[i].texlist;
                break;
            }
        }
        if (city_season_index == 0) {
            object = resource->models[1].model;
            city_season_strips = new StripBufferPair(object, 3);
            preburst_models_store16(&object->child->chunk_model->polygon_list[6],
                                    preburst_models_load16(&object->child->chunk_model->polygon_list[6]) & ~0x1000);
        } else if (city_season_index == 4) {
            object = resource->models[1].model;
            city_season_strips = new StripBufferPair(object, 0);
            preburst_models_store16(&object->child->chunk_model->polygon_list[6],
                                    preburst_models_load16(&object->child->chunk_model->polygon_list[6]) & ~0x1000);
        } else {
            city_season_strips = NULL;
        }
    }

    if (city_season_index == 2) {
        board = new BmlResource(1, &bm_obj_city_board_xmas_resource_descriptor, 0, 0, NULL);
        city_season_board_model = board->models[0].model;
        city_season_board_pillar_model = board->models[1].model;
    } else if (city_season_index == 4) {
        board = new BmlResource(1, &bm_obj_city_board_2001_resource_descriptor, 0, 0, NULL);
        city_season_board_model = board->models[0].model;
        city_season_board_pillar_model = board->models[1].model;
    } else {
        board = new BmlResource(1, &bm_obj_city_board_normal_resource_descriptor, 0, 0, NULL);
        city_season_board_model = board->models[0].model;
        city_season_board_pillar_model = board->models[1].model;
    }

    city_season_board_strips = new StripBufferPair(city_season_board_model, 2);
    preburst_models_store16(&city_season_board_model->chunk_model->polygon_list[6],
                            preburst_models_load16(&city_season_board_model->chunk_model->polygon_list[6]) & ~0x2000);
    city_season_board_resource = board;
    for (i = 0; i < board->model_count; i++) {
        if (board->models[i].texlist != NULL) {
            city_season_board_texlist = board->models[i].texlist;
            break;
        }
    }
}
