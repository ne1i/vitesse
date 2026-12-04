// VITESSE — jeu de descente axé vitesse / précision
// Contrôles : Q/D tourner, Z ollie (sol) / plonger (air), S position aéro (sol) / redresser (air),
//             Shift drift (charge le boost), Espace boost, R recommencer, Echap menu.
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "rider_model.h"   // personnage modélisé dans Blender (tools/rider_blender.py)

#define MAX_SAMPLES 6000
#define MAX_OBJS 1024
#define MAX_TREES 6000
#define GHOST_HZ 30
#define MAX_GHOST (GHOST_HZ * 600)
#define GRAV 20.0f
#define DEG (PI / 180.0f)
#define NUM_TRACKS 6
#define TRAINING NUM_TRACKS      // index menu du mode entraînement
#define NUM_MENU (NUM_TRACKS + 1)
#define NUM_CP 3

// ---------------------------------------------------------------- Texte (police par défaut de raylib)
static void DrawTextF(const char *t, int x, int y, int size, Color c) { DrawText(t, x, y, size, c); }
static int MeasureTextF(const char *t, int size) { return MeasureText(t, size); }

// ---------------------------------------------------------------- RNG
static unsigned int rngState = 1;
static float frand(void) { rngState = rngState * 1664525u + 1013904223u; return (rngState >> 8) / 16777216.0f; }
static float frange(float a, float b) { return a + (b - a) * frand(); }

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
        for (float s = 5; s < T.n - 5 && T.ntree < MAX_TREES - 2; s += frange(2.5f, 6)) {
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
        for (float s = 5; s < T.n - 5 && T.ntree < MAX_TREES - 2; s += frange(10, 22)) {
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

// ---------------------------------------------------------------- Track designs
static void Track1(void) {
    B_begin("1 - INITIATION", 10, 24);
    seg(40, 0, 10, 24); T.startS = 15;
    float s0 = B_s(); seg(220, 0, 18, 24);
    pad(s0 + 120, 0); pad(s0 + 190, 0);
    float c1 = B_s(); seg(200, 40, 18, 24);
    pad(c1 + 70, 8); pad(c1 + 140, 8); rock(c1 + 100, -6, 1.2f); rock(c1 + 160, -3, 1.0f);
    float c2 = B_s(); seg(180, -45, 20, 22);
    pad(c2 + 90, -7); rock(c2 + 50, 5, 1.0f); rock(c2 + 130, 0, 1.2f);
    seg(60, 0, 20, 22);
    float k1 = B_s(); seg(40, 0, 6, 22); lip(24); seg(140, 0, 20, 22);
    pad(k1 + 22, 0);
    seg(160, 0, 18, 22);
    float r1 = B_s(); seg(30, 0, 14, 22); rollers(360, 14, 7, 90, 0);
    rock(r1 + 140, -5, 1.0f); rock(r1 + 230, 5, 1.0f); pad(r1 + 300, 0);
    float c3 = B_s(); seg(220, 70, 17, 20);
    pad(c3 + 60, 6); pad(c3 + 110, 6); pad(c3 + 160, 6); rock(c3 + 90, -2, 1.0f); rock(c3 + 180, 2, 1.0f);
    seg(120, 0, 24, 20);
    float k2 = B_s(); seg(35, 0, 8, 20); lip(28); seg(110, 0, 22, 20);
    pad(k2 + 18, 3);
    float c4 = B_s(); seg(200, -50, 18, 20);
    pad(c4 + 80, -6); pad(c4 + 150, -6);
    float sl = B_s(); seg(260, 0, 20, 20);
    for (int i = 0; i < 6; i++) rock(sl + 40 + i * 32, (i % 2) ? 3.5f : -3.5f, 1.1f);
    pad(sl + 235, 0);
    seg(40, 0, 18, 20);
    T.finishS = B_s(); seg(60, 0, 12, 22); seg(300, 0, 3, 24);
    B_finish(101);
}

static void Track2(void) {
    B_begin("2 - COULOIR", 12, 18);
    seg(40, 0, 12, 18); T.startS = 15;
    float a = B_s(); seg(150, 0, 20, 16); pad(a + 90, 0);
    float b = B_s(); seg(150, 60, 20, 16); pad(b + 50, 5); pad(b + 110, 5); rock(b + 80, -4, 1.0f);
    float c = B_s(); seg(150, -60, 22, 16); pad(c + 50, -5); pad(c + 110, -5); rock(c + 80, 4, 1.0f);
    float g = B_s(); seg(200, 0, 22, 16);
    rock(g + 30, -5, 1.0f); rock(g + 30, -1.5f, 1.0f);
    rock(g + 75, 1.5f, 1.0f); rock(g + 75, 5, 1.0f);
    rock(g + 120, -5, 1.0f); rock(g + 120, -1.5f, 1.0f); pad(g + 120, 4);
    rock(g + 165, 1.5f, 1.0f); rock(g + 165, 5, 1.0f); pad(g + 165, -4);
    float k = B_s(); seg(30, 0, 6, 16); lip(26); seg(120, 0, 24, 18); pad(k + 15, 0);
    float r = B_s(); seg(20, 0, 16, 18); rollers(400, 16, 9, 70, 30);
    rock(r + 100, 3, 1.0f); rock(r + 200, -3, 1.0f); rock(r + 300, 0, 1.2f);
    float h1 = B_s(); seg(120, -80, 18, 16); pad(h1 + 40, -5); pad(h1 + 85, -5);
    float h2 = B_s(); seg(120, 80, 18, 16); pad(h2 + 40, 5); pad(h2 + 85, 5);
    seg(100, 0, 26, 16);
    float k2 = B_s(); seg(30, 0, 10, 16); lip(30); seg(100, 0, 26, 18); pad(k2 + 15, -3);
    float f = B_s(); seg(200, 30, 20, 18);
    for (int i = 0; i < 8; i++) treeO(f + 20 + i * 22, (i % 2) ? frange(1, 6) : -frange(1, 6));
    float r2 = B_s(); seg(20, 0, 18, 18); rollers(250, 18, 8, 60, 0); pad(r2 + 150, 0);
    float c2 = B_s(); seg(150, -40, 22, 18); pad(c2 + 70, -6);
    float e = B_s(); seg(150, 0, 20, 18); pad(e + 40, 0); pad(e + 100, 0);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(202);
}

static void Track3(void) {
    B_begin("3 - VERTIGE", 14, 20);
    seg(40, 0, 14, 20); T.startS = 15;
    seg(120, 0, 26, 20);
    float a = B_s(); seg(160, -70, 26, 18); pad(a + 50, -5); pad(a + 100, -5); rock(a + 75, 3, 1.1f);
    seg(60, 0, 28, 18);
    float k = B_s(); seg(30, 0, 10, 18); lip(32); seg(150, 0, 26, 20); pad(k + 15, 0);
    float b = B_s(); seg(140, 90, 24, 18); pad(b + 45, 5); pad(b + 95, 5); rock(b + 70, -5, 1.2f);
    float c = B_s(); seg(140, -90, 24, 18); pad(c + 45, -5); pad(c + 95, -5); rock(c + 70, 5, 1.2f);
    float d = B_s(); seg(260, 0, 28, 18);
    scatterRocks(d + 20, d + 240, 16, 77);
    pad(d + 60, 0); pad(d + 180, 0);
    float r = B_s(); seg(20, 0, 22, 18); rollers(300, 22, 10, 65, -30); pad(r + 160, 0);
    float k2 = B_s(); seg(25, 0, 12, 18); lip(34); seg(120, 0, 28, 20); pad(k2 + 12, 0);
    float e = B_s(); seg(200, 120, 22, 20);
    for (int i = 0; i < 4; i++) pad(e + 30 + i * 42, 6);
    rock(e + 100, -3, 1.2f);
    seg(80, 0, 30, 18);
    float k3 = B_s(); seg(25, 0, 14, 18); lip(35); seg(140, 0, 24, 20); pad(k3 + 12, 0);
    float f = B_s(); seg(220, 0, 26, 16);
    for (int i = 0; i < 7; i++) treeO(f + 25 + i * 28, (i % 2) ? 3.0f : -3.0f);
    float g = B_s(); seg(120, -45, 24, 18); pad(g + 60, -5);
    seg(40, 0, 22, 18);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(303);
}

// ---- 4 : CANYON (désert) — sol classique coupé de gouffres
static void Track4(void) {
    B_begin("4 - CANYON", 10, 22); B_style(TH_CANYON, false);
    seg(40, 0, 10, 22); T.startS = 15;
    float a = B_s(); seg(180, 0, 17, 20); pad(a + 100, 0);
    float c1 = B_s(); seg(170, 45, 17, 20); pad(c1 + 60, 6); pad(c1 + 115, 6); rock(c1 + 90, -5, 1.1f);
    // gouffre 1 : simple, on plonge
    respawn(42);
    float g1 = B_s(); seg(70, 0, 16, 20); pad(g1 + 35, 0);
    seg(25, 0, 4, 20); lip(14); gap(26, 18, 14); seg(150, 0, 18, 20);
    float c2 = B_s(); seg(160, -50, 18, 18); pad(c2 + 55, -5); pad(c2 + 105, -5); rock(c2 + 80, 4, 1.0f);
    // gouffre 2 : il faut remonter, donc de la vitesse
    respawn(48);
    float g2 = B_s(); seg(90, 0, 20, 18); pad(g2 + 30, -3); pad(g2 + 60, 3);
    seg(30, 0, -8, 18); lip(-8); gap(22, -2, 16); seg(140, 0, 20, 18);
    rollers(220, 18, 7, 70, 25);
    // double gouffre avec une mesa au milieu
    respawn(45);
    float g3 = B_s(); seg(70, 0, 16, 18); pad(g3 + 40, 0);
    seg(20, 0, 5, 18); lip(14); gap(22, 18, 10); seg(45, 0, 10, 16);
    lip(16); gap(24, 22, 16); seg(160, 0, 20, 18);
    float c3 = B_s(); seg(180, 60, 18, 18); pad(c3 + 70, 6); pad(c3 + 130, 6); rock(c3 + 100, -4, 1.1f);
    seg(60, 0, 20, 18);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(404);
}

// ---- 5 : ARCHIPEL — îles flottantes au coucher du soleil
static void Track5(void) {
    B_begin("5 - ARCHIPEL", 10, 18); B_style(TH_SKY, true);
    seg(50, 0, 10, 18); T.startS = 15;
    float a = B_s(); seg(160, 0, 15, 18); pad(a + 90, 0);
    seg(25, 0, 4, 18); lip(16); gap(22, 24, 15);
    // île 2 : en virage
    respawn(40);
    float i2 = B_s(); seg(170, 35, 15, 18); pad(i2 + 70, 4); pad(i2 + 120, 4);
    seg(25, 0, 3, 16); lip(15); gap(24, 24, 15);
    // île 3 : se rétrécit en pont, puis saut vers le haut
    respawn(42);
    float i3 = B_s(); seg(110, 0, 16, 14); rock(i3 + 60, -3, 1.0f);
    seg(60, 0, 17, 10);
    float r3 = B_s(); seg(50, 0, 12, 14); pad(r3 + 10, 0); pad(r3 + 35, 0);
    seg(28, 0, -7, 14); lip(-7); gap(18, -2, 14);
    // île 4 : longue courbe puis lacets
    respawn(46);
    float i4 = B_s(); seg(180, -60, 15, 18); pad(i4 + 60, -4); pad(i4 + 120, -4);
    seg(130, 55, 14, 16); rock(B_s() - 60, 3, 1.0f);
    seg(30, 0, 3, 16); lip(20); gap(30, 28, 18);
    // île 5 : bosses suspendues
    respawn(44);
    float i5 = B_s(); seg(120, 0, 15, 18); pad(i5 + 50, 0);
    rollers(180, 14, 5, 60, 0);
    seg(25, 0, 4, 18); lip(16); gap(22, 26, 14);
    // île finale
    respawn(44);
    seg(140, 0, 14, 20);
    T.finishS = B_s(); seg(60, 0, 8, 20); seg(200, 0, 3, 20);
    B_finish(505);
}

// ---- 6 : NEON — rails lumineux dans le vide, très rapide
static void Track6(void) {
    B_begin("6 - NEON", 14, 20); B_style(TH_NEON, true);
    seg(40, 0, 14, 20); T.startS = 15;
    float a = B_s(); seg(200, 0, 22, 20); pad(a + 80, 0); pad(a + 150, 0);
    seg(20, 0, 8, 20); lip(24); gap(30, 30, 22);
    // rail en courbe
    respawn(55);
    float b = B_s(); seg(150, 0, 22, 18); pad(b + 70, 0);
    seg(150, 70, 20, 16); rock(B_s() - 70, -3, 1.0f);
    // trous en rythme
    respawn(55);
    seg(60, 0, 20, 14);
    for (int i = 0; i < 4; i++) { gap(14, 28, 20); seg(36, 0, 20, 14); }
    // grand saut montant, avec boost
    respawn(55);
    float c = B_s(); seg(80, 0, 18, 18); pad(c + 25, 0); pad(c + 55, 0);
    seg(30, 0, -10, 18); lip(-10); gap(28, -4, 18);
    respawn(58);
    float d = B_s(); seg(200, -45, 22, 18); pad(d + 90, -4); rock(d + 140, 3, 1.1f);
    // rail étroit puis dernier vide
    seg(120, 0, 22, 10);
    seg(20, 0, 8, 12); lip(26); gap(32, 36, 22);
    respawn(58);
    seg(160, 0, 18, 20);
    T.finishS = B_s(); seg(60, 0, 10, 20); seg(200, 0, 3, 20);
    B_finish(606);
}

static void (*TRACKS[NUM_TRACKS])(void) = { Track1, Track2, Track3, Track4, Track5, Track6 };

// cage d'entraînement : large, fermée, tremplins de taille croissante, boucle infinie
static void TrackTraining(void) {
    B_begin("ENTRAINEMENT", 8, 36);
    seg(60, 0, 8, 36); T.startS = 15;
    // tremplin S (~1.2 s de vol)
    seg(80, 0, 8, 36); seg(25, 0, -2, 36); lip(20); seg(100, 0, 20, 36); seg(60, 0, 8, 36);
    seg(80, 0, 8, 36);
    // tremplin M (~2 s)
    seg(30, 0, -6, 36); lip(24); seg(140, 0, 24, 36); seg(80, 0, 8, 36); seg(80, 0, 8, 36);
    // bosses
    seg(20, 0, 8, 36); rollers(280, 8, 7, 70, 0); seg(60, 0, 8, 36);
    // tremplin L (~2.6 s)
    float c = B_s(); seg(60, 0, 8, 36); pad(c + 30, 0);
    seg(35, 0, -12, 36); lip(26); seg(170, 0, 26, 36); seg(100, 0, 8, 36); seg(80, 0, 8, 36);
    // tremplin géant (3.5 s et plus : Double Cork 1080)
    float d = B_s(); seg(60, 0, 8, 36); pad(d + 20, 0); pad(d + 40, 0); pad(d + 20, -8); pad(d + 20, 8);
    seg(40, 0, -10, 36); lip(28); seg(320, 0, 28, 36); seg(120, 0, 8, 36);
    seg(60, 0, 8, 36);
    T.finishS = B_s(); seg(150, 0, 6, 36);
    T.cage = true;
    B_finish(404);
}

// ---------------------------------------------------------------- Effects
typedef struct { char text[48]; Color col; float life, max; } Popup;
static Popup popups[6];
static float gShake = 0, gFlash = 0;
// stats du mode entraînement
static char lastComboName[160] = "", bestComboName[160] = "";
static float lastComboScore = 0, bestComboScore = 0, lastLandErr = -1;
static int tricksLanded = 0, tricksCrashed = 0;
static bool slowmo = false;
static Color gFlashCol = WHITE;
static void RecEvent(const char *t, Color c); // replay : défini plus bas
static void AddPopup(const char *t, Color c) {
    RecEvent(t, c);
#ifdef SIM_LOG
    printf("      [%s]\n", t);
#endif
    for (int i = 5; i > 0; i--) popups[i] = popups[i - 1];
    strncpy(popups[0].text, t, 47); popups[0].text[47] = 0;
    popups[0].col = c; popups[0].life = popups[0].max = 1.3f;
}
static void Flash(Color c, float a) { gFlashCol = c; gFlash = a; }

typedef struct { Vector3 p, v; float life, max, size; Color c; } Part;
#define MAX_PARTS 600
static Part parts[MAX_PARTS];
static int partIdx = 0;
static void Spawn(Vector3 p, Vector3 v, float life, float size, Color c) {
    Part *q = &parts[partIdx]; partIdx = (partIdx + 1) % MAX_PARTS;
    q->p = p; q->v = v; q->life = q->max = life; q->size = size; q->c = c;
}

#define NUM_SNOW 500
static Vector3 snow[NUM_SNOW];
#define NUM_LINES 90
typedef struct { float ang, r, len, w; } SpeedLine;
static SpeedLine slines[NUM_LINES];

// ---------------------------------------------------------------- Player
typedef struct { int spins, flips; bool flipFirst; int dir; int grab; float grabTime; } TUnit;
#define MAX_UNITS 8
typedef struct {
    float s, prevS, x, y, v, vh, vy, a, pitch, steer, lean;
    bool air; float airTime;
    float meter; bool boosting, tuck, drift; float wobble;
    bool zLock;
    float dsdt;
    bool offTrack; float offTime;
    float takeoffPitch, pitchHold;
    float driftTime; int driftDir;
    float fallT, lastSafeS;   // chute dans le vide en cours (s), dernier s où l'on touchait le sol
    float squash, squashV, animT, airK, tuckK, boostK; bool animPrevAir; // animation (ressorts, transitions)
    // tricks
    int tq[4], tqDir[4], tqn;            // file d'actions (0 = spin 180, 1 = flip)
    int tCur, tCurDir; float tT, tDur; bool tActive, unitOpen;
    TUnit units[MAX_UNITS]; int nu;
    float spinBase, spinVis, flipVis; bool flipDiag;
    int grabNow, grabVis; float grabBlend, crouch;
} Player;
typedef struct { bool left, right, up, down, boost, drift, upPressed; bool gH, gJ, kPressed, lPressed; } Input;

static Player P;
static float sprayAcc = 0;

static float PlayerSpeed(const Player *p) { return p->air ? sqrtf(p->vh * p->vh + p->vy * p->vy) : p->v; }
static bool RealAir(const Player *p) { return p->air && p->airTime > 0.1f; }
static Vector3 PlayerVel(const Player *p) {
    Sample sm = S_at(p->s);
    Vector3 d = TDir(sm.psi - p->a);
    float vh = p->air ? p->vh : p->v * cosf(sm.theta);
    return (Vector3){ d.x * vh, p->vy, d.z * vh };
}
static Vector3 PlayerPos(const Player *p) { return TPos(p->s, p->x, p->y); }

static void LandBurst(const Player *p, int n) {
    Vector3 pos = PlayerPos(p), vel = PlayerVel(p);
    for (int i = 0; i < n; i++)
        Spawn(pos, (Vector3){ vel.x * 0.8f + frange(-8, 8), frange(2, 7), vel.z * 0.8f + frange(-8, 8) }, frange(0.3f, 0.6f), frange(0.06f, 0.18f), WHITE);
}

// ---------------------------------------------------------------- Atterrissage
#define LAND_PERFECT 8.0f
#define LAND_GOOD 16.0f
#define LAND_MEH 28.0f
// écart (deg) entre la planche et la pente, + cap au-delà de 8° de tolérance
static float LandErr(float pitch, float a, float tl) {
    return fabsf(pitch + tl) / DEG + 0.4f * fmaxf(0, fabsf(a) / DEG - 8.0f);
}
static Color LandColor(float err) {
    return err < LAND_PERFECT ? (Color){ 80, 255, 120, 255 } : err < LAND_GOOD ? (Color){ 220, 255, 100, 255 } : err < LAND_MEH ? (Color){ 255, 200, 60, 255 } : (Color){ 255, 70, 70, 255 };
}

// ---------------------------------------------------------------- Tricks
#define SPIN_DUR 0.28f
#define FLIP_DUR 0.45f
static const char *GRAB_NAMES[4] = { "", "Mute", "Indy", "Truck Driver" };

static bool UnitValid(const TUnit *u) { return u->spins > 0 || u->flips > 0 || (u->grab && u->grabTime >= 0.25f); }
static void UnitName(const TUnit *u, char *out, int n) {
    char rot[48] = "";
    int s = u->spins, f = u->flips;
    if (f == 0 && s > 0) snprintf(rot, sizeof rot, "%s %d", u->dir < 0 ? "BS" : "FS", 180 * s);
    else if (s == 0 && f > 0) snprintf(rot, sizeof rot, "%s", f == 1 ? "Backflip" : f == 2 ? "Double Backflip" : "Triple Backflip");
    else if (f == 1) snprintf(rot, sizeof rot, "%s %d", u->flipFirst ? "Misty" : "Rodeo", 180 * s + 360);
    else if (f >= 2) snprintf(rot, sizeof rot, "%s Cork %d", f == 2 ? "Double" : "Triple", 180 * s + 180 * f + 180);
    bool g = u->grab && u->grabTime >= 0.25f;
    if (rot[0] && g) snprintf(out, n, "%s %s", rot, GRAB_NAMES[u->grab]);
    else if (rot[0]) snprintf(out, n, "%s", rot);
    else if (g) snprintf(out, n, "%s", GRAB_NAMES[u->grab]);
    else out[0] = 0;
}
static float UnitScore(const TUnit *u) {
    float b = 100.0f * u->spins + 250.0f * u->flips;
    if (u->spins && u->flips) b *= 1.5f;              // rotations désaxées : plus dur
    if (u->grab && u->grabTime >= 0.25f) b += 60 + 120 * fminf(u->grabTime, 2.0f) + (u->grab == 3 ? 40 : 0);
    return b;
}
static float ComboScore(const Player *p) {
    float sc = 0; int nv = 0;
    for (int i = 0; i < p->nu; i++) if (UnitValid(&p->units[i])) { sc += UnitScore(&p->units[i]); nv++; }
    if (nv > 1) sc *= 1 + 0.25f * (nv - 1);              // multiplicateur de combo
    return sc;
}
static void ComboName(const Player *p, char *out, int n) {
    out[0] = 0;
    for (int i = 0; i < p->nu; i++) {
        if (!UnitValid(&p->units[i])) continue;
        char u[64]; UnitName(&p->units[i], u, sizeof u);
        if (out[0]) strncat(out, " + ", n - strlen(out) - 1);
        strncat(out, u, n - strlen(out) - 1);
    }
}
// vitesse gagnée : seulement pour un gros combo
static float ComboBonus(float score) { return Clamp((score - 300) / 2500.0f, 0, 0.40f); }
static void TrickResetAir(Player *p) { p->pitchHold = 0; p->tqn = 0; p->tActive = false; p->unitOpen = false; p->nu = 0; p->flipVis = 0; }
static TUnit *OpenUnit(Player *p) {
    if (!p->unitOpen) {
        if (p->nu >= MAX_UNITS) return NULL;
        memset(&p->units[p->nu++], 0, sizeof(TUnit));
        p->unitOpen = true;
    }
    return &p->units[p->nu - 1];
}
static void UpdateTricks(Player *p, Input in, float dt) {
    bool real = p->air && p->airTime > 0.1f;
    int g = 0;
    if (real) {
        if (in.kPressed && p->tqn < 4) { p->tq[p->tqn] = 0; p->tqDir[p->tqn] = in.left ? -1 : 1; p->tqn++; }
        if (in.lPressed && p->tqn < 4) { p->tq[p->tqn] = 1; p->tqDir[p->tqn] = 1; p->tqn++; }
        g = (in.gH && in.gJ) ? 3 : in.gJ ? 2 : in.gH ? 1 : 0;
    }
    p->grabNow = g;
    if (g) p->grabVis = g;
    // démarrer l'action suivante
    if (!p->tActive && p->tqn > 0) {
        int a = p->tq[0], d = p->tqDir[0];
        for (int i = 1; i < p->tqn; i++) { p->tq[i - 1] = p->tq[i]; p->tqDir[i - 1] = p->tqDir[i]; }
        p->tqn--;
        TUnit *u = OpenUnit(p);
        if (u) {
            if (u->spins == 0 && u->flips == 0) { u->flipFirst = (a == 1); u->dir = d; }
            if (a == 0) u->spins++; else u->flips++;
            if (a == 1) p->flipDiag = u->spins > 0; // flip après un spin = désaxé (rodeo / cork)
        }
        p->tCur = a; p->tCurDir = d; p->tT = 0; p->tDur = a == 0 ? SPIN_DUR : FLIP_DUR; p->tActive = true;
    }
    if (g && real) {
        TUnit *u = OpenUnit(p);
        if (u) { u->grabTime += dt; if (g > u->grab) u->grab = g; }
    }
    if (p->tActive) {
        p->tT += dt;
        float k = Clamp(p->tT / p->tDur, 0, 1), sm = k * k * (3 - 2 * k);
        if (p->tCur == 0) p->spinVis = p->spinBase + p->tCurDir * 180 * sm;
        else p->flipVis = 360 * sm;
        if (p->tT >= p->tDur) {
            if (p->tCur == 0) { p->spinBase += p->tCurDir * 180; p->spinVis = p->spinBase; }
            else p->flipVis = 0;
            p->tActive = false;
        }
    }
    if (p->unitOpen && !p->tActive && p->tqn == 0 && !g) p->unitOpen = false;
    // au sol : "revert" vers l'orientation normale
    if (!p->air) {
        float target = roundf(p->spinBase / 360.0f) * 360.0f;
        float d = target - p->spinBase, st = 900 * dt;
        p->spinBase += Clamp(d, -st, st);
        p->spinVis = p->spinBase;
        p->flipVis = 0;
    }
    // pose
    float ct = p->tuck ? 0.85f : g ? 1.0f : real ? 0.45f : 0.25f;
    p->crouch += (ct - p->crouch) * fminf(1, dt * 12);
    p->grabBlend += ((g ? 1.0f : 0.0f) - p->grabBlend) * fminf(1, dt * 16);
}

static int FirstObj(float s) {
    int lo = 0, hi = T.nobj;
    while (lo < hi) { int m = (lo + hi) / 2; if (T.obj[m].s < s) lo = m + 1; else hi = m; }
    return lo;
}

static void AnimUpdate(Player *p, float dt); // animation du personnage (défini plus bas)
static bool gCamSnap = false; // la caméra doit se replacer d'un coup (reprise après chute)
static int gFalls = 0;
static void StartFall(Player *p) {
    p->fallT = 0.0001f; gFalls++;
    AddPopup("DANS LE VIDE !", (Color){ 255, 70, 70, 255 }); Flash(RED, 0.3f);
}
// reprise au dernier point de reprise déjà atteint, avec une vitesse qui permet de repartir
static void Respawn(Player *p) {
    float rs = T.startS, rv = 18;
    for (int i = 0; i < T.nresp; i++) if (T.respS[i] <= p->lastSafeS + 0.5f) { rs = T.respS[i]; rv = T.respV[i]; }
    float meter = p->meter;
    memset(p, 0, sizeof *p);
    Sample sm = S_at(rs);
    p->s = p->prevS = p->lastSafeS = rs; p->v = rv; p->meter = meter;
    p->y = GroundY(rs, 0); p->vy = -sinf(sm.theta) * rv; p->pitch = -sm.theta;
    gCamSnap = true;
    AddPopup("REPRISE", (Color){ 255, 220, 120, 255 });
}

static void StepPlayer(Player *p, Input in, float dt) {
    AnimUpdate(p, dt);
    if (p->fallT > 0) { // chute dans le vide : on continue de tomber, puis reprise
        p->fallT += dt;
        p->vy -= GRAV * dt; p->y += p->vy * dt;
        Sample fs = S_at(p->s);
        float denom = fmaxf(0.3f, 1 - fs.k * p->x);
        p->prevS = p->s; p->dsdt = p->vh * cosf(p->a) / denom;
        p->s += p->dsdt * dt; p->x += p->vh * sinf(p->a) * dt; p->a -= fs.k * p->dsdt * dt;
        if (p->s > T.n - 3) p->s = T.n - 3;
        if (p->fallT > 0.9f) Respawn(p);
        return;
    }
    Sample sm = S_at(p->s);
    float th = sm.theta, k = sm.k;
    float target = (in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f);
    p->steer += (target - p->steer) * fminf(1, dt * 18);
    float sp01 = Clamp(p->v / 100.0f, 0, 1);
    p->tuck = in.down && !RealAir(p);
    p->drift = in.drift && !RealAir(p) && fabsf(p->steer) > 0.2f;
    float maxTurn = Lerp(1.9f, 1.15f, sp01);
    if (p->tuck) maxTurn *= 0.65f;
    if (p->drift) maxTurn *= 1.7f;
    maxTurn *= 1.0f - 0.6f * p->wobble;
    bool boostOn = in.boost && p->meter > 0.0f;
    p->boosting = boostOn;
    if (boostOn) { p->meter -= 0.38f * dt; if (p->meter < 0) p->meter = 0; }
    p->wobble = fmaxf(0, p->wobble - dt * 1.2f);
    if (!in.up) p->zLock = false;
    p->prevS = p->s;
    UpdateTricks(p, in, dt);
    p->lean += ((RealAir(p) ? 0 : p->steer * (0.25f + 0.35f * sp01) * (p->drift ? 1.5f : 1.0f)) - p->lean) * fminf(1, dt * 10);

    if (!p->air) {
        float turn = p->steer * maxTurn;
        p->a += turn * dt;
        float c = p->tuck ? 0.0009f : 0.0016f;
        float acc = GRAV * sinf(th) * cosf(p->a) - c * p->v * p->v - 0.5f;
        acc -= fabsf(turn) * p->v * 0.042f;                       // carver coûte de la vitesse
        if (p->drift) {
            acc -= p->v * 0.08f;
            // la charge exige un drift tenu dans le même sens (le gauche-droite ne rapporte rien),
            // et on ne charge pas en boostant : le gain max (0.30/s) reste sous la conso du boost (0.38/s)
            int dir = p->steer > 0 ? 1 : -1;
            if (dir != p->driftDir) { p->driftDir = dir; p->driftTime = 0; }
            p->driftTime += dt;
            if (!boostOn && p->driftTime > 0.35f)
                p->meter += fabsf(p->steer) * Clamp(p->v / 60.0f, 0, 1.0f) * 0.30f * dt;
        } else p->driftTime = 0;
        float edge = fabsf(p->x) - sm.w * 0.5f;
        if (edge > 0) {                                   // HORS PISTE : neige profonde
            acc -= p->v * 0.2f + 1.5f;                  // plafonne vers 80-90 km/h
            p->meter -= 0.25f * dt;
            p->wobble = fmaxf(p->wobble, 0.35f);
        } else if (edge > -2.5f) acc -= p->v * 0.10f;      // bord de piste : léger frein
        if (boostOn) acc += 30.0f;
        p->v += acc * dt;
        if (p->v < 3) p->v = 3;
        float vh = p->v * cosf(th);
        float denom = fmaxf(0.3f, 1 - k * p->x);
        p->dsdt = vh * cosf(p->a) / denom;
        // vitesse verticale si on continuait sur la pente actuelle, à la vitesse actuelle
        float vyPrev = -tanf(th) * p->dsdt;
        p->s += p->dsdt * dt;
        p->x += vh * sinf(p->a) * dt;
        p->a -= k * p->dsdt * dt;
        float hn = GroundY(p->s, p->x);
        bool stick = in.down && HasGround(hn); // S : collé au sol, aucun décollage possible (sauf s'il n'y a plus de sol)
        if (in.upPressed && !stick) { // ollie
            p->air = true; p->airTime = 0; p->vh = vh * 0.97f; p->vy = vyPrev + 7.5f; p->y += p->vy * dt;
            p->pitch = -th; p->zLock = true; p->takeoffPitch = p->pitch; TrickResetAir(p);
            p->squashV -= 2.0f; // extension de l'ollie
            LandBurst(p, 10);
        } else {
            float yb = p->y + vyPrev * dt - 0.5f * GRAV * dt * dt;
            float thN = S_at(p->s).theta;
            if (!HasGround(hn) || (yb > hn + 0.0005f && !stick)) {
                p->air = true; p->airTime = 0; p->vh = vh; p->vy = vyPrev - GRAV * dt; p->y = yb; p->pitch = -th; p->takeoffPitch = p->pitch; TrickResetAir(p);
            } else if (yb > hn + 0.0005f) {
                // collé au sol alors que la pente casse sous nous : absorption.
                // rediriger l'élan coûte cos(cassure) : ~0 sur une bosse douce, ~-25% sur une grosse lèvre
                float d = thN - th;
                if (d > 0) {
                    p->v *= cosf(d);
                    if (d > 0.08f) { gShake += d * 3; LandBurst(p, (int)(d * 60)); }
                }
                p->y = hn; p->pitch = -thN;
                p->vy = -tanf(thN) * p->dsdt;    // vitesse verticale cohérente avec la pente (pas de pic)
            } else {
                p->vy = (hn - p->y) / dt; p->y = hn; p->pitch = -thN;
            }
        }
    } else {
        p->airTime += dt;
        bool real = RealAir(p);
        float g = GRAV;
        if (real) {
            // tapoter = réglage fin (~40°/s), maintenir = accélère jusqu'à ~110°/s
            bool zUp = in.up && !p->zLock;
            if (zUp || in.down) p->pitchHold += dt; else p->pitchHold = 0;
            float prate = 1.9f * fminf(1.0f, 0.37f + p->pitchHold * 2.2f);
            if (zUp) { p->pitch -= prate * dt; g *= 1.7f; }
            if (in.down) { p->pitch += prate * dt; g *= 0.85f; }
        }
        p->vy -= g * dt;
        float c = in.down ? 0.0009f : 0.0016f;
        p->vh -= c * p->vh * p->vh * dt * 0.6f;
        if (boostOn) p->vh += 30.0f * dt;
        float turn = real ? p->steer * 0.8f : p->steer * maxTurn;
        p->a += turn * dt;
        float denom = fmaxf(0.3f, 1 - k * p->x);
        p->dsdt = p->vh * cosf(p->a) / denom;
        float xPrev = p->x;
        p->s += p->dsdt * dt;
        p->x += p->vh * sinf(p->a) * dt;
        p->a -= k * p->dsdt * dt;
        p->y += p->vy * dt;
        float hn = GroundY(p->s, p->x);
        // flanc d'une plateforme : le sol "apparaît" plus haut que nous (on arrive par le côté ou par-dessous)
        float hPrev = GroundY(p->prevS, xPrev);
        if (HasGround(hn) && (!HasGround(hPrev) || hPrev < hn - 1.0f) && p->y < hn - 1.2f) { // tolérance : on se rattrape au bord jusqu'à 1,2 m sous le niveau
            p->s = p->prevS; p->x = xPrev;              // on reste devant la paroi
            if (p->vh > 8) { AddPopup("CONTRE LA PAROI !", (Color){ 255, 90, 60, 255 }); gShake += 2.0f; Flash(RED, 0.3f); }
            p->vh *= 0.1f; if (p->vy > 0) p->vy = 0;
            hn = NO_GROUND;
        }
        // S juste après un décollage (micro-saut, < 0.1 s et < 30 cm) : on se recolle au sol
        bool reStick = in.down && p->airTime < 0.1f && HasGround(hn) && p->y - hn < 0.3f;
        if ((HasGround(hn) && p->y <= hn) || reStick) { // atterrissage
            float tl = S_at(p->s).theta;
            float vAlong = p->vh * cosf(tl) - p->vy * sinf(tl);
            float impact = -(p->vh * sinf(tl) + p->vy * cosf(tl));       // vitesse d'enfoncement dans la pente
            p->squashV += Clamp(impact * 0.07f, 0, 3.2f);                // les genoux amortissent
            p->v = fmaxf(vAlong, 3);
            // atterrir de travers : dérapage, perte de vitesse (sans changer brusquement de cap)
            float side = fabsf(sinf(p->a));
            if (side > 0.15f) { p->v *= 1 - 0.6f * (side - 0.15f); p->wobble = fmaxf(p->wobble, Clamp(side * 1.5f, 0, 1)); }
            bool midTrick = p->tActive || p->tqn > 0;
            float combo = ComboScore(p);
            char cname[160]; ComboName(p, cname, sizeof cname);
            if (midTrick) {
                tricksCrashed++;
                // atterri en pleine rotation : chute
                p->v *= 0.5f; p->wobble = 1.0f; p->meter = fmaxf(0, p->meter - 0.2f);
                AddPopup("CHUTE ! -50%", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.45f); gShake += 2.5f;
                p->spinBase = roundf(p->spinVis / 180.0f) * 180.0f; p->spinVis = p->spinBase;
                LandBurst(p, 50);
            } else if (p->grabNow && combo > 0) {
                p->v *= 0.75f; p->wobble = 0.7f; tricksCrashed++;
                AddPopup("GRAB PAS LACHE ! -25%", (Color){ 255, 110, 60, 255 }); Flash(RED, 0.3f); gShake += 1.5f;
                LandBurst(p, 30);
            } else if (p->airTime > 0.35f || combo > 0) {
                float err = LandErr(p->pitch, p->a, tl);
                lastLandErr = err;
                if (combo > 0) {
                    if (err < LAND_GOOD) {
                        tricksLanded++;
                        snprintf(lastComboName, sizeof lastComboName, "%s", cname); lastComboScore = combo;
                        if (combo > bestComboScore) { bestComboScore = combo; snprintf(bestComboName, sizeof bestComboName, "%s", cname); }
                        float b = ComboBonus(combo);
                        p->v *= 1 + b; p->meter += fminf(0.5f, combo / 3000.0f);
                        char t[200];
                        if (b > 0) snprintf(t, sizeof t, "%s  %d pts  +%d%%", cname, (int)combo, (int)(b * 100 + 0.5f));
                        else snprintf(t, sizeof t, "%s  %d pts", cname, (int)combo);
                        AddPopup(t, b > 0 ? (Color){ 255, 120, 255, 255 } : (Color){ 230, 200, 255, 255 });
                        if (b > 0) Flash((Color){ 255, 120, 255, 255 }, 0.25f);
                    } else { tricksCrashed++; AddPopup("COMBO PERDU", (Color){ 255, 90, 90, 255 }); }
                }
                // un saut "facile" (court, même pente au départ et à l'arrivée) ne rapporte rien
                float rot = fabsf(-tl - p->takeoffPitch) / DEG;
                bool worthy = p->airTime > 1.0f || rot > 8.0f;
                if (err < LAND_GOOD && !worthy) { /* atterrissage propre mais trivial : ni bonus ni pénalité */ }
                else if (err < LAND_PERFECT) { p->v *= 1.10f; p->meter += 0.25f; AddPopup("PARFAIT ! +10%", (Color){ 80, 255, 120, 255 }); Flash((Color){ 80, 255, 120, 255 }, 0.25f); gShake += 0.4f; }
                else if (err < LAND_GOOD) { p->meter += 0.10f; AddPopup("BIEN", (Color){ 200, 255, 120, 255 }); gShake += 0.5f; }
                else if (err < LAND_MEH) { p->v *= 0.90f; p->wobble = 0.4f; AddPopup("MOYEN -10%", (Color){ 255, 200, 60, 255 }); gShake += 0.9f; }
                else { p->v *= 0.5f; p->wobble = 1.0f; AddPopup("RATE ! -50%", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.35f); gShake += 2.0f; }
                LandBurst(p, 30);
            }
            TrickResetAir(p);
            p->air = false; p->y = hn; p->pitch = -tl;
            p->vy = -sinf(tl) * p->v * cosf(p->a);
        }
    }

    // limites : grillage de la cage (entraînement), sinon bord du terrain modélisé
    Sample wsm = S_at(p->s);
    int wi = (int)Clamp(p->s, 0, T.n - 1);
    for (int side = -1; side <= 1 && !T.floating; side += 2) {
        float F = side < 0 ? T.smp[wi].farL : T.smp[wi].farR;
        float lim = wsm.w * 0.5f + OFFW + (T.cage ? 0 : fmaxf(0, F - 1.5f));
        if (p->x * side > lim) {
            p->x = lim * side;
            if (!T.cage) { if (p->a * side > 0) p->a *= 0.3f; continue; } // glisse le long du bord
            if (p->a * side > 0) {
                float im = fabsf(sinf(p->a));
                float sc = 1 - 0.75f * im;
                p->v *= sc; p->vh *= sc; p->a = -p->a * 0.25f;
                if (im > 0.05f) { gShake += im * 3; if (im > 0.15f) AddPopup("MUR", (Color){ 255, 120, 60, 255 }); }
            }
        }
    }

    // objets
    float hAbove = p->y - GroundY(p->s, p->x);
    float spd = PlayerSpeed(p);
    // sapins du hors-piste
    if (!T.floating && fabsf(p->x) > wsm.w * 0.5f + OFFW - 1) {
        int lo = 0, hi = T.ntree;
        while (lo < hi) { int m = (lo + hi) / 2; if (T.tree[m].s < p->prevS - 2) lo = m + 1; else hi = m; }
        for (int i = lo; i < T.ntree && T.tree[i].s < p->s + 2; i++) {
            Tree *t = &T.tree[i];
            if (t->kind == DEC_MESA) continue;
            float r = 0.45f + 0.35f * t->scale;
            bool crossed = p->prevS <= t->s + r && p->s >= t->s - r;
            if (!t->hit && crossed && fabsf(p->x - t->x) < r + 0.3f && p->y - t->pos.y < 5.5f * t->scale) {
                t->hit = true;
                p->v *= 0.5f; p->vh *= 0.5f; p->wobble = 1.0f;
                p->x += (p->x >= t->x ? 1 : -1) * 0.25f; p->a += (p->x >= t->x ? 1 : -1) * 0.12f;
                gShake += 2.0f; Flash(RED, 0.35f);
                AddPopup(t->kind == DEC_CACTUS ? "CACTUS ! -50%" : "SAPIN ! -50%", (Color){ 255, 80, 60, 255 });
                LandBurst(p, 40);
            } else if (!t->hit && p->prevS < t->s && p->s >= t->s && fabsf(p->x - t->x) - r < 1.5f && spd > 35 && p->y - t->pos.y < 5.5f * t->scale) {
                t->hit = true; // pas de double comptage
                p->meter += 0.08f;
                AddPopup("FROLE ! +BOOST", (Color){ 255, 230, 80, 255 });
            }
        }
    }
    for (int i = FirstObj(p->prevS - 4); i < T.nobj && T.obj[i].s < p->s + 4; i++) {
        Obj *o = &T.obj[i];
        if (o->type == OBJ_PAD) {
            if (!o->used && p->s > o->s - 3 && p->prevS < o->s + 3 && fabsf(p->x - o->x) < 1.8f && hAbove < 0.6f) {
                o->used = true;
                if (p->air) p->vh += 14; else p->v += 14;
                p->meter += 0.05f;
                AddPopup("BOOST +50", (Color){ 0, 220, 255, 255 }); Flash((Color){ 0, 200, 255, 255 }, 0.2f); gShake += 0.5f;
            }
            continue;
        }
        float hgt = o->type == OBJ_ROCK ? o->r * 1.1f : 9.0f;
        if (!o->used && p->prevS <= o->s + o->r && p->s >= o->s - o->r && fabsf(p->x - o->x) < o->r + 0.35f && hAbove < hgt) {
            o->used = true;
            p->v *= 0.45f; p->vh *= 0.45f;
            p->x += (p->x >= o->x ? 1 : -1) * 0.25f; p->a += (p->x >= o->x ? 1 : -1) * 0.12f;
            p->meter = fmaxf(0, p->meter - 0.15f);
            p->wobble = 1.0f;
            gShake += 2.5f; Flash(RED, 0.4f);
            AddPopup("IMPACT -55%", (Color){ 255, 60, 60, 255 });
            LandBurst(p, 40);
        }
        if (!o->used && !o->passed && p->prevS < o->s && p->s >= o->s) {
            o->passed = true;
            float dx = fabsf(p->x - o->x) - o->r;
            if (dx < 1.8f && spd > 35 && hAbove < hgt + 2) {
                p->meter += 0.12f;
                AddPopup("FROLE ! +BOOST", (Color){ 255, 230, 80, 255 });
            }
        }
    }
    p->meter = Clamp(p->meter, 0, 1);
    // au sol, la hauteur suit toujours le terrain (même après un décalage latéral : choc, bord)
    if (!p->air) {
        float g = GroundY(p->s, p->x);
        if (HasGround(g)) { p->y = g; p->lastSafeS = p->s; }
        else { // poussé hors de la plateforme : on part dans le vide
            Sample gs = S_at(p->s);
            p->air = true; p->airTime = 0; p->vh = p->v * cosf(gs.theta); p->vy = -sinf(gs.theta) * p->v; TrickResetAir(p);
        }
    }
    // tombé sous la piste : c'est la chute
    if (p->air && p->y < S_at(p->s).h - 22) StartFall(p);
    bool off = !RealAir(p) && HasGround(GroundY(p->s, p->x)) && fabsf(p->x) > S_at(p->s).w * 0.5f; // hors piste = dans la neige/le sable, pas au-dessus du vide
    if (off && !p->offTrack) { AddPopup("HORS PISTE !", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.3f); }
    p->offTrack = off;
    p->offTime = off ? p->offTime + dt : 0;
    if (off) gShake = fmaxf(gShake, 0.8f);
    if (p->s > T.n - 3) { p->s = T.n - 3; p->v = 0; p->vh = 0; }
}

// ---------------------------------------------------------------- Ghost / save
typedef struct { float s, x, y, a, pitch; } GFrame;
typedef struct { bool has; float best; float splits[NUM_CP]; int n; GFrame f[MAX_GHOST]; } Ghost;
static Ghost bestG;
static GFrame rec[MAX_GHOST];
static int nRec = 0;
static float curSplits[NUM_CP];

// sauvegardes : Linux $XDG_DATA_HOME/vitesse (ou ~/.local/share/vitesse), Windows %APPDATA%\vitesse
static const char *SaveDir(void) {
    static char dir[1024] = { 0 };
    if (dir[0]) return dir;
#ifdef _WIN32
    const char *app = getenv("APPDATA");
    snprintf(dir, sizeof dir, "%s/vitesse", app && app[0] ? app : ".");
#else
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (xdg && xdg[0]) snprintf(dir, sizeof dir, "%s/vitesse", xdg);
    else if (home && home[0]) snprintf(dir, sizeof dir, "%s/.local/share/vitesse", home);
    else snprintf(dir, sizeof dir, "./vitesse-saves");
#endif
    MakeDirectory(dir); // crée aussi les dossiers parents
    return dir;
}
static const char *SavePath(int t) { return TextFormat("%s/piste%d.sav", SaveDir(), t + 1); }
static void LoadSave(int t) {
    bestG.has = false; bestG.n = 0;
    FILE *f = fopen(SavePath(t), "rb");
    if (!f) return;
    int magic = 0;
    if (fread(&magic, 4, 1, f) == 1 && magic == 0x56545331 &&
        fread(&bestG.best, 4, 1, f) == 1 && fread(bestG.splits, 4, NUM_CP, f) == NUM_CP &&
        fread(&bestG.n, 4, 1, f) == 1 && bestG.n >= 0 && bestG.n <= MAX_GHOST &&
        fread(bestG.f, sizeof(GFrame), bestG.n, f) == (size_t)bestG.n)
        bestG.has = true;
    fclose(f);
}
static void WriteSave(int t) {
    FILE *f = fopen(SavePath(t), "wb");
    if (!f) return;
    int magic = 0x56545331;
    fwrite(&magic, 4, 1, f); fwrite(&bestG.best, 4, 1, f); fwrite(bestG.splits, 4, NUM_CP, f);
    fwrite(&bestG.n, 4, 1, f); fwrite(bestG.f, sizeof(GFrame), bestG.n, f);
    fclose(f);
}
static float bestTimes[NUM_TRACKS];
static void RefreshBestTimes(void) {
    for (int i = 0; i < NUM_TRACKS; i++) {
        bestTimes[i] = -1;
        FILE *f = fopen(SavePath(i), "rb");
        if (!f) continue;
        int magic = 0; float b;
        if (fread(&magic, 4, 1, f) == 1 && magic == 0x56545331 && fread(&b, 4, 1, f) == 1) bestTimes[i] = b;
        fclose(f);
    }
}
static bool GhostAt(float t, GFrame *out) {
    if (!bestG.has || bestG.n < 2) return false;
    float fi = t * GHOST_HZ;
    int i = (int)fi;
    if (i >= bestG.n - 1) { *out = bestG.f[bestG.n - 1]; return true; }
    float f = fi - i; GFrame a = bestG.f[i], b = bestG.f[i + 1];
    out->s = Lerp(a.s, b.s, f); out->x = Lerp(a.x, b.x, f); out->y = Lerp(a.y, b.y, f);
    out->a = Lerp(a.a, b.a, f); out->pitch = Lerp(a.pitch, b.pitch, f);
    return true;
}

// ---------------------------------------------------------------- Audio (vent)
static volatile float gWindVol = 0, gWindCut = 0.05f;
static void WindCallback(void *buf, unsigned int frames) {
    short *d = (short *)buf;
    static float l1 = 0, l2 = 0, vol = 0, cut = 0.05f;
    static unsigned int seed = 12345;
    for (unsigned int i = 0; i < frames; i++) {
        vol += (gWindVol - vol) * 0.0005f; cut += (gWindCut - cut) * 0.0005f;
        seed = seed * 1664525u + 1013904223u;
        float w = ((seed >> 9) / 4194304.0f) * 2 - 1;
        l1 += cut * (w - l1); l2 += cut * (l1 - l2);
        float o = l2 * vol * (1.2f / sqrtf(cut));
        o = Clamp(o, -1, 1);
        d[i] = (short)(o * 30000);
    }
}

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
#embed "assets/rider_atlas.png"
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

static void Quad3(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    DrawTriangle3D(a, b, c, col); DrawTriangle3D(a, c, d, col);
}

static void DrawGate(float s, Color c1, Color c2, bool checker) {
    float hw = HW(s) + 0.5f, h = H(s);
    DrawCylinder(TPos(s, -hw, h), 0.25f, 0.25f, 7.5f, 6, c1);
    DrawCylinder(TPos(s, hw, h), 0.25f, 0.25f, 7.5f, 6, c1);
    int n = checker ? 12 : 1;
    for (int i = 0; i < n; i++) {
        float x0 = -hw + 2 * hw * i / n, x1 = -hw + 2 * hw * (i + 1) / n;
        Color c = (checker && (i % 2)) ? c2 : c1;
        Quad3(TPos(s, x0, h + 6), TPos(s, x1, h + 6), TPos(s, x1, h + 7.5f), TPos(s, x0, h + 7.5f), c);
    }
    if (!checker) Quad3(TPos(s, -hw, h + 6.4f), TPos(s, hw, h + 6.4f), TPos(s, hw, h + 7.1f), TPos(s, -hw, h + 7.1f), c2);
}

static void DrawDecor(const Tree *t) {
    float sc = t->scale; Vector3 p = t->pos;
    switch (t->kind) {
    case DEC_CACTUS: {
        Color c = t->col, c2 = { (unsigned char)(c.r * 0.8f), (unsigned char)(c.g * 0.8f), (unsigned char)(c.b * 0.8f), 255 };
        DrawCylinder(p, 0.32f * sc, 0.38f * sc, 3.6f * sc, 7, c);
        DrawCylinderEx(Vector3Add(p, (Vector3){ 0, 1.6f * sc, 0 }), Vector3Add(p, (Vector3){ 0.9f * sc, 1.9f * sc, 0 }), 0.2f * sc, 0.2f * sc, 6, c2);
        DrawCylinder(Vector3Add(p, (Vector3){ 0.9f * sc, 1.9f * sc, 0 }), 0.2f * sc, 0.2f * sc, 1.1f * sc, 6, c2);
        DrawCylinderEx(Vector3Add(p, (Vector3){ 0, 2.3f * sc, 0 }), Vector3Add(p, (Vector3){ -0.8f * sc, 2.5f * sc, 0.2f * sc }), 0.18f * sc, 0.18f * sc, 6, c2);
        DrawCylinder(Vector3Add(p, (Vector3){ -0.8f * sc, 2.5f * sc, 0.2f * sc }), 0.18f * sc, 0.18f * sc, 0.9f * sc, 6, c2);
    } break;
    case DEC_MESA: {
        Color c2 = { (unsigned char)(t->col.r * 0.85f), (unsigned char)(t->col.g * 0.85f), (unsigned char)(t->col.b * 0.85f), 255 };
        DrawCylinder(p, 8 * sc, 11 * sc, 24 * sc, 7, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 24 * sc, 0 }), 7 * sc, 8 * sc, 3 * sc, 7, c2);
    } break;
    case DEC_ISLET: {
        DrawCylinder(Vector3Add(p, (Vector3){ 0, -6 * sc, 0 }), 4 * sc, 0, 6 * sc, 7, THEMES[TH_SKY].under);
        DrawCylinder(p, 4 * sc, 4 * sc, 0.8f * sc, 7, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 1.2f * sc, 0.8f * sc, 0.5f * sc }), 0, 1.2f * sc, 2.8f * sc, 6, (Color){ 40, 110, 70, 255 });
    } break;
    case DEC_CRYSTAL: {
        DrawCylinder(p, 0, sc, 3.2f * sc, 5, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 0, -2.2f * sc, 0 }), sc, 0, 2.2f * sc, 5, (Color){ (unsigned char)(t->col.r * 0.75f), (unsigned char)(t->col.g * 0.75f), (unsigned char)(t->col.b * 0.75f), 255 });
    } break;
    case DEC_PILLAR: {
        DrawCylinder(p, 0.8f, 0.8f, sc, 6, (Color){ 26, 8, 44, 255 });
        DrawCylinderWires(p, 0.85f, 0.85f, sc, 6, t->col);
        DrawCube(Vector3Add(p, (Vector3){ 0, sc, 0 }), 1.6f, 0.4f, 1.6f, t->col);
    } break;
    default: { // sapin
        DrawCylinder(p, 0.2f * sc, 0.3f * sc, 1.2f * sc, 5, (Color){ 90, 60, 40, 255 });
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 1.0f * sc, 0 }), 0, 2.4f * sc, 4.5f * sc, 7, t->col);
        Color c2 = { (unsigned char)(t->col.r + 15), (unsigned char)(t->col.g + 20), (unsigned char)(t->col.b + 15), 255 };
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 3.4f * sc, 0 }), 0, 1.7f * sc, 3.5f * sc, 7, c2);
    } break;
    }
}

