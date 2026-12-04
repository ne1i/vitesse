// ---------------------------------------------------------------- Track
// type de sol d'un échantillon (couvre [i, i+1])
enum { K_GROUND = 0, K_PLATFORM = 1, K_VOID = 2 };
typedef struct { float px, pz, h, psi, theta, k, w, farL, farR; unsigned char kind; } Sample;
enum { OBJ_ROCK, OBJ_TREE, OBJ_PAD };
typedef struct { int type; float s, x, r; bool used, passed; } Obj;
enum { DEC_PINE, DEC_CACTUS, DEC_MESA, DEC_ISLET, DEC_CRYSTAL, DEC_PILLAR };
typedef struct { float s, x; Vector3 pos; float scale; Color col; bool hit; unsigned char kind; } Tree;

// ---------------------------------------------------------------- Thèmes visuels
enum { TH_SNOW, TH_CANYON, TH_SKY, TH_NEON, NUM_THEMES };
typedef struct {
    Color skyTop, skyBottom, fog;   // fond : haut, sous l'horizon ; fog = couleur d'horizon / brouillard
    float fogDen;
    Color main1, main2, mark, dash, stripe1, stripe2, edge, bank1, bank2, terr1, terr2;
    Color side, under, abyss;       // flancs et dessous des plateformes, fond des gouffres
    Color rock, rockLine, obst1, obst2, spray, part;
    float partFall;                 // vitesse verticale des particules ambiantes
    float keel;                     // profondeur de la quille sous les plateformes
    bool sun, sunStripes; Color sun1, sun2;
    bool arches;
} Theme;
static const Theme THEMES[NUM_THEMES] = {
    [TH_SNOW] = { { 90, 140, 210, 255 }, { 204, 222, 242, 255 }, { 204, 222, 242, 255 }, 1.0f / 480,
        { 250, 251, 255, 255 }, { 214, 224, 240, 255 }, { 165, 180, 208, 255 }, { 150, 172, 215, 255 }, { 225, 45, 60, 255 }, { 250, 250, 252, 255 },
        { 196, 212, 236, 255 }, { 214, 220, 234, 255 }, { 232, 236, 246, 255 }, { 214, 222, 236, 255 }, { 206, 214, 228, 255 },
        { 150, 160, 185, 255 }, { 110, 120, 145, 255 }, { 60, 70, 95, 255 },
        { 85, 88, 100, 255 }, { 40, 40, 50, 255 }, { 20, 70, 50, 255 }, { 30, 90, 60, 255 }, { 245, 250, 255, 255 }, { 255, 255, 255, 200 },
        -1.5f, 6, false, false, { 0 }, { 0 }, false },
    [TH_CANYON] = { { 70, 130, 205, 255 }, { 200, 150, 105, 255 }, { 236, 200, 158, 255 }, 1.0f / 520,
        { 228, 182, 124, 255 }, { 212, 163, 106, 255 }, { 150, 95, 55, 255 }, { 175, 112, 62, 255 }, { 205, 62, 32, 255 }, { 246, 236, 214, 255 },
        { 202, 142, 88, 255 }, { 196, 138, 84, 255 }, { 214, 154, 98, 255 }, { 192, 130, 80, 255 }, { 182, 121, 72, 255 },
        { 168, 98, 58, 255 }, { 120, 70, 42, 255 }, { 72, 36, 26, 255 },
        { 160, 88, 56, 255 }, { 95, 48, 28, 255 }, { 62, 122, 62, 255 }, { 82, 150, 72, 255 }, { 232, 192, 140, 255 }, { 245, 210, 160, 170 },
        -0.4f, 6, false, false, { 0 }, { 0 }, false },
    [TH_SKY] = { { 64, 84, 176, 255 }, { 168, 132, 196, 255 }, { 255, 186, 160, 255 }, 1.0f / 640,
        { 122, 204, 104, 255 }, { 102, 184, 88, 255 }, { 70, 140, 60, 255 }, { 244, 252, 232, 255 }, { 255, 255, 255, 255 }, { 255, 188, 58, 255 },
        { 92, 168, 78, 255 }, { 0 }, { 0 }, { 0 }, { 0 },
        { 158, 112, 74, 255 }, { 118, 88, 72, 255 }, { 168, 132, 196, 255 },
        { 136, 124, 146, 255 }, { 72, 62, 84, 255 }, { 120, 232, 255, 255 }, { 255, 150, 232, 255 }, { 255, 255, 255, 255 }, { 255, 238, 246, 200 },
        -0.6f, 9, true, false, { 255, 236, 180, 255 }, { 255, 150, 120, 255 }, false },
    [TH_NEON] = { { 6, 0, 18, 255 }, { 6, 0, 22, 255 }, { 58, 12, 80, 255 }, 1.0f / 720,
        { 24, 10, 44, 255 }, { 32, 13, 58, 255 }, { 95, 32, 150, 255 }, { 255, 40, 200, 255 }, { 0, 255, 238, 255 }, { 0, 140, 255, 255 },
        { 255, 40, 200, 255 }, { 0 }, { 0 }, { 0 }, { 0 },
        { 44, 14, 78, 255 }, { 16, 6, 32, 255 }, { 6, 0, 22, 255 },
        { 255, 40, 140, 255 }, { 255, 210, 250, 255 }, { 0, 255, 238, 255 }, { 255, 40, 200, 255 }, { 120, 255, 255, 255 }, { 130, 255, 255, 220 },
        0.0f, 1.6f, true, true, { 255, 210, 80, 255 }, { 255, 50, 170, 255 }, true },
};

