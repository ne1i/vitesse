// ---------------------------------------------------------------- Drawing
typedef struct {
    float crouch, grabBlend; int grab; bool tuck; float spin, flip; bool flipDiag;
    float squash, t, speed, steer, airK, tuckK, boostK;
} Pose;

static Vector3 V3(float x, float y, float z) { return (Vector3){ x, y, z }; }

// ---- maillages du personnage et shader (éclairage + brouillard + motif du jean)
static Mesh riderMesh[RP_COUNT];
static Material riderMat;
static Shader riderShader;
static Texture2D riderTex;
static bool riderOk = false;
static int locRView, locRFogC, locRFogD;
static void LoadRider(void) {
    // style Half-Life 1 / PS2 : éclairage par sommet (demi-Lambert, interpolé), texture pixel art sans filtrage
    const char *vs =
        "#version 330\n"
        "in vec3 vertexPosition; in vec3 vertexNormal; in vec2 vertexTexCoord;\n"
        "uniform mat4 mvp; uniform mat4 matModel; uniform mat4 matNormal;\n"
        "out vec3 wPos; out vec2 uv; out float light;\n"
        "void main(){ wPos=(matModel*vec4(vertexPosition,1.0)).xyz;\n"
        "  vec3 n=normalize((matNormal*vec4(vertexNormal,0.0)).xyz);\n"
        "  float h=dot(n, normalize(vec3(0.35,0.85,0.45)))*0.5+0.5;\n"
        "  light=0.40+0.72*h*h; uv=vertexTexCoord; gl_Position=mvp*vec4(vertexPosition,1.0); }\n";
    const char *fs =
        "#version 330\n"
        "in vec3 wPos; in vec2 uv; in float light;\n"
        "uniform sampler2D texture0; uniform vec4 colDiffuse; uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogDensity;\n"
        "out vec4 finalColor;\n"
        "void main(){\n"
        "  vec3 lit = texture(texture0, uv).rgb * light * colDiffuse.rgb;\n"
        "  float dist = length(wPos - viewPos); float fo = 1.0 - exp(-pow(dist * fogDensity, 2.0));\n"
        "  finalColor = vec4(mix(lit, fogColor, clamp(fo, 0.0, 1.0)), colDiffuse.a);\n"
        "}\n";
    riderShader = LoadShaderFromMemory(vs, fs);
    {
        static const unsigned char ATLAS_PNG[] = {
#embed "../assets/rider_atlas.png"
        };
        Image im = LoadImageFromMemory(".png", ATLAS_PNG, (int)sizeof ATLAS_PNG);
        riderTex = LoadTextureFromImage(im);
        UnloadImage(im);
        SetTextureFilter(riderTex, TEXTURE_FILTER_POINT);
        SetTextureWrap(riderTex, TEXTURE_WRAP_CLAMP);
    }
    locRView = GetShaderLocation(riderShader, "viewPos");
    locRFogC = GetShaderLocation(riderShader, "fogColor");
    locRFogD = GetShaderLocation(riderShader, "fogDensity");
    for (int i = 0; i < RP_COUNT; i++) {
        const RiderPartData *d = &RIDER_PARTS[i];
        Mesh m = { 0 };
        m.vertexCount = d->nv; m.triangleCount = d->ni / 3;
        m.vertices = MemAlloc(d->nv * 3 * sizeof(float)); m.normals = MemAlloc(d->nv * 3 * sizeof(float));
        m.texcoords = MemAlloc(d->nv * 2 * sizeof(float));
        m.indices = MemAlloc(d->ni * sizeof(unsigned short));
        for (int k = 0; k < d->nv; k++) {
            memcpy(&m.vertices[k * 3], &d->v[k * 8], 3 * sizeof(float));
            memcpy(&m.normals[k * 3], &d->v[k * 8 + 3], 3 * sizeof(float));
            memcpy(&m.texcoords[k * 2], &d->v[k * 8 + 6], 2 * sizeof(float));
        }
        memcpy(m.indices, d->idx, d->ni * sizeof(unsigned short));
        UploadMesh(&m, false);
        riderMesh[i] = m;
    }
    riderMat = LoadMaterialDefault();
    riderMat.shader = riderShader;
    riderMat.maps[MATERIAL_MAP_DIFFUSE].texture = riderTex;
    riderOk = true;
}
static void SetRiderFog(Vector3 fogC, float den) {
    if (!riderOk) return;
    SetShaderValue(riderShader, locRFogC, &fogC, SHADER_UNIFORM_VEC3);
    SetShaderValue(riderShader, locRFogD, &den, SHADER_UNIFORM_FLOAT);
}