static void DrawWorld(float sView, const Player *p, bool drawPlayer, bool drawGhost, float ghostT) {
    rlDisableBackfaceCulling();
    DrawModel(T.model, (Vector3){ 0 }, 1.0f, WHITE);
    BeginShaderMode(fogShader);
    float s0 = sView - 30, s1 = sView + 750;
    // arbres de décor
    int lo = 0, hi = T.ntree;
    while (lo < hi) { int m = (lo + hi) / 2; if (T.tree[m].s < s0) lo = m + 1; else hi = m; }
    for (int i = lo; i < T.ntree && T.tree[i].s < s1; i++) DrawDecor(&T.tree[i]);
    // arches néon au-dessus de la piste
    if (TH->arches) {
        for (float s = ceilf(fmaxf(s0, 0) / 120) * 120; s < s1 && s < T.n - 2; s += 120) {
            if (T.smp[(int)s].kind != K_PLATFORM) continue;
            float hw = HW(s) + 1.5f, h = H(s);
            Color c = ((int)(s / 120) % 2) ? TH->obst1 : TH->obst2;
            for (int side = -1; side <= 1; side += 2) {
                DrawCylinder(TPos(s, side * hw, h - 25), 0.35f, 0.35f, 35, 6, (Color){ 30, 10, 50, 255 });
                DrawCylinderWires(TPos(s, side * hw, h - 25), 0.4f, 0.4f, 35, 6, c);
            }
            DrawCylinderEx(TPos(s, -hw, h + 10), TPos(s, hw, h + 10), 0.45f, 0.45f, 6, c);
        }
    }
    // portes
    DrawGate(T.startS + 3, (Color){ 40, 40, 50, 255 }, (Color){ 255, 255, 255, 255 }, true);
    for (int i = 0; i < NUM_CP; i++) if (T.cpS[i] > s0 && T.cpS[i] < s1) DrawGate(T.cpS[i], (Color){ 255, 200, 0, 255 }, (Color){ 255, 120, 0, 255 }, false);
    if (T.finishS > s0 && T.finishS < s1) DrawGate(T.finishS, (Color){ 20, 20, 25, 255 }, WHITE, true);
    // lèvres de tremplin : bande orange
    for (int i = 0; i < T.nlip; i++) {
        float ls = T.lipS[i];
        if (ls < s0 || ls > s1) continue;
        float hw = HW(ls);
        Quad3(TPosG(ls - 1.5f, -hw, 0.05f), TPosG(ls - 1.5f, hw, 0.05f), TPosG(ls, hw, 0.05f), TPosG(ls, -hw, 0.05f), (Color){ 255, 130, 20, 255 });
    }
    // cage (mode entraînement) : poteaux + grillage
    if (T.cage) {
        Color fc = { 60, 70, 90, 255 };
        float st = 8;
        for (float s = floorf(fmaxf(s0, 0) / st) * st; s < s1 && s + st < T.n - 2; s += st) {
            for (int side = -1; side <= 1; side += 2) {
                float x0 = side * (HW(s) + OFFW), x1 = side * (HW(s + st) + OFFW);
                float g0 = GroundY(s, x0), g1 = GroundY(s + st, x1);
                DrawCylinder(TPos(s, x0, g0), 0.12f, 0.12f, 5.0f, 5, fc);
                for (int r = 1; r <= 3; r++) DrawLine3D(TPos(s, x0, g0 + r * 1.6f), TPos(s + st, x1, g1 + r * 1.6f), fc);
                DrawLine3D(TPos(s, x0, g0), TPos(s + st, x1, g1 + 4.8f), fc);
                DrawLine3D(TPos(s, x0, g0 + 4.8f), TPos(s + st, x1, g1), fc);
            }
        }
    }
    // objets
    float tnow = (float)GetTime();
    for (int i = FirstObj(s0); i < T.nobj && T.obj[i].s < s1; i++) {
        Obj *o = &T.obj[i];
        if (o->type == OBJ_PAD) {
            Color base = o->used ? (Color){ 120, 160, 190, 255 } : (Color){ 0, 200, 255, 255 };
            Quad3(TPosG(o->s - 3, o->x - 1.6f, 0.03f), TPosG(o->s - 3, o->x + 1.6f, 0.03f), TPosG(o->s + 3, o->x + 1.6f, 0.03f), TPosG(o->s + 3, o->x - 1.6f, 0.03f), base);
            for (int c = 0; c < 3; c++) {
                float off = -2 + c * 1.6f;
                float ph = 0.5f + 0.5f * sinf(tnow * 12 - c * 1.5f);
                Color cc = o->used ? (Color){ 180, 200, 220, 255 } : (Color){ 255, 255, (unsigned char)(150 + 105 * ph), 255 };
                DrawTriangle3D(TPosG(o->s + off + 1.2f, o->x, 0.06f), TPosG(o->s + off - 0.2f, o->x - 1.2f, 0.06f), TPosG(o->s + off - 0.2f, o->x + 1.2f, 0.06f), cc);
            }
        } else if (o->type == OBJ_ROCK) {
            if (T.theme == TH_NEON) { // bloc lumineux
                Vector3 b = TPosG(o->s, o->x, o->r * 0.65f);
                DrawCube(b, o->r * 1.3f, o->r * 1.3f, o->r * 1.3f, (Color){ 40, 6, 32, 255 });
                DrawCubeWires(b, o->r * 1.3f, o->r * 1.3f, o->r * 1.3f, TH->rock);
            } else {
                Vector3 b = TPosG(o->s, o->x, -0.2f);
                DrawCylinder(b, o->r * 0.5f, o->r, o->r * 1.3f, 6, TH->rock);
                DrawCylinderWires(b, o->r * 0.5f, o->r, o->r * 1.3f, 6, TH->rockLine);
            }
        } else {
            Tree ob = { o->s, o->x, TPosG(o->s, o->x, 0), 1.4f, TH->obst1, false, DEC_PINE };
            if (T.theme == TH_CANYON) { ob.kind = DEC_CACTUS; ob.scale = 1.8f; ob.col = TH->obst2; }
            else if (T.theme == TH_SKY) { ob.kind = DEC_CRYSTAL; ob.scale = 1.6f; }
            else if (T.theme == TH_NEON) { ob.kind = DEC_PILLAR; ob.scale = 7; ob.col = TH->obst1; }
            if (ob.kind == DEC_PINE) {
                Vector3 b = ob.pos;
                DrawCylinder(b, 0.3f, 0.4f, 1.5f, 6, (Color){ 90, 60, 40, 255 });
                DrawCylinder(Vector3Add(b, (Vector3){ 0, 1.2f, 0 }), 0, 2.6f, 6.0f, 8, TH->obst1);
                DrawCylinder(Vector3Add(b, (Vector3){ 0, 4.2f, 0 }), 0, 1.9f, 4.5f, 8, TH->obst2);
            } else DrawDecor(&ob);
        }
    }
    // particules de neige ambiantes (traînées)
    if (p) {
        Vector3 vel = PlayerVel(p);
        Vector3 tail = Vector3Scale(vel, 0.022f);
        for (int i = 0; i < NUM_SNOW; i++) DrawLine3D(snow[i], Vector3Add(snow[i], tail), TH->part);
    }
    // gerbes
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        float sz = q->size * (q->life / q->max);
        DrawCube(q->p, sz, sz, sz, q->c);
    }
    // joueur
    if (p && drawPlayer) {
        Sample sm = S_at(p->s);
        Color tint = p->boosting ? (Color){ 215, 245, 255, 255 } : WHITE;
        DrawRider(PlayerPos(p), sm.psi - p->a, p->pitch, p->lean, PlayerPose(p), tint);
        // ombre
        float gy = GroundY(p->s, p->x);
        float hA = p->y - gy;
        if (HasGround(gy) && hA > 0.2f) {
            float r = Clamp(0.9f - hA * 0.02f, 0.3f, 0.9f);
            Vector3 c = TPos(p->s, p->x, gy + 0.05f);
            DrawCylinder(c, r, r, 0.02f, 10, (Color){ 0, 0, 0, 70 });
        }
    }
    if (drawGhost) {
        GFrame g;
        if (GhostAt(ghostT, &g)) {
            Sample sm = S_at(g.s);
            Pose ps = { 0.3f, 0, 0, false, 0, 0, false, 0, 0, 0, 0, 0, 0, 0 };
            DrawRider(TPos(g.s, g.x, g.y), sm.psi - g.a, g.pitch, 0, ps, (Color){ 130, 200, 255, 95 });
        }
    }
    EndShaderMode();
}