typedef struct {
    const char *name;
    Sample smp[MAX_SAMPLES]; int n;
    Obj obj[MAX_OBJS]; int nobj;
    Tree tree[MAX_TREES]; int ntree;
    float startS, finishS, cpS[NUM_CP];
    bool cage; float lipS[32]; int nlip;
    int theme; bool floating;              // floating : plateformes suspendues (pas de terrain autour)
    float respS[64], respV[64]; int nresp; // points de reprise après une chute (position, vitesse)
    Model model; bool loaded;
} Track;

static Track T;
#define TH (&THEMES[T.theme])
static Shader fogShader;
static int locViewPos, locFogColor, locFogDensity;
static const Vector3 FOG_COLOR = { 0.80f, 0.87f, 0.95f };

static Sample S_at(float s) {
    float maxs = (float)(T.n - 2);
    if (s < 0) s = 0;
    if (s > maxs) s = maxs;
    int i = (int)s; float f = s - i;
    Sample a = T.smp[i], b = T.smp[i + 1], r = a; // r.kind = type de sol de [i, i+1]
    r.px = a.px + (b.px - a.px) * f;
    r.pz = a.pz + (b.pz - a.pz) * f;
    r.h = a.h + (b.h - a.h) * f;
    r.psi = a.psi + (b.psi - a.psi) * f;
    r.w = a.w + (b.w - a.w) * f;
    return r;
}
static float H(float s) { return S_at(s).h; }
static Vector3 TDir(float psi) { return (Vector3){ sinf(psi), 0, cosf(psi) }; }
static Vector3 TRight(float psi) { return (Vector3){ -cosf(psi), 0, sinf(psi) }; }
// position monde : s le long de la piste, x latéral (+ = droite), y absolu
static Vector3 TPos(float s, float x, float y) {
    Sample a = S_at(s);
    return (Vector3){ a.px - cosf(a.psi) * x, y, a.pz + sinf(a.psi) * x };
}
static Vector3 TPosG(float s, float x, float up) { return TPos(s, x, H(s) + up); }
#define OFFW 6.0f   // largeur du hors-piste (neige profonde) avant le mur
#define BANKH 2.0f  // hauteur du talus au mur
#define NO_GROUND -1.0e9f
static bool HasGround(float g) { return g > -1.0e8f; }
// hauteur du sol, y compris le talus hors-piste ; NO_GROUND au-dessus du vide ou à côté d'une plateforme
static float GroundY(float s, float x) {
    Sample a = S_at(s);
    if (a.kind == K_VOID) return NO_GROUND;
    float o = fabsf(x) - a.w * 0.5f;
    if (o <= 0) return a.h;
    if (a.kind == K_PLATFORM) return NO_GROUND;
    if (o <= OFFW) return a.h + o / OFFW * BANKH;
    return a.h + BANKH + (o - OFFW) * 0.15f;
}

