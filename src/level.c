// ---------------------------------------------------------------- Niveaux des joueurs : modèle, format texte, construction
// Un niveau est une suite de PIÈCES (comme les pistes officielles de tracks.c) et d'OBJETS rattachés à une pièce.
// Le départ (40 m) et l'arrivée (ligne + 300 m de dégagement) sont ajoutés automatiquement à la construction.
//
// CONTRAT partagé avec editor.c et l'intégration (game.c, app.c, levels_screen.c) : ne pas changer les types ni
// les signatures ci-dessous sans prévenir ; ajouter des champs/fonctions est permis.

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
    [PC_SEG]     = { "Piste", 4, { "longueur", "virage", "pente", "largeur" }, { 10, -180, -30, 6 }, { 600, 180, 45, 40 }, { 10, 5, 1, 1 }, { 150, 0, 18, 20 } },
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

static void LvNew(Level *lv) { memset(lv, 0, sizeof *lv); snprintf(lv->name, LV_NAME, "Nouvelle piste"); lv->startSlope = 10; lv->startW = 24; }
static int LvSerialize(const Level *lv, char *out, int cap) { (void)lv; if (cap > 0) out[0] = 0; return 0; }
static bool LvParse(Level *lv, const char *text, char *err, int errCap) { (void)text; LvNew(lv); if (errCap > 0) err[0] = 0; return true; }
static bool LvSave(const Level *lv, const char *path) { (void)lv; (void)path; return false; }
static bool LvLoad(Level *lv, const char *path, char *err, int errCap) { (void)path; return LvParse(lv, "", err, errCap); }
static unsigned int LvHash(const Level *lv) { (void)lv; return 0; }
static float LvPieceStart(const Level *lv, int piece) { (void)lv; (void)piece; return 40; }
static int LvPieceAt(const Level *lv, float s) { (void)lv; (void)s; return -1; }
static void LvBuildTrack(const Level *lv) { (void)lv; TrackTraining(); }
static const char *LvDir(void) { return "."; }
