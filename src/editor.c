// ---------------------------------------------------------------- Éditeur de niveau
// CONTRAT avec l'intégration (app.c, game.c) : signatures ci-dessous à garder.
// L'éditeur travaille sur curLevel (level.c). Il gère lui-même son entrée clavier/souris et son rendu complet
// (3D + interface) quand state == ST_EDITOR. Annuler/rétablir : Ctrl+Z / Ctrl+Y (et Ctrl+Maj+Z).
//   EditorOpen()              ouvre l'éditeur sur curLevel / curLevelPath (historique remis à zéro)
//   EditorUpdate(dt)          entrée + caméra (avant BeginDrawing)
//   EditorDraw()              rendu complet : ciel, 3D, interface (entre BeginDrawing et EndDrawing)
//   EditorStartTest(fromSel)  lance un test (F5 / Maj+F5) : editorTesting = true, state = ST_COUNT ou ST_RUN
//   EditorReturnFromTest()    retour dans l'éditeur, dans l'état exact d'avant le test
//   EditorDebugShots(dir)     debug (VITESSE_EDITORSHOT) : actions simulées + captures PNG dans dir
// Interface : mode immédiat en deux passes. EdUI() est appelée une fois dans EditorUpdate (edPassDraw = false :
// les widgets lisent la souris et agissent) et une fois dans EditorDraw (edPassDraw = true : ils se dessinent).
static bool editorTesting = false;   // vrai pendant un test lancé depuis l'éditeur (Échap ou l'arrivée y ramènent)

// ---------------------------------------------------------------- état
#define ED_HIST 256
typedef struct { Level lv; int sel; unsigned int id; } EdSnap;
static EdSnap edHist[ED_HIST];        // historique (annuler / rétablir) : copies entières du niveau
static int edHistN = 0, edHistPos = 0;
static unsigned int edNextId = 1, edSavedId = 0;
static int edMergeKey = 0; static double edMergeT = 0;

enum { ED_SELECT, ED_PAD, ED_ROCK, ED_TREE };
static int edSel = -1, edParam = 0, edTool = ED_SELECT;   // edSel = -1 : le départ
static bool edDirty = false; static double edBuiltT = 0;  // piste à reconstruire
static float edStarts[LV_MAX_PIECES + 1];                 // début de chaque pièce (s), edStarts[npc] = arrivée

// caméra orbitale : valeurs courantes et visées (transition douce)
static Vector3 edTgt, edTgtG; static float edYaw, edYawG, edPitch, edPitchG, edDist, edDistG;
static Matrix edView, edProj;

// presse-papiers (une pièce et ses objets)
static LvPiece edClipPc; static LvObj edClipOb[LV_MAX_OBJS]; static int edClipN = 0; static bool edHasClip = false;

// interaction
enum { DR_NONE, DR_RIGHT, DR_ORBIT, DR_PAN, DR_PARAM, DR_OBJ };
static int edDrag = DR_NONE, edPanBtn = 0, edDragParam = 0, edDragObj = -1, edDragTObj = -1;
static Vector2 edDragStart; static double edDragT0; static float edDragVal0; static bool edDragMoved = false;
static int edHoverObj = -1, edHoverPiece = -3;
static bool edPickOk = false; static float edPickS = 0, edPickX = 0;
static bool edNaming = false, edNameFresh = false; static char edNameBak[LV_NAME];   // fresh : le nom est « tout sélectionné »
static bool edConfirm = false, edHelpOpen = false;
static float edIgnoreT = 0;                       // ignore Échap juste après l'ouverture / le retour de test
static float edFrScroll = 0, edFrScrollG = 0; static int edFrSelSeen = -999;
static bool edPassDraw = false, edClickUsed = false, edOnUI = false, edInModal = false;
static Vector2 edM;
static bool edFakeMouse = false; static Vector2 edFakeM;   // souris simulée (captures de debug)
static double edRepT = 0; static int edRepId = 0;
static int edCursor = MOUSE_CURSOR_DEFAULT, edWantCursor = MOUSE_CURSOR_DEFAULT;

static const LvPieceInfo ED_START = { "Départ", 2, { "pente", "largeur" }, { -30, 6 }, { 45, 40 }, { 1, 1 }, { 10, 24 } };
static const char *ED_SHORT[PC_COUNT] = { "Piste", "Tremp.", "Vide", "Bosses", "Repr." };
static const char *ED_DESC[PC_COUNT] = {
    "Ligne droite ou virage. La pente et la largeur évoluent doucement jusqu'aux valeurs indiquées (valeurs de fin de pièce).",
    "Cassure nette de la pente : la piste repart avec cet angle. Après une pente douce, un angle fort fait décoller. Négatif : la piste remonte (kicker).",
    "Trou sans sol. La pente du vide règle la hauteur de l'autre bord : plus elle est forte, plus la réception est basse.",
    "Vagues autour d'une pente moyenne. Amplitude : creux des vagues ; onde : distance entre deux bosses.",
    "Point de reprise : après une chute, on repart d'ici avec cette vitesse.",
};
static const char *ED_THEMES[NUM_THEMES] = { "Neige", "Canyon", "Ciel", "Néon" };

static void EditorStartTest(bool fromSelection);

// ---------------------------------------------------------------- utilitaires
static bool EdCtrl(void) { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL); }
static bool EdShift(void) { return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT); }
static bool EdAlt(void) { return IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT); }
static bool EdKP(int k) { return IsKeyPressed(k); }
static bool EdKPR(int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); }
static Color EdPieceColor(int type) {
    switch (type) {
    case PC_SEG: return (Color){ 64, 118, 206, 255 };
    case PC_JUMP: return (Color){ 240, 128, 28, 255 };
    case PC_GAP: return (Color){ 168, 48, 72, 255 };
    case PC_ROLLERS: return (Color){ 60, 158, 88, 255 };
    case PC_RESPAWN: return (Color){ 150, 86, 210, 255 };
    default: return (Color){ 130, 140, 160, 255 };
    }
}
static Color EdObjColor(int type) {
    return type == LO_PAD ? (Color){ 0, 210, 255, 255 } : type == LO_ROCK ? (Color){ 170, 150, 140, 255 } : (Color){ 40, 190, 90, 255 };
}
static const Color ED_SELC = { 255, 196, 40, 255 };
static const Color ED_ACCENT = { 255, 122, 24, 255 };
static const Color ED_TXT2 = { 175, 188, 214, 255 };

static void EdRect(Rectangle r, float rad, Color c) {
    float m = fminf(r.width, r.height);
    DrawRectangleRounded(r, m > 0 ? Clamp(2 * rad / m, 0, 1) : 0, 6, c);
}
static void EdRectLines(Rectangle r, float rad, float th, Color c) {
    float m = fminf(r.width, r.height);
    DrawRectangleRoundedLinesEx(r, m > 0 ? Clamp(2 * rad / m, 0, 1) : 0, 6, th, c);
}
// texte raccourci pour tenir dans maxw (coupe proprement l'UTF-8)
static const char *EdFit(const char *t, int size, float maxw) {
    static char buf[4][256]; static int bi = 0;
    if (MeasureTextF(t, size) <= maxw) return t;
    char *b = buf[bi++ & 3];
    snprintf(b, 256, "%s", t);
    int n = (int)strlen(b);
    while (n > 0) {
        n--;
        while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80) n--;
        b[n] = 0;
        if (n > 250) continue;
        b[n] = '.'; b[n + 1] = '.'; b[n + 2] = 0;
        if (MeasureTextF(b, size) <= maxw) return b;
        b[n] = 0;
    }
    return "";
}
// texte sur plusieurs lignes, sans dépasser `bottom` ; renvoie le y suivant
static float EdWrap(const char *t, float x, float y, int size, float maxw, float bottom, Color c) {
    char line[300] = "", buf[600]; snprintf(buf, sizeof buf, "%s", t);
    for (char *w = strtok(buf, " "); w; w = strtok(NULL, " ")) {
        char test[300]; snprintf(test, sizeof test, "%s%s%s", line, line[0] ? " " : "", w);
        if (line[0] && MeasureTextF(test, size) > maxw) {
            if (y + size > bottom) return y;
            DrawTextF(line, (int)x, (int)y, size, c); y += size + 4;
            snprintf(line, sizeof line, "%s", w);
        } else snprintf(line, sizeof line, "%s", test);
    }
    if (line[0] && y + size <= bottom) { DrawTextF(line, (int)x, (int)y, size, c); y += size + 4; }
    return y;
}
// touche (DrawKey) ; jetons spéciaux HAUT BAS GAUCHE DROITE : flèches dessinées
static int EdKey1(const char *tok, int x, int y, int h, bool draw) {
    int ar = !strcmp(tok, "HAUT") ? 1 : !strcmp(tok, "BAS") ? 2 : !strcmp(tok, "GAUCHE") ? 3 : !strcmp(tok, "DROITE") ? 4 : 0;
    if (!ar) return draw ? DrawKey(tok, x, y, h) : (int)fmaxf(h, MeasureTextF(tok, h * 52 / 100) + h * 6 / 10);
    if (draw) {
        DrawKey(" ", x, y, h);
        Vector2 c = { x + h * 0.5f, y + h * 0.5f - 1 }; float r = h * 0.2f;
        Vector2 a, b, d;
        if (ar == 1) { a = (Vector2){ c.x, c.y - r }; b = (Vector2){ c.x - r, c.y + r * 0.7f }; d = (Vector2){ c.x + r, c.y + r * 0.7f }; }
        else if (ar == 2) { a = (Vector2){ c.x, c.y + r }; b = (Vector2){ c.x + r, c.y - r * 0.7f }; d = (Vector2){ c.x - r, c.y - r * 0.7f }; }
        else if (ar == 3) { a = (Vector2){ c.x - r, c.y }; b = (Vector2){ c.x + r * 0.7f, c.y + r }; d = (Vector2){ c.x + r * 0.7f, c.y - r }; }
        else { a = (Vector2){ c.x + r, c.y }; b = (Vector2){ c.x - r * 0.7f, c.y - r }; d = (Vector2){ c.x - r * 0.7f, c.y + r }; }
        Color k = { 28, 32, 44, 255 };
        DrawTriangle(a, b, d, k); DrawTriangle(a, d, b, k);
    }
    return h;
}
// suite de touches : "Ctrl + Z", "HAUT BAS", "Maj + F5" ; renvoie la largeur
static int EdKeys(const char *seq, int x, int y, int h, bool draw) {
    char buf[64]; snprintf(buf, sizeof buf, "%s", seq);
    int cx = x;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "+") || !strcmp(tok, "/")) {
            int fs = h * 55 / 100;
            if (draw) DrawTextF(tok, cx + 1, y + (h - fs) / 2, fs, (Color){ 220, 230, 250, 255 });
            cx += MeasureTextF(tok, fs) + 4;
        } else cx += EdKey1(tok, cx, y, h, draw) + 3;
    }
    return cx - x - 3;
}

// ---------------------------------------------------------------- géométrie du niveau
static void EdComputeStarts(void) {
    for (int i = 0; i <= curLevel.npc; i++) edStarts[i] = LvPieceStart(&curLevel, i);
}
static float EdS0(int k) { return k < 0 ? 0 : edStarts[k < curLevel.npc ? k : curLevel.npc]; }
static float EdS1(int k) { return k < 0 ? edStarts[0] : edStarts[k + 1 <= curLevel.npc ? k + 1 : curLevel.npc]; }
// pièce qui contient s : -1 départ, -2 arrivée
static int EdPieceAtS(float s) {
    if (s < edStarts[0]) return -1;
    int k = LvPieceAt(&curLevel, s);
    return k >= 0 ? k : -2;
}
// pente et largeur de la piste juste avant la pièce k
static void EdStateBefore(int k, float *slope, float *w) {
    *slope = curLevel.startSlope; *w = curLevel.startW;
    for (int i = 0; i < k && i < curLevel.npc; i++) {
        const LvPiece *p = &curLevel.pc[i];
        switch (p->type) {
        case PC_SEG: *slope = p->p[2]; *w = p->p[3]; break;
        case PC_JUMP: *slope = p->p[0]; break;
        case PC_GAP: *slope = p->p[2]; break;
        case PC_ROLLERS: *slope = p->p[1]; break;
        default: break;
        }
    }
}
static float EdNearestS(Vector3 p) {
    float best = 1e30f; int bi = 0;
    for (int i = 0; i < T.n; i += 2) {
        float dx = T.smp[i].px - p.x, dz = T.smp[i].pz - p.z, dy = (T.smp[i].h - p.y) * 0.3f;
        float d = dx * dx + dz * dz + dy * dy;
        if (d < best) { best = d; bi = i; }
    }
    return (float)bi;
}