// ---------------------------------------------------------------- Builder
static float bTheta, bW;
static double bPsi;
static unsigned char bKind = K_GROUND;

static void B_push(float theta, float k, float w) {
    if (T.n >= MAX_SAMPLES) return;
    Sample *sm = &T.smp[T.n++];
    memset(sm, 0, sizeof *sm);
    sm->theta = theta; sm->k = k; sm->w = w; sm->psi = (float)bPsi; sm->kind = bKind;
}
static float B_s(void) { return (float)(T.n - 1); }
static float HW(float s) { int i = (int)s; if (i < 0) i = 0; if (i >= T.n) i = T.n - 1; return T.smp[i].w * 0.5f; }
static void B_begin(const char *name, float thetaDeg, float w) {
    T.name = name; T.n = 0; T.nobj = 0; T.ntree = 0; T.cage = false; T.nlip = 0;
    T.theme = TH_SNOW; T.floating = false; T.nresp = 0; bKind = K_GROUND;
    // graine fixe par piste : les placements aléatoires (sapins, rochers) sont identiques à chaque chargement
    rngState = 2166136261u;
    for (const char *c = name; *c; c++) { rngState ^= (unsigned char)*c; rngState *= 16777619u; }
    bTheta = thetaDeg * DEG; bW = w; bPsi = 0;
    B_push(bTheta, 0, bW);
}
// segment : longueur (m), virage total (deg, + = droite), pente finale (deg, + = descente), largeur finale
static void seg(int len, float turnDeg, float thetaDeg, float w) {
    float t0 = bTheta, t1 = thetaDeg * DEG, w0 = bW, k = turnDeg * DEG / len;
    for (int j = 1; j <= len; j++) {
        float t = (float)j / len;
        bPsi -= k;
        bTheta = t0 + (t1 - t0) * t;
        bW = w0 + (w - w0) * t;
        B_push(bTheta, k, bW);
    }
}
// cassure nette de pente (tremplin)
static void lip(float thetaDeg) {
    bTheta = thetaDeg * DEG; T.smp[T.n - 1].theta = bTheta;
    if (T.nlip < 32) T.lipS[T.nlip++] = B_s();
}
// style de la piste : thème visuel, et plateformes suspendues ou sol classique
static void B_style(int theme, bool floating) {
    T.theme = theme; T.floating = floating;
    bKind = floating ? K_PLATFORM : K_GROUND;
    for (int i = 0; i < T.n; i++) T.smp[i].kind = bKind;
}
// vide : len mètres sans sol, pente nominale gapDeg (règle la hauteur de l'autre bord), puis pente afterDeg
static void gap(int len, float gapDeg, float afterDeg) {
    unsigned char k = bKind;
    bKind = K_VOID; bTheta = gapDeg * DEG;
    for (int j = 1; j <= len; j++) B_push(bTheta, 0, bW);
    bKind = k; bTheta = afterDeg * DEG;
}
// point de reprise après une chute : ici, avec cette vitesse (m/s)
static void respawn(float v) {
    if (T.nresp >= 64) return;
    T.respS[T.nresp] = B_s() + 2; T.respV[T.nresp] = v; T.nresp++;
}
static void rollers(int len, float baseDeg, float ampDeg, float wl, float turnDeg) {
    float k = turnDeg * DEG / len;
    for (int j = 1; j <= len; j++) {
        bPsi -= k;
        bTheta = (baseDeg + ampDeg * sinf(2 * PI * j / wl)) * DEG;
        B_push(bTheta, k, bW);
    }
}
static void addObj(int type, float s, float x, float r) {
    if (T.nobj >= MAX_OBJS) return;
    Obj *o = &T.obj[T.nobj++];
    o->type = type; o->s = s; o->x = x; o->r = r; o->used = o->passed = false;
}
static void pad(float s, float x) { addObj(OBJ_PAD, s, x, 1.8f); }
static void rock(float s, float x, float r) { addObj(OBJ_ROCK, s, x, r); }
static void treeO(float s, float x) { addObj(OBJ_TREE, s, x, 0.9f); }
static void scatterRocks(float s0, float s1, int count, unsigned int seed) {
    unsigned int save = rngState; rngState = seed;
    for (int i = 0; i < count; i++) {
        float s = frange(s0, s1); float hw = HW(s) - 2.0f;
        rock(s, frange(-hw, hw), frange(0.8f, 1.3f));
    }
    rngState = save;
}
// tri total (s, puis x, puis type) : qsort n'est pas stable et les libc rangent différemment les égalités
static int cmpObj(const void *a, const void *b) {
    const Obj *p = a, *q = b;
    if (p->s != q->s) return p->s < q->s ? -1 : 1;
    if (p->x != q->x) return p->x < q->x ? -1 : 1;
    return p->type - q->type;
}

