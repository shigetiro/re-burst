// sonar-override: psov3 .text:0x800D8314 portability
// Each corner's x and y are read through CornerRow, a view of the spot at the console's offsets with row i at
// this + 12 * i, which puts its first corner on corners[i]; on the host the members before corners hold
// pointers of eight bytes, so the view would read other members. They are read as corners[i]. Retired when
// the decomp reads the member (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
TDeadSpot::TDeadSpot(TObject *parent, const Vec *point, NJS_TEXLIST *texture, s32 selector, s32 delay, f32 maxScale)
    : TObject(parent) {
    Vec basis[2];
    Vec probe;
    Vec tmp;
    s32 yaw;
    s32 pitch;
    CsnHit *ground;
    f32 n1x, n1y, n1z;
    f32 scale;
    f32 first;
    f32 second;
    f32 b0x, b0y, b0z, b1x, b1y, b1z;
    s32 bad;
    s32 i;
    m_name = dead_spot_class_name;
    this->texture = texture;
    this->selector = selector;
    max_scale = maxScale;
    this->scale = -(0.2f * (f32)delay);
    verts[0].u = 0.0f;
    verts[0].v = 0.0f;
    verts[0].color = -1;
    verts[1].u = 0.0f;
    verts[1].v = 1.0f;
    verts[1].color = -1;
    verts[2].u = 1.0f;
    verts[2].v = 0.0f;
    verts[2].color = -1;
    verts[3].u = 1.0f;
    verts[3].v = 1.0f;
    verts[3].color = -1;
    VecCopy(&probe, point);
    probe.y += 5.0f;
    ground = csnVecterUnder(&probe, 0x16EF);
    if (ground == NULL) {
        (this)->queue_destruction();
        return;
    }
    VecCopy(&center, &ground->contact->point);
    center.y += FUSED_MUL_ADD(0.5f, ((1.0f / 32768.0f) * (f32)rand()), 0.213456f);
    basis[0].x = 0.0f;
    basis[0].y = 0.0f;
    basis[0].z = 1.0f;
    basis[1].x = 0.0f;
    basis[1].y = 1.0f;
    basis[1].z = 0.0f;
    direction_to_rotation_yx(&ground->contact->normal, &yaw, &pitch);
    if (pitch < 0x3000 || pitch > 0x5000) {
        (this)->queue_destruction();
        return;
    }
    push_matrix();
    set_matrix_identity(0);
    rotate_matrix_y(0, yaw);
    rotate_matrix_z(0, pitch);
    rotate_matrix_x(0, random_angle());
    mult_vec_array_sr(0, basis, basis, 2);
    pop_matrix();
    b0x = basis[0].x;
    b0y = basis[0].y;
    b0z = basis[0].z;
    b1x = basis[1].x;
    b1y = basis[1].y;
    b1z = basis[1].z;
    first = random_range(0.35f, 1.55f);
    second = random_range(0.35f, 1.55f);
    corners[0].x = __fmadds(b1x, second, b0x * first);
    corners[0].y = __fmadds(b1y, second, b0y * first);
    corners[0].z = __fmadds(b1z, second, b0z * first);
    first = random_range(0.35f, 1.55f);
    second = random_range(0.35f, 1.55f);
    corners[1].x = __fmsubs(b1x, second, b0x * first);
    corners[1].y = __fmsubs(b1y, second, b0y * first);
    corners[1].z = __fmsubs(b1z, second, b0z * first);
    first = random_range(0.35f, 1.55f);
    second = random_range(0.35f, 1.55f);
    n1x = -b1x;
    n1y = -b1y;
    n1z = -b1z;
    corners[2].x = __fmadds(n1x, second, b0x * first);
    corners[2].y = __fmadds(n1y, second, b0y * first);
    corners[2].z = __fmadds(n1z, second, b0z * first);
    first = random_range(0.35f, 1.55f);
    second = random_range(0.35f, 1.55f);
    corners[3].x = __fmsubs(n1x, second, b0x * first);
    corners[3].y = __fmsubs(n1y, second, b0y * first);
    corners[3].z = __fmsubs(n1z, second, b0z * first);
    scale = max_scale;
    if (scale > 5.0f) {
        for (i = 0; i < 4; i++) {
            VecCopy(&tmp, &center);
            tmp.x = __fmadds(corners[i].x, scale, tmp.x);
            tmp.y = __fmadds(corners[i].y, scale, tmp.y);
            tmp.z = __fmadds(corners[i].z, scale, tmp.z);
            bad = 0;
            ground = csnVecterUnder(&tmp, 0x16EF);
            if (ground != NULL) {
                if (ground->contact->point.y - tmp.y < -3.0f) {
                    bad = 1;
                }
            } else {
                bad = 1;
            }
            if (bad != 0) {
                corners[i].x *= 0.2f;
                corners[i].y *= 0.2f;
                corners[i].z *= 0.2f;
            }
        }
    }
}
