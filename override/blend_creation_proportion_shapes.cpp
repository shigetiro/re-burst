// sonar-override: psov3 .text:0x8028F2A0 portability
// The blend, as the game's own, with reset_invalid_proportions given the proportions it checks. The decompilation's
// unit declares the function with no parameter (TCMCharacter.cpp, its extern "C" block) and calls it with no
// argument; its definition takes the proportions (TCharaMaking.cpp). On the console r3 still held point at the call,
// as the original's code shows, so the check read it; on the host the callee reads whatever the first argument's
// register holds. The unit's declaration stands, so the call goes through the definition's own type. Found by
// ./preburst sanitize as a SEGV in reset_invalid_proportions. Each model whose vertices blend_shape_chunk_vertices
// writes is marked written for the models' seam first (preburst_models_written): the maker's blended head and body
// take the game's own path until step 17g draws them (seam/chunk.cpp, preburst_chunk_counts.written_draws).
#include "preburst_seam.h"

void blend_creation_proportion_shapes(f32 *point) {
    s32 samples[3];
    u32 flags;
    s32 n;
    s32 m;
    reinterpret_cast<s32 (*)(f32 *)>(reset_invalid_proportions)(point);
    calc_shape_region_coefficients(point);
    map_shape_region_samples(creation_shape_blend.region, samples);
    creation_shape_blend.destination = creation_head_shape_destination.nodes;
    creation_shape_blend.sources[0] = creation_head_shape_samples[samples[0]].nodes;
    creation_shape_blend.sources[1] = creation_head_shape_samples[samples[1]].nodes;
    creation_shape_blend.sources[2] = creation_head_shape_samples[samples[2]].nodes;
    for (n = 5; n > 0; n--) {
        if (creation_shape_blend.destination->node != NULL) {
            CreationShapeModel *dst = creation_shape_blend.destination->node->model;
            if (dst != NULL) {
                f32 *a;
                f32 *b;
                f32 *c;
                s32 k;
                for (k = 0; k < 3; k++) {
                }
                a = creation_shape_blend.sources[0]->node->model->center;
                b = creation_shape_blend.sources[1]->node->model->center;
                c = creation_shape_blend.sources[2]->node->model->center;
                dst->center[0] = creation_shape_blend.weights[2] * c[0] + (creation_shape_blend.weights[0] * a[0] + creation_shape_blend.weights[1] * b[0]);
                dst->center[1] = creation_shape_blend.weights[2] * c[1] + (creation_shape_blend.weights[0] * a[1] + creation_shape_blend.weights[1] * b[1]);
                dst->center[2] = creation_shape_blend.weights[2] * c[2] + (creation_shape_blend.weights[0] * a[2] + creation_shape_blend.weights[1] * b[2]);
            }
            if ((creation_shape_blend.sources[0]->flags | creation_shape_blend.sources[1]->flags | creation_shape_blend.sources[2]->flags) & 1) {
                creation_shape_blend.destination->node->eval_flags &= ~1;
                clear_creation_shape_eval_masks(creation_shape_blend.destination->node->pos,
                    creation_shape_blend.sources[0]->node->pos,
                    creation_shape_blend.sources[1]->node->pos,
                    creation_shape_blend.sources[2]->node->pos);
            }
            if (creation_shape_blend.sources[0]->flags & 0x10) {
                preburst_models_written(creation_shape_blend.destination->node->model);
                blend_shape_chunk_vertices();
            }
        }
        creation_shape_blend.destination++;
        creation_shape_blend.sources[0]++;
        creation_shape_blend.sources[1]++;
        creation_shape_blend.sources[2]++;
    }
    creation_shape_blend.destination = creation_body_shape_destination.nodes;
    creation_shape_blend.sources[0] = creation_body_shape_samples[samples[0]].nodes;
    creation_shape_blend.sources[1] = creation_body_shape_samples[samples[1]].nodes;
    creation_shape_blend.sources[2] = creation_body_shape_samples[samples[2]].nodes;
    for (m = 64; m > 0; m--) {
        CreationShapeModel *dst = creation_shape_blend.destination->node->model;
        if (dst != NULL) {
            f32 *a = creation_shape_blend.sources[0]->node->model->center;
            f32 *b = creation_shape_blend.sources[1]->node->model->center;
            f32 *c = creation_shape_blend.sources[2]->node->model->center;
            dst->center[0] = creation_shape_blend.weights[2] * c[0] + (creation_shape_blend.weights[0] * a[0] + creation_shape_blend.weights[1] * b[0]);
            dst->center[1] = creation_shape_blend.weights[2] * c[1] + (creation_shape_blend.weights[0] * a[1] + creation_shape_blend.weights[1] * b[1]);
            dst->center[2] = creation_shape_blend.weights[2] * c[2] + (creation_shape_blend.weights[0] * a[2] + creation_shape_blend.weights[1] * b[2]);
        }
        flags = creation_shape_blend.sources[0]->flags | creation_shape_blend.sources[1]->flags | creation_shape_blend.sources[2]->flags;
        if (flags & 1) {
            creation_shape_blend.destination->node->eval_flags &= ~1;
            clear_creation_shape_eval_masks(creation_shape_blend.destination->node->pos,
                creation_shape_blend.sources[0]->node->pos,
                creation_shape_blend.sources[1]->node->pos,
                creation_shape_blend.sources[2]->node->pos);
        }
        if (flags & 4) {
            creation_shape_blend.destination->node->eval_flags &= ~4;
            clear_creation_shape_eval_masks(creation_shape_blend.destination->node->scl,
                creation_shape_blend.sources[0]->node->scl,
                creation_shape_blend.sources[1]->node->scl,
                creation_shape_blend.sources[2]->node->scl);
        }
        if (flags & 0x10) {
            preburst_models_written(creation_shape_blend.destination->node->model);
            blend_shape_chunk_vertices();
        }
        creation_shape_blend.destination++;
        creation_shape_blend.sources[0]++;
        creation_shape_blend.sources[1]++;
        creation_shape_blend.sources[2]++;
    }
}