// ---------------------------------------------------------------- Game state
enum { ST_MENU, ST_COUNT, ST_RUN, ST_FINISH, ST_REPLAYS, ST_VIEW, ST_TRICKS };
static int state = ST_MENU;
static int curTrack = 0, loadedTrack = -1;
static float runTime = 0, countT = 0, finishTime = 0, menuS = 0, menuTime = 0;
static int cpIdx = 0;
static bool newRecord = false;
static float splitDelta = 0, splitShow = 0;
static float prevBest = -1;
static Camera3D cam;
static float camOffY = 2, fovS = 60;
static float ghostTime = 0;
static unsigned int curTrackHash = 0;
static void FinalizeReplay(void);
static void StartRecording(void);

static void LoadTrack(int i) {
    if (T.loaded) {
        T.model.materials[0].shader = (Shader){ rlGetShaderIdDefault(), rlGetShaderLocsDefault() };
        UnloadModel(T.model);
        T.loaded = false;
    }
    if (i == TRAINING) { TrackTraining(); bestG.has = false; bestG.n = 0; }
    else { TRACKS[i](); LoadSave(i); }
    loadedTrack = i;
    // empreinte grossière de la piste (arrondie : identique sous Linux et Windows)
    unsigned int h = 2166136261u;
    #define MIXH(v) do { h ^= (unsigned int)(v); h *= 16777619u; } while (0)
    MIXH(T.n); MIXH((int)T.finishS); MIXH(T.nobj); MIXH(T.nlip);
    if (T.theme != TH_SNOW || T.nresp) { MIXH(T.theme); MIXH(T.nresp); } // pistes 1-3 : empreinte inchangée
    for (int k = 0; k < T.n; k++) if (T.smp[k].kind != K_GROUND) MIXH(k * 4 + T.smp[k].kind);
    for (int k = 0; k < T.n; k += 100) { MIXH((int)lroundf(T.smp[k].h)); MIXH((int)lroundf(T.smp[k].w)); }
    for (int k = 0; k < T.nobj; k++) { MIXH(T.obj[k].type); MIXH((int)lroundf(T.obj[k].s)); MIXH((int)lroundf(T.obj[k].x)); }
    #undef MIXH
    curTrackHash = h;
    Vector3 fc = { TH->fog.r / 255.0f, TH->fog.g / 255.0f, TH->fog.b / 255.0f };
    float fd = TH->fogDen;
    if (IsWindowReady()) {
        SetShaderValue(fogShader, locFogColor, &fc, SHADER_UNIFORM_VEC3);
        SetShaderValue(fogShader, locFogDensity, &fd, SHADER_UNIFORM_FLOAT);
        SetRiderFog(fc, fd);
    }
}