// os : de a vers b, l'axe x du membre orienté vers "hint" ; rest = longueur modélisée ; bulge = gonflement radial
static Matrix MBone(Vector3 a, Vector3 b, Vector3 hint, float rest, float bulge) {
    Vector3 y = Vector3Subtract(b, a);
    float len = Vector3Length(y);
    if (len < 1e-4f) { y = V3(0, 1, 0); len = rest; } else y = Vector3Scale(y, 1.0f / len);
    Vector3 x = Vector3Subtract(hint, Vector3Scale(y, Vector3DotProduct(hint, y)));
    if (Vector3Length(x) < 1e-3f) x = fabsf(y.x) < 0.9f ? V3(1, 0, 0) : V3(0, 0, 1), x = Vector3Subtract(x, Vector3Scale(y, Vector3DotProduct(x, y)));
    x = Vector3Normalize(x);
    Vector3 z = Vector3CrossProduct(x, y);
    float sy = len / rest;
    Matrix m = { 0 };
    m.m0 = x.x * bulge; m.m1 = x.y * bulge; m.m2 = x.z * bulge;
    m.m4 = y.x * sy;    m.m5 = y.y * sy;    m.m6 = y.z * sy;
    m.m8 = z.x * bulge; m.m9 = z.y * bulge; m.m10 = z.z * bulge;
    m.m12 = a.x; m.m13 = a.y; m.m14 = a.z; m.m15 = 1;
    return m;
}
static Matrix MAt(Vector3 p, float yaw) { return MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(p.x, p.y, p.z)); }
// cinématique inverse à deux segments : position du coude / genou
static Vector3 IK2(Vector3 a, Vector3 c, float l1, float l2, Vector3 hint) {
    Vector3 d = Vector3Subtract(c, a);
    float L = Clamp(Vector3Length(d), 0.05f, l1 + l2 - 1e-3f);
    Vector3 dn = Vector3Normalize(d);
    float x = (L * L + l1 * l1 - l2 * l2) / (2 * L), h = sqrtf(fmaxf(l1 * l1 - x * x, 0));
    Vector3 hn = Vector3Normalize(Vector3Subtract(hint, Vector3Scale(dn, Vector3DotProduct(hint, dn))));
    return Vector3Add(Vector3Add(a, Vector3Scale(dn, x)), Vector3Scale(hn, h));
}
static void DrawPart(int part, Matrix m, Color tint) {
    riderMat.maps[MATERIAL_MAP_DIFFUSE].color = tint;
    DrawMesh(riderMesh[part], riderMat, m);
}

