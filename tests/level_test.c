// Tests headless du module level.c (aucune fenêtre) : make test
#define main vitesse_main
#include "../main.c"
#undef main

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("ECHEC %s:%d : ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static char bufA[LV_TEXT_MAX], bufB[LV_TEXT_MAX];
static Level lvA, lvB;

static void RoundTrip(const Level *lv, const char *what) {
    int na = LvSerialize(lv, bufA, sizeof bufA);
    CHECK(na > 0, "%s : serialisation", what);
    char err[512];
    bool ok = LvParse(&lvB, bufA, err, sizeof err);
    CHECK(ok, "%s : parse (%s)", what, err);
    CHECK(err[0] == 0, "%s : avertissements inattendus : %s", what, err);
    int nb = LvSerialize(&lvB, bufB, sizeof bufB);
    CHECK(na == nb && strcmp(bufA, bufB) == 0, "%s : aller-retour different\n--- A\n%s\n--- B\n%s", what, bufA, bufB);
    CHECK(LvHash(lv) == LvHash(&lvB), "%s : empreinte differente", what);
}

// Track1 de tracks.c, pièce par pièce
static void Track1Level(Level *lv) {
    memset(lv, 0, sizeof *lv);
    snprintf(lv->name, LV_NAME, "Copie initiation");
    lv->startSlope = 10; lv->startW = 24;
    LvAddP(lv, PC_SEG, 220, 0, 18, 24, 0); LvAddO(lv, LO_PAD, 120, 0, 0); LvAddO(lv, LO_PAD, 190, 0, 0);
    LvAddP(lv, PC_SEG, 200, 40, 18, 24, 0);
    LvAddO(lv, LO_PAD, 70, 8, 0); LvAddO(lv, LO_PAD, 140, 8, 0); LvAddO(lv, LO_ROCK, 100, -6, 1.2f); LvAddO(lv, LO_ROCK, 160, -3, 1.0f);
    LvAddP(lv, PC_SEG, 180, -45, 20, 22, 0);
    LvAddO(lv, LO_PAD, 90, -7, 0); LvAddO(lv, LO_ROCK, 50, 5, 1.0f); LvAddO(lv, LO_ROCK, 130, 0, 1.2f);
    LvAddP(lv, PC_SEG, 60, 0, 20, 22, 0);
    LvAddP(lv, PC_SEG, 40, 0, 6, 22, 0); LvAddO(lv, LO_PAD, 22, 0, 0);
    LvAddP(lv, PC_JUMP, 24, 0, 0, 0, 0);
    LvAddP(lv, PC_SEG, 140, 0, 20, 22, 0);
    LvAddP(lv, PC_SEG, 160, 0, 18, 22, 0);
    LvAddP(lv, PC_SEG, 30, 0, 14, 22, 0);
    LvAddP(lv, PC_ROLLERS, 360, 14, 7, 90, 0);
    LvAddO(lv, LO_ROCK, 110, -5, 1.0f); LvAddO(lv, LO_ROCK, 200, 5, 1.0f); LvAddO(lv, LO_PAD, 270, 0, 0);
    LvAddP(lv, PC_SEG, 220, 70, 17, 20, 0);
    LvAddO(lv, LO_PAD, 60, 6, 0); LvAddO(lv, LO_PAD, 110, 6, 0); LvAddO(lv, LO_PAD, 160, 6, 0); LvAddO(lv, LO_ROCK, 90, -2, 1.0f); LvAddO(lv, LO_ROCK, 180, 2, 1.0f);
    LvAddP(lv, PC_SEG, 120, 0, 24, 20, 0);
    LvAddP(lv, PC_SEG, 35, 0, 8, 20, 0); LvAddO(lv, LO_PAD, 18, 3, 0);
    LvAddP(lv, PC_JUMP, 28, 0, 0, 0, 0);
    LvAddP(lv, PC_SEG, 110, 0, 22, 20, 0);
    LvAddP(lv, PC_SEG, 200, -50, 18, 20, 0); LvAddO(lv, LO_PAD, 80, -6, 0); LvAddO(lv, LO_PAD, 150, -6, 0);
    LvAddP(lv, PC_SEG, 260, 0, 20, 20, 0);
    for (int i = 0; i < 6; i++) LvAddO(lv, LO_ROCK, 40 + i * 32, (i % 2) ? 3.5f : -3.5f, 1.1f);
    LvAddO(lv, LO_PAD, 235, 0, 0);
    LvAddP(lv, PC_SEG, 40, 0, 18, 20, 0);
}

static void TestTrack1(void) {
    static Level lv;
    Track1Level(&lv);
    char msg[256];
    CHECK(LvValidate(&lv, msg, sizeof msg), "Track1 : validation (%s)", msg);
    RoundTrip(&lv, "Track1");
    // passer par le texte : la piste construite doit être la même
    char err[256];
    LvSerialize(&lv, bufA, sizeof bufA);
    CHECK(LvParse(&lv, bufA, err, sizeof err), "Track1 : reparse");
    LvBuildTrack(&lv);
    static Sample smp[MAX_SAMPLES]; static Obj obj[MAX_OBJS];
    int n = T.n, nobj = T.nobj, nlip = T.nlip; float finishS = T.finishS, startS = T.startS, lips[32];
    memcpy(smp, T.smp, sizeof smp); memcpy(obj, T.obj, sizeof obj); memcpy(lips, T.lipS, sizeof lips);
    CHECK(finishS == LvFinishS(&lv), "LvFinishS %g != T.finishS %g", LvFinishS(&lv), finishS);
    // les tremplins sont à l'abscisse de début de leur pièce
    for (int i = 0, k = 0; i < lv.npc; i++) if (lv.pc[i].type == PC_JUMP) { CHECK(k < nlip && lips[k] == LvPieceStart(&lv, i), "tremplin %d : %g != %g", k, lips[k], LvPieceStart(&lv, i)); k++; }
    Track1();
    CHECK(T.n == n, "T.n %d != %d", n, T.n);
    CHECK(T.finishS == finishS, "finishS %g != %g", finishS, T.finishS);
    CHECK(T.startS == startS, "startS");
    CHECK(T.nobj == nobj, "nobj %d != %d", nobj, T.nobj);
    CHECK(T.nlip == nlip, "nlip %d != %d", nlip, T.nlip);
    int bad = 0;
    for (int i = 0; i < n && i < T.n; i++)
        if (smp[i].h != T.smp[i].h || smp[i].psi != T.smp[i].psi || smp[i].px != T.smp[i].px || smp[i].theta != T.smp[i].theta) bad++;
    CHECK(bad == 0, "%d echantillons differents (h, psi, px, theta)", bad);
    // la largeur ne diffère qu'après l'arrivée (Track1 élargit à 22, le builder garde la largeur courante)
    int badw = 0;
    for (int i = 0; i <= (int)finishS && i < T.n; i++) if (smp[i].w != T.smp[i].w) badw++;
    CHECK(badw == 0, "%d largeurs differentes avant l'arrivee", badw);
    int bado = 0;
    for (int i = 0; i < nobj && i < T.nobj; i++)
        if (obj[i].type != T.obj[i].type || obj[i].s != T.obj[i].s || obj[i].x != T.obj[i].x || obj[i].r != T.obj[i].r) bado++;
    CHECK(bado == 0, "%d objets differents", bado);
    printf("Track1 : n=%d finishS=%g nobj=%d h[1000]=%g h[n-1]=%g\n", n, finishS, nobj, smp[1000].h, smp[n - 1].h);
}

static void TestNew(void) {
    LvNew(&lvA);
    char msg[256];
    CHECK(LvValidate(&lvA, msg, sizeof msg), "LvNew : validation (%s)", msg);
    CHECK(lvA.npc >= 5 && lvA.nob >= 5, "LvNew : trop petit");
    RoundTrip(&lvA, "LvNew");
    LvBuildTrack(&lvA);
    CHECK(T.n == 1 + LV_START_LEN + LvTotalLen(&lvA) + LV_END_LEN, "LvNew : T.n %d", T.n);
    CHECK(T.finishS == LvFinishS(&lvA), "LvNew : finishS");
    CHECK(T.nobj == lvA.nob, "LvNew : nobj %d != %d", T.nobj, lvA.nob);
    CHECK(T.name == lvA.name, "LvNew : nom");
    CHECK(T.nlip == 1, "LvNew : un tremplin");
    // cohérence LvPieceStart / LvPieceAt / LvObjS
    for (int i = 0; i < lvA.npc; i++) {
        float s = LvPieceStart(&lvA, i); int len = LvPieceLen(&lvA.pc[i]);
        if (len > 0) { CHECK(LvPieceAt(&lvA, s) == i && LvPieceAt(&lvA, s + len - 0.5f) == i, "LvPieceAt piece %d", i); }
    }
    CHECK(LvPieceAt(&lvA, 10) == -1 && LvPieceAt(&lvA, LvFinishS(&lvA) + 1) == -1, "LvPieceAt hors pieces");
    for (int i = 0; i < T.nobj; i++) {
        bool found = false;
        for (int j = 0; j < lvA.nob; j++) if (LvObjS(&lvA, j) == T.obj[i].s && lvA.ob[j].x == T.obj[i].x) found = true;
        CHECK(found, "objet %d (s=%g) introuvable", i, T.obj[i].s);
    }
    printf("LvNew : %d pieces, %d objets, %d m, empreinte %08x\n%s", lvA.npc, lvA.nob, LvTotalLen(&lvA), LvHash(&lvA), (LvSerialize(&lvA, bufA, sizeof bufA), bufA));
}

static void TestTwisted(void) {
    const char *txt =
        "\xEF\xBB\xBF# un commentaire avant l'en-tete\r\n"
        "\r\n"
        "   VITESSE-NIVEAU   1   \r\n"
        "nom    Mon niveau #2   \r\n"
        "THEME Canyon\r\n"
        "suspendu oui\r\n"
        "depart\t12.4\t30 # commentaire\r\n"
        "boost 1 2\r\n"                         // avant toute pièce : ignoré
        "piste 123 7 50 3\r\n"                  // 125, 5, 45 (max), 6 (min)
        "rocher 500 -40 9\r\n"                  // ds borné à 125, x à -20, rayon à 3
        "rocher 10,26 1.25\r\n"                 // virgule acceptée ; rayon manquant -> 1
        "tremplin -99\r\n"                      // -30
        "inconnu 1 2 3\r\n"                     // ignoré
        "vide 22.6 18 14 99\r\n"                // 23 ; valeur en trop
        "bosses 250 14\r\n"                     // valeurs manquantes -> défaut
        "reprise 45\r\n"
        "sapin 0.04 -0.05\r\n";
    char err[1024];
    bool ok = LvParse(&lvA, txt, err, sizeof err);
    CHECK(ok, "tordu : parse (%s)", err);
    printf("tordu : avertissements :\n%s\n", err);
    CHECK(err[0] != 0, "tordu : avertissements attendus");
    CHECK(strcmp(lvA.name, "Mon niveau #2") == 0, "tordu : nom \"%s\"", lvA.name);
    CHECK(lvA.theme == TH_CANYON && lvA.floating, "tordu : theme/suspendu");
    CHECK(lvA.startSlope == 12 && lvA.startW == 30, "tordu : depart %g %g", lvA.startSlope, lvA.startW);
    CHECK(lvA.npc == 5, "tordu : npc %d", lvA.npc);
    CHECK(lvA.pc[0].type == PC_SEG && lvA.pc[0].p[0] == 125 && lvA.pc[0].p[1] == 5 && lvA.pc[0].p[2] == 45 && lvA.pc[0].p[3] == 6, "tordu : piste %g %g %g %g", lvA.pc[0].p[0], lvA.pc[0].p[1], lvA.pc[0].p[2], lvA.pc[0].p[3]);
    CHECK(lvA.pc[1].type == PC_JUMP && lvA.pc[1].p[0] == -30, "tordu : tremplin");
    CHECK(lvA.pc[2].type == PC_GAP && lvA.pc[2].p[0] == 23, "tordu : vide %g", lvA.pc[2].p[0]);
    CHECK(lvA.pc[3].type == PC_ROLLERS && lvA.pc[3].p[2] == 7 && lvA.pc[3].p[3] == 70, "tordu : bosses");
    CHECK(lvA.nob == 3, "tordu : nob %d", lvA.nob);
    CHECK(lvA.ob[0].ds == 125 && lvA.ob[0].x == -20 && lvA.ob[0].r == 3, "tordu : rocher 1 %g %g %g", lvA.ob[0].ds, lvA.ob[0].x, lvA.ob[0].r);
    CHECK(lvA.ob[1].ds == 10.3f && lvA.ob[1].x == 1.3f && lvA.ob[1].r == 1, "tordu : rocher 2 %g %g %g", lvA.ob[1].ds, lvA.ob[1].x, lvA.ob[1].r);
    CHECK(lvA.ob[2].type == LO_TREE && lvA.ob[2].piece == 4 && lvA.ob[2].ds == 0 && lvA.ob[2].x == -0.1f, "tordu : sapin %d %g %g", lvA.ob[2].piece, lvA.ob[2].ds, lvA.ob[2].x);
    RoundTrip(&lvA, "tordu");
    LvBuildTrack(&lvA);
    CHECK(T.theme == TH_CANYON && T.floating && T.nresp == 1 && T.nlip == 1, "tordu : construction");

    // erreurs : lvB inchangé
    LvNew(&lvB); unsigned int h0 = LvHash(&lvB);
    CHECK(!LvParse(&lvB, "", err, sizeof err) && strstr(err, "VITESSE"), "vide : %s", err);
    CHECK(!LvParse(&lvB, "piste 100 0 10 20\n", err, sizeof err) && strstr(err, "Ligne 1"), "sans en-tete : %s", err);
    CHECK(!LvParse(&lvB, "VITESSE-NIVEAU 1\npiste 100 abc 10 20\n", err, sizeof err) && strstr(err, "Ligne 2"), "nombre invalide : %s", err);
    CHECK(!LvParse(&lvB, "VITESSE-NIVEAU 1\nnom x\n", err, sizeof err), "aucune piece : %s", err);
    CHECK(!LvParse(&lvB, "VITESSE-NIVEAU 1\npiste 1e5 0 10 20\n", err, sizeof err), "notation scientifique refusee : %s", err);
    CHECK(LvHash(&lvB) == h0, "niveau modifie apres echec");
    printf("erreur typique : %s\n", err);
    // NULL / err nul
    CHECK(LvParse(&lvB, "VITESSE-NIVEAU 1\nreprise 40\n", NULL, 0), "err NULL");
    // version plus récente : avertissement
    CHECK(LvParse(&lvB, "VITESSE-NIVEAU 2\nreprise 40\n", err, sizeof err) && err[0], "version 2");
    // CR seuls (vieux Mac) et pas de saut de ligne final
    CHECK(LvParse(&lvB, "VITESSE-NIVEAU 1\rpiste 100 0 10 20\rboost 5 0", err, sizeof err) && lvB.npc == 1 && lvB.nob == 1, "CR seuls");
}

static void TestLimits(void) {
    // trop long : tronqué avec avertissement, jamais de dépassement
    static char big[LV_TEXT_MAX * 2]; int n = 0;
    n += sprintf(big + n, "VITESSE-NIVEAU 1\n");
    for (int i = 0; i < 300; i++) { n += sprintf(big + n, "piste 600 10 20 20\nrocher 10 0 1\nboost 20 0\n"); n += sprintf(big + n, "tremplin 20\nreprise 40\n"); }
    char err[1024];
    CHECK(LvParse(&lvA, big, err, sizeof err), "trop long : parse (%s)", err);
    printf("trop long : %d pieces, %d m, %d objets ; %s\n", lvA.npc, LvTotalLen(&lvA), lvA.nob, err);
    CHECK(strstr(err, "trop long") != NULL, "trop long : message");
    CHECK(LvTotalLen(&lvA) <= LV_MAX_LEN, "trop long : longueur");
    char msg[256];
    CHECK(LvValidate(&lvA, msg, sizeof msg), "trop long : validation apres troncature (%s)", msg);
    LvBuildTrack(&lvA);
    CHECK(T.n <= MAX_SAMPLES && T.n == 1 + LV_START_LEN + LvTotalLen(&lvA) + LV_END_LEN, "trop long : T.n %d", T.n);
    CHECK(T.finishS == LvFinishS(&lvA), "trop long : finishS");
    RoundTrip(&lvA, "trop long");
    // beaucoup de tremplins / reprises / objets
    n = sprintf(big, "VITESSE-NIVEAU 1\npiste 600 0 20 20\n");
    for (int i = 0; i < 600; i++) n += sprintf(big + n, "boost %d 0\n", i);
    for (int i = 0; i < 40; i++) n += sprintf(big + n, "tremplin 20\npiste 20 0 20 20\n");
    for (int i = 0; i < 70; i++) n += sprintf(big + n, "reprise 40\n");
    CHECK(LvParse(&lvA, big, err, sizeof err), "limites : parse");
    CHECK(lvA.nob == LV_MAX_OBJS, "limites : nob %d", lvA.nob);
    int lips = 0, resp = 0;
    for (int i = 0; i < lvA.npc; i++) { lips += lvA.pc[i].type == PC_JUMP; resp += lvA.pc[i].type == PC_RESPAWN; }
    CHECK(lips == LV_MAX_LIPS && resp == LV_MAX_RESP, "limites : %d tremplins %d reprises", lips, resp);
    CHECK(LvValidate(&lvA, msg, sizeof msg), "limites : validation (%s)", msg);
    LvBuildTrack(&lvA);
    CHECK(T.nobj == LV_MAX_OBJS && T.nlip == LV_MAX_LIPS && T.nresp == LV_MAX_RESP, "limites : construction");
    // niveau construit à la main au-delà des limites (éditeur) : construction sûre, validation refuse
    memset(&lvA, 0, sizeof lvA); snprintf(lvA.name, LV_NAME, "Geant"); lvA.startSlope = 10; lvA.startW = 20;
    for (int i = 0; i < LV_MAX_PIECES; i++) LvAddP(&lvA, PC_ROLLERS, 800, 14, 7, 70, 0);
    CHECK(!LvValidate(&lvA, msg, sizeof msg), "geant : validation devrait echouer");
    printf("geant : %s\n", msg);
    LvBuildTrack(&lvA);
    CHECK(T.n <= MAX_SAMPLES && T.finishS == LvFinishS(&lvA), "geant : construction (n=%d)", T.n);
}

static void TestNumbers(void) {
    char o[32];
    long vals[] = { 0, 5, -5, 50, -50, 123, -123, 100, -100, 12345, 10, 1 };
    const char *exp[] = { "0", "0.05", "-0.05", "0.5", "-0.5", "1.23", "-1.23", "1", "-1", "123.45", "0.1", "0.01" };
    for (int i = 0; i < (int)(sizeof vals / sizeof vals[0]); i++) {
        LvFmtQ(o, vals[i]);
        CHECK(strcmp(o, exp[i]) == 0, "LvFmtQ(%ld) = %s", vals[i], o);
        long q; CHECK(LvReadQ(o, &q) && q == vals[i], "LvReadQ(%s)", o);
    }
    long q;
    CHECK(LvReadQ("1.005", &q) && q == 101, "arrondi 3e decimale");
    CHECK(LvReadQ("-.5", &q) && q == -50, ".5");
    CHECK(LvReadQ("7.", &q) && q == 700, "7.");
    CHECK(!LvReadQ("-", &q) && !LvReadQ(".", &q) && !LvReadQ("1.2.3", &q) && !LvReadQ("12abc", &q), "invalides");
    // quantification idempotente
    for (float v = -40; v < 50; v += 0.37f) {
        float a = LvQuant(v, 6, 40, 10), b = LvQuant(a, 6, 40, 10);
        CHECK(a == b && a >= 6 && a <= 40, "LvQuant(%g) %g %g", v, a, b);
    }
}

static void TestEdit(void) {
    LvNew(&lvA);
    int nob = lvA.nob, npc = lvA.npc;
    float s3 = LvPieceStart(&lvA, 3);
    LvPiece p; LvDefaultPiece(&p, PC_SEG);
    CHECK(LvInsertPiece(&lvA, 1, &p), "insertion");
    CHECK(lvA.npc == npc + 1 && LvPieceStart(&lvA, 4) == s3 + LvPieceLen(&p), "insertion : decalage");
    int on1 = 0; for (int i = 0; i < lvA.nob; i++) on1 += lvA.ob[i].piece == 1;
    CHECK(on1 == 0, "insertion : aucun objet sur la nouvelle piece");
    int k = LvAddObjAt(&lvA, LO_ROCK, LvPieceStart(&lvA, 1) + 33.33f, 4.44f);
    CHECK(k >= 0 && lvA.ob[k].piece == 1 && lvA.ob[k].ds == 33.3f && lvA.ob[k].x == 4.4f, "LvAddObjAt");
    CHECK(fabsf(LvObjS(&lvA, k) - (LvPieceStart(&lvA, 1) + 33.3f)) < 1e-3f, "LvObjS");
    CHECK(LvAddObjAt(&lvA, LO_PAD, 5, 0) == -1, "LvAddObjAt dans le depart");
    LvDeletePiece(&lvA, 1);
    CHECK(lvA.npc == npc && lvA.nob == nob, "suppression %d %d", lvA.npc, lvA.nob);
    Level ref; LvNew(&ref);
    CHECK(LvHash(&ref) == LvHash(&lvA), "insertion+suppression = identite");
    LvDeletePiece(&lvA, 0);
    for (int i = 0; i < lvA.nob; i++) CHECK(lvA.ob[i].piece >= 0 && lvA.ob[i].piece < lvA.npc, "objet orphelin");
    LvSetName(&lvA, "  \t\x01" "Abc\x7f  ");
    CHECK(strcmp(lvA.name, "Abc") == 0, "LvSetName \"%s\"", lvA.name);
    LvSetName(&lvA, "\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9");
    CHECK(strlen(lvA.name) == 46, "UTF-8 coupe proprement (%d)", (int)strlen(lvA.name));
}

static void TestFiles(void) {
    const char *dir = LvDir();
    printf("LvDir : %s\n", dir);
    CHECK(DirectoryExists(dir), "LvDir cree");
    const char *xdg = getenv("XDG_DATA_HOME");
    CHECK(xdg && strncmp(dir, xdg, strlen(xdg)) == 0, "LvDir sous XDG_DATA_HOME");
    Track1Level(&lvA);
    char path[1200]; snprintf(path, sizeof path, "%s/essai.vniv", dir);
    CHECK(LvSave(&lvA, path), "LvSave");
    CHECK(LvSave(&lvA, path), "LvSave (ecrasement)");
    char err[256];
    CHECK(LvLoad(&lvB, path, err, sizeof err), "LvLoad (%s)", err);
    CHECK(LvHash(&lvA) == LvHash(&lvB), "LvLoad : meme niveau");
    CHECK(!LvLoad(&lvB, "/nexiste/pas.vniv", err, sizeof err), "LvLoad absent");
    printf("fichier absent : %s\n", err);
}

int main(void) {
    const char *xdg = getenv("XDG_DATA_HOME");
    if (!xdg || !strstr(xdg, "tmp")) { printf("Lancer avec XDG_DATA_HOME vers un dossier temporaire (make test le fait)\n"); return 2; }
    SetTraceLogLevel(LOG_WARNING);
    TestNumbers();
    TestNew();
    TestTwisted();
    TestLimits();
    TestEdit();
    TestTrack1();
    TestFiles();
    printf("%d verifications, %d echec(s)\n", checks, fails);
    return fails ? 1 : 0;
}