static void ResetSnow(void) {
    for (int i = 0; i < NUM_SNOW; i++) {
        float s = P.s + frange(-10, 220); float hw = HW(s) + 15;
        snow[i] = TPosG(s, frange(-hw, hw), frange(0.3f, 15));
    }
}

static void ResetRun(bool countdown) {
    FinalizeReplay();
    if (loadedTrack != curTrack) LoadTrack(curTrack);
    for (int i = 0; i < T.nobj; i++) T.obj[i].used = T.obj[i].passed = false;
    for (int i = 0; i < T.ntree; i++) T.tree[i].hit = false;
    memset(&P, 0, sizeof P);
    P.s = P.prevS = T.startS; P.x = 0; P.v = 18; P.meter = 0.25f;
    P.y = H(P.s);
    Sample sm = S_at(P.s);
    P.vy = -sinf(sm.theta) * P.v; P.pitch = -sm.theta;
    runTime = 0; ghostTime = 0; countT = 1.5f; cpIdx = 0; nRec = 0; newRecord = false; splitShow = 0;
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    for (int i = 0; i < 6; i++) popups[i].life = 0;
    gShake = 0; gFlash = 0;
    ResetSnow();
    camOffY = 2.0f;
    P.lastSafeS = P.s; gFalls = 0;
    gCamSnap = true;
    if (countdown) state = ST_COUNT;
    else { state = ST_RUN; countT = 0; }
    StartRecording();
}

static Input ReadInput(void) {
    Input in = { 0 };
    in.left = IsKeyDown(KEY_A) || IsKeyDown(KEY_Q) || IsKeyDown(KEY_LEFT);
    in.right = IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT);
    in.up = IsKeyDown(KEY_W) || IsKeyDown(KEY_Z) || IsKeyDown(KEY_UP);
    in.upPressed = IsKeyPressed(KEY_W) || IsKeyPressed(KEY_Z) || IsKeyPressed(KEY_UP);
    in.down = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
    in.boost = IsKeyDown(KEY_SPACE);
    in.drift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    in.gH = IsKeyDown(KEY_H); in.gJ = IsKeyDown(KEY_J);
    in.kPressed = IsKeyPressed(KEY_K); in.lPressed = IsKeyPressed(KEY_L);
    return in;
}

static const char *FmtTime(float t) {
    if (t < 0) return "--:--.---";
    int m = (int)(t / 60); float s = t - m * 60;
    return TextFormat("%02d:%06.3f", m, s);
}

static void DrawTextC(const char *t, int cx, int y, int size, Color c) {
    DrawTextF(t, cx - MeasureTextF(t, size) / 2, y, size, c);
}
static void DrawTextShadow(const char *t, int x, int y, int size, Color c) {
    DrawTextF(t, x + 2, y + 2, size, (Color){ 0, 0, 0, 120 });
    DrawTextF(t, x, y, size, c);
}
static void DrawTextCS(const char *t, int cx, int y, int size, Color c) {
    DrawTextShadow(t, cx - MeasureTextF(t, size) / 2, y, size, c);
}

// prédiction du point d'atterrissage (pente)
static bool PredictLanding(const Player *p, float *thetaLand) {
    float s = p->s, x = p->x, y = p->y, vh = p->vh, vy = p->vy, a = p->a;
    float dt = 1.0f / 60;
    for (int i = 0; i < 900; i++) {
        Sample sm = S_at(s);
        vy -= GRAV * dt;
        float denom = fmaxf(0.3f, 1 - sm.k * x);
        float ds = vh * cosf(a) / denom * dt;
        s += ds; x += vh * sinf(a) * dt; a -= sm.k * ds; y += vy * dt;
        if (y <= GroundY(s, x)) { *thetaLand = S_at(s).theta; return true; }
    }
    return false;
}

static void UpdateCamera3(float dt, bool snap) {
    Sample sm = S_at(P.s);
    float spd = PlayerSpeed(&P);
    float psiC = sm.psi - P.a * 0.5f;
    Vector3 dir = TDir(psiC);
    float camDist = 6.5f + spd * 0.02f;
    float camH = 4.0f + spd * 0.015f;
    Vector3 pp = PlayerPos(&P);
    Vector3 want = Vector3Add(Vector3Subtract(pp, Vector3Scale(dir, camDist)), (Vector3){ 0, camH, 0 });
    if (gCamSnap) { snap = true; gCamSnap = false; }
    // lissage de la hauteur relativement à la piste nominale (définie partout, même au-dessus du vide)
    float href = H(P.s - camDist);
    float off = want.y - href;
    if (snap) camOffY = off; else camOffY += (off - camOffY) * fminf(1, dt * 10);
    want.y = href + camOffY;
    float gH = GroundY(P.s - camDist, P.x);
    if (HasGround(gH) && want.y < gH + 0.8f) want.y = gH + 0.8f; // jamais sous le sol
    float look = 32.0f + spd * 0.12f;
    Vector3 target = Vector3Add(pp, Vector3Scale(dir, look));
    // regarde la pente devant, relativement au joueur (reste correct en l'air)
    float gp = GroundY(P.s, P.x); if (!HasGround(gp)) gp = H(P.s);
    target.y = P.y + 0.5f + (H(P.s + look) - gp) * 0.85f;
    // tremblement
    float shk = gShake * 0.12f + (spd > 50 ? (spd - 50) * 0.0012f : 0) + (P.boosting ? 0.05f : 0);
    want.x += frange(-1, 1) * shk; want.y += frange(-1, 1) * shk; want.z += frange(-1, 1) * shk;
    cam.position = want; cam.target = target; cam.up = (Vector3){ 0, 1, 0 };
    float fovT = 58 + Clamp((spd - 20) * 0.4f, 0, 42) + (P.boosting ? 8 : 0);
    if (snap) fovS = fovT; else fovS += (fovT - fovS) * fminf(1, dt * 4);
    cam.fovy = fovS; cam.projection = CAMERA_PERSPECTIVE;
}

static void UpdateEffects(float dt, bool running) {
    gShake = fmaxf(0, gShake - dt * 4);
    gFlash = fmaxf(0, gFlash - dt * 1.5f);
    for (int i = 0; i < 6; i++) popups[i].life -= dt;
    splitShow -= dt;
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        q->life -= dt; q->v.y -= 12 * dt;
        q->p = Vector3Add(q->p, Vector3Scale(q->v, dt));
    }
    // neige ambiante : recycler derrière la caméra
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    for (int i = 0; i < NUM_SNOW; i++) {
        snow[i].y += TH->partFall * dt;
        Vector3 d = Vector3Subtract(snow[i], cam.position);
        if (Vector3DotProduct(d, fwd) < -2 || Vector3Length(d) > 260) {
            float s = P.s + frange(30, 230); float hw = HW(s) + 15;
            snow[i] = TPosG(s, frange(-hw, hw), frange(0.3f, 15));
        }
    }
    if (!running) return;
    // gerbes de neige quand on carve / drift
    float spd = PlayerSpeed(&P);
    if (!RealAir(&P)) {
        float rate = fabsf(P.steer) * spd * 1.2f + (P.drift ? spd * 2.5f : 0) + (P.offTrack ? spd * 4.0f : 0);
        sprayAcc += rate * dt;
        Sample sm = S_at(P.s);
        Vector3 vel = PlayerVel(&P), r = TRight(sm.psi - P.a);
        Vector3 pos = PlayerPos(&P);
        while (sprayAcc > 1) {
            sprayAcc -= 1;
            float side = P.offTrack ? frange(-1, 1) : (P.steer > 0 ? -1.0f : 1.0f);
            Vector3 v = Vector3Add(Vector3Scale(vel, 0.75f), Vector3Scale(r, side * frange(4, 12)));
            v.y += frange(2, 6);
            Spawn(Vector3Add(pos, (Vector3){ frange(-0.3f, 0.3f), 0.1f, frange(-0.3f, 0.3f) }), v, frange(0.25f, 0.55f), frange(0.06f, 0.16f), TH->spray);
        }
    }
    if (P.boosting) {
        Sample sm = S_at(P.s);
        Vector3 vel = PlayerVel(&P), d = TDir(sm.psi - P.a);
        Vector3 pos = Vector3Add(PlayerPos(&P), (Vector3){ 0, 0.6f, 0 });
        for (int k = 0; k < 3; k++)
            Spawn(Vector3Subtract(pos, Vector3Scale(d, 0.6f)), Vector3Add(Vector3Scale(vel, 0.93f), (Vector3){ frange(-2, 2), frange(-1, 2), frange(-2, 2) }), frange(0.12f, 0.25f), frange(0.08f, 0.18f), (Color){ 0, frange(180, 255), 255, 255 });
    }
}

static void DrawSpeedFX(float dt, float spd, bool boosting) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    Vector2 c = { W * 0.5f, Hh * 0.42f };
    float R = sqrtf((float)(W * W + Hh * Hh)) * 0.5f;
    float inten = Clamp((spd - 40) / 70.0f, 0, 1) + (boosting ? 0.4f : 0);
    for (int i = 0; i < NUM_LINES; i++) {
        SpeedLine *l = &slines[i];
        l->r += dt * (0.3f + spd * 0.035f) * l->r;
        if (l->r > 1.4f || l->r <= 0) { l->r = frange(0.15f, 0.5f); l->ang = frange(0, 2 * PI); l->len = frange(0.05f, 0.25f); l->w = frange(1, 3.5f); }
        if (inten <= 0.01f) continue;
        Vector2 d = { cosf(l->ang), sinf(l->ang) };
        float r0 = l->r * R, r1 = (l->r + l->len * (spd / 80.0f)) * R;
        Color col = boosting ? (Color){ 150, 230, 255, 255 } : WHITE;
        col.a = (unsigned char)(Clamp(inten * 160 * Clamp(l->r * 1.5f, 0, 1), 0, 255));
        DrawLineEx((Vector2){ c.x + d.x * r0, c.y + d.y * r0 }, (Vector2){ c.x + d.x * r1, c.y + d.y * r1 }, l->w, col);
    }
    // vignette
    float v = Clamp((spd - 50) / 80.0f, 0, 0.7f);
    Color vc = boosting ? (Color){ 0, 120, 255, 0 } : (Color){ 10, 20, 40, 0 };
    unsigned char va = (unsigned char)(v * 200 + (boosting ? 60 : 0));
    Color vs = vc; vs.a = va;
    int e = W / 6;
    DrawRectangleGradientH(0, 0, e, Hh, vs, vc);
    DrawRectangleGradientH(W - e, 0, e, Hh, vc, vs);
    DrawRectangleGradientV(0, 0, W, Hh / 6, vs, vc);
    DrawRectangleGradientV(0, Hh - Hh / 6, W, Hh / 6, vc, vs);
    if (gFlash > 0) { Color f = gFlashCol; f.a = (unsigned char)(gFlash * 255 * 0.5f); DrawRectangle(0, 0, W, Hh, f); }
}

static void DrawPopups(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    for (int i = 0; i < 6; i++) {
        Popup *q = &popups[i];
        if (q->life <= 0) continue;
        float a = Clamp(q->life / 0.3f, 0, 1);
        float k = 1 - q->life / q->max;
        int size = (int)(46 - i * 6 + (k < 0.1f ? (0.1f - k) * 200 : 0));
        while (size > 14 && MeasureTextF(q->text, size) > W - 40) size -= 2;
        Color c = q->col; c.a = (unsigned char)(255 * a);
        DrawTextCS(q->text, W / 2, (int)(Hh * 0.22f + i * 46 - k * 20), size, c);
    }
}

static void DrawHUD(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    float spd = PlayerSpeed(&P);
    // vitesse
    const char *st = TextFormat("%d", (int)(spd * 3.6f));
    Color sc = P.boosting ? (Color){ 0, 230, 255, 255 } : (spd * 3.6f > 250 ? (Color){ 255, 220, 60, 255 } : WHITE);
    int sw = MeasureTextF(st, 80);
    DrawTextShadow(st, 28, Hh - 140, 80, sc);
    DrawTextShadow("km/h", 28 + sw + 10, Hh - 100, 30, WHITE);
    // jauge de boost
    int bw = 340, bx = 28, by = Hh - 50;
    DrawRectangle(bx - 3, by - 3, bw + 6, 24, (Color){ 0, 0, 0, 140 });
    Color mc = P.meter >= 0.999f ? ((int)(GetTime() * 8) % 2 ? (Color){ 0, 255, 255, 255 } : WHITE) : (Color){ 0, 190, 255, 255 };
    DrawRectangle(bx, by, (int)(bw * P.meter), 18, mc);
    for (int i = 1; i < 4; i++) DrawRectangle(bx + bw * i / 4 - 1, by, 2, 18, (Color){ 0, 0, 0, 120 });
    DrawTextShadow("BOOST [ESPACE]", bx, by - 22, 18, WHITE);
    if (P.drift) {
        bool charging = !P.boosting && P.driftTime > 0.35f;
        const char *dt_ = charging ? "DRIFT - CHARGE" : "DRIFT";
        DrawTextShadow(dt_, bx + bw - MeasureTextF(dt_, 18), by - 22, 18, charging ? (Color){ 255, 200, 60, 255 } : (Color){ 200, 180, 140, 255 });
    }
    else if (P.tuck) DrawTextShadow("AERO + COLLE", bx + bw - MeasureTextF("AERO + COLLE", 18), by - 22, 18, (Color){ 150, 255, 150, 255 });
    if (curTrack == TRAINING) {
        int x = 18, y = 16, lh = 24;
        DrawRectangle(x - 8, y - 6, 470, 12 * lh + 14, (Color){ 0, 0, 0, 130 });
        DrawTextShadow("ENTRAINEMENT", x, y, 30, (Color){ 255, 220, 60, 255 }); y += 38;
        DrawTextShadow(TextFormat("Ralenti [T] : %s", slowmo ? "ON" : "OFF"), x, y, 20, slowmo ? (Color){ 120, 255, 160, 255 } : WHITE); y += lh;
        DrawTextShadow(TextFormat("Dernier : %s (%d)", lastComboName[0] ? lastComboName : "-", (int)lastComboScore), x, y, 18, WHITE); y += lh;
        DrawTextShadow(TextFormat("Meilleur : %s (%d)", bestComboName[0] ? bestComboName : "-", (int)bestComboScore), x, y, 18, (Color){ 255, 150, 255, 255 }); y += lh;
        DrawTextShadow(TextFormat("Reussis : %d    Chutes : %d", tricksLanded, tricksCrashed), x, y, 18, WHITE); y += lh;
        if (lastLandErr >= 0) DrawTextShadow(TextFormat("Dernier atterrissage : %.0f deg", lastLandErr), x, y, 18, LandColor(lastLandErr));
        y += lh + 8;
        DrawTextShadow("H Mute   J Indy   H+J Truck Driver", x, y, 18, (Color){ 200, 220, 255, 255 }); y += lh;
        DrawTextShadow("K spin 180 (Q+K = BS)   L flip", x, y, 18, (Color){ 200, 220, 255, 255 }); y += lh;
        DrawTextShadow("K L Rodeo   L K Misty   K K Spin 360", x, y, 18, (Color){ 200, 220, 255, 255 }); y += lh;
        DrawTextShadow("K K L L Double Cork 900   KKKLL 1080", x, y, 18, (Color){ 200, 220, 255, 255 }); y += lh;
        DrawTextShadow("Z/S en l'air : aligner avec la pente", x, y, 18, (Color){ 200, 220, 255, 255 });
    } else {
    // chrono
    float t = state == ST_FINISH ? finishTime : runTime;
    DrawTextShadow(FmtTime(t), 20, 16, 44, WHITE);
    DrawTextShadow(TextFormat("RECORD %s", bestG.has ? FmtTime(bestG.best) : "--:--.---"), 22, 64, 20, (Color){ 220, 230, 255, 255 });
    if (splitShow > 0) {
        Color c = splitDelta <= 0 ? (Color){ 80, 255, 120, 255 } : (Color){ 255, 80, 80, 255 };
        DrawTextShadow(TextFormat("%+.3f", splitDelta), 22, 90, 32, c);
    }
    // progression
    int pw = 420, px = W / 2 - pw / 2, py = 20;
    DrawRectangle(px, py, pw, 8, (Color){ 0, 0, 0, 120 });
    float prog = Clamp((P.s - T.startS) / (T.finishS - T.startS), 0, 1);
    DrawRectangle(px, py, (int)(pw * prog), 8, (Color){ 255, 120, 20, 255 });
    for (int i = 0; i < NUM_CP; i++) {
        float f = (T.cpS[i] - T.startS) / (T.finishS - T.startS);
        DrawRectangle(px + (int)(pw * f) - 1, py - 3, 3, 14, (Color){ 255, 200, 0, 255 });
    }
    GFrame g;
    if (GhostAt(ghostTime, &g)) {
        float gf = Clamp((g.s - T.startS) / (T.finishS - T.startS), 0, 1);
        DrawCircle(px + (int)(pw * gf), py + 4, 6, (Color){ 120, 200, 255, 220 });
    }
    DrawCircle(px + (int)(pw * prog), py + 4, 7, WHITE);
    DrawTextCS(T.name, W / 2, py + 14, 16, (Color){ 230, 235, 255, 220 });
    }
    if (P.offTrack) {
        float bl = 0.5f + 0.5f * sinf((float)GetTime() * 18);
        Color r0 = { 255, 30, 30, (unsigned char)(90 + 80 * bl) }, r1 = { 255, 30, 30, 0 };
        int e = W / 5;
        DrawRectangleGradientH(0, 0, e, Hh, r0, r1);
        DrawRectangleGradientH(W - e, 0, e, Hh, r1, r0);
        DrawTextCS("HORS PISTE", W / 2, Hh - 200, 34, (Color){ 255, 70, 70, (unsigned char)(150 + 105 * bl) });
    }
    // combo en cours
    if (P.air && P.nu > 0) {
        char cn[160]; ComboName(&P, cn, sizeof cn);
        float sc = ComboScore(&P);
        if (cn[0]) {
            int sz = 30; while (sz > 14 && MeasureTextF(cn, sz) > W - 60) sz -= 2;
            DrawTextCS(cn, W / 2, 62, sz, (Color){ 255, 150, 255, 255 });
            float b = ComboBonus(sc);
            const char *t = b > 0 ? TextFormat("%d pts   +%d%% a l'atterrissage", (int)sc, (int)(b * 100 + 0.5f)) : TextFormat("%d pts   (gros combo = vitesse)", (int)sc);
            DrawTextCS(t, W / 2, 62 + sz + 4, 20, b > 0 ? (Color){ 120, 255, 160, 255 } : (Color){ 230, 230, 255, 220 });
        }
        if (P.tActive || P.tqn > 0) DrawTextCS("EN ROTATION - PAS D'ATTERRISSAGE !", W / 2, Hh - 230, 22, (Color){ 255, 200, 60, 255 });
    }
    DrawPopups();
    // indicateur d'atterrissage
    if (RealAir(&P) && P.airTime > 0.15f) {
        float tl;
        if (PredictLanding(&P, &tl)) {
            Vector2 c = { W - 140.0f, Hh - 150.0f };
            float R = 80;
            DrawCircleV(c, R + 10, (Color){ 0, 0, 0, 120 });
            float err = LandErr(P.pitch, P.a, tl);
            Color bc = LandColor(err);
            DrawLineEx((Vector2){ c.x - cosf(tl) * R, c.y - sinf(tl) * R }, (Vector2){ c.x + cosf(tl) * R, c.y + sinf(tl) * R }, 4, (Color){ 255, 255, 255, 200 });
            Vector2 b0 = { c.x - cosf(P.pitch) * R * 0.75f, c.y + sinf(P.pitch) * R * 0.75f };
            Vector2 b1 = { c.x + cosf(P.pitch) * R * 0.75f, c.y - sinf(P.pitch) * R * 0.75f };
            DrawLineEx(b0, b1, 9, bc);
            DrawCircleV(b1, 7, bc);
            DrawTextCS("ATTERRISSAGE", (int)c.x, (int)(c.y + R + 14), 16, WHITE);
            DrawTextCS(TextFormat("%.0f deg", err), (int)c.x, (int)(c.y - R - 34), 20, bc);
            if (fabsf(P.a) > 10 * DEG) DrawTextCS("CAP !", (int)c.x, (int)(c.y - 10), 20, (Color){ 255, 120, 60, 255 });
        }
    }
}

