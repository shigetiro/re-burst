// sonar-override: psov3 .text:0x803DC76C seam
// draw_ginja_model's matrices, which GX's memory no longer holds: the Ginja draws' seam (seam/chunk.cpp) takes the
// model's matrix at its leaf, and the kit makes its normal and environment matrices from it. Its one caller is
// draw_ginja_model.
void load_ginja_model_matrices(int matrix_id) {
    (void)matrix_id;
}