// ---------------------------------------------------------------- historique
static bool EdModified(void) { return edHist[edHistPos].id != edSavedId; }
static void EdTouch(void) { EdComputeStarts(); edDirty = true; }
static void EdHistReset(void) {
    edHistN = 1; edHistPos = 0;
    edHist[0].lv = curLevel; edHist[0].sel = edSel; edHist[0].id = edNextId++;
    edSavedId = edHist[0].id; edMergeKey = 0;
}
// enregistre l'état courant ; key != 0 : les modifications de même clé à moins de 0,6 s ne font qu'une étape
static void EdCommit(int key) {
    double now = GetTime();
    if (key && key == edMergeKey && now - edMergeT < 0.6 && edHistPos == edHistN - 1 && edHistPos > 0) {
        edHist[edHistPos].lv = curLevel; edHist[edHistPos].sel = edSel; edHist[edHistPos].id = edNextId++;
    } else {
        if (edHistPos + 1 >= ED_HIST) { memmove(&edHist[0], &edHist[1], (ED_HIST - 1) * sizeof(EdSnap)); edHistPos--; }
        edHistPos++; edHistN = edHistPos + 1;
        edHist[edHistPos].lv = curLevel; edHist[edHistPos].sel = edSel; edHist[edHistPos].id = edNextId++;
    }
    edMergeKey = key; edMergeT = now;
    EdTouch();
}
static void EdClampSel(void) {
    if (edSel >= curLevel.npc) edSel = curLevel.npc - 1;
    if (edSel < -1) edSel = -1;
    int np = edSel < 0 ? ED_START.np : LV_PIECES[curLevel.pc[edSel].type].np;
    if (edParam >= np) edParam = np - 1;
    if (edParam < 0) edParam = 0;
}
static void EdRestore(int pos) {
    edHistPos = pos; curLevel = edHist[pos].lv; edSel = edHist[pos].sel;
    edMergeKey = 0; EdClampSel(); EdTouch();
}
static void EdUndo(void) {
    if (edHistPos <= 0) { Status("Rien à annuler"); return; }
    EdRestore(edHistPos - 1);
}
static void EdRedo(void) {
    if (edHistPos >= edHistN - 1) { Status("Rien à rétablir"); return; }
    EdRestore(edHistPos + 1);
}

// ---------------------------------------------------------------- reconstruction de la piste
static void EdRebuild(void) {
    curTrack = CUSTOM_TRACK; loadedTrack = -1;
    LoadTrack(CUSTOM_TRACK);
    edDirty = false; edBuiltT = GetTime(); edDragTObj = -1;
    EdComputeStarts();
}