// touche dessinée façon clavier ; renvoie sa largeur
static int DrawKey(const char *label, int x, int y, int h) {
    int fs = h * 52 / 100;
    int w = MeasureTextF(label, fs) + h * 6 / 10;
    if (w < h) w = h;
    DrawRectangleRounded((Rectangle){ (float)x, (float)y + 3, (float)w, (float)h }, 0.25f, 6, (Color){ 120, 130, 150, 255 });
    DrawRectangleRounded((Rectangle){ (float)x, (float)y, (float)w, (float)h }, 0.25f, 6, (Color){ 244, 246, 250, 255 });
    DrawTextF(label, x + (w - MeasureTextF(label, fs)) / 2, y + (h - fs) / 2 - 1, fs, (Color){ 28, 32, 44, 255 });
    return w;
}
// suite de touches : "K K", "H + J", "K > L" ; renvoie la largeur
static int DrawKeySeq(const char *seq, int x, int y, int h, bool draw) {
    char buf[64]; snprintf(buf, sizeof buf, "%s", seq);
    int cx = x;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "+") || !strcmp(tok, ">")) {
            const char *sep = tok[0] == '>' ? "puis" : "+";
            int fs = h * 45 / 100;
            if (draw) DrawTextF(sep, cx + 4, y + (h - fs) / 2, fs, (Color){ 220, 230, 250, 255 });
            cx += MeasureTextF(sep, fs) + 10;
        } else {
            int w = draw ? DrawKey(tok, cx, y, h) : (int)fmaxf(h, MeasureTextF(tok, h * 52 / 100) + h * 6 / 10);
            cx += w + 6;
        }
    }
    return cx - x;
}

static void DrawMenu(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, W, Hh, (Color){ 8, 16, 34, 170 }, (Color){ 8, 16, 34, 90 });
    DrawTextCS("VITESSE", W / 2, 28, 96, WHITE);
    DrawTextCS("Choisis ta piste avec Q / D", W / 2, 132, 22, (Color){ 210, 225, 255, 255 });
    for (int i = 0; i < NUM_MENU; i++) {
        int row = i < 4 ? 0 : 1, col = i < 4 ? i : i - 4, nrow = row ? NUM_MENU - 4 : 4;
        int x = W / 2 - (nrow * 228 - 20) / 2 + col * 228, y = 172 + row * 100;
        bool sel = i == curTrack;
        Rectangle r = { (float)x, (float)y, 208, 88 };
        DrawRectangleRounded(r, 0.14f, 6, sel ? (Color){ 255, 122, 24, 240 } : (Color){ 10, 14, 26, 170 });
        if (sel) DrawRectangleRoundedLinesEx(r, 0.14f, 6, 3, WHITE);
        static const char *names[NUM_MENU] = { "Initiation", "Couloir", "Vertige", "Canyon", "Archipel", "Néon", "Entraînement" };
        Color sub = sel ? (Color){ 255, 240, 225, 255 } : (Color){ 175, 190, 215, 255 };
        DrawTextC(i == TRAINING ? "MODE LIBRE" : TextFormat("PISTE %d", i + 1), x + 104, y + 10, 16, sub);
        DrawTextC(names[i], x + 104, y + 31, 28, WHITE);
        DrawTextC(i == TRAINING ? "tricks, sans chrono" : bestTimes[i] > 0 ? TextFormat("record %s", FmtTime(bestTimes[i])) : "pas encore de temps", x + 104, y + 64, 16, sub);
    }
    // touches de base
    int px = W / 2 - 470, py = 382, pw = 940, ph = 196;
    DrawRectangleRounded((Rectangle){ (float)px, (float)py, (float)pw, (float)ph }, 0.08f, 6, (Color){ 10, 14, 26, 175 });
    DrawTextF("Contrôles", px + 24, py + 14, 22, (Color){ 255, 200, 80, 255 });
    struct { const char *keys, *what; } ctl[6] = {
        { "Q D", "tourner" }, { "Z", "sauter (ollie)" }, { "S", "position aéro, collé au sol" },
        { "Maj", "drift : charge le boost" }, { "Espace", "boost" }, { "R", "recommencer" },
    };
    for (int i = 0; i < 6; i++) {
        int cx = px + 24 + (i % 2) * 460, cy = py + 50 + (i / 2) * 46;
        int w = DrawKeySeq(ctl[i].keys, cx, cy, 34, true);
        DrawTextF(ctl[i].what, cx + w + 14, cy + 6, 22, WHITE);
    }
    // navigation
    struct { const char *k, *what; } nav[4] = { { "Entrée", "jouer" }, { "T", "tricks et figures" }, { "Tab", "replays" }, { "Échap", "quitter" } };
    int tot = 0;
    for (int i = 0; i < 4; i++) tot += DrawKeySeq(nav[i].k, 0, 0, 34, false) + 12 + MeasureTextF(nav[i].what, 22) + 40;
    int nx = W / 2 - (tot - 40) / 2, ny = Hh - 62;
    for (int i = 0; i < 4; i++) {
        nx += DrawKeySeq(nav[i].k, nx, ny, 34, true) + 12;
        DrawTextF(nav[i].what, nx, ny + 6, 22, i == 1 ? (Color){ 255, 200, 80, 255 } : WHITE);
        nx += MeasureTextF(nav[i].what, 22) + 40;
    }
}

// ================================================================ Replays
// Format .vrep (portable) : en-tête little-endian écrit octet par octet + données compressées (DEFLATE).
//   "VREP" | u16 version | u8 piste | u8 drapeaux | f32 temps final | f32 durée | u32 empreinte piste
//   | i64 date (unix) | u8 images/s | u32 nb images | u32 nb événements | u32 taille brute | u32 taille compressée
//   | u32 somme de contrôle (FNV-1a des données brutes) | données
// Données : images (33 octets en v3, 28 en v1/v2, valeurs quantifiées) puis événements (f32 t, rgb, u8 len, texte).
#define REP_HZ 30
#define REP_MAX (REP_HZ * 600)          // 10 minutes max par replay
#define REP_MAX_EV 2048
#define REP_KEEP 10                      // dernières courses conservées
#define REP_VERSION 3                    // v2 : 6 pistes (l'entraînement passe de l'indice 3 à 6)
                                         // v3 : + état lissé de l'animation (tuckK, airK, boostK, squash) : pose 1:1
#define REP_FRAME_BYTES_V2 28
#define REP_FRAME_BYTES 33
static const char *TRACK_TITLES[NUM_MENU] = { "1 - INITIATION", "2 - COULOIR", "3 - VERTIGE", "4 - CANYON", "5 - ARCHIPEL", "6 - NEON", "ENTRAINEMENT" };
static const char *TRACK_FILE[NUM_MENU] = { "Piste1", "Piste2", "Piste3", "Piste4", "Piste5", "Piste6", "Entrainement" };

typedef struct { float s, x, y, a, pitch, lean, spin, flip, speed, meter, crouch, grabBlend, steer; unsigned char grab, flags;
                 float tuckK, airK, boostK, squash; } RFrame; // v3 : animation telle qu'affichée en jeu
enum { RF_TUCK = 1, RF_BOOST = 2, RF_DRIFT = 4, RF_AIR = 8, RF_FLIPDIAG = 16, RF_OFF = 32 };
typedef struct { float t; Color c; char text[48]; } REvent;
typedef struct { int track; bool finished; float finishTime, duration; unsigned int trackHash; long long date; int nframes, nevents; int version; } RHeader;

static RFrame recR[REP_MAX]; static int nRecR = 0;
static REvent recE[REP_MAX_EV]; static int nRecE = 0;
static bool recActive = false, recFinished = false;
static float repTime = 0, recFinishTime = 0;
static int recTrackIdx = 0; static unsigned int recHash = 0;
static char lastReplayPath[1200] = "";
static char statusMsg[600] = ""; static float statusT = 0;
static void Status(const char *m) { snprintf(statusMsg, sizeof statusMsg, "%s", m); statusT = 5; }

// ---------- écriture / lecture binaire portable
typedef struct { unsigned char *d; int n, cap; } Buf;
static void BReserve(Buf *b, int add) {
    if (b->n + add <= b->cap) return;
    int nc = b->cap ? b->cap * 2 : 8192;
    while (nc < b->n + add) nc *= 2;
    b->d = MemRealloc(b->d, nc); b->cap = nc;
}
static void BU8(Buf *b, unsigned v) { BReserve(b, 1); b->d[b->n++] = (unsigned char)(v & 255); }
static void BU16(Buf *b, unsigned v) { BU8(b, v); BU8(b, v >> 8); }
static void BU32(Buf *b, unsigned v) { BU16(b, v & 0xffff); BU16(b, v >> 16); }
static void BI16(Buf *b, float v) { long q = lroundf(v); if (q < -32768) q = -32768; if (q > 32767) q = 32767; BU16(b, (unsigned)(q & 0xffff)); }
static void BF32(Buf *b, float f) { unsigned u; memcpy(&u, &f, 4); BU32(b, u); }
static void BI64(Buf *b, long long v) { unsigned long long u = (unsigned long long)v; BU32(b, (unsigned)(u & 0xffffffffu)); BU32(b, (unsigned)(u >> 32)); }
static void BBytes(Buf *b, const void *p, int n) { BReserve(b, n); memcpy(b->d + b->n, p, n); b->n += n; }
typedef struct { const unsigned char *d; int n, p; bool err; } Rd;
static unsigned RU8(Rd *r) { if (r->p + 1 > r->n) { r->err = true; return 0; } return r->d[r->p++]; }
static unsigned RU16(Rd *r) { unsigned a = RU8(r); return a | (RU8(r) << 8); }
static unsigned RU32(Rd *r) { unsigned a = RU16(r); return a | (RU16(r) << 16); }
static float RI16(Rd *r) { return (float)(short)RU16(r); }
static float RF32(Rd *r) { unsigned u = RU32(r); float f; memcpy(&f, &u, 4); return isfinite(f) ? f : 0; }
static long long RI64(Rd *r) { unsigned long long lo = RU32(r), hi = RU32(r); return (long long)(lo | (hi << 32)); }

static unsigned int Fnv1a(const unsigned char *d, int n) {
    unsigned int h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= d[i]; h *= 16777619u; }
    return h;
}
static float WrapDeg(float d) { d = fmodf(d, 360.0f); if (d > 180) d -= 360; if (d < -180) d += 360; return d; }

static bool WriteReplayFile(const char *path, const RHeader *h, const RFrame *fr, const REvent *ev) {
    Buf pl = { 0 }, out = { 0 };
    for (int i = 0; i < h->nframes; i++) {
        const RFrame *f = &fr[i];
        BF32(&pl, f->s); BI16(&pl, f->x * 100); BF32(&pl, f->y);
        BI16(&pl, f->a * 10000); BI16(&pl, f->pitch * 10000); BI16(&pl, f->lean * 10000);
        BI16(&pl, WrapDeg(f->spin) * 10); BI16(&pl, f->flip * 10);
        BU16(&pl, (unsigned)Clamp(f->speed * 100, 0, 65535));
        BU8(&pl, (unsigned)Clamp(f->meter * 255, 0, 255)); BU8(&pl, (unsigned)Clamp(f->crouch * 255, 0, 255));
        BU8(&pl, (unsigned)Clamp(f->grabBlend * 255, 0, 255)); BU8(&pl, (unsigned)(Clamp(f->steer, -1, 1) * 127 + 128));
        BU8(&pl, f->grab); BU8(&pl, f->flags);
        BU8(&pl, (unsigned)Clamp(f->tuckK * 255, 0, 255)); BU8(&pl, (unsigned)Clamp(f->airK * 255, 0, 255));
        BU8(&pl, (unsigned)Clamp(f->boostK * 255, 0, 255)); BI16(&pl, Clamp(f->squash, -1, 1) * 10000);
    }
    for (int i = 0; i < h->nevents; i++) {
        BF32(&pl, ev[i].t); BU8(&pl, ev[i].c.r); BU8(&pl, ev[i].c.g); BU8(&pl, ev[i].c.b);
        int len = (int)strlen(ev[i].text); if (len > 47) len = 47;
        BU8(&pl, len); BBytes(&pl, ev[i].text, len);
    }
    int clen = 0;
    unsigned char *comp = CompressData(pl.d, pl.n, &clen);
    bool ok = false;
    if (comp) {
        BBytes(&out, "VREP", 4); BU16(&out, REP_VERSION); BU8(&out, h->track);
        BU8(&out, (h->finished ? 1 : 0) | (h->track == TRAINING ? 2 : 0));
        BF32(&out, h->finishTime); BF32(&out, h->duration); BU32(&out, h->trackHash); BI64(&out, h->date);
        BU8(&out, REP_HZ); BU32(&out, h->nframes); BU32(&out, h->nevents); BU32(&out, pl.n); BU32(&out, clen);
        BU32(&out, Fnv1a(pl.d, pl.n));
        BBytes(&out, comp, clen);
        ok = SaveFileData(path, out.d, out.n);
        MemFree(comp);
    }
    MemFree(pl.d); MemFree(out.d);
    return ok;
}

// lit l'en-tête (et optionnellement les données) ; tout est vérifié, un fichier abîmé est refusé proprement
static bool ParseReplay(const unsigned char *data, int size, RHeader *h, RFrame **frOut, REvent **evOut) {
    Rd r = { data, size, 0, false };
    if (size < 49 || memcmp(data, "VREP", 4) != 0) return false;
    r.p = 4;
    unsigned ver = RU16(&r);
    if (ver < 1 || ver > REP_VERSION) return false;
    h->version = (int)ver;
    unsigned fbytes = ver >= 3 ? REP_FRAME_BYTES : REP_FRAME_BYTES_V2;
    h->track = RU8(&r); unsigned fl = RU8(&r); h->finished = fl & 1;
    if (fl & 2) h->track = TRAINING; // drapeau "entraînement" : vaut pour v1 (indice 3) comme pour v2
    h->finishTime = RF32(&r); h->duration = RF32(&r); h->trackHash = RU32(&r); h->date = RI64(&r);
    unsigned hz = RU8(&r); h->nframes = (int)RU32(&r); h->nevents = (int)RU32(&r);
    unsigned raw = RU32(&r), clen = RU32(&r), sum = RU32(&r);
    if (r.err || h->track >= NUM_MENU || hz != REP_HZ || h->nframes < 2 || h->nframes > REP_MAX || h->nevents < 0 || h->nevents > REP_MAX_EV) return false;
    if (clen > (unsigned)(size - r.p) || raw < (unsigned)h->nframes * fbytes || raw > 64u * 1024 * 1024) return false;
    if (!frOut) return true;
    int dlen = 0;
    unsigned char *dec = DecompressData(data + r.p, (int)clen, &dlen);
    if (!dec) return false;
    if ((unsigned)dlen != raw || Fnv1a(dec, dlen) != sum) { MemFree(dec); return false; } // fichier abîmé
    Rd p = { dec, dlen, 0, false };
    RFrame *fr = MemAlloc(sizeof(RFrame) * h->nframes);
    REvent *ev = MemAlloc(sizeof(REvent) * (h->nevents + 1));
    for (int i = 0; i < h->nframes; i++) {
        RFrame *f = &fr[i];
        f->s = RF32(&p); f->x = RI16(&p) / 100; f->y = RF32(&p);
        f->a = RI16(&p) / 10000; f->pitch = RI16(&p) / 10000; f->lean = RI16(&p) / 10000;
        f->spin = RI16(&p) / 10; f->flip = RI16(&p) / 10;
        f->speed = RU16(&p) / 100.0f; f->meter = RU8(&p) / 255.0f; f->crouch = RU8(&p) / 255.0f;
        f->grabBlend = RU8(&p) / 255.0f; f->steer = ((int)RU8(&p) - 128) / 127.0f;
        f->grab = RU8(&p); if (f->grab > 3) f->grab = 0; f->flags = RU8(&p);
        if (ver >= 3) {
            f->tuckK = RU8(&p) / 255.0f; f->airK = RU8(&p) / 255.0f; f->boostK = RU8(&p) / 255.0f;
            f->squash = RI16(&p) / 10000;
        } else { // anciens fichiers : état lissé absent, le lecteur le re-simule (voir UpdateViewer)
            f->tuckK = (f->flags & RF_TUCK) ? 1 : 0; f->airK = (f->flags & RF_AIR) ? 1 : 0;
            f->boostK = (f->flags & RF_BOOST) ? 1 : 0; f->squash = 0;
        }
    }
    for (int i = 0; i < h->nevents; i++) {
        REvent *e = &ev[i];
        e->t = RF32(&p); e->c.r = RU8(&p); e->c.g = RU8(&p); e->c.b = RU8(&p); e->c.a = 255;
        int len = RU8(&p); if (len > 47) { p.err = true; break; }
        for (int k = 0; k < len; k++) { unsigned ch = RU8(&p); e->text[k] = (ch >= 32 && ch < 127) ? (char)ch : '?'; }
        e->text[len] = 0;
    }
    MemFree(dec);
    if (p.err) { MemFree(fr); MemFree(ev); return false; }
    *frOut = fr; *evOut = ev;
    return true;
}
static bool ReadReplayHeader(const char *path, RHeader *h) {
    int size = 0; unsigned char *d = LoadFileData(path, &size);
    if (!d) return false;
    bool ok = ParseReplay(d, size, h, NULL, NULL);
    UnloadFileData(d);
    return ok;
}

