// ---------------------------------------------------------------- Niveaux des joueurs : modèle, format texte, construction
// Un niveau est une suite de PIÈCES (comme les pistes officielles de tracks.c) et d'OBJETS rattachés à une pièce.
// Le départ (40 m) et l'arrivée (ligne + 300 m de dégagement) sont ajoutés automatiquement à la construction.
//
// CONTRAT partagé avec editor.c et l'intégration (game.c, app.c, levels_screen.c) : ne pas changer les types ni
// les signatures ci-dessous sans prévenir ; ajouter des champs/fonctions est permis.
//
// Fonctions utilitaires en plus du contrat (voir plus bas) :
//   int   LvPieceLen(const LvPiece *p)            longueur (m) d'une pièce dans la piste (0 : tremplin, reprise)
//   int   LvTotalLen(const Level *lv)             somme des longueurs des pièces construites (hors départ/arrivée)
//   float LvFinishS(const Level *lv)              abscisse de la ligne d'arrivée (= LvPieceStart(lv, lv->npc))
//   float LvQuant(float v, float lo, float hi, float step)   borne et arrondit une valeur (au pas, puis au centième)
//   void  LvClampPiece(LvPiece *p)                borne/arrondit les paramètres d'une pièce (LV_PIECES)
//   void  LvClampObj(const Level *lv, LvObj *o)   borne/arrondit un objet (ds dans [0, longueur de sa pièce])
//   void  LvSanitize(Level *lv)                   tout borner/arrondir, nom propre, objets orphelins supprimés
//   void  LvSetName(Level *lv, const char *name)  nom nettoyé (caractères de contrôle retirés, espaces rognés)
//   void  LvDefaultPiece(LvPiece *p, int type)    pièce aux valeurs par défaut
//   bool  LvValidate(const Level *lv, char *msg, int cap)   vérifie les limites ; msg : avertissement lisible
//   bool  LvInsertPiece(Level *lv, int at, const LvPiece *p) insère avant la pièce `at` (objets recalés)
//   void  LvDeletePiece(Level *lv, int at)        supprime la pièce et ses objets (les autres sont recalés)
//   float LvObjS(const Level *lv, int i)          abscisse s absolue de l'objet i
//   int   LvAddObjAt(Level *lv, int type, float s, float x)  ajoute un objet à l'abscisse s (-1 si hors pièces / plein)
//   void  LvDeleteObj(Level *lv, int i)
//   const char *LvThemeWord(int theme)            mot-clé du thème dans le fichier ("neige", ...)
// Constantes : LV_MAX_LEN (longueur max des pièces cumulées), LV_MAX_LIPS, LV_MAX_RESP, LV_START_LEN,
//   LV_OBJ_STEP (pas des objets), LV_XMAX (|x| max), LV_RMIN/LV_RMAX (rayon des rochers).
// LvParse : renvoie false et un message d'erreur si le texte est inutilisable ; renvoie true sinon, et `err`
//   contient alors les éventuels avertissements (lignes ignorées, valeurs corrigées, niveau tronqué), "" si aucun.

#define LV_MAX_PIECES 256
#define LV_MAX_OBJS 512
#define LV_NAME 48
#define LV_TEXT_MAX 65536            // taille max d'un niveau sérialisé

// types de pièces (paramètres dans p[] : voir LvPieceInfo)
enum {
    PC_SEG,        // ligne droite / virage : longueur (m), virage (deg, + droite), pente finale (deg, + descente), largeur finale (m)
    PC_JUMP,       // tremplin (cassure de pente) : angle (deg, négatif = la piste remonte)
    PC_GAP,        // vide : longueur (m), pente nominale du vide (deg, règle la hauteur de l'autre bord), pente après (deg)
    PC_ROLLERS,    // bosses : longueur (m), pente moyenne (deg), amplitude (deg), longueur d'onde (m), virage (deg)
    PC_RESPAWN,    // point de reprise après une chute : vitesse (m/s)
    PC_COUNT
};
enum { LO_PAD, LO_ROCK, LO_TREE, LO_COUNT };   // boost, rocher (rayon), sapin

typedef struct { int type; float p[5]; } LvPiece;
// objet : rattaché à la pièce `piece`, à `ds` mètres de son début, `x` latéral (+ droite), `r` rayon (rochers)
typedef struct { int type; int piece; float ds, x, r; } LvObj;
typedef struct {
    char name[LV_NAME];
    int theme;                 // TH_SNOW, TH_CANYON, TH_SKY, TH_NEON
    bool floating;             // plateformes suspendues (pas de terrain autour)
    float startSlope, startW;  // pente (deg) et largeur (m) du départ
    LvPiece pc[LV_MAX_PIECES]; int npc;
    LvObj ob[LV_MAX_OBJS]; int nob;
} Level;