// ---------------------------------------------------------------- caméra
static float EdWrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
static void EdApplyCam(void) {
    float cp = cosf(edPitch);
    cam.target = edTgt;
    cam.position = (Vector3){ edTgt.x - sinf(edYaw) * cp * edDist, edTgt.y + sinf(edPitch) * edDist, edTgt.z - cosf(edYaw) * cp * edDist };
    cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 55; cam.projection = CAMERA_PERSPECTIVE;
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    edView = MatrixLookAt(cam.position, cam.target, cam.up);
    edProj = MatrixPerspective(cam.fovy * DEG2RAD, (double)W / (Hh > 0 ? Hh : 1), rlGetCullDistanceNear(), rlGetCullDistanceFar());
}
// cadre la sélection (transition douce, ou immédiate si snap)
static void EdRebuild(void);
static void EdFocus(bool snap) {
    if (edDirty) EdRebuild();   // cadrer sur la piste à jour
    if (T.n < 3) return;
    float s0 = EdS0(edSel), s1 = EdS1(edSel);
    if (s1 - s0 < 1) { s0 -= 35; s1 += 55; }   // tremplin, reprise : un peu de contexte
    float mx = (float)(T.n - 2);
    s0 = Clamp(s0, 0, mx); s1 = Clamp(s1, 0, mx);
    float sm = (s0 + s1) * 0.5f;
    Vector3 a = TPosG(s0, 0, 0), b = TPosG(s1, 0, 0), m = TPosG(sm, 0, 0);
    edTgtG = Vector3Scale(Vector3Add(Vector3Add(a, b), Vector3Scale(m, 2)), 0.25f);
    float ext = fmaxf(Vector3Distance(a, b), 2 * fmaxf(Vector3Distance(a, m), Vector3Distance(b, m)));
    edDistG = Clamp(ext * 0.8f + 26, 40, 900);
    float yaw = S_at(sm).psi + 0.5f;
    edYawG = edYaw + EdWrapAngle(yaw - edYaw);
    edPitchG = 0.48f;
    if (snap) { edTgt = edTgtG; edDist = edDistG; edYaw = edYawG; edPitch = edPitchG; }
}
static void EdCamStep(float dt) {
    float k = 1 - expf(-dt * 8);
    edTgt = Vector3Lerp(edTgt, edTgtG, k);
    edDist += (edDistG - edDist) * k;
    edYaw += (edYawG - edYaw) * k;
    edPitch += (edPitchG - edPitch) * k;
    EdApplyCam();
}
// monde -> écran ; w : profondeur (faux si derrière la caméra)
static bool EdToScreen(Vector3 p, Vector2 *out, float *w) {
    Matrix V = edView, Pm = edProj;
    float vx = V.m0 * p.x + V.m4 * p.y + V.m8 * p.z + V.m12;
    float vy = V.m1 * p.x + V.m5 * p.y + V.m9 * p.z + V.m13;
    float vz = V.m2 * p.x + V.m6 * p.y + V.m10 * p.z + V.m14;
    float cx = Pm.m0 * vx + Pm.m4 * vy + Pm.m8 * vz + Pm.m12;
    float cy = Pm.m1 * vx + Pm.m5 * vy + Pm.m9 * vz + Pm.m13;
    float cw = Pm.m3 * vx + Pm.m7 * vy + Pm.m11 * vz + Pm.m15;
    if (cw < 0.1f) return false;
    out->x = (cx / cw + 1) * 0.5f * GetScreenWidth();
    out->y = (1 - cy / cw) * 0.5f * GetScreenHeight();
    if (w) *w = cw;
    return true;
}
static bool EdBary(Vector2 p, Vector2 a, Vector2 b, Vector2 c, float *u, float *v) {
    float d = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (fabsf(d) < 1e-6f) return false;
    float px = p.x - a.x, py = p.y - a.y;
    *u = (px * (c.y - a.y) - (c.x - a.x) * py) / d;
    *v = ((b.x - a.x) * py - px * (b.y - a.y)) / d;
    return *u >= -0.001f && *v >= -0.001f && *u + *v <= 1.002f;
}
// point de la piste sous la souris : quadrilatères échantillon par échantillon, le plus proche de la caméra
static bool EdPick(Vector2 m, float *outS, float *outX) {
    if (T.n < 3) return false;
    float best = 1e30f; bool hit = false;
    Vector2 pl = { 0 }, pr = { 0 }; float wl = 0, wr = 0; bool okPrev = false;
    for (int i = 0; i < T.n - 1; i++) {
        const Sample *sm = &T.smp[i];
        float hw = sm->w * 0.5f + 1.0f;
        Vector2 l, r; float lw, rw;
        bool ok = EdToScreen(SPt(sm, -hw, 0), &l, &lw) & EdToScreen(SPt(sm, hw, 0), &r, &rw);
        if (ok && okPrev) {
            // quad (i-1) : A0 = prev gauche, A1 = prev droite, B1 = cur droite, B0 = cur gauche
            float minx = fminf(fminf(pl.x, pr.x), fminf(l.x, r.x)), maxx = fmaxf(fmaxf(pl.x, pr.x), fmaxf(l.x, r.x));
            float miny = fminf(fminf(pl.y, pr.y), fminf(l.y, r.y)), maxy = fmaxf(fmaxf(pl.y, pr.y), fmaxf(l.y, r.y));
            if (m.x >= minx && m.x <= maxx && m.y >= miny && m.y <= maxy) {
                float u, v, s = 0, xn = 0; bool in = false;
                if (EdBary(m, pl, pr, r, &u, &v)) { s = (i - 1) + v; xn = -1 + 2 * u + 2 * v; in = true; }
                else if (EdBary(m, pl, r, l, &u, &v)) { s = (i - 1) + u + v; xn = -1 + 2 * u; in = true; }
                float w = (wl + wr + lw + rw) * 0.25f;
                if (in && w < best) {
                    best = w; hit = true;
                    float h0 = T.smp[i - 1].w * 0.5f + 1, h1 = hw, f = s - (i - 1);
                    *outS = s; *outX = Clamp(xn, -1, 1) * (h0 + (h1 - h0) * f);
                }
            }
        }
        pl = l; pr = r; wl = lw; wr = rw; okPrev = ok;
    }
    return hit;
}
// position 3D (repère) d'un objet du niveau
static Vector3 EdObjPos(const LvObj *o, float up) {
    float s = EdS0(o->piece) + o->ds;
    return TPosG(Clamp(s, 0, T.n - 2), o->x, up);
}
static int EdObjUnderMouse(void) {
    int best = -1; float bd = 1e9f;
    float f = GetScreenHeight() / (2 * tanf(cam.fovy * 0.5f * DEG2RAD));
    for (int i = 0; i < curLevel.nob; i++) {
        const LvObj *o = &curLevel.ob[i];
        if (o->piece < 0 || o->piece >= curLevel.npc) continue;
        Vector2 sp; float w;
        if (!EdToScreen(EdObjPos(o, o->type == LO_TREE ? 2.5f : 0.6f), &sp, &w)) continue;
        float R = o->type == LO_PAD ? 2.8f : o->type == LO_TREE ? 2.8f : o->r * 1.3f + 0.4f;
        float rad = fmaxf(10, R * f / w);
        float dd = Vector2Distance(sp, edM);
        if (dd < rad && dd < bd) { bd = dd; best = i; }
    }
    return best;
}
static int EdFindTObj(const LvObj *o) {
    int type = o->type == LO_PAD ? OBJ_PAD : o->type == LO_ROCK ? OBJ_ROCK : OBJ_TREE;
    float s = EdS0(o->piece) + o->ds; int best = -1; float bd = 1.0f;
    for (int i = 0; i < T.nobj; i++) {
        if (T.obj[i].type != type) continue;
        float d = fabsf(T.obj[i].s - s) + fabsf(T.obj[i].x - o->x);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

// ---------------------------------------------------------------- actions sur le niveau
static void EdSelect(int k, bool focus) {
    if (k < -1) k = -1;
    if (k > curLevel.npc - 1) k = curLevel.npc - 1;
    if (k != edSel) edParam = 0;
    edSel = k; EdClampSel();
    if (focus) EdFocus(false);
}
static const LvPieceInfo *EdInfo(void) { return edSel < 0 ? &ED_START : &LV_PIECES[curLevel.pc[edSel].type]; }
static float *EdParamPtr(int k) {
    if (edSel < 0) return k == 0 ? &curLevel.startSlope : &curLevel.startW;
    return &curLevel.pc[edSel].p[k];
}
static void EdClampObjs(void) { for (int i = 0; i < curLevel.nob; i++) LvClampObj(&curLevel, &curLevel.ob[i]); }
static void EdSetParam(int k, float v) {
    const LvPieceInfo *in = EdInfo();
    if (k < 0 || k >= in->np) return;
    v = LvQuant(v, in->pmin[k], in->pmax[k], in->pstep[k]);
    float *p = EdParamPtr(k);
    if (*p == v) return;
    *p = v;
    EdClampObjs();
    EdCommit(1000 + (edSel + 1) * 8 + k);
}
static void EdStepParam(int k, int n) {
    const LvPieceInfo *in = EdInfo();
    if (k < 0 || k >= in->np) return;
    EdSetParam(k, *EdParamPtr(k) + n * in->pstep[k]);
}
// pièce par défaut, raccordée à la pente et à la largeur du point d'insertion
static LvPiece EdNewPiece(int type, int at) {
    LvPiece pc; LvDefaultPiece(&pc, type);
    float sl, w; EdStateBefore(at, &sl, &w);
    if (type == PC_SEG) { if (sl >= 4 && sl <= 35) pc.p[2] = sl; pc.p[3] = w; }
    if (type == PC_ROLLERS && sl >= 4 && sl <= 30) pc.p[1] = sl;
    return pc;
}
static void EdAdd(int type) {
    int at = edSel + 1;
    LvPiece pc = EdNewPiece(type, at);
    if (!LvInsertPiece(&curLevel, at, &pc)) { Status("Nombre maximum de pièces atteint"); return; }
    edSel = at; edParam = 0; EdCommit(0); EdFocus(false);
}
static const char *ED_PRESETS[5] = { "Saut complet", "Saut + vide", "Virage gauche", "Virage droite", "Slalom" };
static void EdPreset(int k) {
    int at = edSel + 1; float sl, w; EdStateBefore(at, &sl, &w);
    float slope = (sl >= 4 && sl <= 35) ? sl : 18;
    LvPiece ps[4]; int n = 0;
    struct { int rel, type; float ds, x, r; } ob[8]; int no = 0;
    #define EDP(t, a, b, c, d) do { LvPiece p_ = { t, { a, b, c, d, 0 } }; ps[n++] = p_; } while (0)
    switch (k) {
    case 0: EDP(PC_SEG, 40, 0, 6, w); EDP(PC_JUMP, 24, 0, 0, 0); EDP(PC_SEG, 140, 0, 22, w);
        ob[no].rel = 0; ob[no].type = LO_PAD; ob[no].ds = 15; ob[no].x = 0; ob[no].r = 0; no++; break;
    case 1: EDP(PC_SEG, 60, 0, 8, w); EDP(PC_JUMP, 22, 0, 0, 0); EDP(PC_GAP, 24, 20, 20, 0); EDP(PC_SEG, 120, 0, 18, w);
        ob[no].rel = 0; ob[no].type = LO_PAD; ob[no].ds = 25; ob[no].x = 0; ob[no].r = 0; no++; break;
    case 2: EDP(PC_SEG, 160, -70, slope, w); break;
    case 3: EDP(PC_SEG, 160, 70, slope, w); break;
    default:
        EDP(PC_SEG, 240, 0, slope, w);
        for (int i = 0; i < 6; i++) { ob[no].rel = 0; ob[no].type = LO_ROCK; ob[no].ds = 30 + i * 35.0f; ob[no].x = (i % 2 ? 1 : -1) * w * 0.18f; ob[no].r = 1.1f; no++; }
        break;
    }
    #undef EDP
    if (curLevel.npc + n > LV_MAX_PIECES) { Status("Nombre maximum de pièces atteint"); return; }
    for (int i = 0; i < n; i++) LvInsertPiece(&curLevel, at + i, &ps[i]);
    for (int i = 0; i < no && curLevel.nob < LV_MAX_OBJS; i++) {
        LvObj o = { ob[i].type, at + ob[i].rel, ob[i].ds, ob[i].x, ob[i].r };
        LvClampObj(&curLevel, &o); curLevel.ob[curLevel.nob++] = o;
    }
    edSel = at + n - 1; edParam = 0; EdCommit(0); EdFocus(false);
}
static void EdSetType(int type) {
    if (edSel < 0) return;
    LvPiece *pc = &curLevel.pc[edSel];
    if (pc->type == type) return;
    int len = LvPieceLen(pc);
    LvPiece np = EdNewPiece(type, edSel);
    if (len > 0 && LvPieceLen(&np) > 0) np.p[0] = len;
    LvClampPiece(&np);
    *pc = np; edParam = 0;
    EdClampObjs(); EdCommit(0);
}
static void EdDeleteSel(void) {
    if (edSel < 0) { Status("Le départ ne se supprime pas"); return; }
    LvDeletePiece(&curLevel, edSel);
    if (edSel >= curLevel.npc) edSel = curLevel.npc - 1;
    EdClampSel(); EdCommit(0);
}
static void EdCopy(void) {
    if (edSel < 0) return;
    edClipPc = curLevel.pc[edSel]; edClipN = 0;
    for (int i = 0; i < curLevel.nob; i++) if (curLevel.ob[i].piece == edSel) { edClipOb[edClipN] = curLevel.ob[i]; edClipOb[edClipN++].piece = 0; }
    edHasClip = true;
    Status(TextFormat("Pièce copiée (%s%s)", LV_PIECES[edClipPc.type].name, edClipN ? TextFormat(", %d objet%s", edClipN, edClipN > 1 ? "s" : "") : ""));
}
static void EdPasteData(const LvPiece *pc, const LvObj *ob, int n) {
    int at = edSel + 1;
    if (!LvInsertPiece(&curLevel, at, pc)) { Status("Nombre maximum de pièces atteint"); return; }
    for (int i = 0; i < n && curLevel.nob < LV_MAX_OBJS; i++) { LvObj o = ob[i]; o.piece = at; curLevel.ob[curLevel.nob++] = o; }
    edSel = at; EdClampSel(); EdCommit(0); EdFocus(false);
}
static void EdPaste(void) {
    if (!edHasClip) { Status("Presse-papiers vide : Ctrl+C sur une pièce d'abord"); return; }
    EdPasteData(&edClipPc, edClipOb, edClipN);
}
static void EdDuplicate(void) {
    if (edSel < 0) return;
    static LvObj tmp[LV_MAX_OBJS]; int n = 0;
    for (int i = 0; i < curLevel.nob; i++) if (curLevel.ob[i].piece == edSel) tmp[n++] = curLevel.ob[i];
    LvPiece pc = curLevel.pc[edSel];
    EdPasteData(&pc, tmp, n);
}
static void EdMove(int dir) {
    int a = edSel, b = edSel + dir;
    if (a < 0 || b < 0 || b >= curLevel.npc) return;
    LvPiece t = curLevel.pc[a]; curLevel.pc[a] = curLevel.pc[b]; curLevel.pc[b] = t;
    for (int i = 0; i < curLevel.nob; i++) {
        if (curLevel.ob[i].piece == a) curLevel.ob[i].piece = b;
        else if (curLevel.ob[i].piece == b) curLevel.ob[i].piece = a;
    }
    edSel = b; EdCommit(0);
}
static void EdPlaceObj(int type, float s, float x) {
    int k = EdPieceAtS(s);
    if (k < 0) { Status("Les objets se posent sur les pièces, pas sur le départ ni l'arrivée"); return; }
    if ((int)s < T.n && T.smp[(int)s].kind == K_VOID) { Status("Pas d'objet au-dessus du vide"); return; }
    float hw = HW(s) - 0.6f;
    x = Clamp(x, -hw, hw);
    int i = LvAddObjAt(&curLevel, type, s, x);
    if (i < 0) { Status(TextFormat("Impossible de poser l'objet (maximum %d)", LV_MAX_OBJS)); return; }
    if (type == LO_ROCK) curLevel.ob[i].r = 1.1f;
    EdCommit(0);
}
static void EdDeleteObj(int i) {
    if (i < 0 || i >= curLevel.nob) return;
    LvDeleteObj(&curLevel, i);
    edHoverObj = -1; EdCommit(0);
}
static void EdSlug(const char *name, char *out, int cap) {
    static const char *lat = "aaaaaaaceeeeiiiidnooooo-ouuuuyty";   // U+00E0..U+00FF (et majuscules U+00C0..U+00DF)
    int n = 0; bool dash = false;
    for (const unsigned char *c = (const unsigned char *)name; *c && n < cap - 2; c++) {
        char ch = 0;
        if ((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9')) ch = (char)*c;
        else if (*c >= 'A' && *c <= 'Z') ch = (char)(*c + 32);
        else if (*c == 0xC3 && c[1] >= 0x80 && c[1] <= 0xBF) { ch = lat[(c[1] - 0x80) & 31]; c++; }
        else if (*c >= 0x80) { while ((c[1] & 0xC0) == 0x80) c++; }
        if (ch && ch != '-') { if (dash && n > 0) out[n++] = '-'; out[n++] = ch; dash = false; }
        else dash = true;
    }
    out[n] = 0;
    if (!n) snprintf(out, cap, "niveau");
}
static bool EdSave(void) {
    char path[sizeof curLevelPath];
    if (curLevelPath[0]) snprintf(path, sizeof path, "%s", curLevelPath);
    else {
        char slug[64]; EdSlug(curLevel.name, slug, sizeof slug);
        snprintf(path, sizeof path, "%s/%s.vniv", LvDir(), slug);
        for (int k = 2; FileExists(path) && k < 10000; k++) snprintf(path, sizeof path, "%s/%s-%d.vniv", LvDir(), slug, k);
    }
    if (strlen(path) >= sizeof curLevelPath - 1 || !LvSave(&curLevel, path)) { Status(TextFormat("Impossible d'enregistrer : %s", path)); return false; }
    snprintf(curLevelPath, sizeof curLevelPath, "%s", path);
    edSavedId = edHist[edHistPos].id;
    char msg[160]; msg[0] = 0;
    if (!LvValidate(&curLevel, msg, sizeof msg) && msg[0]) Status(TextFormat("Enregistré (%s) - attention : %s", GetFileName(path), msg));
    else Status(TextFormat("Niveau enregistré : %s", GetFileName(path)));
    return true;
}
static void EdExportText(void) {
    static char buf[LV_TEXT_MAX];
    int n = LvSerialize(&curLevel, buf, sizeof buf);
    if (n < 0) { Status("Niveau trop gros pour être copié"); return; }
    SetClipboardText(buf);
    Status("Niveau copié dans le presse-papiers (texte)");
}
static void EdDoQuit(void) {
    edConfirm = false; edNaming = false; edDrag = DR_NONE;
    float fd = TH->fogDen; SetShaderValue(fogShader, locFogDensity, &fd, SHADER_UNIFORM_FLOAT);
    if (edCursor != MOUSE_CURSOR_DEFAULT) { SetMouseCursor(MOUSE_CURSOR_DEFAULT); edCursor = MOUSE_CURSOR_DEFAULT; }
    state = ST_LEVELS; menuTime = 0;
}
static void EdRequestQuit(void) { if (EdModified()) edConfirm = true; else EdDoQuit(); }
static void EdNameStart(void) {
    if (edNaming) return;
    edNaming = true; edNameFresh = true; snprintf(edNameBak, sizeof edNameBak, "%s", curLevel.name);
    while (GetCharPressed() > 0) {}
}
static void EdNameEnd(bool keep) {
    if (!edNaming) return;
    edNaming = false;
    if (!keep) { snprintf(curLevel.name, LV_NAME, "%s", edNameBak); return; }
    char nm[LV_NAME]; snprintf(nm, sizeof nm, "%s", curLevel.name);
    LvSetName(&curLevel, nm);
    if (strcmp(curLevel.name, edNameBak)) EdCommit(0);
    edIgnoreT = 0.15f;
}

// ---------------------------------------------------------------- mise en page
typedef struct { Rectangle top, left, right, frieze, help; int W, H; } EdLayout;
static EdLayout EdLay(void) {
    EdLayout L; L.W = GetScreenWidth(); L.H = GetScreenHeight();
    float m = 8, topH = 44, helpH = 26, frH = 74;
    float rw = L.W >= 1500 ? 320 : L.W >= 1100 ? 300 : 250, lw = L.W >= 1500 ? 210 : 186;
    L.top = (Rectangle){ m, m, L.W - 2 * m, topH };
    L.help = (Rectangle){ 0, L.H - helpH, (float)L.W, helpH };
    L.frieze = (Rectangle){ m, L.H - helpH - m - frH, L.W - 2 * m, frH };
    float y0 = m + topH + m, y1 = L.frieze.y - m;
    L.left = (Rectangle){ m, y0, lw, y1 - y0 };
    L.right = (Rectangle){ L.W - m - rw, y0, rw, y1 - y0 };
    return L;
}
static bool EdMouseOnUI(void) {
    if (edConfirm || edHelpOpen) return true;
    EdLayout L = EdLay();
    Rectangle rs[5] = { L.top, L.left, L.right, L.frieze, L.help };
    for (int i = 0; i < 5; i++) if (CheckCollisionPointRec(edM, rs[i])) return true;
    return false;
}

// ---------------------------------------------------------------- widgets (deux passes)
static bool EdHot(Rectangle r) {
    if ((edConfirm || edHelpOpen) && !edInModal) return false;
    if (edDrag != DR_NONE) return false;
    return CheckCollisionPointRec(edM, r);
}
static bool EdPressed(Rectangle r) {
    if (edPassDraw || edClickUsed || !EdHot(r) || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    edClickUsed = true; return true;
}
static void EdPanelBg(Rectangle r) { if (edPassDraw) EdRect(r, 10, (Color){ 10, 14, 26, 205 }); }
// bouton : chip (couleur, alpha 0 = aucune), touche optionnelle à droite ; texte centré si pas de touche
static bool EdBtn(Rectangle r, const char *label, const char *key, bool on, Color chip, int fs) {
    if (!edPassDraw) return EdPressed(r);
    bool hot = EdHot(r);
    Color bg = on ? ED_ACCENT : hot ? (Color){ 54, 64, 94, 240 } : (Color){ 28, 34, 54, 230 };
    EdRect(r, 6, bg);
    float tx = r.x + 8, maxw = r.width - 16;
    if (chip.a) { EdRect((Rectangle){ r.x + 6, r.y + 5, 6, r.height - 10 }, 2, chip); tx += 10; maxw -= 10; }
    int kh = (int)fminf(r.height - 8, 22), kw = 0;
    if (key) {
        kw = EdKeys(key, 0, 0, kh, false);
        if (kw < maxw * 0.55f) { EdKeys(key, (int)(r.x + r.width - kw - 6), (int)(r.y + (r.height - kh) / 2 - 1), kh, true); maxw -= kw + 6; }
        else key = NULL;
    }
    const char *t = EdFit(label, fs, maxw);
    int ty = (int)(r.y + (r.height - fs) / 2);
    if (!key && !chip.a) DrawTextF(t, (int)(r.x + (r.width - MeasureTextF(t, fs)) / 2), ty, fs, WHITE);
    else DrawTextF(t, (int)tx, ty, fs, WHITE);
    return false;
}
// bouton à répétition (maintenu)
static bool EdRepBtn(Rectangle r, int id, const char *label) {
    if (edPassDraw) {
        bool hot = EdHot(r) || (edRepId == id && IsMouseButtonDown(MOUSE_BUTTON_LEFT));
        EdRect(r, 5, hot ? (Color){ 64, 76, 110, 245 } : (Color){ 34, 42, 66, 235 });
        DrawTextF(label, (int)(r.x + (r.width - MeasureTextF(label, 20)) / 2), (int)(r.y + (r.height - 20) / 2), 20, WHITE);
        return false;
    }
    double now = GetTime();
    if (EdPressed(r)) { edRepId = id; edRepT = now + 0.4; return true; }
    if (edRepId == id) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { edRepId = 0; return false; }
        if (CheckCollisionPointRec(edM, r) && now >= edRepT) { edRepT = now + 0.06; return true; }
    }
    return false;
}

// ---------------------------------------------------------------- barre du haut
static void EdTopBar(Rectangle r) {
    EdPanelBg(r);
    float y = r.y + 6, h = r.height - 12, g = 6;
    float xr = r.x + r.width - 8;
    Rectangle bHelp = { xr - 34, y, 34, h }; xr -= 34 + g;
    Rectangle bQuit = { xr - 122, y, 122, h }; xr -= 122 + g;
    Rectangle bSave = { xr - 172, y, 172, h }; xr -= 172 + g;
    Rectangle bTest = { xr - 104, y, 104, h }; xr -= 104 + 12;
    float x = r.x + 8;
    float wMod = 86, wTheme = 132, wSusp = 140, wStart = 160;
    bool showStart = true;
    float nameW = xr - x - (wMod + wTheme + wSusp + wStart + 4 * g);
    if (nameW < 150) { showStart = false; nameW += wStart + g; }
    nameW = Clamp(nameW, 100, 340);
    Rectangle bName = { x, y, nameW, h }; x += nameW + g;
    Rectangle rMod = { x, y, wMod, h }; x += wMod + g;
    Rectangle bTheme = { x, y, wTheme, h }; x += wTheme + g;
    Rectangle bSusp = { x, y, wSusp, h }; x += wSusp + g;
    Rectangle bStart = { x, y, wStart, h };
    int fs = 16;
    if (!edPassDraw) {
        if (edNaming && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(edM, bName)) EdNameEnd(true);
        if (EdPressed(bName)) { if (edNaming) edNameFresh = false; else EdNameStart(); }
        if (EdPressed(bTheme)) { curLevel.theme = (curLevel.theme + 1) % NUM_THEMES; EdCommit(0); }
        if (EdPressed(bSusp)) { curLevel.floating = !curLevel.floating; EdCommit(0); }
        if (showStart && EdPressed(bStart)) EdSelect(-1, true);
        if (EdPressed(bTest)) EditorStartTest(false);
        if (EdPressed(bSave)) EdSave();
        if (EdPressed(bQuit)) EdRequestQuit();
        if (EdPressed(bHelp)) edHelpOpen = true;
        return;
    }
    // nom
    bool hot = EdHot(bName);
    EdRect(bName, 6, edNaming ? (Color){ 6, 8, 16, 250 } : hot ? (Color){ 40, 48, 74, 240 } : (Color){ 20, 26, 44, 230 });
    if (edNaming) EdRectLines(bName, 6, 2, ED_ACCENT);
    int nfs = 20, tw = MeasureTextF(curLevel.name, nfs);
    float avail = bName.width - 18;
    if (edNaming) {
        BeginScissorMode((int)bName.x + 4, (int)bName.y, (int)bName.width - 8, (int)bName.height);
        float off = tw + 4 > avail ? tw + 4 - avail : 0;
        if (edNameFresh && tw > 0) DrawRectangle((int)(bName.x + 8 - off), (int)bName.y + 6, tw + 2, (int)h - 12, (Color){ 50, 110, 220, 220 });
        DrawTextF(curLevel.name, (int)(bName.x + 9 - off), (int)(bName.y + (h - nfs) / 2), nfs, WHITE);
        if (fmodf((float)GetTime(), 1.0f) < 0.6f) DrawRectangle((int)(bName.x + 10 - off + tw), (int)(bName.y + 6), 2, (int)h - 12, ED_ACCENT);
        EndScissorMode();
    } else DrawTextF(EdFit(curLevel.name, nfs, avail), (int)bName.x + 9, (int)(bName.y + (h - nfs) / 2), nfs, WHITE);
    // modifié / enregistré
    if (EdModified()) {
        DrawCircle((int)rMod.x + 8, (int)(rMod.y + h / 2), 5, ED_ACCENT);
        DrawTextF("modifié", (int)rMod.x + 18, (int)(rMod.y + (h - 16) / 2), 16, (Color){ 255, 190, 120, 255 });
    } else DrawTextF(curLevelPath[0] ? "enregistré" : "nouveau", (int)rMod.x + 4, (int)(rMod.y + (h - 16) / 2), 16, ED_TXT2);
    EdBtn(bTheme, TextFormat("Thème : %s", ED_THEMES[curLevel.theme % NUM_THEMES]), NULL, false, (Color){ 0 }, fs);
    EdBtn(bSusp, TextFormat("Suspendu : %s", curLevel.floating ? "oui" : "non"), NULL, false, (Color){ 0 }, fs);
    if (showStart) EdBtn(bStart, TextFormat("Départ %d° · %d m", (int)lroundf(curLevel.startSlope), (int)lroundf(curLevel.startW)), NULL, edSel < 0, (Color){ 0 }, fs);
    EdBtn(bTest, "Tester", "F5", false, (Color){ 0 }, fs);
    EdBtn(bSave, "Enregistrer", "Ctrl+S", false, (Color){ 0 }, fs);
    EdBtn(bQuit, "Quitter", "Échap", false, (Color){ 0 }, fs);
    EdBtn(bHelp, "?", NULL, edHelpOpen, (Color){ 0 }, 20);
}

// ---------------------------------------------------------------- panneau gauche : ajouter, préréglages, objets
static void EdHeader(const char *t, const char *sub, float x, float y, float w) {
    if (!edPassDraw) return;
    DrawTextF(t, (int)x, (int)y, 16, (Color){ 255, 200, 80, 255 });
    if (sub) DrawTextF(EdFit(sub, 12, w - MeasureTextF(t, 16) - 8), (int)x + MeasureTextF(t, 16) + 8, (int)y + 4, 12, ED_TXT2);
}
static void EdLeftPanel(Rectangle r) {
    EdPanelBg(r);
    float x = r.x + 10, w = r.width - 20, y = r.y + 10;
    float hh = 24, gap = 4;
    float bh = Clamp((r.height - 20 - 3 * hh - 2 * 8 - 14 * gap) / 14, 18, 30);
    int fs = bh >= 24 ? 16 : 14;
    static const char *keys[10] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" };
    EdHeader("AJOUTER", "à la suite", x, y, w); y += hh;
    for (int t = 0; t < PC_COUNT; t++) {
        if (EdBtn((Rectangle){ x, y, w, bh }, LV_PIECES[t].name, keys[t], false, EdPieceColor(t), fs)) EdAdd(t);
        y += bh + gap;
    }
    y += 8;
    EdHeader("PRÉRÉGLAGES", NULL, x, y, w); y += hh;
    for (int k = 0; k < 5; k++) {
        if (EdBtn((Rectangle){ x, y, w, bh }, ED_PRESETS[k], keys[5 + k], false, (Color){ 0 }, fs)) EdPreset(k);
        y += bh + gap;
    }
    y += 8;
    EdHeader("OBJETS", "clic sur la piste", x, y, w); y += hh;
    static const char *tn[4] = { "Sélection", "Boost", "Rocher", "Sapin" }, *tk[4] = { "V", "B", "R", "A" };
    for (int t = 0; t < 4; t++) {
        Color chip = t == 0 ? (Color){ 0 } : EdObjColor(t - 1);
        if (EdBtn((Rectangle){ x, y, w, bh }, tn[t], tk[t], edTool == t, chip, fs)) edTool = t;
        y += bh + gap;
    }
}

// ---------------------------------------------------------------- panneau droit : la pièce sélectionnée
static const char *EdUnit(const char *pn) {
    if (strstr(pn, "longueur") || strstr(pn, "largeur") || strstr(pn, "onde")) return "m";
    if (strstr(pn, "vitesse")) return "m/s";
    return "°";
}
static const char *EdValStr(const char *pn, float v) {
    const char *u = EdUnit(pn); int iv = (int)lroundf(v);
    if (!strcmp(pn, "virage")) return TextFormat("%d°", abs(iv));
    if (!strcmp(u, "m")) return TextFormat("%d m", iv);
    if (!strcmp(u, "m/s")) return TextFormat("%d m/s", iv);
    return TextFormat("%d°", iv);
}
static const char *EdHint(const char *pn, float v) {
    if (!strcmp(pn, "virage")) return v > 0 ? "à droite" : v < 0 ? "à gauche" : "tout droit";
    if (strstr(pn, "pente") || !strcmp(pn, "angle")) return v < 0 ? "monte" : v == 0 ? "plat" : "descend";
    if (!strcmp(pn, "vitesse")) return TextFormat("%d km/h", (int)lroundf(v * 3.6f));
    return "";
}
static void EdParamRow(Rectangle row, int k) {
    const LvPieceInfo *in = EdInfo();
    float v = *EdParamPtr(k); const char *pn = in->pname[k];
    Rectangle bm = { row.x + 4, row.y + 21, 30, 24 }, bp = { row.x + row.width - 34, row.y + 21, 30, 24 };
    Rectangle bv = { bm.x + 34, row.y + 21, bp.x - 4 - (bm.x + 34), 24 };
    int id = 10 + k * 2;
    int mult = EdShift() ? 10 : 1;
    if (!edPassDraw) {
        bool hotRow = EdHot(row);
        if (EdRepBtn(bm, id, "-")) { edParam = k; EdStepParam(k, -mult); }
        if (EdRepBtn(bp, id + 1, "+")) { edParam = k; EdStepParam(k, mult); }
        if (EdHot(bv)) edWantCursor = MOUSE_CURSOR_RESIZE_EW;
        if (EdPressed(bv)) { edParam = k; edDrag = DR_PARAM; edDragParam = k; edDragStart = edM; edDragVal0 = v; }
        else if (EdPressed(row)) edParam = k;
        float wh = GetMouseWheelMove();
        if (hotRow && wh != 0) { edParam = k; EdStepParam(k, (wh > 0 ? 1 : -1) * mult); }
        return;
    }
    bool sel = k == edParam;
    if (sel) { EdRect(row, 6, (Color){ 255, 255, 255, 20 }); DrawRectangle((int)row.x, (int)row.y + 6, 3, (int)row.height - 12, ED_SELC); }
    char name[48]; snprintf(name, sizeof name, "%s", pn);
    if (name[0] >= 'a' && name[0] <= 'z') name[0] -= 32;
    const char *hint = EdHint(pn, v);
    int hw = MeasureTextF(hint, 14);
    DrawTextF(EdFit(name, 16, row.width - 16 - hw - 8), (int)row.x + 8, (int)row.y + 2, 16, sel ? WHITE : (Color){ 205, 214, 234, 255 });
    DrawTextF(hint, (int)(row.x + row.width - 6 - hw), (int)row.y + 4, 14, ED_TXT2);
    EdRepBtn(bm, id, "-"); EdRepBtn(bp, id + 1, "+");
    bool drag = edDrag == DR_PARAM && edDragParam == k;
    EdRect(bv, 5, drag ? (Color){ 90, 60, 20, 245 } : EdHot(bv) ? (Color){ 44, 54, 84, 245 } : (Color){ 14, 18, 32, 240 });
    float f = (v - in->pmin[k]) / fmaxf(1e-3f, in->pmax[k] - in->pmin[k]);
    DrawRectangle((int)bv.x + 4, (int)(bv.y + bv.height - 4), (int)((bv.width - 8) * Clamp(f, 0, 1)), 2, sel ? ED_SELC : (Color){ 120, 140, 180, 255 });
    const char *vs = EdValStr(pn, v);
    DrawTextF(vs, (int)(bv.x + (bv.width - MeasureTextF(vs, 18)) / 2), (int)bv.y + 3, 18, WHITE);
}
static void EdRightPanel(Rectangle r) {
    EdPanelBg(r);
    float x = r.x + 12, w = r.width - 24, y = r.y + 10, bottom = r.y + r.height - 10;
    const LvPieceInfo *in = EdInfo();
    bool start = edSel < 0;
    if (edPassDraw) {
        Color tc = start ? (Color){ 140, 150, 170, 255 } : EdPieceColor(curLevel.pc[edSel].type);
        EdRect((Rectangle){ x, y + 2, 8, 24 }, 3, tc);
        const char *num = start ? "" : TextFormat("%d / %d", edSel + 1, curLevel.npc);
        int nw = MeasureTextF(num, 16);
        DrawTextF(EdFit(in->name, 24, w - 22 - nw), (int)x + 16, (int)y + 2, 24, WHITE);
        DrawTextF(num, (int)(x + w - nw), (int)y + 8, 16, ED_TXT2);
        float s0 = EdS0(edSel), s1 = EdS1(edSel);
        const char *sub = s1 - s0 >= 1 ? TextFormat("de %d à %d m  (%d m)", (int)s0, (int)s1, (int)(s1 - s0)) : TextFormat("à %d m du haut", (int)s0);
        DrawTextF(EdFit(sub, 14, w), (int)x, (int)y + 32, 14, ED_TXT2);
    }
    y += 54;
    if (!start) {
        float cw = (w - 4 * 4) / 5;
        for (int t = 0; t < PC_COUNT; t++) {
            Rectangle c = { x + t * (cw + 4), y, cw, 24 };
            bool cur = curLevel.pc[edSel].type == t;
            if (!edPassDraw) { if (EdPressed(c)) EdSetType(t); continue; }
            Color pc = EdPieceColor(t);
            EdRect(c, 5, cur ? pc : EdHot(c) ? (Color){ 54, 64, 94, 240 } : (Color){ 26, 32, 50, 230 });
            if (!cur) DrawRectangle((int)c.x + 3, (int)c.y + 20, (int)c.width - 6, 2, pc);
            const char *t2 = EdFit(ED_SHORT[t], 14, cw - 4);
            DrawTextF(t2, (int)(c.x + (cw - MeasureTextF(t2, 14)) / 2), (int)c.y + 5, 14, WHITE);
        }
        y += 32;
    }
    for (int k = 0; k < in->np; k++) {
        if (y + 48 > bottom) break;
        EdParamRow((Rectangle){ x - 4, y, w + 8, 48 }, k);
        y += 52;
    }
    y += 4;
    if (!start && y + 28 <= bottom) {
        float bw = (w - 6) / 2;
        if (EdBtn((Rectangle){ x, y, bw, 28 }, "Dupliquer", NULL, false, (Color){ 0 }, 16)) EdDuplicate();
        if (EdBtn((Rectangle){ x + bw + 6, y, bw, 28 }, "Supprimer", NULL, false, (Color){ 0 }, 16)) EdDeleteSel();
        y += 34;
    }
    if (y + 28 <= bottom) {
        if (EdBtn((Rectangle){ x, y, w, 28 }, start ? "Tester depuis le départ" : "Tester depuis ici", start ? "F5" : "Maj + F5", false, (Color){ 0 }, 16))
            EditorStartTest(!start);
        y += 38;
    }
    if (!edPassDraw) return;
    if (!start) {
        int n = 0; for (int i = 0; i < curLevel.nob; i++) if (curLevel.ob[i].piece == edSel) n++;
        if (y + 16 <= bottom) { DrawTextF(TextFormat("Objets sur la pièce : %d", n), (int)x, (int)y, 14, (Color){ 210, 220, 240, 255 }); y += 22; }
    }
    const char *desc = start ? "Le départ : 40 m de piste avant la première pièce. La ligne d'arrivée est ajoutée après la dernière pièce."
                             : ED_DESC[curLevel.pc[edSel].type];
    EdWrap(desc, x, y, 14, w, bottom, ED_TXT2);
}

// ---------------------------------------------------------------- frise des pièces
static float edFrX[LV_MAX_PIECES + 2], edFrW[LV_MAX_PIECES + 2], edFrTotal = 0;
static void EdFriezeLayout(Rectangle fr) {
    int n = curLevel.npc; float L = 0; int nz = 0;
    for (int i = 0; i < n; i++) { int l = LvPieceLen(&curLevel.pc[i]); if (l > 0) L += l; else nz++; }
    float avail = fr.width - 16 - 2 * 76 - (n + 2) * 4 - nz * 40;
    float sc = L > 0 ? Clamp(avail / L, 0.1f, 1.6f) : 1;
    float x = 0;
    edFrX[0] = 0; edFrW[0] = 76; x = 80;
    for (int i = 0; i < n; i++) {
        int l = LvPieceLen(&curLevel.pc[i]);
        float w = l > 0 ? fmaxf(46, l * sc) : 40;
        edFrX[i + 1] = x; edFrW[i + 1] = w; x += w + 4;
    }
    edFrX[n + 1] = x; edFrW[n + 1] = 76; x += 76;
    edFrTotal = x;
}
static const char *EdPieceInfoStr(const LvPiece *p) {
    switch (p->type) {
    case PC_SEG: return fabsf(p->p[1]) >= 1 ? TextFormat("%d m %s%d°", (int)p->p[0], p->p[1] > 0 ? "D" : "G", (int)fabsf(p->p[1])) : TextFormat("%d m", (int)p->p[0]);
    case PC_JUMP: return TextFormat("%d°", (int)lroundf(p->p[0]));
    case PC_GAP: return TextFormat("%d m", (int)p->p[0]);
    case PC_ROLLERS: return TextFormat("%d m", (int)p->p[0]);
    default: return TextFormat("%d m/s", (int)p->p[0]);
    }
}
static void EdFrieze(Rectangle fr) {
    EdPanelBg(fr);
    EdFriezeLayout(fr);
    float vis = fr.width - 16;
    float maxScroll = fmaxf(0, edFrTotal - vis);
    float bx0 = fr.x + 8, by = fr.y + 8, bh = fr.height - 22;
    if (!edPassDraw) {
        if (edSel != edFrSelSeen) {   // garder la sélection visible
            edFrSelSeen = edSel;
            int j = edSel + 1;
            float a = edFrX[j] - 30, b = edFrX[j] + edFrW[j] + 30;
            if (a < edFrScrollG) edFrScrollG = a;
            if (b > edFrScrollG + vis) edFrScrollG = b - vis;
        }
        if (!edConfirm && !edHelpOpen && edDrag == DR_NONE && CheckCollisionPointRec(edM, fr)) {
            float wh = GetMouseWheelMove();
            if (wh != 0) edFrScrollG -= wh * 90;
        }
        edFrScrollG = Clamp(edFrScrollG, 0, maxScroll);
        edFrScroll += (edFrScrollG - edFrScroll) * fminf(1, GetFrameTime() * 14);
        if (fabsf(edFrScroll - edFrScrollG) < 0.5f) edFrScroll = edFrScrollG;
        for (int j = 0; j <= curLevel.npc + 1; j++) {
            Rectangle b = { bx0 + edFrX[j] - edFrScroll, by, edFrW[j], bh };
            if (b.x + b.width < fr.x || b.x > fr.x + fr.width) continue;
            if (CheckCollisionPointRec(edM, fr) && EdPressed(b)) {
                if (j <= curLevel.npc) EdSelect(j - 1, true);
                else { Status("L'arrivée est ajoutée automatiquement après la dernière pièce"); }
            }
        }
        return;
    }
    BeginScissorMode((int)fr.x + 4, (int)fr.y, (int)fr.width - 8, (int)fr.height);
    for (int j = 0; j <= curLevel.npc + 1; j++) {
        Rectangle b = { bx0 + edFrX[j] - edFrScroll, by, edFrW[j], bh };
        if (b.x + b.width < fr.x || b.x > fr.x + fr.width) continue;
        bool sel = j == edSel + 1, hot = CheckCollisionPointRec(edM, b) && CheckCollisionPointRec(edM, fr) && EdHot(b);
        bool fin = j == curLevel.npc + 1;
        Color c = j == 0 ? (Color){ 110, 120, 140, 255 } : fin ? (Color){ 60, 60, 70, 255 } : EdPieceColor(curLevel.pc[j - 1].type);
        if (!sel) c = ColorBrightness(c, hot ? -0.1f : -0.35f);
        EdRect(b, 6, c);
        if (fin) {   // damier d'arrivée
            for (int q = 0; q < 6; q++) DrawRectangle((int)(b.x + 6 + q * 6), (int)(b.y + 4), 6, 6, (q % 2) ? WHITE : BLACK);
        }
        const char *t1, *t2;
        if (j == 0) { t1 = "Départ"; t2 = TextFormat("%d° · %d m", (int)lroundf(curLevel.startSlope), (int)lroundf(curLevel.startW)); }
        else if (fin) { t1 = "Arrivée"; t2 = TextFormat("%d m", (int)edStarts[curLevel.npc]); }
        else { const LvPiece *p = &curLevel.pc[j - 1]; t1 = LvPieceLen(p) > 0 || b.width >= 70 ? LV_PIECES[p->type].name : ED_SHORT[p->type]; t2 = EdPieceInfoStr(p); }
        float tw = b.width - 10;
        if (tw > 14) {
            const char *a = EdFit(t1, 16, tw), *bb = EdFit(t2, 14, tw);
            DrawTextF(a, (int)b.x + 6, (int)b.y + (fin ? 13 : 6), 16, WHITE);
            DrawTextF(bb, (int)b.x + 6, (int)b.y + (fin ? 31 : 26), 14, (Color){ 235, 240, 250, 220 });
        }
        if (j >= 1 && !fin) {   // repères des objets
            int len = LvPieceLen(&curLevel.pc[j - 1]);
            for (int i = 0; i < curLevel.nob; i++) {
                const LvObj *o = &curLevel.ob[i];
                if (o->piece != j - 1) continue;
                float f = len > 0 ? o->ds / len : 0.5f;
                DrawRectangle((int)(b.x + 3 + f * (b.width - 10)), (int)(b.y + b.height - 9), 5, 5, EdObjColor(o->type));
            }
        }
        if (sel) EdRectLines(b, 6, 2.5f, WHITE);
    }
    // point d'insertion (après la sélection)
    {
        int j = edSel + 1;
        float ix = bx0 + edFrX[j] + edFrW[j] - edFrScroll + 2;
        DrawTriangle((Vector2){ ix - 6, fr.y + 1 }, (Vector2){ ix, fr.y + 8 }, (Vector2){ ix + 6, fr.y + 1 }, ED_SELC);
        DrawTriangle((Vector2){ ix - 6, fr.y + 1 }, (Vector2){ ix + 6, fr.y + 1 }, (Vector2){ ix, fr.y + 8 }, ED_SELC);
    }
    EndScissorMode();
    if (maxScroll > 0) {
        float tw = vis * vis / edFrTotal;
        float tx = fr.x + 8 + (vis - tw) * (edFrScroll / maxScroll);
        DrawRectangle((int)fr.x + 8, (int)(fr.y + fr.height - 8), (int)vis, 3, (Color){ 255, 255, 255, 30 });
        DrawRectangle((int)tx, (int)(fr.y + fr.height - 8), (int)tw, 3, (Color){ 255, 255, 255, 150 });
    }
}

// ---------------------------------------------------------------- aide
typedef struct { const char *k, *t; } EdHelpItem;
static void EdHelpBar(Rectangle r) {
    if (!edPassDraw) return;
    DrawRectangleRec(r, (Color){ 6, 10, 20, 200 });
    static const EdHelpItem it[] = {
        { "F1", "toutes les touches" }, { NULL, "Clic droit glissé : tourner  ·  Molette : zoom  ·  Clic milieu : déplacer" },
        { "F", "recadrer" }, { "Ctrl + Z", "annuler" }, { "Ctrl + Y", "rétablir" }, { "Tab", "pièce suivante" },
        { "HAUT BAS", "paramètre" }, { "GAUCHE DROITE", "régler" }, { "Suppr", "supprimer" }, { "F5", "tester" },
    };
    int x = 10, kh = 18, fs = 14, y = (int)r.y + 4;
    for (int i = 0; i < (int)(sizeof it / sizeof it[0]); i++) {
        int kw = it[i].k ? EdKeys(it[i].k, 0, 0, kh, false) + 6 : 0;
        int w = kw + MeasureTextF(it[i].t, fs) + 22;
        if (x + w > r.width - 6) break;
        if (it[i].k) EdKeys(it[i].k, x, y - 1, kh, true);
        DrawTextF(it[i].t, x + kw, y + 2, fs, (Color){ 205, 215, 235, 255 });
        x += w;
    }
}
static void EdHelpOverlay(int W, int Hh) {
    static const EdHelpItem it[] = {
        { "Clic", "choisir une pièce, poser un objet" }, { "Glisser", "déplacer un objet" },
        { "Clic droit", "supprimer l'objet survolé" }, { "Clic droit glissé", "tourner autour" },
        { "Molette", "zoom (sur un rocher : sa taille)" }, { "Clic milieu", "déplacer la vue (ou Maj + clic droit)" },
        { "F", "recadrer sur la sélection" }, { "Tab / PgSuiv", "pièce suivante (Maj : précédente)" },
        { "HAUT BAS", "choisir le paramètre" }, { "GAUCHE DROITE", "régler (Maj : x10)" },
        { "T", "changer le type de la pièce" }, { "1 .. 5", "ajouter une pièce après la sélection" },
        { "6 .. 0", "préréglages" }, { "V B R A", "outils : sélection, boost, rocher, sapin" },
        { "Suppr", "supprimer l'objet survolé ou la pièce" }, { "Alt + GAUCHE DROITE", "déplacer la pièce" },
        { "Ctrl + C / Ctrl + V", "copier / coller une pièce" }, { "Ctrl + D", "dupliquer la pièce" },
        { "Ctrl + Z", "annuler" }, { "Ctrl + Y", "rétablir (ou Ctrl + Maj + Z)" },
        { "Ctrl + S", "enregistrer" }, { "Ctrl + E", "copier le niveau en texte" },
        { "F5", "tester depuis le départ" }, { "Maj + F5", "tester depuis la pièce choisie" },
    };
    int n = (int)(sizeof it / sizeof it[0]), rows = (n + 1) / 2;
    int lh = Hh >= 700 ? 30 : 24, kh = lh - 8;
    float pw = fminf(W - 40, 1000), ph = fminf(Hh - 40, 90 + rows * lh + 40);
    Rectangle b = { (W - pw) / 2, (Hh - ph) / 2, pw, ph };
    edInModal = true;
    if (!edPassDraw) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !edClickUsed) { edClickUsed = true; edHelpOpen = false; }
        edInModal = false; return;
    }
    DrawRectangle(0, 0, W, Hh, (Color){ 0, 0, 0, 130 });
    EdRect(b, 12, (Color){ 12, 16, 30, 245 });
    DrawTextF("ÉDITEUR : TOUCHES ET SOURIS", (int)b.x + 24, (int)b.y + 18, 24, (Color){ 255, 200, 80, 255 });
    float colW = (pw - 48) / 2;
    for (int i = 0; i < n; i++) {
        int c = i / rows, rr = i % rows;
        int x = (int)(b.x + 24 + c * colW), y = (int)(b.y + 64 + rr * lh);
        if (y + lh > b.y + ph - 30) continue;
        bool mouse = !strncmp(it[i].k, "Clic", 4) || !strcmp(it[i].k, "Glisser") || !strcmp(it[i].k, "Molette");
        int kw;
        if (mouse) { kw = MeasureTextF(it[i].k, 16); DrawTextF(it[i].k, x, y + 3, 16, (Color){ 140, 220, 255, 255 }); }
        else kw = EdKeys(it[i].k, x, y, kh, true);
        float tx = x + fmaxf(kw + 10, 150);
        DrawTextF(EdFit(it[i].t, 16, colW - (tx - x) - 10), (int)tx, y + 3, 16, WHITE);
    }
    const char *close = "F1, Échap ou clic : fermer";
    DrawTextF(close, (int)(b.x + pw - 24 - MeasureTextF(close, 14)), (int)(b.y + ph - 26), 14, ED_TXT2);
    edInModal = false;
}
static void EdConfirmBox(int W, int Hh) {
    Rectangle b = { W / 2.0f - 280, Hh / 2.0f - 100, 560, 200 };
    edInModal = true;
    float bw = (b.width - 48 - 16) / 3, by = b.y + b.height - 58;
    Rectangle b1 = { b.x + 24, by, bw, 36 }, b2 = { b1.x + bw + 8, by, bw, 36 }, b3 = { b2.x + bw + 8, by, bw, 36 };
    if (edPassDraw) {
        DrawRectangle(0, 0, W, Hh, (Color){ 0, 0, 0, 140 });
        EdRect(b, 12, (Color){ 14, 18, 34, 250 });
        EdRectLines(b, 12, 2, ED_ACCENT);
        DrawTextF("Modifications non enregistrées", (int)b.x + 24, (int)b.y + 22, 24, WHITE);
        DrawTextF(EdFit(TextFormat("« %s »", curLevel.name), 18, b.width - 48), (int)b.x + 24, (int)b.y + 60, 18, (Color){ 255, 220, 160, 255 });
        DrawTextF("Enregistrer avant de quitter ?", (int)b.x + 24, (int)b.y + 86, 18, ED_TXT2);
    }
    if (EdBtn(b1, "Enregistrer", "Entrée", false, (Color){ 0 }, 16)) { if (EdSave()) EdDoQuit(); }
    if (EdBtn(b2, "Ne pas enreg.", "N", false, (Color){ 0 }, 16)) EdDoQuit();
    if (EdBtn(b3, "Annuler", "Échap", false, (Color){ 0 }, 16)) edConfirm = false;
    edInModal = false;
}
static void EdToast(EdLayout L) {
    if (statusT <= 0 || !statusMsg[0]) return;
    float a = fminf(1, statusT);
    float x0 = L.left.x + L.left.width + 10, x1 = L.right.x - 10, maxw = x1 - x0;
    int sz = 18; while (sz > 12 && MeasureTextF(statusMsg, sz) > maxw - 30) sz -= 2;
    const char *t = EdFit(statusMsg, sz, maxw - 30);
    int w = MeasureTextF(t, sz) + 30;
    Rectangle r = { (x0 + x1) / 2 - w / 2.0f, L.top.y + L.top.height + 10, (float)w, (float)sz + 16 };
    EdRect(r, 8, (Color){ 0, 0, 0, (unsigned char)(200 * a) });
    DrawTextF(t, (int)r.x + 15, (int)r.y + 8, sz, (Color){ 255, 230, 120, (unsigned char)(255 * a) });
}
static void EdUI(void) {
    EdLayout L = EdLay();
    EdTopBar(L.top);
    EdLeftPanel(L.left);
    EdRightPanel(L.right);
    EdFrieze(L.frieze);
    EdHelpBar(L.help);
    if (edPassDraw) EdToast(L);
    if (edHelpOpen) EdHelpOverlay(L.W, L.H);
    if (edConfirm) EdConfirmBox(L.W, L.H);
}

// ---------------------------------------------------------------- clavier
static void EdKeysInput(void) {
    bool ctrl = EdCtrl(), shift = EdShift(), alt = EdAlt();
    if (ctrl) {
        if (EdKPR(KEY_Z) || EdKPR(KEY_W)) { if (shift) EdRedo(); else EdUndo(); }    // AZERTY : Z arrive comme W
        else if (EdKPR(KEY_Y)) EdRedo();
        else if (EdKP(KEY_C)) EdCopy();
        else if (EdKP(KEY_V)) EdPaste();
        else if (EdKP(KEY_D)) EdDuplicate();
        else if (EdKP(KEY_S)) EdSave();
        else if (EdKP(KEY_E)) EdExportText();
        return;
    }
    if (EdKP(KEY_F5)) { EditorStartTest(shift); return; }
    if (EdKP(KEY_F1)) { edHelpOpen = true; return; }
    if (alt) {
        if (EdKPR(KEY_LEFT)) EdMove(-1);
        if (EdKPR(KEY_RIGHT)) EdMove(1);
        return;
    }
    if (EdKP(KEY_TAB)) EdSelect(shift ? (edSel <= -1 ? curLevel.npc - 1 : edSel - 1) : (edSel >= curLevel.npc - 1 ? -1 : edSel + 1), true);
    if (EdKPR(KEY_PAGE_DOWN)) EdSelect(edSel + 1, true);
    if (EdKPR(KEY_PAGE_UP)) EdSelect(edSel - 1, true);
    if (EdKP(KEY_HOME)) EdSelect(-1, true);
    if (EdKP(KEY_END)) EdSelect(curLevel.npc - 1, true);
    int np = EdInfo()->np;
    if (EdKPR(KEY_UP)) edParam = (edParam + np - 1) % np;
    if (EdKPR(KEY_DOWN)) edParam = (edParam + 1) % np;
    if (EdKPR(KEY_LEFT)) EdStepParam(edParam, shift ? -10 : -1);
    if (EdKPR(KEY_RIGHT)) EdStepParam(edParam, shift ? 10 : 1);
    if (EdKP(KEY_DELETE) || EdKP(KEY_BACKSPACE)) { if (edHoverObj >= 0) EdDeleteObj(edHoverObj); else EdDeleteSel(); }
    static const int num[10] = { KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT, KEY_NINE, KEY_ZERO };
    static const int kp[10] = { KEY_KP_1, KEY_KP_2, KEY_KP_3, KEY_KP_4, KEY_KP_5, KEY_KP_6, KEY_KP_7, KEY_KP_8, KEY_KP_9, KEY_KP_0 };
    for (int i = 0; i < 10; i++) if (EdKP(num[i]) || EdKP(kp[i])) { if (i < 5) EdAdd(i); else EdPreset(i - 5); }
    if (EdKP(KEY_V)) edTool = ED_SELECT;
    if (EdKP(KEY_B)) edTool = edTool == ED_PAD ? ED_SELECT : ED_PAD;
    if (EdKP(KEY_R)) edTool = edTool == ED_ROCK ? ED_SELECT : ED_ROCK;
    if (EdKP(KEY_A) || EdKP(KEY_Q)) edTool = edTool == ED_TREE ? ED_SELECT : ED_TREE;   // AZERTY : A arrive comme Q
    if (EdKP(KEY_T) && edSel >= 0) EdSetType((curLevel.pc[edSel].type + (shift ? PC_COUNT - 1 : 1)) % PC_COUNT);
    if (EdKP(KEY_F)) EdFocus(false);
    if (EdKP(KEY_ESCAPE) && edIgnoreT <= 0) { if (edTool != ED_SELECT) edTool = ED_SELECT; else EdRequestQuit(); }
}
static void EdNameAppend(const char *u, int n) {
    if (edNameFresh) { curLevel.name[0] = 0; edNameFresh = false; }
    int len = (int)strlen(curLevel.name);
    if (len + n < LV_NAME) { memcpy(curLevel.name + len, u, n); curLevel.name[len + n] = 0; }
}
static void EdNameInput(void) {
    int c;
    if (EdCtrl() && EdKP(KEY_V)) {   // coller (une ligne)
        const char *cb = GetClipboardText();
        if (cb) for (const char *q = cb; *q && *q != '\n' && *q != '\r'; q++) if ((unsigned char)*q >= 32) EdNameAppend(q, 1);
        while (GetCharPressed() > 0) {}
    }
    while ((c = GetCharPressed()) > 0) {
        if (c < 32 || c == 127) continue;
        int n; const char *u = CodepointToUTF8(c, &n);
        EdNameAppend(u, n);
    }
    if (EdKPR(KEY_BACKSPACE) && edNameFresh) { curLevel.name[0] = 0; edNameFresh = false; }
    else if (EdKPR(KEY_BACKSPACE)) {
        int len = (int)strlen(curLevel.name);
        if (len > 0) { len--; while (len > 0 && ((unsigned char)curLevel.name[len] & 0xC0) == 0x80) len--; curLevel.name[len] = 0; }
    }
    if (EdKP(KEY_ENTER) || EdKP(KEY_KP_ENTER)) EdNameEnd(true);
    else if (EdKP(KEY_ESCAPE)) { EdNameEnd(false); edIgnoreT = 0.15f; }
}

// ---------------------------------------------------------------- souris dans la vue 3D
static void EdMouse3D(void) {
    bool shift = EdShift();
    Vector2 d = GetMouseDelta();
    if (edFakeMouse) d = (Vector2){ 0 };
    switch (edDrag) {
    case DR_RIGHT:
        if (Vector2Distance(edM, edDragStart) > 4) edDrag = DR_ORBIT;
        else if (!IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            edDrag = DR_NONE;
            if (GetTime() - edDragT0 < 0.4 && edHoverObj >= 0) EdDeleteObj(edHoverObj);
        }
        return;
    case DR_ORBIT:
        if (!IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) { edDrag = DR_NONE; return; }
        edYaw -= d.x * 0.006f; edPitch = Clamp(edPitch + d.y * 0.005f, 0.06f, 1.5f);
        edYawG = edYaw; edPitchG = edPitch;
        EdApplyCam();
        return;
    case DR_PAN: {
        if (!IsMouseButtonDown(edPanBtn)) { edDrag = DR_NONE; return; }
        float sc = edDist * 0.0016f;
        Vector3 fwd = { sinf(edYaw), 0, cosf(edYaw) }, right = { -cosf(edYaw), 0, sinf(edYaw) };
        Vector3 mv = Vector3Add(Vector3Scale(right, -d.x * sc), Vector3Scale(fwd, d.y * sc / fmaxf(0.3f, sinf(edPitch))));
        edTgt = Vector3Add(edTgt, mv);
        float s = EdNearestS(edTgt);
        edTgt.y += (H(s) - edTgt.y) * 0.15f;   // suit doucement la hauteur de la piste
        edTgtG = edTgt;
        EdApplyCam();
        return;
    }
    case DR_PARAM: {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { edDrag = DR_NONE; return; }
        edWantCursor = MOUSE_CURSOR_RESIZE_EW;
        const LvPieceInfo *in = EdInfo();
        if (edDragParam >= in->np) { edDrag = DR_NONE; return; }
        float steps = roundf((edM.x - edDragStart.x) / 7.0f);
        EdSetParam(edDragParam, edDragVal0 + steps * in->pstep[edDragParam] * (shift ? 10 : 1));
        return;
    }
    case DR_OBJ: {
        if (edDragObj < 0 || edDragObj >= curLevel.nob) { edDrag = DR_NONE; return; }
        if (!edDragMoved && Vector2Distance(edM, edDragStart) > 4) edDragMoved = true;
        if (edDragMoved) {
            float s, x;
            if (EdPick(edM, &s, &x)) {
                int k = EdPieceAtS(s);
                if (k >= 0 && T.smp[(int)s].kind != K_VOID) {
                    LvObj *o = &curLevel.ob[edDragObj];
                    float hw = HW(s) - 0.6f;
                    o->piece = k; o->ds = s - edStarts[k]; o->x = Clamp(x, -hw, hw);
                    LvClampObj(&curLevel, o);
                    if (edDragTObj >= 0 && edDragTObj < T.nobj) { T.obj[edDragTObj].s = edStarts[k] + o->ds; T.obj[edDragTObj].x = o->x; }
                }
            }
        }
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            edDrag = DR_NONE;
            if (edDragMoved) EdCommit(0);
            else EdSelect(curLevel.ob[edDragObj].piece, false);
        }
        return;
    }
    default: break;
    }
    edPickOk = false; edHoverObj = -1; edHoverPiece = -3;
    if (edOnUI) return;
    edPickOk = EdPick(edM, &edPickS, &edPickX);
    edHoverObj = EdObjUnderMouse();
    if (edPickOk && edTool == ED_SELECT && edHoverObj < 0) edHoverPiece = EdPieceAtS(edPickS);
    float wh = GetMouseWheelMove();
    if (wh != 0) {
        if (edHoverObj >= 0 && curLevel.ob[edHoverObj].type == LO_ROCK) {
            LvObj *o = &curLevel.ob[edHoverObj];
            float r0 = o->r;
            o->r = LvQuant(o->r + (wh > 0 ? 0.1f : -0.1f) * (shift ? 5 : 1), LV_RMIN, LV_RMAX, LV_OBJ_STEP);
            if (o->r != r0) {
                EdCommit(5000 + edHoverObj);
                int ti = EdFindTObj(o); (void)ti;
                for (int i = 0; i < T.nobj; i++)   // retour visuel immédiat, avant la reconstruction
                    if (T.obj[i].type == OBJ_ROCK && fabsf(T.obj[i].s - (edStarts[o->piece] + o->ds)) < 0.05f && fabsf(T.obj[i].x - o->x) < 0.05f) T.obj[i].r = o->r;
            }
        } else edDistG = Clamp(edDistG * powf(0.85f, wh), 8, 1400);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        if (shift) { edDrag = DR_PAN; edPanBtn = MOUSE_BUTTON_RIGHT; }
        else { edDrag = DR_RIGHT; edDragStart = edM; edDragT0 = GetTime(); }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) { edDrag = DR_PAN; edPanBtn = MOUSE_BUTTON_MIDDLE; }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !edClickUsed) {
        if (edHoverObj >= 0) {
            edDrag = DR_OBJ; edDragObj = edHoverObj; edDragStart = edM; edDragMoved = false;
            edDragTObj = EdFindTObj(&curLevel.ob[edDragObj]);
        } else if (edTool != ED_SELECT) { if (edPickOk) EdPlaceObj(edTool - 1, edPickS, edPickX); }
        else if (edPickOk) { int k = EdPieceAtS(edPickS); if (k >= -1) EdSelect(k, false); }
    }
}