static Color StripColor(int i, int j) {
    const Theme *th = TH;
    if (j == 5 || j == 7) // pointillés de couloir
        return ((i / 3) % 2) ? th->dash : StripColor(i, 4);
    if (j >= 4 && j <= 8) j = 4;
    else if (j > 8) j -= 4;
    switch (j) {
    case 0: case 8: return ((i / 15) % 2) ? th->terr2 : th->terr1;
    case 1: case 7: return ((i / 3) % 3 == 0) ? th->bank1 : th->bank2;
    case 2: case 6: return ((i / 4) % 2) ? th->stripe1 : th->stripe2;
    case 3: case 5: return th->edge;
    default: return (i % 50 == 0) ? th->mark : ((i / 6) % 2) ? th->main1 : th->main2;
    }
}
// dessus d'une plateforme : 7 bandes (bord, piste, pointillé, piste, pointillé, piste, bord)
static Color PlatColor(int i, int j) {
    const Theme *th = TH;
    if (j == 0 || j == 6) return ((i / 4) % 2) ? th->stripe1 : th->stripe2;
    if (j == 2 || j == 4) return ((i / 3) % 2) ? th->dash : th->main1;
    return (i % 50 == 0) ? th->mark : ((i / 6) % 2) ? th->main1 : th->main2;
}

