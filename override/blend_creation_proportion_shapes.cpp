// sonar-override: psov3 .text:0x8028F2A0 seam
// The blend, the game's lines, with the models whose vertices blend_shape_chunk_vertices writes handed to the models'
// seam after each tree's loop, with the tree's root, its samples' roots and the weights (preburst_models_shaped, step
// 17g): its draws draw the blend as a morph of the samples' compiled models at the weights, as the character maker's
// preview and every character whose preview samples TChCrLoadReq loads are drawn, and no draw reads the bytes the
// game still writes.
#include "preburst_seam.h"

namespace {

// The models a tree's loop blended, with its root and its samples' roots: handed to the models' seam once the loop
// ends, as the samples' table names them (make_node_flag_table, its root the table's first node).
struct Blended {
    const void *models[64];
    uint32_t count;
};

void shaped(NodeFlagEntry *destination, NodeFlagEntry *const *sources, const Blended &blended) {
    const void *samples[3] = {sources[0]->object, sources[1]->object, sources[2]->object};
    preburst_models_shaped(destination->object, samples, creation_shape_blend.weights, blended.models, blended.count);
}

} // namespace

void blend_creation_proportion_shapes(f32 *point) {
    s32 samples[3];
    u32 flags;
    s32 n;
    s32 m;
    reset_invalid_proportions(point);
    calc_shape_region_coefficients(point);
    map_shape_region_samples(creation_shape_blend.region, samples);
    creation_shape_blend.destination = creation_head_shape_destination.nodes;
    creation_shape_blend.sources[0] = creation_head_shape_samples[samples[0]].nodes;
    creation_shape_blend.sources[1] = creation_head_shape_samples[samples[1]].nodes;
    creation_shape_blend.sources[2] = creation_head_shape_samples[samples[2]].nodes;
    Blended head = {};
    NodeFlagEntry *const head_root = creation_shape_blend.destination;
    NodeFlagEntry *const head_samples[3] = {creation_shape_blend.sources[0], creation_shape_blend.sources[1],
                                            creation_shape_blend.sources[2]};
    for (n = 5; n > 0; n--) {
        if (creation_shape_blend.destination->object != NULL) {
            NJS_CNK_MODEL *dst = creation_shape_blend.destination->object->chunk_model;
            if (dst != NULL) {
                f32 *a;
                f32 *b;
                f32 *c;
                s32 k;
                for (k = 0; k < 3; k++) {
                }
                a = creation_shape_blend.sources[0]->object->chunk_model->center;
                b = creation_shape_blend.sources[1]->object->chunk_model->center;
                c = creation_shape_blend.sources[2]->object->chunk_model->center;
                dst->center[0] =
                    __fmadds(creation_shape_blend.weights[2], c[0],
                             __fmadds(creation_shape_blend.weights[0], a[0], creation_shape_blend.weights[1] * b[0]));
                dst->center[1] =
                    __fmadds(creation_shape_blend.weights[2], c[1],
                             __fmadds(creation_shape_blend.weights[0], a[1], creation_shape_blend.weights[1] * b[1]));
                dst->center[2] =
                    __fmadds(creation_shape_blend.weights[2], c[2],
                             __fmadds(creation_shape_blend.weights[0], a[2], creation_shape_blend.weights[1] * b[2]));
            }
            if ((creation_shape_blend.sources[0]->flags | creation_shape_blend.sources[1]->flags |
                 creation_shape_blend.sources[2]->flags) &
                1) {
                creation_shape_blend.destination->object->evalflags &= ~1;
                clear_creation_shape_eval_masks(
                    creation_shape_blend.destination->object->pos, creation_shape_blend.sources[0]->object->pos,
                    creation_shape_blend.sources[1]->object->pos, creation_shape_blend.sources[2]->object->pos);
            }
            if (creation_shape_blend.sources[0]->flags & 0x10) {
                head.models[head.count++] = creation_shape_blend.destination->object->chunk_model;
                blend_shape_chunk_vertices();
            }
        }
        creation_shape_blend.destination++;
        creation_shape_blend.sources[0]++;
        creation_shape_blend.sources[1]++;
        creation_shape_blend.sources[2]++;
    }
    shaped(head_root, head_samples, head);
    creation_shape_blend.destination = creation_body_shape_destination.nodes;
    creation_shape_blend.sources[0] = creation_body_shape_samples[samples[0]].nodes;
    creation_shape_blend.sources[1] = creation_body_shape_samples[samples[1]].nodes;
    creation_shape_blend.sources[2] = creation_body_shape_samples[samples[2]].nodes;
    Blended body = {};
    NodeFlagEntry *const body_root = creation_shape_blend.destination;
    NodeFlagEntry *const body_samples[3] = {creation_shape_blend.sources[0], creation_shape_blend.sources[1],
                                            creation_shape_blend.sources[2]};
    for (m = 64; m > 0; m--) {
        NJS_CNK_MODEL *dst = creation_shape_blend.destination->object->chunk_model;
        if (dst != NULL) {
            f32 *a = creation_shape_blend.sources[0]->object->chunk_model->center;
            f32 *b = creation_shape_blend.sources[1]->object->chunk_model->center;
            f32 *c = creation_shape_blend.sources[2]->object->chunk_model->center;
            dst->center[0] =
                __fmadds(creation_shape_blend.weights[2], c[0],
                         __fmadds(creation_shape_blend.weights[0], a[0], creation_shape_blend.weights[1] * b[0]));
            dst->center[1] =
                __fmadds(creation_shape_blend.weights[2], c[1],
                         __fmadds(creation_shape_blend.weights[0], a[1], creation_shape_blend.weights[1] * b[1]));
            dst->center[2] =
                __fmadds(creation_shape_blend.weights[2], c[2],
                         __fmadds(creation_shape_blend.weights[0], a[2], creation_shape_blend.weights[1] * b[2]));
        }
        flags = creation_shape_blend.sources[0]->flags | creation_shape_blend.sources[1]->flags |
                creation_shape_blend.sources[2]->flags;
        if (flags & 1) {
            creation_shape_blend.destination->object->evalflags &= ~1;
            clear_creation_shape_eval_masks(
                creation_shape_blend.destination->object->pos, creation_shape_blend.sources[0]->object->pos,
                creation_shape_blend.sources[1]->object->pos, creation_shape_blend.sources[2]->object->pos);
        }
        if (flags & 4) {
            creation_shape_blend.destination->object->evalflags &= ~4;
            clear_creation_shape_eval_masks(
                creation_shape_blend.destination->object->scl, creation_shape_blend.sources[0]->object->scl,
                creation_shape_blend.sources[1]->object->scl, creation_shape_blend.sources[2]->object->scl);
        }
        if (flags & 0x10) {
            body.models[body.count++] = creation_shape_blend.destination->object->chunk_model;
            blend_shape_chunk_vertices();
        }
        creation_shape_blend.destination++;
        creation_shape_blend.sources[0]++;
        creation_shape_blend.sources[1]++;
        creation_shape_blend.sources[2]++;
    }
    shaped(body_root, body_samples, body);
}