// ---------------------------------------------------------------- API
static void EditorOpen(void) {   // ouvre l'éditeur sur curLevel
    state = ST_EDITOR; editorTesting = false; curTrack = CUSTOM_TRACK;
    LvSanitize(&curLevel);
    edSel = curLevel.npc > 0 ? 0 : -1; edParam = 0; edTool = ED_SELECT; edDrag = DR_NONE;
    edNaming = edConfirm = edHelpOpen = false; edHoverObj = -1;
    EdRebuild();
    EdHistReset();
    edYaw = 0; edDist = 200; edTgt = (Vector3){ 0 };
    EdFocus(true); EdApplyCam();
    edFrScroll = edFrScrollG = 0; edFrSelSeen = -999;
    edIgnoreT = 0.25f;
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
}
static void EditorUpdate(float dt) {
    edIgnoreT -= dt;
    edM = edFakeMouse ? edFakeM : GetMousePosition();
    edWantCursor = MOUSE_CURSOR_DEFAULT;
    if (loadedTrack != CUSTOM_TRACK) EdRebuild();
    if (edDrag != DR_ORBIT && edDrag != DR_PAN) EdCamStep(dt); else EdApplyCam();
    edOnUI = EdMouseOnUI() && edDrag == DR_NONE;
    edClickUsed = false; edPassDraw = false;
    EdUI();
    if (edNaming) EdNameInput();
    else if (edConfirm) {
        if (EdKP(KEY_ENTER) || EdKP(KEY_KP_ENTER)) { if (EdSave()) EdDoQuit(); }
        else if (EdKP(KEY_N)) EdDoQuit();
        else if (EdKP(KEY_ESCAPE)) edConfirm = false;
    } else if (edHelpOpen) {
        if (EdKP(KEY_F1) || EdKP(KEY_ESCAPE)) edHelpOpen = false;
    } else EdKeysInput();
    if (state != ST_EDITOR) return;   // test lancé ou éditeur quitté
    if (!edConfirm && !edHelpOpen && !edNaming) EdMouse3D();
    else { edHoverObj = -1; edPickOk = false; edHoverPiece = -3; }
    // reconstruction : tout de suite, sauf pendant un réglage glissé (au plus ~8 fois par seconde)
    if (edDirty && edDrag != DR_OBJ && (edDrag != DR_PARAM || GetTime() - edBuiltT > 0.12)) EdRebuild();
    if (edWantCursor != edCursor) { SetMouseCursor(edWantCursor); edCursor = edWantCursor; }
}
// surlignage d'une portion de piste [s0, s1]
static void EdHighlight(float s0, float s1, Color c, bool strong, float lift) {
    float mx = (float)(T.n - 2);
    s0 = Clamp(s0, 0, mx); s1 = Clamp(s1, 0, mx);
    if (s1 - s0 < 0.5f) {   // pièce ponctuelle : arche
        float hw = HW(s0) + 0.4f, h = H(s0);
        DrawCylinder(TPos(s0, -hw, h), 0.3f, 0.3f, 6, 6, c);
        DrawCylinder(TPos(s0, hw, h), 0.3f, 0.3f, 6, 6, c);
        DrawCylinderEx(TPos(s0, -hw, h + 6), TPos(s0, hw, h + 6), 0.3f, 0.3f, 6, c);
        if (strong) Quad3(TPosG(s0 - 1, -hw, lift), TPosG(s0 - 1, hw, lift), TPosG(s0 + 1, hw, lift), TPosG(s0 + 1, -hw, lift), c);
        return;
    }
    float step = fmaxf(1, (s1 - s0) / 400);
    Color fill = c; fill.a = strong ? 46 : 26;
    for (float s = s0; s < s1 - 0.01f; s += step) {
        float e = fminf(s + step, s1);
        float h0 = HW(s), h1 = HW(e);
        for (int side = -1; side <= 1; side += 2) {
            float a0 = side * (h0 - 0.2f), a1 = side * (h0 + 0.5f), b0 = side * (h1 - 0.2f), b1 = side * (h1 + 0.5f);
            Quad3(TPosG(s, a0, lift), TPosG(s, a1, lift), TPosG(e, b1, lift), TPosG(e, b0, lift), c);
        }
        Quad3(TPosG(s, -h0, lift * 0.8f), TPosG(s, h0, lift * 0.8f), TPosG(e, h1, lift * 0.8f), TPosG(e, -h1, lift * 0.8f), fill);
    }
    if (strong) {
        Color g0 = { 80, 255, 140, 255 }, g1 = { 255, 80, 90, 255 };
        float hw0 = HW(s0) + 0.6f, hw1 = HW(s1) + 0.6f;
        for (int side = -1; side <= 1; side += 2) {
            DrawCylinder(TPos(s0, side * hw0, H(s0)), 0.28f, 0.28f, 4.5f, 6, g0);
            DrawCylinder(TPos(s1, side * hw1, H(s1)), 0.28f, 0.28f, 4.5f, 6, g1);
        }
    }
}
static void EdDraw3D(void) {
    rlDisableBackfaceCulling();
    float lift = 0.06f + edDist * 0.0012f;
    // limites des pièces
    for (int i = 0; i <= curLevel.npc; i++) {
        float s = edStarts[i];
        if (s > T.n - 2) break;
        float hw = HW(s);
        DrawLine3D(TPosG(s, -hw, lift), TPosG(s, hw, lift), (Color){ 255, 255, 255, 140 });
    }
    // reprises : drapeau violet
    for (int i = 0; i < curLevel.npc; i++) {
        if (curLevel.pc[i].type != PC_RESPAWN) continue;
        float s = edStarts[i]; if (s > T.n - 2) continue;
        Vector3 b = TPos(s, -HW(s) - 1, H(s));
        DrawCylinder(b, 0.15f, 0.15f, 5, 5, (Color){ 230, 230, 240, 255 });
        Vector3 t = Vector3Add(b, (Vector3){ 0, 5, 0 }), t2 = Vector3Add(b, (Vector3){ 0, 3.6f, 0 });
        Vector3 f = Vector3Add(Vector3Add(b, (Vector3){ 0, 4.3f, 0 }), Vector3Scale(TDir(S_at(s).psi), 2));
        DrawTriangle3D(t, t2, f, EdPieceColor(PC_RESPAWN));
    }
    if (edHoverPiece >= -1 && edHoverPiece != edSel && edDrag == DR_NONE) EdHighlight(EdS0(edHoverPiece), EdS1(edHoverPiece), (Color){ 255, 255, 255, 150 }, false, lift);
    EdHighlight(EdS0(edSel), EdS1(edSel), ED_SELC, true, lift * 1.2f);
    // objet survolé / déplacé
    int ho = edDrag == DR_OBJ ? edDragObj : edHoverObj;
    if (ho >= 0 && ho < curLevel.nob) {
        const LvObj *o = &curLevel.ob[ho];
        float R = o->type == LO_ROCK ? o->r + 0.8f : 2.6f;
        Vector3 p = EdObjPos(o, 0.05f);
        DrawCylinderWires(p, R, R, 0.3f, 18, ED_SELC);
        DrawCylinderWires(p, R + 0.15f, R + 0.15f, 0.3f, 18, ED_SELC);
    }
    // aperçu de l'objet à poser
    if (edTool != ED_SELECT && edPickOk && edHoverObj < 0 && edDrag == DR_NONE) {
        int k = EdPieceAtS(edPickS);
        bool ok = k >= 0 && T.smp[(int)edPickS].kind != K_VOID;
        float hw = HW(edPickS) - 0.6f, x = Clamp(edPickX, -hw, hw);
        Color c = ok ? EdObjColor(edTool - 1) : (Color){ 255, 60, 60, 255 }; c.a = 150;
        Vector3 b = TPosG(edPickS, x, 0.05f);
        if (edTool == ED_PAD) Quad3(TPosG(edPickS - 3, x - 1.6f, lift), TPosG(edPickS - 3, x + 1.6f, lift), TPosG(edPickS + 3, x + 1.6f, lift), TPosG(edPickS + 3, x - 1.6f, lift), c);
        else if (edTool == ED_ROCK) DrawCylinder(b, 0.55f, 1.1f, 1.4f, 7, c);
        else { DrawCylinder(b, 0.3f, 0.4f, 1.5f, 6, c); DrawCylinder(Vector3Add(b, (Vector3){ 0, 1.2f, 0 }), 0, 2.6f, 6.0f, 8, c); }
        DrawCylinderWires(b, 2.2f, 2.2f, 0.1f, 16, c);
    }
}
// repères 2D des objets (lisibles même de loin), objet survolé et curseur de l'outil
static void EdDrawPins(void) {
    int ho = edDrag == DR_OBJ ? edDragObj : edHoverObj;
    for (int i = 0; i < curLevel.nob; i++) {
        const LvObj *o = &curLevel.ob[i];
        if (o->piece < 0 || o->piece >= curLevel.npc) continue;
        Vector2 sp; float w;
        if (!EdToScreen(EdObjPos(o, o->type == LO_TREE ? 0.8f : 0.4f), &sp, &w) || w > 900) continue;
        bool h = i == ho;
        float r = h ? 8 : 5;
        DrawCircleV(sp, r + 2, (Color){ 10, 14, 26, 200 });
        DrawCircleV(sp, r, EdObjColor(o->type));
        if (h) {
            DrawCircleLinesV(sp, r + 6, ED_SELC); DrawCircleLinesV(sp, r + 7, ED_SELC);
            const char *t = o->type == LO_ROCK ? TextFormat("Rocher  %.1f m  (molette : taille)", o->r) : TextFormat("%s  (glisser : déplacer, clic droit : supprimer)", LV_OBJ_NAMES[o->type]);
            int tw = MeasureTextF(t, 14);
            Rectangle b = { sp.x - tw / 2.0f - 8, sp.y - r - 34, (float)tw + 16, 22 };
            EdRect(b, 6, (Color){ 10, 14, 26, 220 });
            DrawTextF(t, (int)b.x + 8, (int)b.y + 4, 14, WHITE);
        }
    }
    if (edTool != ED_SELECT && edPickOk && edHoverObj < 0 && edDrag == DR_NONE && !edOnUI) {
        Vector2 sp;
        if (EdToScreen(TPosG(edPickS, edPickX, 0.2f), &sp, NULL)) {
            int k = EdPieceAtS(edPickS);
            bool ok = k >= 0 && T.smp[(int)edPickS].kind != K_VOID;
            Color c = ok ? EdObjColor(edTool - 1) : (Color){ 255, 70, 70, 255 };
            DrawCircleLinesV(sp, 10, c); DrawCircleLinesV(sp, 11, c);
            const char *t = ok ? TextFormat("+ %s", LV_OBJ_NAMES[edTool - 1]) : (k < 0 ? "pas sur le départ / l'arrivée" : "pas au-dessus du vide");
            DrawTextF(t, (int)sp.x + 16, (int)sp.y - 8, 16, (Color){ 10, 14, 26, 255 });
            DrawTextF(t, (int)sp.x + 15, (int)sp.y - 9, 16, c);
        }
    }
}
static void EditorDraw(void) {   // appelé entre BeginDrawing et EndDrawing
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    if (W != 0 && Hh != 0) EdApplyCam();
    float fd = TH->fogDen * 0.35f;   // brouillard allégé : on voit loin
    SetShaderValue(fogShader, locFogDensity, &fd, SHADER_UNIFORM_FLOAT);
    SetShaderValue(fogShader, locViewPos, &cam.position, SHADER_UNIFORM_VEC3);
    ClearBackground(TH->fog);
    DrawSky();
    BeginMode3D(cam);
    if (T.loaded) {
        float sv = fmaxf(0, EdNearestS(edTgt) - 260);
        DrawWorld(sv, NULL, false, false, 0);
        EdDraw3D();
    }
    EndMode3D();
    if (T.loaded) EdDrawPins();
    bool pd = edPassDraw; edPassDraw = true;
    EdUI();
    edPassDraw = pd;
}
// lance un test : depuis le départ (compte à rebours) ou depuis la pièce sélectionnée
static void EditorStartTest(bool fromSelection) {
    if (edNaming) EdNameEnd(true);
    if (edDirty || loadedTrack != CUSTOM_TRACK) EdRebuild();
    char msg[160] = "";
    if (!LvValidate(&curLevel, msg, sizeof msg) && curLevel.npc == 0) { Status(msg[0] ? msg : "Niveau vide"); return; }
    float fd = TH->fogDen; SetShaderValue(fogShader, locFogDensity, &fd, SHADER_UNIFORM_FLOAT);
    if (edCursor != MOUSE_CURSOR_DEFAULT) { SetMouseCursor(MOUSE_CURSOR_DEFAULT); edCursor = MOUSE_CURSOR_DEFAULT; }
    edDrag = DR_NONE; edConfirm = false; edHelpOpen = false;
    editorTesting = true; curTrack = CUSTOM_TRACK;
    if (!fromSelection || edSel < 0) { ResetRun(true); return; }
    ResetRun(false);
    float s = edStarts[edSel], v = 30;
    int type = curLevel.pc[edSel].type;
    for (int i = edSel; i >= 0; i--) if (curLevel.pc[i].type == PC_RESPAWN) { v = curLevel.pc[i].p[0]; break; }
    if (type == PC_RESPAWN) s += 2;
    if (type == PC_JUMP || type == PC_GAP) s -= 40;   // de l'élan avant le tremplin / le vide
    while (s > T.startS && T.smp[(int)s].kind == K_VOID) s -= 1;
    if (s < T.startS) s = T.startS;
    P.s = P.prevS = s; P.x = 0; P.v = v; P.y = H(s);
    Sample sm = S_at(s);
    P.vy = -sinf(sm.theta) * v; P.pitch = -sm.theta; P.lastSafeS = s;
    cpIdx = 0; while (cpIdx < NUM_CP && T.cpS[cpIdx] <= s) cpIdx++;
    ResetSnow(); gCamSnap = true;
}
static void EditorReturnFromTest(void) {   // appelé par le jeu à la fin d'un test (Échap, arrivée)
    editorTesting = false; state = ST_EDITOR; curTrack = CUSTOM_TRACK;
    if (loadedTrack != CUSTOM_TRACK) EdRebuild();
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    for (int i = 0; i < 6; i++) popups[i].life = 0;
    gFlash = 0; gShake = 0; P.fallT = 0;
    edDrag = DR_NONE; edRepId = 0; edIgnoreT = 0.3f;
    EdApplyCam();
}