// description des paramètres d'une pièce, pour l'éditeur (nom affiché, bornes, pas)
typedef struct { const char *name; int np; const char *pname[5]; float pmin[5], pmax[5], pstep[5], pdef[5]; } LvPieceInfo;
static const LvPieceInfo LV_PIECES[PC_COUNT] = {
    [PC_SEG]     = { "Piste", 4, { "longueur", "virage", "pente", "largeur" }, { 10, -180, -30, 6 }, { 600, 180, 45, 40 }, { 5, 5, 1, 1 }, { 150, 0, 18, 20 } },
    [PC_JUMP]    = { "Tremplin", 1, { "angle" }, { -30 }, { 45 }, { 1 }, { 24 } },
    [PC_GAP]     = { "Vide", 3, { "longueur", "pente du vide", "pente après" }, { 4, -20, -10 }, { 80, 45, 45 }, { 1, 1, 1 }, { 22, 20, 15 } },
    [PC_ROLLERS] = { "Bosses", 5, { "longueur", "pente", "amplitude", "onde", "virage" }, { 30, -10, 1, 20, -180 }, { 800, 40, 20, 200 , 180 }, { 10, 1, 1, 5, 5 }, { 250, 14, 7, 70, 0 } },
    [PC_RESPAWN] = { "Reprise", 1, { "vitesse" }, { 10 }, { 90 }, { 1 }, { 45 } },
};
static const char *LV_OBJ_NAMES[LO_COUNT] = { "Boost", "Rocher", "Sapin" };

#define CUSTOM_TRACK NUM_MENU     // valeur de curTrack quand on joue curLevel
static Level curLevel;           // niveau joué / édité
static char curLevelPath[512];   // fichier d'où il vient ("" si nouveau)

// --- à implémenter (level.c) ---
static void LvNew(Level *lv);                                    // niveau par défaut jouable (départ, quelques pièces)
static int LvSerialize(const Level *lv, char *out, int cap);     // texte (format ci-dessous) ; renvoie la longueur, -1 si trop petit
static bool LvParse(Level *lv, const char *text, char *err, int errCap);   // tolérant ; err : message lisible en français
static bool LvSave(const Level *lv, const char *path);
static bool LvLoad(Level *lv, const char *path, char *err, int errCap);
static unsigned int LvHash(const Level *lv);                     // empreinte stable (Linux = Windows) du contenu
static float LvPieceStart(const Level *lv, int piece);           // abscisse s (m) du début de la pièce dans la piste construite
static int LvPieceAt(const Level *lv, float s);                  // pièce qui contient s (-1 : départ/arrivée)
static void LvBuildTrack(const Level *lv);                       // construit T (B_begin ... B_finish) ; ne charge pas de modèle si pas de fenêtre
static const char *LvDir(void);                                  // dossier des niveaux (créé si besoin) : <données>/vitesse/niveaux

// Format texte (.vniv), une instruction par ligne, '#' = commentaire, nombres avec '.' :
//   VITESSE-NIVEAU 1
//   nom Ma piste
//   theme neige|canyon|ciel|neon
//   suspendu 0|1
//   depart <pente> <largeur>
//   piste <longueur> <virage> <pente> <largeur>
//   tremplin <angle>
//   vide <longueur> <pente du vide> <pente après>
//   bosses <longueur> <pente> <amplitude> <onde> <virage>
//   reprise <vitesse>
//   boost <ds> <x>        (objets : rattachés à la dernière pièce écrite au-dessus)
//   rocher <ds> <x> <rayon>
//   sapin <ds> <x>
// Valeurs : bornées aux plages de LV_PIECES et arrondies au pas ; objets au dixième de mètre.
// Le départ : pente dans [-30, 45] (pas 1), largeur dans [6, 40] (pas 1).

// ---------------------------------------------------------------- limites et utilitaires
#define LV_START_LEN 40
#define LV_END_LEN (60 + 300)
#define LV_MAX_LEN (MAX_SAMPLES - 1 - LV_START_LEN - LV_END_LEN)   // longueur cumulée max des pièces
#define LV_MAX_LIPS 32
#define LV_MAX_RESP 64
#define LV_OBJ_STEP 0.1f
#define LV_XMAX 20.0f
#define LV_RMIN 0.3f
#define LV_RMAX 3.0f

static const char *LV_THEME_WORDS[NUM_THEMES] = { [TH_SNOW] = "neige", [TH_CANYON] = "canyon", [TH_SKY] = "ciel", [TH_NEON] = "neon" };
static const char *LV_PIECE_WORDS[PC_COUNT] = { [PC_SEG] = "piste", [PC_JUMP] = "tremplin", [PC_GAP] = "vide", [PC_ROLLERS] = "bosses", [PC_RESPAWN] = "reprise" };
static const char *LV_OBJ_WORDS[LO_COUNT] = { [LO_PAD] = "boost", [LO_ROCK] = "rocher", [LO_TREE] = "sapin" };

static const char *LvThemeWord(int theme) { return (theme >= 0 && theme < NUM_THEMES) ? LV_THEME_WORDS[theme] : LV_THEME_WORDS[TH_SNOW]; }