// construction du maillage
typedef struct { float *v; unsigned char *c; int n, cap; } MeshB;
static void MBTri(MeshB *mb, Vector3 a, Vector3 b, Vector3 c, Color col, float shade) {
    if (mb->n + 3 > mb->cap) {
        int nc = mb->cap ? mb->cap * 2 : 65536;
        mb->v = MemRealloc(mb->v, nc * 3 * sizeof(float)); mb->c = MemRealloc(mb->c, nc * 4); mb->cap = nc;
    }
    float l = shade;
    if (l < 0) { // éclairage diffus simple (les faces vers le bas sont traitées comme vers le haut)
        static const Vector3 L = { 0.3405f, 0.8513f, 0.5108f };
        Vector3 nrm = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(c, a), Vector3Subtract(b, a)));
        if (nrm.y < 0) nrm = Vector3Negate(nrm);
        l = 0.62f + 0.38f * fmaxf(0, Vector3DotProduct(nrm, L));
    }
    unsigned char cc[4] = { (unsigned char)fminf(255, col.r * l), (unsigned char)fminf(255, col.g * l), (unsigned char)fminf(255, col.b * l), 255 };
    Vector3 t[3] = { a, b, c };
    for (int k = 0; k < 3; k++) {
        mb->v[mb->n * 3] = t[k].x; mb->v[mb->n * 3 + 1] = t[k].y; mb->v[mb->n * 3 + 2] = t[k].z;
        memcpy(&mb->c[mb->n * 4], cc, 4); mb->n++;
    }
}
static void MBQuad(MeshB *mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col, float shade) {
    MBTri(mb, a, b, c, col, shade); MBTri(mb, a, c, d, col, shade);
}
static Vector3 SPt(const Sample *sm, float x, float y) { return (Vector3){ sm->px - cosf(sm->psi) * x, sm->h + y, sm->pz + sinf(sm->psi) * x }; }
#define GROUND_PTS 14
static void GroundProfile(const Sample *sm, Vector3 *P) {
    float hw = sm->w * 0.5f, FL = sm->farL, FR = sm->farR, l3 = hw / 3;
    float xs[GROUND_PTS] = { -(hw + OFFW + FL), -(hw + OFFW), -hw, -hw + 1, -hw + 2.5f, -l3 - 0.15f, -l3 + 0.15f, l3 - 0.15f, l3 + 0.15f, hw - 2.5f, hw - 1, hw, hw + OFFW, hw + OFFW + FR };
    float ys[GROUND_PTS] = { BANKH + FL * 0.15f, BANKH, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, BANKH, BANKH + FR * 0.15f };
    for (int j = 0; j < GROUND_PTS; j++) P[j] = SPt(sm, xs[j], ys[j]);
}
#define PLAT_PTS 8
static void PlatProfile(const Sample *sm, Vector3 *P) {
    float hw = sm->w * 0.5f, l3 = hw / 3;
    float xs[PLAT_PTS] = { -hw, -hw + 0.7f, -l3 - 0.15f, -l3 + 0.15f, l3 - 0.15f, l3 + 0.15f, hw - 0.7f, hw };
    for (int j = 0; j < PLAT_PTS; j++) P[j] = SPt(sm, xs[j], 0);
}
// contour du dessous d'une plateforme : haut gauche, bas gauche, quille, bas droit, haut droit
static void PlatHull(const Sample *sm, Vector3 *Q) {
    float hw = sm->w * 0.5f, k = TH->keel;
    Q[0] = SPt(sm, -hw, 0); Q[1] = SPt(sm, -hw, -1.2f); Q[2] = SPt(sm, 0, -1.2f - k); Q[3] = SPt(sm, hw, -1.2f); Q[4] = SPt(sm, hw, 0);
}
#define CANYON_DEPTH 70.0f
static void GroundWall(MeshB *mb, const Sample *sm) { // paroi verticale au bord d'un gouffre
    Vector3 P[GROUND_PTS]; GroundProfile(sm, P);
    for (int j = 0; j < GROUND_PTS - 1; j++) {
        Vector3 a = P[j], b = P[j + 1], c = b, d = a;
        c.y = sm->h - CANYON_DEPTH; d.y = sm->h - CANYON_DEPTH;
        MBQuad(mb, a, b, c, d, TH->side, (j % 2) ? 0.85f : 0.75f);
    }
}
static void PlatCap(MeshB *mb, const Sample *sm) { // face avant / arrière d'une plateforme
    Vector3 Q[5]; PlatHull(sm, Q);
    Vector3 c = SPt(sm, 0, -0.6f);
    for (int j = 0; j < 4; j++) MBTri(mb, c, Q[j], Q[j + 1], TH->side, 0.7f);
    MBTri(mb, c, Q[4], Q[0], TH->side, 0.7f);
}