// ---------- dossiers
static const char *ReplayDir(int saved) {
    static char d[2][1100];
    if (!d[saved][0]) { snprintf(d[saved], sizeof d[saved], "%s/replays/%s", SaveDir(), saved ? "gardes" : "recents"); MakeDirectory(d[saved]); }
    return d[saved];
}
static bool InDir(const char *path, const char *dir) { size_t n = strlen(dir); return strncmp(path, dir, n) == 0 && (path[n] == '/' || path[n] == '\\'); }
static const char *ExportDir(void) {
    static char d[1100];
#ifdef _WIN32
    const char *up = getenv("USERPROFILE");
    if (!up) return ".";
    snprintf(d, sizeof d, "%s\\Downloads", up);
    if (!DirectoryExists(d)) snprintf(d, sizeof d, "%s", up);
    return d;
#else
    const char *home = getenv("HOME");
    if (!home) return ".";
    // dossier Téléchargements de l'utilisateur (xdg-user-dirs), sinon ~/Downloads, sinon ~
    char cfg[1100]; const char *xc = getenv("XDG_CONFIG_HOME");
    if (xc && xc[0]) snprintf(cfg, sizeof cfg, "%s/user-dirs.dirs", xc); else snprintf(cfg, sizeof cfg, "%s/.config/user-dirs.dirs", home);
    char *txt = FileExists(cfg) ? LoadFileText(cfg) : NULL;
    if (txt) {
        char *l = strstr(txt, "XDG_DOWNLOAD_DIR=\"");
        if (l) {
            l += strlen("XDG_DOWNLOAD_DIR=\"");
            char *e = strchr(l, '"');
            if (e) {
                *e = 0;
                if (strncmp(l, "$HOME", 5) == 0) snprintf(d, sizeof d, "%s%s", home, l + 5); else snprintf(d, sizeof d, "%s", l);
                UnloadFileText(txt);
                if (DirectoryExists(d)) return d;
                txt = NULL;
            }
        }
        if (txt) UnloadFileText(txt);
    }
    snprintf(d, sizeof d, "%s/Downloads", home); if (DirectoryExists(d)) return d;
    snprintf(d, sizeof d, "%s/T\xc3\xa9l\xc3\xa9" "chargements", home); if (DirectoryExists(d)) return d;
    snprintf(d, sizeof d, "%s", home);
    return d;
#endif
}
// nom lisible et sans caractères interdits (Windows) : Piste1_00m42.123s_2026-12-03_10h31.vrep
static void NiceName(const RHeader *h, char *out, int n) {
    time_t t = (time_t)h->date; struct tm *tm = localtime(&t);
    char date[32] = "date";
    if (tm) strftime(date, sizeof date, "%Y-%m-%d_%Hh%M", tm);
    if (h->finished) { int m = (int)(h->finishTime / 60); snprintf(out, n, "%s_%02dm%06.3fs_%s", TRACK_FILE[h->track], m, h->finishTime - m * 60, date); }
    else if (h->track == TRAINING) snprintf(out, n, "%s_%s", TRACK_FILE[h->track], date);
    else snprintf(out, n, "%s_abandon_%s", TRACK_FILE[h->track], date);
}
static void UniquePath(const char *dir, const char *base, char *out, int n) {
    snprintf(out, n, "%s/%s.vrep", dir, base);
    for (int k = 2; FileExists(out) && k < 1000; k++) snprintf(out, n, "%s/%s_%d.vrep", dir, base, k);
}
static bool SameFile(const char *a, const char *b) {
    int na = 0, nb = 0; unsigned char *da = LoadFileData(a, &na), *db = LoadFileData(b, &nb);
    bool same = da && db && na == nb && memcmp(da, db, na) == 0;
    if (da) UnloadFileData(da);
    if (db) UnloadFileData(db);
    return same;
}

// ---------- enregistrement
static void RecEvent(const char *t, Color c) {
    if (!recActive || nRecE >= REP_MAX_EV) return;
    REvent *e = &recE[nRecE++];
    e->t = repTime; e->c = c; snprintf(e->text, sizeof e->text, "%s", t);
}
static void StartRecording(void) {
    nRecR = nRecE = 0; repTime = 0; recFinished = false; recFinishTime = 0;
    recTrackIdx = curTrack; recHash = curTrackHash; recActive = true;
    lastReplayPath[0] = 0;
}
static void RecordFrames(void) {
    while (recActive && nRecR < REP_MAX && repTime >= nRecR / (float)REP_HZ) {
        RFrame *f = &recR[nRecR++];
        f->s = P.s; f->x = P.x; f->y = P.y; f->a = P.a; f->pitch = P.pitch; f->lean = P.lean;
        f->spin = P.spinVis; f->flip = P.flipVis; f->speed = PlayerSpeed(&P); f->meter = P.meter;
        f->crouch = P.crouch; f->grabBlend = P.grabBlend; f->steer = P.steer; f->grab = (unsigned char)P.grabVis;
        f->flags = (P.tuck ? RF_TUCK : 0) | (P.boosting ? RF_BOOST : 0) | (P.drift ? RF_DRIFT : 0) | (RealAir(&P) ? RF_AIR : 0)
                 | (P.flipDiag ? RF_FLIPDIAG : 0) | (P.offTrack ? RF_OFF : 0);
        f->tuckK = P.tuckK; f->airK = P.airK; f->boostK = P.boostK; f->squash = P.squash;
    }
}
static int CmpStr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void PruneRecent(void) {
    FilePathList fl = LoadDirectoryFilesEx(ReplayDir(0), ".vrep", false);
    if ((int)fl.count > REP_KEEP) {
        qsort(fl.paths, fl.count, sizeof(char *), CmpStr);   // noms horodatés : ordre chronologique
        for (int i = 0; i < (int)fl.count - REP_KEEP; i++) FileRemove(fl.paths[i]);
    }
    UnloadDirectoryFiles(fl);
}
// écrit le replay de la course en cours dans les "récents" (courses finies, ou abandonnées après 5 s)
static void FinalizeReplay(void) {
    if (!recActive) return;
    recActive = false;
    float dur = nRecR / (float)REP_HZ;
    if (nRecR < 2 || (!recFinished && dur < 5.0f)) return;
    RHeader h = { recTrackIdx, recFinished, recFinishTime, dur, recHash, (long long)time(NULL), nRecR, nRecE };
    // nom horodaté + compteur à 3 chiffres qui ne fait qu'augmenter (jamais de réutilisation d'un
    // numéro libéré par la purge) : l'ordre alphabétique est toujours l'ordre chronologique
    static long long seqTs = -1; static int seq = 0;
    if (h.date != seqTs) { seqTs = h.date; seq = 0; }
    char path[1200];
    do { snprintf(path, sizeof path, "%s/run_%012lld_%03d.vrep", ReplayDir(0), h.date, seq++); } while (FileExists(path) && seq < 1000);
    if (WriteReplayFile(path, &h, recR, recE)) { snprintf(lastReplayPath, sizeof lastReplayPath, "%s", path); PruneRecent(); }
}

// ---------- garder / exporter / importer
static bool KeepReplay(const char *src, char *dest, int n) {
    RHeader h;
    if (!ReadReplayHeader(src, &h)) { Status("Replay illisible"); return false; }
    if (InDir(src, ReplayDir(1))) { snprintf(dest, n, "%s", src); Status("Ce replay est deja garde"); return true; }
    char base[128]; NiceName(&h, base, sizeof base);
    UniquePath(ReplayDir(1), base, dest, n);
    if (FileCopy(src, dest) != 0) { Status("Echec de la sauvegarde"); return false; }
    Status(TextFormat("Replay garde : %s", GetFileName(dest)));
    return true;
}
#ifdef _WIN32
__declspec(dllimport) void *__stdcall ShellExecuteA(void *hwnd, const char *op, const char *file, const char *params, const char *dir, int show);
#endif
// ouvre le dossier dans le gestionnaire de fichiers (raylib OpenURL n'accepte que http/https)
static void OpenFolder(const char *dir) {
#ifdef _WIN32
    ShellExecuteA(NULL, "open", dir, NULL, NULL, 1);
#else
    if (strchr(dir, '\'')) return; // on ne passe jamais de guillemet simple au shell
    char cmd[1300];
    snprintf(cmd, sizeof cmd, "xdg-open '%s' >/dev/null 2>&1 &", dir);
    int r = system(cmd); (void)r;
#endif
}
static void ExportReplay(const char *src) {
    RHeader h;
    if (!ReadReplayHeader(src, &h)) { Status("Replay illisible"); return; }
    char base[128], dest[1200]; NiceName(&h, base, sizeof base);
    const char *dir = ExportDir();
    UniquePath(dir, base, dest, sizeof dest);
    if (FileCopy(src, dest) != 0) { Status("Echec de l'export"); return; }
    SetClipboardText(dest);
    Status(TextFormat("Exporte : %s  (chemin copie)", dest));
    OpenFolder(dir);
}
static bool ImportReplay(const char *src, char *dest, int n) {
    RHeader h;
    if (!ReadReplayHeader(src, &h)) { Status(TextFormat("Fichier invalide : %s", GetFileName(src))); return false; }
    if (InDir(src, ReplayDir(1)) || InDir(src, ReplayDir(0))) { snprintf(dest, n, "%s", src); return true; }
    char base[200]; snprintf(base, sizeof base, "%s", GetFileName(src));
    char *dot = strrchr(base, '.'); if (dot) *dot = 0;
    for (char *c = base; *c; c++) if (strchr("<>:\"/\\|?*", *c)) *c = '_';
    char cand[1200]; snprintf(cand, sizeof cand, "%s/%s.vrep", ReplayDir(1), base);
    if (FileExists(cand) && SameFile(src, cand)) { snprintf(dest, n, "%s", cand); return true; }
    UniquePath(ReplayDir(1), base, dest, n);
    if (FileCopy(src, dest) != 0) { Status("Echec de l'import"); return false; }
    return true;
}

// ---------- liste
typedef struct { char path[1200]; RHeader h; bool saved; } RItem;
#define MAX_ITEMS 300
static RItem items[MAX_ITEMS]; static int nItems = 0, nRecentItems = 0, selItem = 0;
static float browserTime = 0; static int delConfirm = -1; static float delT = 0;
static int CmpItemDate(const void *a, const void *b) { long long d = ((const RItem *)b)->h.date - ((const RItem *)a)->h.date; return (d > 0) - (d < 0); }
static void RefreshReplayList(void) {
    nItems = 0;
    for (int saved = 0; saved < 2; saved++) {
        int start = nItems;
        FilePathList fl = LoadDirectoryFilesEx(ReplayDir(saved), ".vrep", false);
        for (int i = 0; i < (int)fl.count && nItems < MAX_ITEMS; i++) {
            RItem *it = &items[nItems];
            if (!ReadReplayHeader(fl.paths[i], &it->h)) continue;
            snprintf(it->path, sizeof it->path, "%s", fl.paths[i]); it->saved = saved; nItems++;
        }
        UnloadDirectoryFiles(fl);
        qsort(items + start, nItems - start, sizeof(RItem), CmpItemDate);
        if (!saved) nRecentItems = nItems;
    }
    if (selItem >= nItems) selItem = nItems - 1;
    if (selItem < 0) selItem = 0;
}

// ---------- lecteur
static RHeader vH; static RFrame *vF = NULL; static REvent *vE = NULL;
static float vT = 0, vTimer = 0; static bool vPause = false, vSnap = true, vMismatch = false;
static int vSpeedIdx = 2, vCam = 0; static char vPath[1200] = "";
static const float V_SPEEDS[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
static const char *CAM_NAMES[] = { "POURSUITE", "COTE", "TV", "AERIENNE" };

static void ApplyReplayFrame(float t) {
    float fi = Clamp(t * REP_HZ, 0, (float)(vH.nframes - 1));
    int i = (int)fi; if (i >= vH.nframes - 1) i = vH.nframes - 2;
    float f = fi - i;
    RFrame a = vF[i], b = vF[i + 1];
    if (fabsf(b.s - a.s) > 30 || fabsf(b.y - a.y) > 8) f = 0;  // bouclage de l'entraînement, reprise après chute : pas d'interpolation
    P.s = P.prevS = Lerp(a.s, b.s, f); P.x = Lerp(a.x, b.x, f); P.y = Lerp(a.y, b.y, f);
    P.a = Lerp(a.a, b.a, f); P.pitch = Lerp(a.pitch, b.pitch, f); P.lean = Lerp(a.lean, b.lean, f);
    P.spinVis = a.spin + WrapDeg(b.spin - a.spin) * f;
    P.flipVis = b.flip >= a.flip ? Lerp(a.flip, b.flip, f) : (f < 0.5f ? a.flip : b.flip);
    float sp = Lerp(a.speed, b.speed, f);
    P.v = P.vh = sp; P.vy = 0;
    P.air = a.flags & RF_AIR; P.airTime = P.air ? 1.0f : 0.0f;
    P.meter = Lerp(a.meter, b.meter, f); P.crouch = Lerp(a.crouch, b.crouch, f); P.grabBlend = Lerp(a.grabBlend, b.grabBlend, f);
    P.steer = Lerp(a.steer, b.steer, f); P.grabVis = a.grab;
    P.tuck = a.flags & RF_TUCK; P.boosting = a.flags & RF_BOOST; P.drift = a.flags & RF_DRIFT;
    P.flipDiag = a.flags & RF_FLIPDIAG; P.offTrack = a.flags & RF_OFF;
    P.tActive = false; P.tqn = 0; P.nu = 0;
    if (vH.version >= 3) { // pose lue telle qu'elle était affichée en jeu (aucune re-simulation)
        P.tuckK = Lerp(a.tuckK, b.tuckK, f); P.airK = Lerp(a.airK, b.airK, f);
        P.boostK = Lerp(a.boostK, b.boostK, f); P.squash = Lerp(a.squash, b.squash, f); P.squashV = 0;
    }
}
static void ViewerSeek(float t) {
    vT = Clamp(t, 0, vH.duration);
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    for (int i = 0; i < 6; i++) popups[i].life = 0;
    vSnap = true;
}
static bool OpenViewer(const char *path) {
    int size = 0; unsigned char *d = LoadFileData(path, &size);
    RHeader h; RFrame *fr = NULL; REvent *ev = NULL;
    bool ok = d && ParseReplay(d, size, &h, &fr, &ev);
    if (d) UnloadFileData(d);
    if (!ok) { Status(TextFormat("Replay illisible : %s", GetFileName(path))); return false; }
    FinalizeReplay();
    if (vF) MemFree(vF);
    if (vE) MemFree(vE);
    vH = h; vF = fr; vE = ev;
    vH.duration = (vH.nframes - 1) / (float)REP_HZ;
    snprintf(vPath, sizeof vPath, "%s", path);
    curTrack = vH.track;
    if (loadedTrack != curTrack) LoadTrack(curTrack);
    vMismatch = vH.trackHash != curTrackHash;
    for (int i = 0; i < T.nobj; i++) T.obj[i].used = T.obj[i].passed = false;
    memset(&P, 0, sizeof P);
    vPause = false; vSpeedIdx = 2; vCam = 0; vTimer = 0;
    ViewerSeek(0);
    ApplyReplayFrame(0);
    ResetSnow();
    state = ST_VIEW;
    return true;
}
static void ReplayCamera(float dt) {
    Vector3 up = { 0, 1, 0 };
    Vector3 pp = PlayerPos(&P);
    Sample sm = S_at(P.s);
    cam.up = up; cam.projection = CAMERA_PERSPECTIVE;
    switch (vCam) {
    case 0: UpdateCamera3(dt, vSnap); break;
    case 1: { // côté
        Vector3 r = TRight(sm.psi);
        cam.position = Vector3Add(Vector3Add(pp, Vector3Scale(r, -10)), (Vector3){ 0, 2.5f, 0 });
        float g = GroundY(P.s, P.x - 10) + 1.0f; if (cam.position.y < g) cam.position.y = g;
        cam.target = Vector3Add(Vector3Add(pp, Vector3Scale(TDir(sm.psi), 3)), (Vector3){ 0, 0.8f, 0 });
        cam.fovy = 50;
    } break;
    case 2: { // TV : caméras fixes au bord de la piste, qui zooment sur le rider
        float sp = 150;
        int k = (int)floorf((P.s + 70) / sp);
        float ps = k * sp + 40;
        float side = (k % 2) ? 1.0f : -1.0f;
        float x = side * (HW(ps) + 9);
        cam.position = TPos(ps, x, GroundY(ps, x) + 5);
        cam.target = Vector3Add(pp, (Vector3){ 0, 0.7f, 0 });
        float dist = Vector3Distance(cam.position, cam.target);
        cam.fovy = Clamp(2 * atanf(7.0f / fmaxf(dist, 1)) / DEG, 6, 65);
    } break;
    default: { // aérienne
        Vector3 dd = TDir(sm.psi - P.a);
        cam.position = Vector3Add(Vector3Subtract(pp, Vector3Scale(dd, 7)), (Vector3){ 0, 13, 0 });
        cam.target = Vector3Add(pp, Vector3Scale(dd, 4));
        cam.fovy = 55;
    } break;
    }
    vSnap = false;
}
static bool KeyNav(int k1, int k2, int k3) {
    return IsKeyPressed(k1) || IsKeyPressedRepeat(k1) || IsKeyPressed(k2) || IsKeyPressedRepeat(k2) || (k3 && (IsKeyPressed(k3) || IsKeyPressedRepeat(k3)));
}
static void UpdateViewer(float dt) {
    vTimer += dt;
    if (IsKeyPressed(KEY_ESCAPE) && vTimer > 0.25f) { RefreshReplayList(); state = ST_REPLAYS; browserTime = 0; return; }
    if (IsKeyPressed(KEY_SPACE)) { if (vT >= vH.duration - 0.01f) ViewerSeek(0); vPause = !vPause; }
    if (KeyNav(KEY_LEFT, KEY_A, KEY_Q)) ViewerSeek(vT - 5);
    if (KeyNav(KEY_RIGHT, KEY_D, 0)) ViewerSeek(vT + 5);
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_Z)) vSpeedIdx = vSpeedIdx < 4 ? vSpeedIdx + 1 : 4;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) vSpeedIdx = vSpeedIdx > 0 ? vSpeedIdx - 1 : 0;
    if (IsKeyPressed(KEY_C)) { vCam = (vCam + 1) % 4; vSnap = true; }
    if (IsKeyPressed(KEY_R)) { ViewerSeek(0); vPause = false; }
    if (IsKeyPressed(KEY_F)) { char dest[1200]; if (KeepReplay(vPath, dest, sizeof dest)) snprintf(vPath, sizeof vPath, "%s", dest); }
    if (IsKeyPressed(KEY_E)) ExportReplay(vPath);
    float pdt = 0;
    if (!vPause) {
        float prev = vT;
        pdt = dt * V_SPEEDS[vSpeedIdx];
        vT += pdt;
        if (vT >= vH.duration) { vT = vH.duration; vPause = true; }
        for (int i = 0; i < vH.nevents; i++) if (vE[i].t > prev && vE[i].t <= vT) AddPopup(vE[i].text, vE[i].c);
    }
    ApplyReplayFrame(vT);
    if (vH.version >= 3) P.animT += pdt;  // pose entièrement enregistrée : seul le temps d'animation avance
    else {
        // anciens fichiers : re-simulation approchée des transitions. Après un saut (début, Q/D, R, même en pause),
        // les transitions sont posées directement sur la cible (sinon la pose resterait figée sur l'ancienne)
        if (vSnap) {
            P.tuckK = P.tuck ? 1 : 0; P.airK = RealAir(&P) ? 1 : 0; P.boostK = P.boosting ? 1 : 0;
            P.squash = P.squashV = 0;
        } else if (P.animPrevAir && !P.air) P.squashV += 1.8f;   // amorti des genoux à l'atterrissage
        P.animPrevAir = P.air;
        AnimUpdate(&P, pdt);
    }
    ReplayCamera(dt);
    UpdateEffects(pdt, true);
    float spd = P.v;
    gWindVol = vPause ? 0.03f : Clamp(powf(Clamp((spd - 5) / 110.0f, 0, 1), 1.3f) * 0.5f, 0, 0.7f);
    gWindCut = 0.015f + 0.2f * Clamp(spd / 120.0f, 0, 1);
}