// valeurs en centièmes entiers : formatage et arrondi identiques sous Linux et Windows (pas de printf de flottants)
static long LvRoundDiv(long q, long s) { return q >= 0 ? (q + s / 2) / s : -((-q + s / 2) / s); }
static long LvToQ(float v) {
    if (v != v) return 0;                       // NaN
    if (v > 1e7f) v = 1e7f;
    if (v < -1e7f) v = -1e7f;
    return lround((double)v * 100.0);
}
// borne q (centièmes) dans [lo, hi], arrondi au pas, en restant dans les bornes : idempotent
static long LvQuantQ(long q, float lo, float hi, float step) {
    long qlo = LvToQ(lo), qhi = LvToQ(hi), qs = LvToQ(step);
    if (qs < 1) qs = 1;
    if (q < qlo) q = qlo;
    if (q > qhi) q = qhi;
    q = LvRoundDiv(q, qs) * qs;
    if (q > qhi) q -= qs;
    if (q < qlo) q += qs;
    if (q < qlo) q = qlo;
    if (q > qhi) q = qhi;
    return q;
}
static float LvFromQ(long q) { return (float)q / 100.0f; }
static float LvQuant(float v, float lo, float hi, float step) { return LvFromQ(LvQuantQ(LvToQ(v), lo, hi, step)); }

// écrit un nombre (centièmes) : "12", "-3.5", "0.25"
static int LvFmtQ(char *o, long q) {
    char tmp[32]; int n = 0;
    if (q < 0) { o[n++] = '-'; q = -q; }
    long ip = q / 100, fp = q % 100;
    snprintf(tmp, sizeof tmp, "%ld", ip);
    for (char *c = tmp; *c; c++) o[n++] = *c;
    if (fp) {
        o[n++] = '.'; o[n++] = (char)('0' + fp / 10);
        if (fp % 10) o[n++] = (char)('0' + fp % 10);
    }
    o[n] = 0;
    return n;
}

static int LvPieceLen(const LvPiece *p) {
    switch (p->type) {
    case PC_SEG: case PC_GAP: case PC_ROLLERS: return (int)lroundf(p->p[0]);
    default: return 0;
    }
}
// longueur réellement construite de chaque pièce : une pièce qui dépasserait LV_MAX_LEN est ignorée
static int LvBuiltLen(const Level *lv, int i, int *acc) {
    int l = LvPieceLen(&lv->pc[i]);
    if (l < 0) l = 0;
    if (*acc + l > LV_MAX_LEN) return -1;
    *acc += l;
    return l;
}
__attribute__((unused)) static int LvTotalLen(const Level *lv) {
    int acc = 0;
    for (int i = 0; i < lv->npc; i++) LvBuiltLen(lv, i, &acc);
    return acc;
}
static float LvPieceStart(const Level *lv, int piece) {
    int acc = 0;
    if (piece > lv->npc) piece = lv->npc;
    for (int i = 0; i < piece; i++) LvBuiltLen(lv, i, &acc);
    return (float)(LV_START_LEN + acc);
}
static float LvFinishS(const Level *lv) { return LvPieceStart(lv, lv->npc); }
static int LvPieceAt(const Level *lv, float s) {
    int acc = 0;
    for (int i = 0; i < lv->npc; i++) {
        float st = (float)(LV_START_LEN + acc);
        int l = LvBuiltLen(lv, i, &acc);
        if (l > 0 && s >= st && s < st + l) return i;
    }
    return -1;
}
__attribute__((unused)) static float LvObjS(const Level *lv, int i) {
    if (i < 0 || i >= lv->nob) return 0;
    return LvPieceStart(lv, lv->ob[i].piece) + lv->ob[i].ds;
}

static void LvDefaultPiece(LvPiece *p, int type) {
    memset(p, 0, sizeof *p);
    if (type < 0 || type >= PC_COUNT) type = PC_SEG;
    p->type = type;
    for (int k = 0; k < LV_PIECES[type].np; k++) p->p[k] = LV_PIECES[type].pdef[k];
}
static void LvClampPiece(LvPiece *p) {
    if (p->type < 0 || p->type >= PC_COUNT) { LvDefaultPiece(p, PC_SEG); return; }
    const LvPieceInfo *in = &LV_PIECES[p->type];
    for (int k = 0; k < 5; k++) p->p[k] = k < in->np ? LvQuant(p->p[k], in->pmin[k], in->pmax[k], in->pstep[k]) : 0;
}
static void LvClampObj(const Level *lv, LvObj *o) {
    if (o->type < 0 || o->type >= LO_COUNT) o->type = LO_PAD;
    float len = (o->piece >= 0 && o->piece < lv->npc) ? (float)LvPieceLen(&lv->pc[o->piece]) : 0;
    o->ds = LvQuant(o->ds, 0, len, LV_OBJ_STEP);
    o->x = LvQuant(o->x, -LV_XMAX, LV_XMAX, LV_OBJ_STEP);
    o->r = o->type == LO_ROCK ? LvQuant(o->r, LV_RMIN, LV_RMAX, LV_OBJ_STEP) : 0;
}
static void LvSetName(Level *lv, const char *name) {
    char buf[LV_NAME]; int n = 0;
    while (*name == ' ' || *name == '\t') name++;
    for (const unsigned char *c = (const unsigned char *)name; *c && n < LV_NAME - 1; c++) {
        if (*c < 0x20 || *c == 0x7f) continue;
        buf[n++] = (char)*c;
    }
    // pas de caractère UTF-8 coupé en deux
    if (n > 0 && ((unsigned char)buf[n - 1] & 0x80)) {
        int k = n - 1;
        while (k > 0 && ((unsigned char)buf[k] & 0xC0) == 0x80) k--;
        unsigned char lead = (unsigned char)buf[k];
        int need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (n - k < need) n = k;
    }
    while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t')) n--;
    buf[n] = 0;
    snprintf(lv->name, LV_NAME, "%s", n ? buf : "Sans nom");
}
static void LvSanitize(Level *lv) {
    lv->name[LV_NAME - 1] = 0;
    char nm[LV_NAME]; memcpy(nm, lv->name, LV_NAME); LvSetName(lv, nm);
    if (lv->theme < 0 || lv->theme >= NUM_THEMES) lv->theme = TH_SNOW;
    lv->floating = lv->floating ? true : false;
    lv->startSlope = LvQuant(lv->startSlope, -30, 45, 1);
    lv->startW = LvQuant(lv->startW, 6, 40, 1);
    if (lv->npc < 0) lv->npc = 0;
    if (lv->npc > LV_MAX_PIECES) lv->npc = LV_MAX_PIECES;
    for (int i = 0; i < lv->npc; i++) LvClampPiece(&lv->pc[i]);
    if (lv->nob < 0) lv->nob = 0;
    if (lv->nob > LV_MAX_OBJS) lv->nob = LV_MAX_OBJS;
    int n = 0;
    for (int i = 0; i < lv->nob; i++) {
        LvObj o = lv->ob[i];
        if (o.piece < 0 || o.piece >= lv->npc) continue;
        LvClampObj(lv, &o);
        lv->ob[n++] = o;
    }
    lv->nob = n;
}