static void BuildMesh(void) {
    MeshB mb = { 0 };
    for (int i = 0; i < T.n - 1; i++) {
        Sample *s0 = &T.smp[i], *s1 = &T.smp[i + 1];
        if (s0->kind == K_GROUND) {
            Vector3 A[GROUND_PTS], B[GROUND_PTS];
            GroundProfile(s0, A); GroundProfile(s1, B);
            for (int j = 0; j < GROUND_PTS - 1; j++) MBQuad(&mb, A[j], A[j + 1], B[j + 1], B[j], StripColor(i, j), -1);
            if (s1->kind == K_VOID) GroundWall(&mb, s1);
        } else if (s0->kind == K_PLATFORM) {
            Vector3 A[PLAT_PTS], B[PLAT_PTS], QA[5], QB[5];
            PlatProfile(s0, A); PlatProfile(s1, B);
            for (int j = 0; j < PLAT_PTS - 1; j++) MBQuad(&mb, A[j], A[j + 1], B[j + 1], B[j], PlatColor(i, j), -1);
            PlatHull(s0, QA); PlatHull(s1, QB);
            for (int j = 0; j < 4; j++) MBQuad(&mb, QA[j], QA[j + 1], QB[j + 1], QB[j], (j == 0 || j == 3) ? TH->side : TH->under, (j == 0 || j == 3) ? 0.82f : (((i / 7) % 2) ? 0.62f : 0.55f));
            if (i == 0 || T.smp[i - 1].kind != K_PLATFORM) PlatCap(&mb, s0);
            if (s1->kind != K_PLATFORM) PlatCap(&mb, s1);
        } else if (!T.floating) { // gouffre dans un terrain : fond sombre
            Vector3 A[GROUND_PTS], B[GROUND_PTS];
            GroundProfile(s0, A); GroundProfile(s1, B);
            Vector3 a = A[0], b = A[GROUND_PTS - 1], c = B[GROUND_PTS - 1], d = B[0];
            a.y = b.y = s0->h - CANYON_DEPTH; c.y = d.y = s1->h - CANYON_DEPTH;
            MBQuad(&mb, a, b, c, d, TH->abyss, 1.0f);
            if (s1->kind == K_GROUND) GroundWall(&mb, s1);
        }
    }
    Mesh m = { 0 };
    m.vertexCount = mb.n; m.triangleCount = mb.n / 3;
    m.vertices = mb.v; m.colors = mb.c;
    UploadMesh(&m, false);
    T.model = LoadModelFromMesh(m);
    T.model.materials[0].shader = fogShader;
    T.loaded = true;
}