static const char *ItemLabel(const RHeader *h) {
    time_t t = (time_t)h->date; struct tm *tm = localtime(&t);
    char date[32] = ""; if (tm) strftime(date, sizeof date, "%d/%m %H:%M", tm);
    const char *res = h->finished ? FmtTime(h->finishTime) : (h->track == TRAINING ? "libre" : "abandon");
    char resb[32]; snprintf(resb, sizeof resb, "%s", res);
    int m = (int)(h->duration / 60), s = (int)h->duration % 60;
    return TextFormat("%-16s  %-10s   %s   (%d:%02d)", TRACK_TITLES[h->track], resb, date, m, s);
}
static void DrawStatus(void) {
    if (statusT <= 0 || !statusMsg[0]) return;
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    int sz = 20; while (sz > 12 && MeasureTextF(statusMsg, sz) > W - 40) sz -= 2;
    int w = MeasureTextF(statusMsg, sz) + 30, y = state == ST_REPLAYS ? Hh - 112 : 118;
    DrawRectangle(W / 2 - w / 2, y, w, sz + 14, (Color){ 0, 0, 0, (unsigned char)(200 * fminf(1, statusT)) });
    DrawTextC(statusMsg, W / 2, y + 7, sz, (Color){ 255, 230, 120, (unsigned char)(255 * fminf(1, statusT)) });
    (void)Hh;
}
static void UpdateBrowser(float dt) {
    browserTime += dt; delT -= dt;
    if (IsKeyPressed(KEY_ESCAPE) && browserTime > 0.25f) { state = ST_MENU; menuTime = 0; return; }
    if (nItems > 0) {
        if (KeyNav(KEY_UP, KEY_W, KEY_Z)) selItem = (selItem + nItems - 1) % nItems;
        if (KeyNav(KEY_DOWN, KEY_S, 0)) selItem = (selItem + 1) % nItems;
        RItem *it = &items[selItem];
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) { OpenViewer(it->path); return; }
        if (IsKeyPressed(KEY_F)) { char dest[1200]; if (KeepReplay(it->path, dest, sizeof dest)) RefreshReplayList(); }
        if (IsKeyPressed(KEY_E)) ExportReplay(it->path);
        if (IsKeyPressed(KEY_X) || IsKeyPressed(KEY_DELETE)) {
            if (delConfirm == selItem && delT > 0) {
                FileRemove(it->path); Status("Replay supprime"); delConfirm = -1; RefreshReplayList();
            } else { delConfirm = selItem; delT = 2.5f; Status("Appuie encore sur X pour supprimer ce replay"); }
        }
    }
}
static void DrawBrowser(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    DrawRectangle(0, 0, W, Hh, (Color){ 10, 20, 40, 170 });
    DrawTextCS("REPLAYS", W / 2, 24, 60, WHITE);
    int x = W / 2 - 430, y = 100, rowH = 28;
    // lignes : en-têtes + éléments, avec défilement pour garder la sélection visible
    int maxRows = (Hh - 260) / rowH; if (maxRows < 5) maxRows = 5;
    int selRow = selItem + 1 + (selItem >= nRecentItems ? 1 : 0);
    int totalRows = nItems + 2;
    int first = selRow - maxRows / 2; if (first > totalRows - maxRows) first = totalRows - maxRows; if (first < 0) first = 0;
    int row = 0;
    for (int part = 0; part < 2; part++) {
        int a = part ? nRecentItems : 0, b = part ? nItems : nRecentItems;
        if (row >= first && row < first + maxRows) {
            const char *hd = part ? TextFormat("GARDES (%d)", b - a) : TextFormat("DERNIERES COURSES (%d / %d)", b - a, REP_KEEP);
            DrawTextShadow(hd, x, y + (row - first) * rowH + 4, 20, (Color){ 255, 200, 60, 255 });
            if (b == a) DrawTextF(part ? "  aucun : F pour garder un replay" : "  aucun : termine une course !", x + 330, y + (row - first) * rowH + 6, 18, (Color){ 200, 210, 230, 255 });
        }
        row++;
        for (int i = a; i < b; i++, row++) {
            if (row < first || row >= first + maxRows) continue;
            int ry = y + (row - first) * rowH;
            bool sel = i == selItem;
            if (sel) DrawRectangle(x - 10, ry, 880, rowH - 2, (Color){ 255, 120, 20, 220 });
            DrawTextF(ItemLabel(&items[i].h), x + 10, ry + 5, 20, WHITE);
        }
    }
    const char *help1 = "Z/S choisir   ENTREE regarder   F garder   E exporter   X supprimer   ECHAP menu";
    const char *help2 = "Importer : glisser un fichier .vrep sur la fenetre du jeu";
    DrawTextCS(help1, W / 2, Hh - 80, 20, WHITE);
    DrawTextCS(help2, W / 2, Hh - 54, 18, (Color){ 200, 220, 255, 255 });
    DrawTextCS(TextFormat("Dossier : %s", TextFormat("%s/replays", SaveDir())), W / 2, Hh - 30, 14, (Color){ 170, 185, 210, 255 });
    DrawStatus();
}
static void DrawViewerHUD(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    DrawPopups();
    // en-tête
    DrawRectangle(10, 8, 560, 92, (Color){ 0, 0, 0, 120 });
    if (((int)(GetTime() * 2)) % 2 || vPause) DrawCircle(30, 32, 9, (Color){ 255, 60, 60, 255 });
    DrawTextShadow("REPLAY", 46, 14, 36, WHITE);
    time_t t = (time_t)vH.date; struct tm *tm = localtime(&t); char date[32] = ""; if (tm) strftime(date, sizeof date, "%d/%m/%Y %H:%M", tm);
    DrawTextShadow(TextFormat("%s   %s   %s", TRACK_TITLES[vH.track], vH.finished ? FmtTime(vH.finishTime) : (vH.track == TRAINING ? "libre" : "abandon"), date), 22, 54, 18, (Color){ 220, 230, 255, 255 });
    DrawTextShadow(TextFormat("%s / %s", FmtTime(vT), FmtTime(vH.duration)), 22, 76, 18, WHITE);
    if (vMismatch) DrawTextShadow("Attention : la piste a change depuis l'enregistrement, le replay peut etre decale", 22, 108, 16, (Color){ 255, 150, 80, 255 });
    // vitesse
    const char *st = TextFormat("%d", (int)(P.v * 3.6f));
    DrawTextShadow(st, 28, Hh - 160, 64, P.boosting ? (Color){ 0, 230, 255, 255 } : WHITE);
    DrawTextShadow("km/h", 28 + MeasureTextF(st, 64) + 8, Hh - 128, 26, WHITE);
    // barre de temps + événements
    int tx = 30, tw = W - 60, ty = Hh - 70;
    DrawRectangle(tx, ty, tw, 10, (Color){ 0, 0, 0, 150 });
    DrawRectangle(tx, ty, (int)(tw * (vT / fmaxf(vH.duration, 0.01f))), 10, (Color){ 255, 70, 70, 255 });
    for (int i = 0; i < vH.nevents; i++) { int ex = tx + (int)(tw * vE[i].t / fmaxf(vH.duration, 0.01f)); DrawRectangle(ex, ty - 4, 2, 18, (Color){ vE[i].c.r, vE[i].c.g, vE[i].c.b, 200 }); }
    DrawTextShadow(TextFormat("%s   x%g   camera %s", vPause ? (vT >= vH.duration ? "FIN" : "PAUSE") : "LECTURE", V_SPEEDS[vSpeedIdx], CAM_NAMES[vCam]), tx, ty - 28, 20, (Color){ 255, 220, 120, 255 });
    DrawTextCS("ESPACE pause   Q/D -5s/+5s   Z/S vitesse   C camera   F garder   E exporter   R debut   ECHAP retour", W / 2, Hh - 40, 18, WHITE);
    DrawStatus();
}

// ciel : dégradé haut -> horizon -> dessous, et soleil (fixe dans le monde)
static void DrawSky(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    // hauteur de l'horizon à l'écran (le point à l'infini dans la direction horizontale de la caméra)
    Vector3 f = Vector3Subtract(cam.target, cam.position); f.y = 0;
    if (Vector3Length(f) < 1e-3f) f = (Vector3){ 0, 0, 1 };
    f = Vector3Normalize(f);
    float hy = GetWorldToScreen(Vector3Add(cam.position, Vector3Scale(f, 5000)), cam).y;
    hy = Clamp(hy, -Hh, 2.0f * Hh);
    DrawRectangleGradientV(0, (int)hy - Hh, W, Hh, TH->skyTop, TH->fog);
    DrawRectangle(0, 0, W, (int)(hy - Hh), TH->skyTop);
    DrawRectangleGradientV(0, (int)hy, W, Hh / 2, TH->fog, TH->skyBottom);
    DrawRectangle(0, (int)hy + Hh / 2, W, Hh, TH->skyBottom);
    if (!TH->sun) return;
    Vector3 sd = Vector3Normalize((Vector3){ 0.25f, 0.07f, 1.0f });
    if (Vector3DotProduct(sd, Vector3Normalize(Vector3Subtract(cam.target, cam.position))) < 0.2f) return;
    Vector2 c = GetWorldToScreen(Vector3Add(cam.position, Vector3Scale(sd, 5000)), cam);
    float R = Hh * 0.16f;
    if (TH->sunStripes) { // soleil synthwave : dégradé + bandes horizontales
        for (float y = -R; y < R; y += 2) {
            float t = (y + R) / (2 * R);
            if (y > 0 && fmodf(y, R * 0.22f) < R * 0.22f * Clamp(y / R, 0.15f, 0.8f)) continue;
            float hw = sqrtf(R * R - y * y);
            DrawRectangle((int)(c.x - hw), (int)(c.y + y), (int)(2 * hw), 2, ColorLerp(TH->sun1, TH->sun2, t));
        }
    } else {
        DrawCircleGradient(c, R * 2.2f, Fade(TH->sun1, 0.55f), Fade(TH->sun2, 0));
        DrawCircleV(c, R * 0.55f, TH->sun1);
    }
}

// ================================================================ Mise à jour automatique
// Seulement dans les exécutables publiés (Linux portable, Windows) : VITESSE_UPDATER défini à la compilation,
// VITESSE_BUILD = numéro de la release (build-N). La version Nix se met à jour via Nix.
#ifndef VITESSE_BUILD
#define VITESSE_BUILD 0
#endif
#define UPD_REPO "ne1i/vitesse"
enum { UPD_OFF, UPD_CHECKING, UPD_UPTODATE, UPD_AVAILABLE, UPD_DOWNLOADING, UPD_READY, UPD_FAILED };
static volatile int updState = UPD_OFF, updLatest = 0;
static bool updRestart = false;
static char **gArgv = NULL;

#ifdef VITESSE_UPDATER
static char updExe[1024] = "", updNew[1100] = "";
#ifdef _WIN32
// Win32 déclaré à la main (windows.h entre en conflit avec raylib)
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void *mod, char *buf, unsigned long size);
__declspec(dllimport) int __stdcall MoveFileExA(const char *from, const char *to, unsigned long flags);
__declspec(dllimport) int __stdcall DeleteFileA(const char *f);
__declspec(dllimport) void *__stdcall CreateThread(void *sec, size_t stack, unsigned long (__stdcall *fn)(void *), void *arg, unsigned long flags, unsigned long *id);
__declspec(dllimport) int __stdcall CloseHandle(void *h);
__declspec(dllimport) long __stdcall URLDownloadToFileA(void *caller, const char *url, const char *file, unsigned long reserved, void *cb);
#define UPD_ASSET "vitesse-windows.exe"
static bool UpdExePath(void) { return GetModuleFileNameA(NULL, updExe, sizeof updExe) > 0; }
static bool Download(const char *url, const char *dest) { DeleteFileA(dest); return URLDownloadToFileA(NULL, url, dest, 0, NULL) == 0; }
static void (*updJob)(void);
static unsigned long __stdcall UpdThread(void *a) { (void)a; updJob(); return 0; }
static void RunAsync(void (*fn)(void)) { updJob = fn; void *h = CreateThread(NULL, 0, UpdThread, NULL, 0, NULL); if (h) CloseHandle(h); else fn(); }
#else
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
#define UPD_ASSET "vitesse-linux-x86_64"
static bool UpdExePath(void) {
    const char *e = getenv("VITESSE_EXE"); // lancé via le lanceur NixOS : /proc/self/exe serait le chargeur de la glibc
    if (e && e[0]) { snprintf(updExe, sizeof updExe, "%s", e); return true; }
    ssize_t n = readlink("/proc/self/exe", updExe, sizeof updExe - 1); if (n <= 0) return false; updExe[n] = 0; return true;
}
static bool Download(const char *url, const char *dest) {
    if (strchr(dest, '\'') || strchr(url, '\'')) return false; // jamais de guillemet simple passé au shell
    char cmd[2600];
    snprintf(cmd, sizeof cmd, "curl -fsSL --max-time 120 -o '%s' '%s' >/dev/null 2>&1", dest, url);
    return system(cmd) == 0;
}
static void (*updJob)(void);
static void *UpdThread(void *a) { (void)a; updJob(); return NULL; }
static void RunAsync(void (*fn)(void)) { updJob = fn; pthread_t t; if (pthread_create(&t, NULL, UpdThread, NULL) == 0) pthread_detach(t); else fn(); }
#endif

// dernière release : "tag_name": "build-N" dans la réponse de l'API GitHub
static void UpdCheckJob(void) {
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.latest.json", updExe);
    char url[256]; snprintf(url, sizeof url, "https://api.github.com/repos/" UPD_REPO "/releases/latest?t=%ld", (long)time(NULL)); // ?t= : pas de cache
    int latest = -1;
    if (Download(url, tmp)) {
        char *txt = LoadFileText(tmp);
        if (txt) {
            char *p = strstr(txt, "\"tag_name\"");
            if (p && (p = strstr(p, "build-"))) latest = atoi(p + 6);
            UnloadFileText(txt);
        }
    }
    remove(tmp);
    if (latest > VITESSE_BUILD) { updLatest = latest; updState = UPD_AVAILABLE; }
    else updState = latest >= 0 ? UPD_UPTODATE : UPD_FAILED;
}
static void UpdDownloadJob(void) {
    char url[256]; snprintf(url, sizeof url, "https://github.com/" UPD_REPO "/releases/download/build-%d/" UPD_ASSET, updLatest);
    snprintf(updNew, sizeof updNew, "%s.new", updExe);
    bool ok = Download(url, updNew);
    if (ok) { // vérification : taille plausible et signature d'exécutable (ELF / MZ)
        int n = 0; unsigned char *d = LoadFileData(updNew, &n);
#ifdef _WIN32
        ok = d && n > 500000 && d[0] == 'M' && d[1] == 'Z';
#else
        ok = d && n > 500000 && d[0] == 0x7f && d[1] == 'E' && d[2] == 'L' && d[3] == 'F';
#endif
        if (d) UnloadFileData(d);
    }
    if (!ok) remove(updNew);
    updState = ok ? UPD_READY : UPD_FAILED;
}
// remplace l'exécutable ; le redémarrage a lieu à la sortie de la boucle principale
static bool UpdApply(void) {
#ifdef _WIN32
    char old[1100]; snprintf(old, sizeof old, "%s.old", updExe);
    DeleteFileA(old);
    if (!MoveFileExA(updExe, old, 1)) return false;            // un exe lancé peut être renommé
    if (!MoveFileExA(updNew, updExe, 1)) { MoveFileExA(old, updExe, 1); return false; }
#else
    chmod(updNew, 0755);
    if (rename(updNew, updExe) != 0) return false;            // le processus en cours garde l'ancien fichier
#endif
    return true;
}
static void UpdStart(void) {
    if (!UpdExePath()) return;
#ifdef _WIN32
    char old[1100]; snprintf(old, sizeof old, "%s.old", updExe); DeleteFileA(old); // reste d'une mise à jour précédente
#endif
    updState = UPD_CHECKING;
    RunAsync(UpdCheckJob);
}
static void UpdRestartNow(void) {
#ifdef _WIN32
    ShellExecuteA(NULL, "open", updExe, NULL, NULL, 1);
#else
    const char *l = getenv("VITESSE_LAUNCHER");             // NixOS : on relance via le lanceur
    execv(l && l[0] ? l : updExe, gArgv);
#endif
}
#else
static void UpdStart(void) {}
static void UpdRestartNow(void) {}
static bool UpdApply(void) { return false; }
static void RunAsync(void (*fn)(void)) { fn(); }
static void UpdDownloadJob(void) {}
#endif

// menu : bandeau de mise à jour + touche U
static void UpdateUpdater(void) {
    if (updState == UPD_AVAILABLE && IsKeyPressed(KEY_U)) { updState = UPD_DOWNLOADING; RunAsync(UpdDownloadJob); }
    if (updState == UPD_READY) {
        if (UpdApply()) { updRestart = true; }
        else { updState = UPD_FAILED; Status("Mise a jour impossible (dossier du jeu en lecture seule ?)"); }
    }
}
static void DrawUpdater(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    const char *ver = VITESSE_BUILD ? TextFormat("build %d", VITESSE_BUILD) : "version de dev";
    DrawTextF(ver, W - MeasureTextF(ver, 16) - 12, Hh - 24, 16, (Color){ 220, 230, 255, 200 });
    const char *msg = NULL; Color c = { 255, 220, 80, 255 };
    if (updState == UPD_AVAILABLE) msg = TextFormat("Mise a jour disponible : build %d  -  appuie sur U pour mettre a jour", updLatest);
    else if (updState == UPD_DOWNLOADING) msg = TextFormat("Telechargement du build %d...", updLatest);
    else if (updState == UPD_READY) msg = "Redemarrage...";
    if (!msg) return;
    int w = MeasureTextF(msg, 22) + 30;
    DrawRectangle(W / 2 - w / 2, 126, w, 36, (Color){ 20, 80, 30, 230 });
    DrawRectangleLines(W / 2 - w / 2, 126, w, 36, c);
    DrawTextC(msg, W / 2, 133, 22, c);
}

// ================================================================ Écran des tricks : démos animées en 3D
typedef struct { char key; float t0, t1; } DemoEv;   // 'K' spin, 'B' spin backside (Q+K), 'L' flip, 'H' / 'J' grab tenu de t0 à t1
typedef struct { const char *name, *keys, *desc; float air; DemoEv ev[6]; int nev; } TrickDemo;
static const TrickDemo DEMOS[] = {
    { "Mute", "H", "Main avant sur la carre. Garde H appuyé.", 1.7f, { { 'H', 0.15f, 1.35f } }, 1 },
    { "Indy", "J", "Main arrière sur la carre. Garde J appuyé.", 1.7f, { { 'J', 0.15f, 1.35f } }, 1 },
    { "Truck Driver", "H + J", "Les deux mains en même temps.", 1.7f, { { 'H', 0.15f, 1.35f }, { 'J', 0.15f, 1.35f } }, 2 },
    { "360", "K K", "Chaque K = 180°. Avec Q : backside.", 1.6f, { { 'K', 0.15f, 0 }, { 'K', 0.21f, 0 } }, 2 },
    { "Backflip", "L", "Un flip arrière, bien droit.", 1.6f, { { 'L', 0.15f, 0 } }, 1 },
    { "Rodeo 540", "K > L", "Rotation puis flip : désaxé.", 1.7f, { { 'K', 0.15f, 0 }, { 'L', 0.21f, 0 } }, 2 },
    { "Misty 540", "L > K", "Flip puis rotation.", 1.7f, { { 'L', 0.15f, 0 }, { 'K', 0.21f, 0 } }, 2 },
    { "Double Cork 1080", "K K K L L", "Le gros morceau : il faut un grand saut.", 2.05f,
      { { 'K', 0.15f, 0 }, { 'K', 0.21f, 0 }, { 'K', 0.27f, 0 }, { 'L', 0.33f, 0 }, { 'L', 0.39f, 0 } }, 5 },
};
#define NUM_DEMOS ((int)(sizeof DEMOS / sizeof DEMOS[0]))
static Player demoP[NUM_DEMOS];
static float demoT[NUM_DEMOS];
static char demoName[NUM_DEMOS][160];
static RenderTexture2D demoRT[NUM_DEMOS];
static bool demoInit = false;
static float tricksTime = 0;
#define DEMO_W 280
#define DEMO_H 150
#define DEMO_GROUND 0.45f // temps au sol avant le saut

static void UpdateDemos(float dt) {
    if (!demoInit) {
        for (int i = 0; i < NUM_DEMOS; i++) { demoRT[i] = LoadRenderTexture(DEMO_W, DEMO_H); demoT[i] = -0.15f * i; }
        demoInit = true;
    }
    for (int i = 0; i < NUM_DEMOS; i++) {
        const TrickDemo *d = &DEMOS[i];
        Player *p = &demoP[i];
        float period = DEMO_GROUND + d->air + 0.75f;
        float t0 = demoT[i];
        demoT[i] += dt;
        if (demoT[i] >= period) { demoT[i] -= period; t0 = -1; }
        float t = demoT[i];
        Input in = { 0 };
        if (t >= DEMO_GROUND && t < DEMO_GROUND + d->air) {
            float at = t - DEMO_GROUND, pat = t0 - DEMO_GROUND;
            if (!p->air) { p->air = true; p->airTime = 0; TrickResetAir(p); p->squashV -= 2.0f; }
            p->airTime = at;
            for (int k = 0; k < d->nev; k++) {
                const DemoEv *e = &d->ev[k];
                if (e->key == 'H' || e->key == 'J') { bool on = at >= e->t0 && at < e->t1; if (e->key == 'H') in.gH |= on; else in.gJ |= on; }
                else if (pat < e->t0 && at >= e->t0) {
                    if (e->key == 'L') in.lPressed = true;
                    else { in.kPressed = true; in.left = e->key == 'B'; }
                }
            }
        } else if (p->air) { // atterrissage
            ComboName(p, demoName[i], sizeof demoName[i]);
            p->air = false; TrickResetAir(p); p->squashV += 2.6f;
        }
        if (p->air) ComboName(p, demoName[i], sizeof demoName[i]);
        else if (t < DEMO_GROUND) demoName[i][0] = 0;
        UpdateTricks(p, in, dt);
        AnimUpdate(p, dt);
    }
}
// rendu des aperçus (dans des textures, avant BeginDrawing)
static void RenderDemos(void) {
    if (!demoInit || !riderOk) return;
    for (int i = 0; i < NUM_DEMOS; i++) {
        const TrickDemo *d = &DEMOS[i];
        Player *p = &demoP[i];
        float at = p->air ? Clamp(demoT[i] - DEMO_GROUND, 0, d->air) / d->air : 0;
        float y = 2.4f * 4 * at * (1 - at);
        float a = tricksTime * 0.35f + i * 0.7f;
        Camera3D c = { 0 };
        c.position = V3(3.3f * cosf(a), 1.5f + y * 0.6f, 3.3f * sinf(a));
        c.target = V3(0, 0.85f + y * 0.85f, 0);
        c.up = V3(0, 1, 0); c.fovy = 42; c.projection = CAMERA_PERSPECTIVE;
        SetShaderValue(riderShader, locRView, &c.position, SHADER_UNIFORM_VEC3);
        BeginTextureMode(demoRT[i]);
        ClearBackground((Color){ 120, 165, 225, 255 });
        DrawRectangleGradientV(0, 0, DEMO_W, DEMO_H, (Color){ 70, 125, 205, 255 }, (Color){ 200, 222, 245, 255 });
        BeginMode3D(c);
        DrawCylinder(V3(0, -0.05f, 0), 6, 6, 0.05f, 32, (Color){ 238, 244, 252, 255 });
        float sh = Clamp(0.9f - y * 0.15f, 0.35f, 0.9f);
        DrawCylinder(V3(0, 0.005f, 0), sh, sh, 0.01f, 20, (Color){ 150, 165, 195, 255 });
        DrawRider(V3(0, y, 0), 0, 0, 0, PlayerPose(p), WHITE);
        EndMode3D();
        EndTextureMode();
    }
}
// texte sur plusieurs lignes dans une largeur donnée
static void DrawTextWrap(const char *t, int x, int y, int size, int maxw, Color c) {
    char line[256] = "", buf[256]; snprintf(buf, sizeof buf, "%s", t);
    int ly = y;
    for (char *w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
        char test[256]; snprintf(test, sizeof test, "%s%s%s", line, line[0] ? " " : "", w);
        if (line[0] && MeasureTextF(test, size) > maxw) { DrawTextF(line, x, ly, size, c); ly += size + 4; snprintf(line, sizeof line, "%s", w); }
        else snprintf(line, sizeof line, "%s", test);
    }
    if (line[0]) DrawTextF(line, x, ly, size, c);
}