static bool LvValidate(const Level *lv, char *msg, int cap) {
    if (cap > 0) msg[0] = 0;
    int acc = 0, lips = 0, resp = 0, skipped = 0;
    for (int i = 0; i < lv->npc; i++) {
        if (LvBuiltLen(lv, i, &acc) < 0) { skipped++; continue; }
        if (lv->pc[i].type == PC_JUMP) lips++;
        if (lv->pc[i].type == PC_RESPAWN) resp++;
    }
    if (lv->npc == 0) { snprintf(msg, cap, "Le niveau n'a aucune piece"); return false; }
    if (skipped) { snprintf(msg, cap, "Niveau trop long : %d piece(s) au-dela de %d m ignoree(s)", skipped, LV_MAX_LEN); return false; }
    if (lips > LV_MAX_LIPS) { snprintf(msg, cap, "Trop de tremplins (%d, max %d)", lips, LV_MAX_LIPS); return false; }
    if (resp > LV_MAX_RESP) { snprintf(msg, cap, "Trop de reprises (%d, max %d)", resp, LV_MAX_RESP); return false; }
    if (lv->nob > LV_MAX_OBJS) { snprintf(msg, cap, "Trop d'objets (max %d)", LV_MAX_OBJS); return false; }
    return true;
}

static bool LvInsertPiece(Level *lv, int at, const LvPiece *p) {
    if (lv->npc >= LV_MAX_PIECES) return false;
    if (at < 0) at = 0;
    if (at > lv->npc) at = lv->npc;
    memmove(&lv->pc[at + 1], &lv->pc[at], (lv->npc - at) * sizeof(LvPiece));
    lv->pc[at] = *p; LvClampPiece(&lv->pc[at]);
    lv->npc++;
    for (int i = 0; i < lv->nob; i++) if (lv->ob[i].piece >= at) lv->ob[i].piece++;
    return true;
}
static void LvDeleteObj(Level *lv, int i) {
    if (i < 0 || i >= lv->nob) return;
    memmove(&lv->ob[i], &lv->ob[i + 1], (lv->nob - i - 1) * sizeof(LvObj));
    lv->nob--;
}
static void LvDeletePiece(Level *lv, int at) {
    if (at < 0 || at >= lv->npc) return;
    memmove(&lv->pc[at], &lv->pc[at + 1], (lv->npc - at - 1) * sizeof(LvPiece));
    lv->npc--;
    int n = 0;
    for (int i = 0; i < lv->nob; i++) {
        LvObj o = lv->ob[i];
        if (o.piece == at) continue;
        if (o.piece > at) o.piece--;
        lv->ob[n++] = o;
    }
    lv->nob = n;
}
static int LvAddObjAt(Level *lv, int type, float s, float x) {
    if (lv->nob >= LV_MAX_OBJS || type < 0 || type >= LO_COUNT) return -1;
    int pc = LvPieceAt(lv, s);
    if (pc < 0) return -1;
    LvObj *o = &lv->ob[lv->nob];
    o->type = type; o->piece = pc; o->ds = s - LvPieceStart(lv, pc); o->x = x; o->r = 1.0f;
    LvClampObj(lv, o);
    return lv->nob++;
}