// ---------------------------------------------------------------- captures de debug (VITESSE_EDITORSHOT=<dossier>)
static void EdDebugFrame(const char *pathIn) {
    char pbuf[600], *path = NULL;
    if (pathIn) { snprintf(pbuf, sizeof pbuf, "%s", pathIn); path = pbuf; }
    float dt = 1.0f / 60;
    statusT -= dt;
    EditorUpdate(dt);
    BeginDrawing();
    EditorDraw();
    if (path) {
        rlDrawRenderBatchActive();
        Image im = LoadImageFromScreen();
        ExportImage(im, path);
        UnloadImage(im);
    }
    EndDrawing();
}
// place la souris simulée sur un point de la piste
static bool EdDebugAim(float s, float x) {
    Vector2 sp;
    if (!EdToScreen(TPosG(s, x, 0), &sp, NULL)) return false;
    edFakeM = sp; return true;
}
static void EditorDebugShots(const char *dir) {
    int n = 0;
    #define EDSHOT(name, frames) do { for (int f_ = 0; f_ < (frames); f_++) EdDebugFrame(NULL); EdDebugFrame(TextFormat("%s/%02d_%s.png", dir, ++n, name)); } while (0)
    edFakeMouse = true; edFakeM = (Vector2){ GetScreenWidth() * 0.5f, 3 };
    LvNew(&curLevel); curLevelPath[0] = 0;
    EditorOpen();
    EDSHOT("ouverture", 50);
    EdSelect(2, true); EDSHOT("selection_piece3", 50);
    EdPreset(0); EDSHOT("saut_complet", 50);
    printf("[edshot] apres saut complet : %d pieces, sel %d, modifie %d\n", curLevel.npc, edSel, EdModified());
    EdAdd(PC_ROLLERS); edParam = 2;
    for (int i = 0; i < 5; i++) EdStepParam(2, 1);   // fusionnés en une seule étape (< 0,6 s)
    EDSHOT("bosses_amplitude", 40);
    int h0 = edHistPos; float amp = curLevel.pc[edSel].p[2];
    EdUndo(); EDSHOT("annuler", 30);
    printf("[edshot] amplitude %.0f -> annuler -> %.0f (historique %d -> %d)\n", amp, curLevel.pc[edSel].p[2], h0, edHistPos);
    EdRedo(); EDSHOT("retablir", 30);
    printf("[edshot] retablir -> %.0f\n", curLevel.pc[edSel].p[2]);
    // objets : souris simulée sur la piste, puis pose
    EdSelect(0, true); EDSHOT("piece1", 50);
    int nob0 = curLevel.nob;
    float s0 = edStarts[0];
    edTool = ED_ROCK;
    for (int i = 0; i < 3; i++) {
        if (EdDebugAim(s0 + 60 + i * 30, (i - 1) * 6.0f)) { EdDebugFrame(NULL); if (edPickOk) EdPlaceObj(LO_ROCK, edPickS, edPickX); }
    }
    edTool = ED_TREE;
    if (EdDebugAim(s0 + 140, 7)) { EdDebugFrame(NULL); if (edPickOk) EdPlaceObj(LO_TREE, edPickS, edPickX); }
    edTool = ED_PAD;
    EdDebugAim(s0 + 40, 3); EDSHOT("objets_apercu_boost", 5);
    printf("[edshot] objets : %d -> %d (pick %d s=%.1f x=%.1f)\n", nob0, curLevel.nob, edPickOk, edPickS, edPickX);
    edTool = ED_SELECT;
    EdDebugAim(s0 + 90, 0); EDSHOT("survol_rocher", 5);
    printf("[edshot] objet survole : %d\n", edHoverObj);
    edFakeM = (Vector2){ GetScreenWidth() * 0.5f, 3 };
    curLevel.theme = TH_NEON; curLevel.floating = true; EdCommit(0); EDSHOT("neon_suspendu", 40);
    curLevel.theme = TH_CANYON; curLevel.floating = false; EdCommit(0);
    EdSelect(-1, true); EDSHOT("depart_canyon", 50);
    curLevel.theme = TH_SKY; curLevel.floating = true; EdCommit(0);
    for (int i = 0; i < 14; i++) EdPreset(i % 5);
    EDSHOT("long_niveau_ciel", 60);
    EdNameStart(); snprintf(curLevel.name, LV_NAME, "Descente de l'été à Noël"); EDSHOT("renommer", 10); EdNameEnd(true);
    edHelpOpen = true; EDSHOT("aide_F1", 5); edHelpOpen = false;
    edConfirm = true; EDSHOT("confirmer_quitter", 5); edConfirm = false;
    Status("Exemple de message d'état"); EDSHOT("message", 5);
    // test depuis la sélection, puis retour
    EdSelect(5, true); EDSHOT("avant_test", 40);
    EditorStartTest(true);
    printf("[edshot] test : state %d (RUN=%d) editorTesting %d P.s %.1f debut piece %.1f v %.1f\n", state, ST_RUN, editorTesting, P.s, edStarts[5], P.v);
    EditorReturnFromTest(); EDSHOT("retour_test", 3);
    printf("[edshot] retour : state %d sel %d historique %d/%d\n", state, edSel, edHistPos, edHistN);
    // enregistrement
    bool ok = EdSave();
    printf("[edshot] enregistrement %d -> %s (modifie %d)\n", ok, curLevelPath, EdModified());
    EDSHOT("enregistre", 5);
    // fenêtres plus grande et plus petite
    SetWindowSize(1920, 1080); EDSHOT("grand_1920", 30);
    SetWindowSize(1024, 640); EDSHOT("petit_1024", 30);
    SetWindowSize(1280, 720); EDSHOT("fin_1280", 30);
    edFakeMouse = false;
    #undef EDSHOT
}