// décor stable (niveaux des joueurs) : chaque pas du décor a son propre tirage, indépendant des précédents,
// pour qu'une modification de la piste ne redistribue pas tous les sapins. Désactivé pour les pistes officielles.
static bool bStableDecor = false;
static void B_finish(unsigned int seed) {
    // positions
    T.smp[0].px = T.smp[0].pz = T.smp[0].h = 0;
    for (int i = 1; i < T.n; i++) {
        Sample *p = &T.smp[i - 1], *c = &T.smp[i];
        float ps = (p->psi + c->psi) * 0.5f;
        c->px = p->px + sinf(ps); c->pz = p->pz + cosf(ps);
        c->h = p->h - tanf(p->theta);
    }
    // largeur du terrain limitée à l'intérieur des virages (évite le repliement)
    static float rawL[MAX_SAMPLES], rawR[MAX_SAMPLES];
    for (int i = 0; i < T.n; i++) {
        float hw = T.smp[i].w * 0.5f, k = T.smp[i].k;
        float lim = fabsf(k) > 1e-5f ? 0.8f / fabsf(k) - hw - OFFW : 90;
        lim = Clamp(lim, 3, 90);
        rawL[i] = k < 0 ? lim : 90; rawR[i] = k > 0 ? lim : 90;
    }
    for (int i = 0; i < T.n; i++) {
        float l = 90, r = 90;
        for (int j = i - 80; j <= i + 80; j++) {
            if (j < 0 || j >= T.n) continue;
            if (rawL[j] < l) l = rawL[j];
            if (rawR[j] < r) r = rawR[j];
        }
        T.smp[i].farL = l; T.smp[i].farR = r;
    }
    // décor
    rngState = seed;
    if (!T.floating) {
        // sur le terrain : sapins (neige), cactus et mesas (canyon)
        int it = 0;
        for (float s = 5; s < T.n - 5 && T.ntree < MAX_TREES - 2; s += frange(2.5f, 6)) {
            if (bStableDecor) rngState = seed ^ (++it * 2654435761u);
            for (int side = -1; side <= 1; side += 2) {
                if (frand() > 0.75f) continue;
                Sample *sm = &T.smp[(int)s];
                if (sm->kind == K_VOID) continue;
                float F = side < 0 ? sm->farL : sm->farR;
                if (F < 4) continue;
                float off = frange(2, F);
                float hw = sm->w * 0.5f;
                Tree *t = &T.tree[T.ntree++];
                t->s = s; t->hit = false;
                t->x = side * (hw + OFFW + off);
                t->pos = TPos(s, t->x, sm->h + BANKH + off * 0.15f);
                t->scale = frange(0.6f, 1.5f);
                int g = (int)frange(0, 30);
                if (T.theme == TH_CANYON) {
                    t->kind = (off > 62 && frand() < 0.15f) ? DEC_MESA : DEC_CACTUS;
                    t->col = t->kind == DEC_MESA ? (Color){ (unsigned char)(170 + g), (unsigned char)(98 + g / 2), 60, 255 } : (Color){ 50 + g / 2, 112 + g, 58, 255 };
                    if (t->kind == DEC_MESA) t->scale = frange(0.8f, 1.5f);
                } else { t->kind = DEC_PINE; t->col = (Color){ 30 + g / 2, 75 + g, 60 + g / 2, 255 }; }
            }
        }
    } else {
        // dans le ciel : îlots et cristaux (archipel), piliers (néon)
        int it = 0;
        for (float s = 5; s < T.n - 5 && T.ntree < MAX_TREES - 2; s += frange(10, 22)) {
            if (bStableDecor) rngState = seed ^ (++it * 2654435761u);
            for (int side = -1; side <= 1; side += 2) {
                if (frand() > 0.7f) continue;
                Sample *sm = &T.smp[(int)s];
                Tree *t = &T.tree[T.ntree++];
                t->s = s; t->hit = false;
                float hw = sm->w * 0.5f;
                if (T.theme == TH_NEON) {
                    t->kind = DEC_PILLAR;
                    t->x = side * (hw + frange(7, 75));
                    t->scale = frange(40, 110);                          // hauteur
                    t->pos = TPos(s, t->x, sm->h - frange(30, 80));
                    t->col = frand() < 0.5f ? TH->obst1 : TH->obst2;
                } else {
                    t->kind = frand() < 0.3f ? DEC_CRYSTAL : DEC_ISLET;
                    t->x = side * (hw + frange(12, 95));
                    t->scale = t->kind == DEC_CRYSTAL ? frange(1.0f, 2.6f) : frange(1.5f, 5.5f);
                    t->pos = TPos(s, t->x, sm->h + frange(-60, 22));
                    int g = (int)frange(0, 40);
                    t->col = t->kind == DEC_CRYSTAL ? (frand() < 0.5f ? TH->obst1 : TH->obst2) : (Color){ 96 + g / 2, 180 + g / 2, 84, 255 };
                }
            }
        }
    }
    qsort(T.obj, T.nobj, sizeof(Obj), cmpObj);
    // checkpoints : jamais au-dessus du vide
    for (int i = 0; i < NUM_CP; i++) {
        float c = T.finishS * (i + 1) / (NUM_CP + 1);
        while (c < T.finishS - 1 && T.smp[(int)c].kind == K_VOID) c += 1;
        T.cpS[i] = c;
    }
    if (IsWindowReady()) BuildMesh();
}