// ---------------------------------------------------------------- niveau par défaut
static void LvAddP(Level *lv, int type, float a, float b, float c, float d, float e) {
    if (lv->npc >= LV_MAX_PIECES) return;
    LvPiece *p = &lv->pc[lv->npc++];
    p->type = type; p->p[0] = a; p->p[1] = b; p->p[2] = c; p->p[3] = d; p->p[4] = e;
    LvClampPiece(p);
}
static void LvAddO(Level *lv, int type, float ds, float x, float r) {
    if (lv->nob >= LV_MAX_OBJS || lv->npc == 0) return;
    LvObj *o = &lv->ob[lv->nob++];
    o->type = type; o->piece = lv->npc - 1; o->ds = ds; o->x = x; o->r = r;
    LvClampObj(lv, o);
}
static void LvNew(Level *lv) {
    memset(lv, 0, sizeof *lv);
    snprintf(lv->name, LV_NAME, "Nouvelle piste");
    lv->theme = TH_SNOW; lv->floating = false;
    lv->startSlope = 10; lv->startW = 24;
    LvAddP(lv, PC_SEG, 200, 0, 18, 24, 0);       LvAddO(lv, LO_PAD, 110, 0, 0); LvAddO(lv, LO_PAD, 170, 0, 0);
    LvAddP(lv, PC_SEG, 180, 40, 18, 22, 0);      LvAddO(lv, LO_PAD, 70, 7, 0); LvAddO(lv, LO_ROCK, 100, -5, 1.1f); LvAddO(lv, LO_PAD, 130, 7, 0);
    LvAddP(lv, PC_SEG, 40, 0, 6, 22, 0);         LvAddO(lv, LO_PAD, 20, 0, 0);
    LvAddP(lv, PC_JUMP, 24, 0, 0, 0, 0);
    LvAddP(lv, PC_SEG, 140, 0, 20, 22, 0);
    LvAddP(lv, PC_SEG, 30, 0, 14, 22, 0);
    LvAddP(lv, PC_ROLLERS, 250, 14, 7, 70, 0);   LvAddO(lv, LO_ROCK, 100, 4, 1.0f); LvAddO(lv, LO_ROCK, 170, -4, 1.0f); LvAddO(lv, LO_PAD, 220, 0, 0);
    LvAddP(lv, PC_SEG, 180, -45, 18, 20, 0);     LvAddO(lv, LO_PAD, 60, -6, 0); LvAddO(lv, LO_TREE, 95, 3, 0); LvAddO(lv, LO_PAD, 120, -6, 0);
    LvAddP(lv, PC_SEG, 60, 0, 18, 20, 0);
}

// ---------------------------------------------------------------- sérialisation
typedef struct { char *o; int cap, n; bool over; } LvOut;
static void LvPut(LvOut *w, const char *s) {
    int l = (int)strlen(s);
    if (w->over || w->n + l + 1 > w->cap) { w->over = true; return; }
    memcpy(w->o + w->n, s, l + 1); w->n += l;
}
static void LvPutLine(LvOut *w, const char *word, const long *q, int nq) {
    char line[160]; int n = snprintf(line, sizeof line, "%s", word);
    for (int k = 0; k < nq; k++) { line[n++] = ' '; n += LvFmtQ(line + n, q[k]); }
    line[n++] = '\n'; line[n] = 0;
    LvPut(w, line);
}
static int LvSerialize(const Level *lv, char *out, int cap) {
    LvOut w = { out, cap, 0, false };
    if (cap > 0) out[0] = 0;
    char line[LV_NAME + 32];
    LvPut(&w, "VITESSE-NIVEAU 1\n");
    snprintf(line, sizeof line, "nom %s\n", lv->name[0] ? lv->name : "Sans nom"); LvPut(&w, line);
    snprintf(line, sizeof line, "theme %s\n", LvThemeWord(lv->theme)); LvPut(&w, line);
    snprintf(line, sizeof line, "suspendu %d\n", lv->floating ? 1 : 0); LvPut(&w, line);
    long q[5] = { LvToQ(lv->startSlope), LvToQ(lv->startW) };
    LvPutLine(&w, "depart", q, 2);
    for (int i = 0; i < lv->npc && i < LV_MAX_PIECES; i++) {
        const LvPiece *p = &lv->pc[i];
        if (p->type < 0 || p->type >= PC_COUNT) continue;
        int np = LV_PIECES[p->type].np;
        for (int k = 0; k < np; k++) q[k] = LvToQ(p->p[k]);
        LvPutLine(&w, LV_PIECE_WORDS[p->type], q, np);
        for (int j = 0; j < lv->nob; j++) {
            const LvObj *o = &lv->ob[j];
            if (o->piece != i || o->type < 0 || o->type >= LO_COUNT) continue;
            q[0] = LvToQ(o->ds); q[1] = LvToQ(o->x); q[2] = LvToQ(o->r);
            LvPutLine(&w, LV_OBJ_WORDS[o->type], q, o->type == LO_ROCK ? 3 : 2);
        }
    }
    return w.over ? -1 : w.n;
}

static unsigned int LvHash(const Level *lv) {
    static char buf[LV_TEXT_MAX];
    int n = LvSerialize(lv, buf, sizeof buf);
    if (n < 0) n = (int)strlen(buf);
    unsigned int h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= (unsigned char)buf[i]; h *= 16777619u; }
    return h;
}