static void DrawTricksScreen(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    DrawRectangle(0, 0, W, Hh, (Color){ 8, 16, 34, 200 });
    DrawTextCS("TRICKS", W / 2, 16, 60, WHITE);
    DrawTextCS("En l'air seulement. Enchaîne-les : un gros combo donne de la vitesse à l'atterrissage.", W / 2, 84, 20, (Color){ 215, 228, 255, 255 });
    int cw = DEMO_W, ch = DEMO_H + 92, gap = 18;
    int x0 = W / 2 - (4 * cw + 3 * gap) / 2, y0 = 120;
    for (int i = 0; i < NUM_DEMOS; i++) {
        int x = x0 + (i % 4) * (cw + gap), y = y0 + (i / 4) * (ch + gap);
        DrawRectangleRounded((Rectangle){ (float)x - 6, (float)y - 6, (float)cw + 12, (float)ch + 12 }, 0.06f, 6, (Color){ 10, 14, 26, 200 });
        if (demoInit) DrawTextureRec(demoRT[i].texture, (Rectangle){ 0, 0, DEMO_W, -DEMO_H }, (Vector2){ (float)x, (float)y }, WHITE);
        if (demoName[i][0]) {
            int w = MeasureTextF(demoName[i], 16) + 14;
            DrawRectangleRounded((Rectangle){ (float)x + 6, (float)y + 6, (float)w, 24 }, 0.4f, 6, (Color){ 0, 0, 0, 150 });
            DrawTextF(demoName[i], x + 13, y + 10, 16, (Color){ 255, 160, 255, 255 });
        }
        DrawTextF(DEMOS[i].name, x + 2, y + DEMO_H + 8, 24, WHITE);
        DrawKeySeq(DEMOS[i].keys, x + 2, y + DEMO_H + 38, 28, true);
        DrawTextWrap(DEMOS[i].desc, x + 2, y + DEMO_H + 68, 10, cw - 4, (Color){ 190, 205, 230, 255 });
    }
    const char *tip = "À l'atterrissage : aligne la planche avec la pente (Z / S en l'air). Atterrir en pleine rotation = chute.";
    DrawTextCS(tip, W / 2, Hh - 80, 18, (Color){ 255, 210, 110, 255 });
    int kx = W / 2 - 120;
    kx += DrawKey("Échap", kx, Hh - 46, 32) + 12;
    DrawTextF("retour au menu", kx, Hh - 40, 22, WHITE);
}

static void MenuFlyover(float dt) {
    if (curTrack != loadedTrack) { LoadTrack(curTrack); menuS = 0; }
    menuS += dt * 45;
    if (menuS > T.finishS) menuS = 0;
    float hw = HW(menuS);
    cam.position = TPosG(menuS, sinf(menuS * 0.01f) * hw * 0.6f, 7);
    cam.target = TPosG(menuS + 45, 0, 1);
    cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 65; cam.projection = CAMERA_PERSPECTIVE;
    P.s = menuS; P.x = 0; P.y = H(menuS); P.v = 45;
    UpdateEffects(dt, false);
    gWindVol = 0.08f; gWindCut = 0.04f;
}

int main(int argc, char **argv) {
    gArgv = argv;
    if (argc > 1 && !strcmp(argv[1], "--build")) { printf("%d\n", VITESSE_BUILD); return 0; } // utilisé par le lanceur NixOS
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "VITESSE");
    SetExitKey(KEY_NULL);
    InitAudioDevice();
    AudioStream wind = { 0 };
    bool audio = IsAudioDeviceReady();
    if (audio) {
        wind = LoadAudioStream(44100, 16, 1);
        SetAudioStreamCallback(wind, WindCallback);
        PlayAudioStream(wind);
    }

    const char *vs =
        "#version 330\n"
        "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor;\n"
        "uniform mat4 mvp;\n"
        "out vec4 fragColor; out vec3 fragPos;\n"
        "void main(){ fragColor=vertexColor; fragPos=vertexPosition; gl_Position=mvp*vec4(vertexPosition,1.0); }\n";
    const char *fs =
        "#version 330\n"
        "in vec4 fragColor; in vec3 fragPos;\n"
        "uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogDensity;\n"
        "out vec4 finalColor;\n"
        "void main(){ float d=length(fragPos-viewPos); float f=1.0-exp(-pow(d*fogDensity,2.0));\n"
        "  finalColor=vec4(mix(fragColor.rgb,fogColor,clamp(f,0.0,1.0)),fragColor.a); }\n";
    LoadRider();
    {   // icône de la fenêtre (sous Windows, l'icône vient aussi de la ressource du .exe)
        static const unsigned char ICON_PNG[] = {
#embed "assets/icon.png"
        };
        Image ic = LoadImageFromMemory(".png", ICON_PNG, (int)sizeof ICON_PNG);
        if (ic.data) { SetWindowIcon(ic); UnloadImage(ic); }
    }
    fogShader = LoadShaderFromMemory(vs, fs);
    locViewPos = GetShaderLocation(fogShader, "viewPos");
    locFogColor = GetShaderLocation(fogShader, "fogColor");
    locFogDensity = GetShaderLocation(fogShader, "fogDensity");
    float fogDen = 1.0f / 480.0f;
    SetShaderValue(fogShader, locFogColor, &FOG_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(fogShader, locFogDensity, &fogDen, SHADER_UNIFORM_FLOAT);

    for (int i = 0; i < NUM_LINES; i++) slines[i].r = -1;
    RefreshBestTimes();
    LoadTrack(0);
    P.s = T.startS; P.y = H(P.s);
    ResetSnow();

    bool quit = false;
    // debug : VITESSE_SHOT=dossier -> lance une run auto et prend des captures
    const char *shotDir = getenv("VITESSE_SHOT");
    int frame = 0;
    if (shotDir) { curTrack = atoi(getenv("VITESSE_TRACK") ? getenv("VITESSE_TRACK") : "0"); ResetRun(true); }
    // debug : VITESSE_RIDERSHOT=dossier -> photos du personnage au repos sous plusieurs angles, puis quitte
    const char *riderShot = getenv("VITESSE_RIDERSHOT");
    if (riderShot && riderOk) {
        RenderTexture2D rt = LoadRenderTexture(720, 900);
        struct { const char *nom; Vector3 pos; float ty, fov; } vues[] = {
            { "face", { 2.9f, 1.3f, 1.5f }, 0.75f, 39.6f }, { "profil", { 0.1f, 1.0f, 3.3f }, 0.75f, 39.6f },
            { "dos", { -2.2f, 1.6f, -2.6f }, 0.75f, 39.6f }, { "tete", { 1.3f, 1.65f, 0.9f }, 1.45f, 23.9f },
            { "pieds", { 1.0f, 0.5f, 1.1f }, 0.15f, 33.4f }, { "loin", { 7.0f, 3.0f, 3.5f }, 0.75f, 39.6f } };
        Pose ps = { 0 }; ps.crouch = 0.25f;
        SetRiderFog(V3(0.55f, 0.65f, 0.8f), 0);
        for (int v = 0; v < (int)(sizeof vues / sizeof vues[0]); v++) {
            Camera3D c = { vues[v].pos, V3(0, vues[v].ty, 0), V3(0, 1, 0), vues[v].fov, CAMERA_PERSPECTIVE };
            SetShaderValue(riderShader, locRView, &c.position, SHADER_UNIFORM_VEC3);
            BeginTextureMode(rt);
            ClearBackground((Color){ 140, 166, 204, 255 });
            BeginMode3D(c);
            rlDisableBackfaceCulling();
            DrawRider(V3(0, 0, 0), 0, 0, 0, ps, WHITE);
            rlEnableBackfaceCulling();
            EndMode3D();
            EndTextureMode();
            Image im = LoadImageFromTexture(rt.texture);
            ImageFlipVertical(&im);
            ExportImage(im, TextFormat("%s/rider_%s.png", riderShot, vues[v].nom));
            UnloadImage(im);
        }
        CloseWindow();
        return 0;
    }
    UpdStart(); // vérification des mises à jour en arrière-plan (exécutables publiés seulement)
    // vitesse fichier.vrep : ouvre directement le replay
    if (argc > 1 && IsFileExtension(argv[1], ".vrep")) OpenViewer(argv[1]);
    while (!WindowShouldClose() && !quit) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        Input in = ReadInput();
        if (shotDir) {
            dt = 1.0f / 60; frame++;
            in.boost = (frame / 120) % 4 == 3;
            in.down = !in.boost;
            float e = Clamp(-P.x * 0.04f, -0.3f, 0.3f) + S_at(P.s + 20).k * 25 - P.a;
            in.right = e > 0.02f; in.left = e < -0.02f;
            static int nshot = 0, airF = 0;
            if (RealAir(&P)) {
                airF++;
                in.gJ = (airF / 30) % 2 == 0;
                in.kPressed = airF % 30 == 1; in.lPressed = airF % 60 == 15;
                if (airF % 9 == 0 && nshot < 24) TakeScreenshot(TextFormat("air%03d.png", nshot++));
            } else airF = 0;
            if (frame % 150 == 0) TakeScreenshot(TextFormat("shot%03d.png", frame / 150)); // enregistré dans le dossier courant
            if (frame > 150 * 8) quit = true;
        }

        statusT -= dt;
        // import : glisser un ou plusieurs .vrep sur la fenêtre
        if (IsFileDropped()) {
            FilePathList fl = LoadDroppedFiles();
            char last[1200] = ""; int nimp = 0;
            for (int i = 0; i < (int)fl.count; i++) {
                char dest[1200];
                if (!IsFileExtension(fl.paths[i], ".vrep")) { Status(TextFormat("Pas un replay (.vrep) : %s", GetFileName(fl.paths[i]))); continue; }
                if (ImportReplay(fl.paths[i], dest, sizeof dest)) { snprintf(last, sizeof last, "%s", dest); nimp++; }
            }
            UnloadDroppedFiles(fl);
            if (nimp > 0 && OpenViewer(last)) Status(nimp > 1 ? TextFormat("%d replays importes", nimp) : TextFormat("Replay importe : %s", GetFileName(last)));
        }

        if (state == ST_TRICKS) {
            MenuFlyover(dt);
            tricksTime += dt;
            UpdateDemos(dt);
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_T) || IsKeyPressed(KEY_BACKSPACE)) { state = ST_MENU; menuTime = 0; }
        } else if (state == ST_REPLAYS) {
            MenuFlyover(dt);
            UpdateBrowser(dt);
        } else if (state == ST_VIEW) {
            UpdateViewer(dt);
        } else if (state == ST_MENU) {
            if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_LEFT)) curTrack = (curTrack + NUM_MENU - 1) % NUM_MENU;
            if (IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) curTrack = (curTrack + 1) % NUM_MENU;
            menuTime += dt;
            // délai : l'appui sur Echap qui ramène au menu ne doit pas aussi quitter le jeu
            if (IsKeyPressed(KEY_ESCAPE) && menuTime > 0.3f) quit = true;
            MenuFlyover(dt);
            UpdateUpdater();
            if (updRestart) quit = true;
            if (IsKeyPressed(KEY_TAB)) { RefreshReplayList(); selItem = 0; state = ST_REPLAYS; browserTime = 0; }
            else if (IsKeyPressed(KEY_T)) { state = ST_TRICKS; tricksTime = 0; }
            // en dernier : sinon le survol du menu écrase la position de départ
            else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) ResetRun(true);  // entrée sur la piste : 3-2-1
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            FinalizeReplay();
            state = ST_MENU; RefreshBestTimes(); menuS = 0; menuTime = 0; // pas de 'continue' : l'image doit se terminer
        } else if (state == ST_FINISH && (IsKeyPressed(KEY_V) || IsKeyPressed(KEY_F))) {
            bool view = IsKeyPressed(KEY_V);
            FinalizeReplay();
            if (!lastReplayPath[0]) Status("Pas de replay pour cette course");
            else if (view) OpenViewer(lastReplayPath);
            else { char dest[1200]; KeepReplay(lastReplayPath, dest, sizeof dest); }
        } else {
            if (IsKeyPressed(KEY_R)) ResetRun(false);  // relance immédiate, sans compte à rebours
            bool training = curTrack == TRAINING;
            if (training && IsKeyPressed(KEY_T)) slowmo = !slowmo;
            float pdt = (training && slowmo) ? dt * 0.35f : dt;
            if (state == ST_COUNT) {
                countT -= dt;
                if (countT <= 0) { state = ST_RUN; AddPopup("GO !", (Color){ 80, 255, 120, 255 }); }
                UpdateCamera3(dt, true);
            } else {
                int nsub = (int)ceilf(pdt / (1.0f / 240.0f));
                if (nsub < 1) nsub = 1;
                float sd = pdt / nsub;
                for (int k = 0; k < nsub; k++) {
                    Input pin = in;
                    if (k > 0) { pin.upPressed = false; pin.kPressed = false; pin.lPressed = false; }
                    if (state == ST_FINISH) { memset(&pin, 0, sizeof pin); }
                    StepPlayer(&P, pin, sd);
                    if (recActive) { repTime += sd; RecordFrames(); }
                    if (state == ST_FINISH && recActive && repTime > recFinishTime + 2.5f) FinalizeReplay(); // glissade d'arrivée incluse
                    if (state == ST_RUN && training) {
                        if (P.s >= T.finishS) { // boucle : retour en haut en gardant la vitesse
                            float dy = P.y - H(P.s);
                            P.s = T.startS + (P.s - T.finishS); P.prevS = P.s; P.y = H(P.s) + dy;
                            for (int i = 0; i < T.nobj; i++) T.obj[i].used = T.obj[i].passed = false;
                            for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
                            ResetSnow();
                        }
                    } else if (state == ST_RUN) {
                        runTime += sd; ghostTime = runTime;
                        while (nRec < MAX_GHOST && runTime >= nRec / (float)GHOST_HZ)
                            rec[nRec++] = (GFrame){ P.s, P.x, P.y, P.a, P.pitch };
                        if (cpIdx < NUM_CP && P.s >= T.cpS[cpIdx]) {
                            curSplits[cpIdx] = runTime;
                            if (bestG.has) { splitDelta = runTime - bestG.splits[cpIdx]; splitShow = 3; }
                            cpIdx++;
                        }
                        if (P.s >= T.finishS) {
                            finishTime = runTime - (P.s - T.finishS) / fmaxf(5, P.dsdt);
                            state = ST_FINISH;
                            recFinished = true; recFinishTime = repTime - (runTime - finishTime);
                            prevBest = bestG.has ? bestG.best : -1;
                            if (!bestG.has || finishTime < bestG.best) {
                                newRecord = true;
                                bestG.has = true; bestG.best = finishTime;
                                memcpy(bestG.splits, curSplits, sizeof curSplits);
                                bestG.n = nRec; memcpy(bestG.f, rec, sizeof(GFrame) * nRec);
                                WriteSave(curTrack);
                            }
                            AddPopup(newRecord ? "NOUVEAU RECORD !" : "ARRIVEE", newRecord ? (Color){ 255, 220, 60, 255 } : WHITE);
                        }
                    } else {
                        ghostTime += sd;
                        P.v *= 1 - 1.2f * sd; P.vh *= 1 - 1.2f * sd;
                    }
                }
                UpdateCamera3(dt, false);
            }
            UpdateEffects(pdt, state != ST_COUNT);
            float spd = PlayerSpeed(&P);
            gWindVol = Clamp(powf(Clamp((spd - 5) / 110.0f, 0, 1), 1.3f) * 0.55f + (P.boosting ? 0.12f : 0), 0, 0.8f);
            gWindCut = 0.015f + 0.2f * Clamp(spd / 120.0f, 0, 1);
        }

        if (state == ST_TRICKS) RenderDemos();
        SetShaderValue(fogShader, locViewPos, &cam.position, SHADER_UNIFORM_VEC3);
        if (riderOk) SetShaderValue(riderShader, locRView, &cam.position, SHADER_UNIFORM_VEC3);

        BeginDrawing();
        ClearBackground(TH->fog);
        DrawSky();
        BeginMode3D(cam);
        bool inGame = state == ST_COUNT || state == ST_RUN || state == ST_FINISH;
        bool withPlayer = inGame || state == ST_VIEW;
        DrawWorld(withPlayer ? P.s : menuS, withPlayer ? &P : NULL, withPlayer, inGame && state != ST_COUNT && curTrack != TRAINING, ghostTime);
        EndMode3D();
        int W = GetScreenWidth(), Hh = GetScreenHeight();
        static float fade = 0;
        fade = P.fallT > 0 ? Clamp(P.fallT / 0.9f, 0, 1) : fmaxf(0, fade - dt * 3);
        if (fade > 0 && (inGame || state == ST_VIEW)) DrawRectangle(0, 0, W, Hh, Fade(TH->abyss, fade * 0.9f));
        if (inGame) {
            DrawSpeedFX(dt, PlayerSpeed(&P), P.boosting);
            DrawHUD();
            if (state == ST_COUNT) {
                int n = (int)ceilf(countT / 0.5f);
                DrawTextCS(TextFormat("%d", n), W / 2, Hh / 2 - 100, 140, WHITE);
            }
            if (state == ST_FINISH) {
                DrawRectangle(W / 2 - 300, Hh / 2 - 110, 600, 200, (Color){ 0, 0, 0, 170 });
                DrawTextCS(FmtTime(finishTime), W / 2, Hh / 2 - 90, 70, newRecord ? (Color){ 255, 220, 60, 255 } : WHITE);
                if (newRecord && prevBest > 0) DrawTextCS(TextFormat("%+.3f  NOUVEAU RECORD", finishTime - prevBest), W / 2, Hh / 2 - 10, 26, (Color){ 80, 255, 120, 255 });
                else if (newRecord) DrawTextCS("PREMIER TEMPS ENREGISTRE", W / 2, Hh / 2 - 10, 26, (Color){ 80, 255, 120, 255 });
                else DrawTextCS(TextFormat("%+.3f  (record %s)", finishTime - bestG.best, FmtTime(bestG.best)), W / 2, Hh / 2 - 10, 26, (Color){ 255, 100, 100, 255 });
                DrawTextCS("R : recommencer    V : revoir    F : garder le replay    ECHAP : menu", W / 2, Hh / 2 + 40, 20, (Color){ 220, 230, 255, 255 });
            }
            DrawStatus();
        } else if (state == ST_VIEW) {
            DrawSpeedFX(dt, P.v, P.boosting);
            DrawViewerHUD();
        } else if (state == ST_REPLAYS) {
            DrawBrowser();
        } else if (state == ST_TRICKS) {
            DrawTricksScreen();
        } else {
            DrawMenu();
            DrawUpdater();
            DrawStatus();
        }
        DrawFPS(W - 90, 10);
        EndDrawing();
    }

    FinalizeReplay(); // la course en cours est gardée dans les récents
    if (vF) MemFree(vF);
    if (vE) MemFree(vE);
    if (audio) { UnloadAudioStream(wind); CloseAudioDevice(); }
    CloseWindow();
    if (updRestart) UpdRestartNow(); // lance le nouvel exécutable (Linux : remplace ce processus)
    return 0;
}