// personnage de profil sur la planche (planche selon Z, rider face à +X, nez de la planche vers +Z)
static void DrawRider(Vector3 pos, float psi, float pitch, float lean, Pose ps, Color tint) {
    if (!riderOk) return;
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    rlRotatef(psi / DEG, 0, 1, 0);
    rlRotatef(-pitch / DEG, 1, 0, 0);
    rlRotatef(lean / DEG, 0, 0, 1);
    // rotations de trick autour du centre de gravité
    rlTranslatef(0, 0.8f, 0);
    rlRotatef(ps.spin, 0, 1, 0);
    if (ps.flip != 0) { if (ps.flipDiag) rlRotatef(-ps.flip, 0.7071f, 0, 0.7071f); else rlRotatef(-ps.flip, 1, 0, 0); }
    rlTranslatef(0, -0.8f, 0);

    float g = ps.grabBlend, tk = ps.tuckK;
    float c = Clamp(ps.crouch + ps.squash, -0.2f, 1.25f);
    float hipY = 1.00f - 0.30f * c - 0.30f * g;
    Vector3 pel = V3(-0.04f - 0.05f * c - 0.04f * g, hipY, 0);
    DrawPart(RP_BOARD, MatrixIdentity(), tint);
    // jambes : pieds fixés aux fixations, genoux vers l'avant ; le jean flotte avec la vitesse
    float flut = 0.028f * Clamp(ps.speed / 60.0f, 0, 1.6f) + 0.035f * ps.airK;
    for (int s = 0; s < 2; s++) {
        float zs = s == 0 ? 1.0f : -1.0f;
        Vector3 ank = V3(0.0f, 0.17f, 0.25f * zs);
        Vector3 hp = Vector3Add(pel, V3(0, 0, 0.10f * zs));
        Vector3 kn = IK2(hp, ank, RIG_THIGH, RIG_SHIN, V3(1, 0, 0.25f));
        DrawPart(RP_SHOE, MAt(ank, zs > 0 ? -0.22f : 0.12f), tint);
        float w1 = 1 + flut * sinf(ps.t * 23 + s * 1.7f), w2 = 1 + flut * 0.8f * sinf(ps.t * 19 + s * 2.9f + 1);
        DrawPart(RP_SHIN, MBone(ank, kn, V3(1, 0, 0), RIG_SHIN, w1), tint);
        DrawPart(RP_THIGH, MBone(kn, hp, V3(1, 0, 0), RIG_THIGH, w2), tint);
    }
    // bassin et torse : penché en avant selon la flexion, épaules ouvertes vers le nez
    float bend = 0.18f + 0.42f * c + 0.45f * tk + 0.95f * g;
    Vector3 tdir = V3(sinf(bend), cosf(bend), 0);
    Vector3 thint = V3(cosf(0.35f), 0, sinf(0.35f));
    Vector3 pup = Vector3Normalize(Vector3Lerp(V3(0, 1, 0), tdir, 0.35f));
    DrawPart(RP_PELVIS, MBone(pel, Vector3Add(pel, Vector3Scale(pup, 0.2f)), V3(1, 0, 0), 0.2f, 1), tint);
    Vector3 neck = Vector3Add(pel, Vector3Scale(tdir, RIG_TORSO));
    Matrix mtorso = MBone(pel, neck, thint, RIG_TORSO, 1);
    DrawPart(RP_TORSO, mtorso, tint);
    DrawPart(RP_TANK, mtorso, tint);   // marcel : vêtement à part, porté par le torse
    Vector3 tx = Vector3Normalize(Vector3Subtract(thint, Vector3Scale(tdir, Vector3DotProduct(thint, tdir))));
    Vector3 tz = Vector3CrossProduct(tx, tdir);
    // tête : reste à peu près droite, regarde vers le nez de la planche (la pente)
    float headYaw = -0.85f - 0.15f * ps.steer, headPitch = -0.12f - 0.25f * (bend - 0.3f);
    Matrix mh = MatrixMultiply(MatrixMultiply(MatrixRotateZ(headPitch), MatrixRotateY(headYaw)), MatrixTranslate(neck.x, neck.y, neck.z));
    DrawPart(RP_HEAD, mh, tint);
    // bras
    Vector3 chest = Vector3Add(pel, Vector3Scale(tdir, RIG_TORSO - 0.10f));
    float sway = sinf(ps.t * 2.1f) * 0.02f;
    for (int s = 0; s < 2; s++) {
        float zs = s == 0 ? 1.0f : -1.0f;
        Vector3 sh = Vector3Add(chest, Vector3Scale(tz, 0.19f * zs));
        Vector3 ride = s == 0 ? V3(0.16f, -0.34f + 0.06f * ps.steer, 0.20f) : V3(0.06f, -0.36f - 0.06f * ps.steer, -0.18f);
        Vector3 air = V3(0.05f, -0.08f, 0.42f * zs);
        Vector3 tuck = V3(0.34f, -0.30f, -0.06f * zs);
        Vector3 boost = V3(-0.24f, -0.30f, 0.10f * zs);
        Vector3 off = Vector3Lerp(ride, air, ps.airK);
        off = Vector3Lerp(off, tuck, tk * (1 - ps.airK));
        off = Vector3Lerp(off, boost, ps.boostK * (1 - ps.airK) * (1 - tk));
        off.y += sway * zs; off.z += sway;
        Vector3 hand = Vector3Add(sh, off);
        // grabs : la main va chercher la carre côté orteils
        Vector3 gt = hand; bool uses = false;
        if (ps.grab == 1 && s == 0) { gt = V3(0.15f, 0.11f, 0.09f); uses = true; }       // Mute : main avant
        if (ps.grab == 2 && s == 1) { gt = V3(0.15f, 0.11f, -0.05f); uses = true; }      // Indy : main arrière
        if (ps.grab == 3) { gt = s == 0 ? V3(0.15f, 0.11f, 0.16f) : V3(0.15f, 0.11f, -0.12f); uses = true; }
        if (uses) hand = Vector3Lerp(hand, gt, g);
        Vector3 el = IK2(sh, hand, RIG_UPPERARM, RIG_FOREARM, V3(-0.4f, -1, 0.7f * zs));
        Vector3 fd = Vector3Normalize(Vector3Subtract(hand, el));
        Vector3 wr = Vector3Add(el, Vector3Scale(fd, RIG_FOREARM));
        DrawPart(RP_UPPERARM, MBone(sh, el, V3(1, 0, 0), RIG_UPPERARM, 1), tint);
        DrawPart(RP_FOREARM, MBone(el, wr, V3(1, 0, 0), RIG_FOREARM, 1), tint);
        DrawPart(RP_HAND, MBone(wr, Vector3Add(wr, Vector3Scale(fd, 0.1f)), V3(0, 0, zs), 0.1f, 1), tint);
    }
    rlPopMatrix();
}

// lissage des transitions d'animation + ressort des genoux (atterrissage, ollie)
static void AnimUpdate(Player *p, float dt) {
    p->animT += dt;
    bool air = p->air && p->airTime > 0.1f;
    p->airK += ((air ? 1.0f : 0.0f) - p->airK) * fminf(1, dt * 7);
    p->tuckK += ((p->tuck ? 1.0f : 0.0f) - p->tuckK) * fminf(1, dt * 9);
    p->boostK += ((p->boosting ? 1.0f : 0.0f) - p->boostK) * fminf(1, dt * 7);
    float sa = -110.0f * p->squash - 15.0f * p->squashV;
    p->squashV += sa * dt; p->squash += p->squashV * dt;
    p->squash = Clamp(p->squash, -0.25f, 0.6f);
}
static Pose PlayerPose(const Player *p) {
    Pose ps = { p->crouch, p->grabBlend, p->grabVis, p->tuck, p->spinVis, p->flipVis, p->flipDiag,
                p->squash, p->animT, PlayerSpeed(p), p->steer, p->airK, p->tuckK, p->boostK };
    return ps;
}