// ---------------------------------------------------------------- lecture
// nombre décimal ('.' ou ',') lu directement en centièmes, sans strtod (indépendant de la locale)
static bool LvReadQ(const char *tok, long *q) {
    const char *c = tok; int sign = 1;
    if (*c == '+' || *c == '-') { if (*c == '-') sign = -1; c++; }
    long ip = 0; int nd = 0;
    while (*c >= '0' && *c <= '9') { if (ip < 100000000L) ip = ip * 10 + (*c - '0'); c++; nd++; }
    long fp = 0; int nf = 0; bool up = false;
    if (*c == '.' || *c == ',') {
        c++;
        while (*c >= '0' && *c <= '9') {
            if (nf < 2) fp = fp * 10 + (*c - '0');
            else if (nf == 2) up = *c >= '5';
            c++; nf++;
        }
    }
    if (*c || nd + nf == 0) return false;
    if (nf == 1) fp *= 10;
    long v = ip * 100 + fp + (up ? 1 : 0);
    *q = sign * v;
    return true;
}
static bool LvWordEq(const char *a, const char *b) {   // insensible à la casse (ASCII)
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return false;
    }
    return *a == *b;
}
static void LvWarn(char *err, int errCap, int *nwarn, const char *msg) {
    if (errCap <= 0) return;
    (*nwarn)++;
    if (*nwarn > 6) return;
    int l = (int)strlen(err);
    if (*nwarn == 6) { snprintf(err + l, errCap - l, "%s(autres avertissements...)", l ? "\n" : ""); return; }
    snprintf(err + l, errCap - l, "%s%s", l ? "\n" : "", msg);
}

static bool LvParse(Level *lv, const char *text, char *err, int errCap) {
    char tmpErr[2];
    if (!err || errCap <= 0) { err = tmpErr; errCap = 0; }
    if (errCap > 0) err[0] = 0;
    Level *L = MemAlloc(sizeof *L);      // on ne touche à *lv qu'en cas de succès
    if (!L) { if (errCap) snprintf(err, errCap, "Memoire insuffisante"); return false; }
    LvNew(L); L->npc = 0; L->nob = 0;
    if (!text) text = "";
    const char *c = text;
    if ((unsigned char)c[0] == 0xEF && (unsigned char)c[1] == 0xBB && (unsigned char)c[2] == 0xBF) c += 3;
    bool header = false, truncated = false, hasPiece = false; int nwarn = 0, line = 0, acc = 0, lips = 0, resp = 0;
    int curPiece = -1;   // -1 : pièce ignorée ou pas encore de pièce
    char ln[1024], msg[256];
    while (*c) {
        // une ligne (LF, CRLF ou CR)
        int n = 0; line++;
        while (*c && *c != '\n' && *c != '\r') { if (n < (int)sizeof ln - 1) ln[n++] = *c; c++; }
        if (*c == '\r') c++;
        if (*c == '\n') c++;
        ln[n] = 0;
        // commentaire (sauf dans le nom)
        char *s = ln;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == '#' || *s == 0) continue;
        // mot-clé
        char *kw = s;
        while (*s && *s != ' ' && *s != '\t') s++;
        if (*s) *s++ = 0;
        while (*s == ' ' || *s == '\t') s++;
        char *rest = s;
        if (!header) {
            if (!LvWordEq(kw, "VITESSE-NIVEAU")) {
                if (errCap) snprintf(err, errCap, "Ligne %d : ce fichier n'est pas un niveau VITESSE (en-tete VITESSE-NIVEAU attendue)", line);
                MemFree(L); return false;
            }
            long v;
            char *e = rest; while (*e && *e != ' ' && *e != '\t' && *e != '#') e++; *e = 0;
            if (!LvReadQ(rest, &v) || v < 100) {
                if (errCap) snprintf(err, errCap, "Ligne %d : version du format illisible", line);
                MemFree(L); return false;
            }
            if (v > 100) LvWarn(err, errCap, &nwarn, "Format plus recent que le jeu : certaines instructions peuvent etre ignorees");
            header = true; continue;
        }
        if (LvWordEq(kw, "nom")) { LvSetName(L, rest); continue; }   // tout le reste de la ligne ('#' compris)
        // découpe des arguments ; commentaire en fin de ligne permis
        char *arg[8]; int na = 0;
        while (*s && *s != '#') {
            char *a = s;
            while (*s && *s != ' ' && *s != '\t') s++;
            if (*s) *s++ = 0;
            if (na < 8) arg[na++] = a; else na++;
            while (*s == ' ' || *s == '\t') s++;
        }
        if (LvWordEq(kw, "theme")) {
            int th = -1;
            for (int t = 0; t < NUM_THEMES && na > 0; t++) if (LvWordEq(arg[0], LV_THEME_WORDS[t])) th = t;
            if (na > 0 && th < 0 && strcmp(arg[0], "n\xc3\xa9on") == 0) th = TH_NEON;
            if (th < 0) { snprintf(msg, sizeof msg, "Ligne %d : theme inconnu (neige, canyon, ciel ou neon), neige utilise", line); LvWarn(err, errCap, &nwarn, msg); th = TH_SNOW; }
            L->theme = th; continue;
        }
        if (LvWordEq(kw, "suspendu")) {
            long v = 0;
            if (na > 0 && (LvWordEq(arg[0], "oui") || LvWordEq(arg[0], "vrai"))) v = 100;
            else if (na > 0 && (LvWordEq(arg[0], "non") || LvWordEq(arg[0], "faux"))) v = 0;
            else if (na == 0 || !LvReadQ(arg[0], &v)) { snprintf(msg, sizeof msg, "Ligne %d : suspendu attend 0 ou 1", line); LvWarn(err, errCap, &nwarn, msg); v = 0; }
            L->floating = v != 0; continue;
        }
        // instructions numériques
        int kind = -1, type = -1, np = 0;   // kind 0 : départ, 1 : pièce, 2 : objet
        if (LvWordEq(kw, "depart") || strcmp(kw, "d\xc3\xa9part") == 0) { kind = 0; np = 2; }
        for (int t = 0; t < PC_COUNT && kind < 0; t++) if (LvWordEq(kw, LV_PIECE_WORDS[t])) { kind = 1; type = t; np = LV_PIECES[t].np; }
        for (int t = 0; t < LO_COUNT && kind < 0; t++) if (LvWordEq(kw, LV_OBJ_WORDS[t])) { kind = 2; type = t; np = t == LO_ROCK ? 3 : 2; }
        if (kind < 0) { snprintf(msg, sizeof msg, "Ligne %d : instruction inconnue \"%.40s\" ignoree", line, kw); LvWarn(err, errCap, &nwarn, msg); continue; }
        long q[5] = { 0 };
        for (int k = 0; k < np; k++) {
            if (k >= na) {
                const char *what = kind == 1 ? LV_PIECES[type].pname[k] : kind == 2 ? (k == 0 ? "ds" : k == 1 ? "x" : "rayon") : (k == 0 ? "pente" : "largeur");
                float def = kind == 1 ? LV_PIECES[type].pdef[k] : kind == 2 ? (k == 2 ? 1.0f : 0.0f) : (k == 0 ? 10.0f : 24.0f);
                q[k] = LvToQ(def);
                snprintf(msg, sizeof msg, "Ligne %d : %.40s : valeur \"%s\" manquante, %g utilise", line, kw, what, def);
                LvWarn(err, errCap, &nwarn, msg);
            } else if (!LvReadQ(arg[k], &q[k])) {
                if (errCap) snprintf(err, errCap, "Ligne %d : \"%.40s\" n'est pas un nombre (%.40s, valeur %d)", line, arg[k], kw, k + 1);
                MemFree(L); return false;
            }
        }
        if (na > np) { snprintf(msg, sizeof msg, "Ligne %d : %.40s : valeurs en trop ignorees", line, kw); LvWarn(err, errCap, &nwarn, msg); }
        if (kind == 0) {
            long a = LvQuantQ(q[0], -30, 45, 1), b = LvQuantQ(q[1], 6, 40, 1);
            if (a != q[0] || b != q[1]) { snprintf(msg, sizeof msg, "Ligne %d : depart : valeur hors bornes corrigee", line); LvWarn(err, errCap, &nwarn, msg); }
            L->startSlope = LvFromQ(a); L->startW = LvFromQ(b);
        } else if (kind == 1) {
            curPiece = -1;
            if (truncated) continue;
            hasPiece = true;
            LvPiece p = { type, { 0 } };
            const LvPieceInfo *in = &LV_PIECES[type];
            bool fixed = false;
            for (int k = 0; k < np; k++) {
                long v = LvQuantQ(q[k], in->pmin[k], in->pmax[k], in->pstep[k]);
                if (v != q[k]) fixed = true;
                p.p[k] = LvFromQ(v);
            }
            if (fixed) { snprintf(msg, sizeof msg, "Ligne %d : %.40s : valeur hors bornes ou hors pas corrigee", line, kw); LvWarn(err, errCap, &nwarn, msg); }
            int len = LvPieceLen(&p);
            if (L->npc >= LV_MAX_PIECES || acc + len > LV_MAX_LEN) {
                snprintf(msg, sizeof msg, "Ligne %d : niveau trop long (max %d pieces, %d m) : la suite est ignoree", line, LV_MAX_PIECES, LV_MAX_LEN);
                LvWarn(err, errCap, &nwarn, msg); truncated = true; continue;
            }
            if (type == PC_JUMP && ++lips > LV_MAX_LIPS) { snprintf(msg, sizeof msg, "Ligne %d : plus de %d tremplins, ignore", line, LV_MAX_LIPS); LvWarn(err, errCap, &nwarn, msg); continue; }
            if (type == PC_RESPAWN && ++resp > LV_MAX_RESP) { snprintf(msg, sizeof msg, "Ligne %d : plus de %d reprises, ignoree", line, LV_MAX_RESP); LvWarn(err, errCap, &nwarn, msg); continue; }
            acc += len;
            curPiece = L->npc;
            L->pc[L->npc++] = p;
        } else {
            if (curPiece < 0) {
                if (!truncated && !(hasPiece && (lips > LV_MAX_LIPS || resp > LV_MAX_RESP))) { snprintf(msg, sizeof msg, "Ligne %d : %.40s avant toute piece, ignore", line, kw); LvWarn(err, errCap, &nwarn, msg); }
                continue;
            }
            if (L->nob >= LV_MAX_OBJS) {
                snprintf(msg, sizeof msg, "Ligne %d : plus de %d objets, ignore", line, LV_MAX_OBJS); LvWarn(err, errCap, &nwarn, msg); continue;
            }
            LvObj o = { type, curPiece, LvFromQ(q[0]), LvFromQ(q[1]), type == LO_ROCK ? LvFromQ(q[2]) : 0 };
            LvObj o0 = o;
            LvClampObj(L, &o);
            if (o.ds != o0.ds || o.x != o0.x || o.r != o0.r) { snprintf(msg, sizeof msg, "Ligne %d : %.40s : valeur hors bornes corrigee", line, kw); LvWarn(err, errCap, &nwarn, msg); }
            L->ob[L->nob++] = o;
        }
    }
    if (!header) {
        if (errCap) snprintf(err, errCap, "Fichier vide : ce n'est pas un niveau VITESSE");
        MemFree(L); return false;
    }
    if (L->npc == 0) {
        if (errCap) snprintf(err, errCap, "Le niveau ne contient aucune piece");
        MemFree(L); return false;
    }
    *lv = *L;
    MemFree(L);
    return true;
}

// ---------------------------------------------------------------- fichiers
static const char *SaveDir(void);   // save.c
static const char *LvDir(void) {
    static char dir[1100] = { 0 };
    if (!dir[0]) snprintf(dir, sizeof dir, "%s/niveaux", SaveDir());
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    return dir;
}
static bool LvSave(const Level *lv, const char *path) {
    static char buf[LV_TEXT_MAX];
    int n = LvSerialize(lv, buf, sizeof buf);
    if (n < 0 || !path || !path[0]) return false;
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(buf, 1, n, f) == (size_t)n;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp); return false; }
    remove(path);                        // Windows : rename n'écrase pas
    if (rename(tmp, path) != 0) { remove(tmp); return false; }
    return true;
}
static bool LvLoad(Level *lv, const char *path, char *err, int errCap) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) { if (errCap > 0) snprintf(err, errCap, "Impossible d'ouvrir le fichier"); return false; }
    char *buf = MemAlloc(LV_TEXT_MAX * 4 + 1);
    if (!buf) { fclose(f); if (errCap > 0) snprintf(err, errCap, "Memoire insuffisante"); return false; }
    size_t n = fread(buf, 1, LV_TEXT_MAX * 4 + 1, f);
    fclose(f);
    if (n > LV_TEXT_MAX * 4) { MemFree(buf); if (errCap > 0) snprintf(err, errCap, "Fichier trop gros pour un niveau"); return false; }
    buf[n] = 0;
    if (memchr(buf, 0, n)) { MemFree(buf); if (errCap > 0) snprintf(err, errCap, "Ce fichier n'est pas un niveau VITESSE (fichier binaire)"); return false; }
    bool ok = LvParse(lv, buf, err, errCap);
    MemFree(buf);
    return ok;
}

// ---------------------------------------------------------------- construction de la piste
static void LvBuildTrack(const Level *lv) {
    B_begin(lv->name, lv->startSlope, lv->startW);
    if (lv->theme != TH_SNOW || lv->floating) B_style(lv->theme >= 0 && lv->theme < NUM_THEMES ? lv->theme : TH_SNOW, lv->floating);
    seg(LV_START_LEN, 0, lv->startSlope, lv->startW); T.startS = 15;
    float w = lv->startW;
    int acc = 0;
    for (int i = 0; i < lv->npc && i < LV_MAX_PIECES; i++) {
        const LvPiece *p = &lv->pc[i];
        int len = LvBuiltLen(lv, i, &acc);
        if (len < 0) continue;                         // au-delà de la longueur max : ignorée
        float s0 = B_s();
        switch (p->type) {
        case PC_SEG: if (len > 0) { seg(len, p->p[1], p->p[2], p->p[3]); w = p->p[3]; } break;
        case PC_JUMP: lip(p->p[0]); break;
        case PC_GAP: if (len > 0) gap(len, p->p[1], p->p[2]); break;
        case PC_ROLLERS: if (len > 0) rollers(len, p->p[1], p->p[2], p->p[3] >= 1 ? p->p[3] : 1, p->p[4]); break;
        case PC_RESPAWN: respawn(p->p[0]); break;
        default: break;
        }
        for (int j = 0; j < lv->nob; j++) {
            const LvObj *o = &lv->ob[j];
            if (o->piece != i) continue;
            switch (o->type) {
            case LO_PAD: pad(s0 + o->ds, o->x); break;
            case LO_ROCK: rock(s0 + o->ds, o->x, o->r); break;
            case LO_TREE: treeO(s0 + o->ds, o->x); break;
            default: break;
            }
        }
    }
    T.finishS = B_s(); seg(60, 0, 12, w); seg(300, 0, 3, 24);
    // graine fixe et décor stable : poser un objet ou modifier une pièce ne déplace pas les sapins
    bStableDecor = true; B_finish(0x5EEDu); bStableDecor = false;
}
