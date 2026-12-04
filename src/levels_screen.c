// ---------------------------------------------------------------- Écran "Mes niveaux" : liste, jouer, éditer, importer, exporter
// Les niveaux sont des fichiers texte .vniv dans LvDir(). Partage : C copie le texte du niveau dans le presse-papiers,
// Ctrl+V l'importe ; un fichier .vniv glissé sur la fenêtre (n'importe où) ou passé en ligne de commande est importé.
typedef struct {
    char path[1024];
    char name[LV_NAME];
    bool ok;                 // fichier lisible
    char err[120];           // sinon : pourquoi
    int theme, npc;
    float len;               // longueur approximative (m)
    float best;              // record (-1 : aucun)
    unsigned int hash;
    long mtime;
} LvItem;
#define LVS_MAX 300
static LvItem lvItems[LVS_MAX]; static int lvN = 0, lvSel = 0, lvFirst = 0;
static float lvTime = 0, lvPreviewT = 0, lvClickT = -10;
static int lvClickIdx = -1;
static char lvPreviewPath[1024] = "";
static int lvConfirmDel = -1;            // indice du niveau dont on demande la suppression (-1 : pas de question)
static Vector2 lvMousePrev = { -1, -1 };
static Level lvTmp, lvImp;               // tampons (Level est gros : jamais sur la pile)
static char lvText[LV_TEXT_MAX];
static char lvErrBuf[200];
static const char *LV_THEME_NAMES[] = { "Neige", "Canyon", "Ciel", "Néon" };

// actions (touches du bas, cliquables)
enum { LA_PLAY, LA_EDIT, LA_NEW, LA_DEL, LA_COPY, LA_PASTE, LA_FOLDER, LA_BACK, LA_COUNT };
static const struct { const char *keys, *what; } LV_ACTIONS[LA_COUNT] = {
    { "Entrée", "jouer" }, { "E", "éditer" }, { "N", "nouveau niveau" }, { "Suppr", "supprimer" },
    { "C", "copier (partager)" }, { "Ctrl + V", "coller un niveau" }, { "O", "ouvrir le dossier" }, { "Échap", "menu" },
};
static Rectangle lvActRect[LA_COUNT];
static Rectangle lvYes, lvNo;

static float LvLength(const Level *lv) { return LvFinishS(lv); }   // du départ à la ligne d'arrivée
static const char *LvLengthStr(float m) { return m >= 1000 ? TextFormat("%.1f km", m / 1000) : TextFormat("%d m", (int)(m / 10) * 10); }
static const char *LvThemeName(int th) { return th >= 0 && th < NUM_THEMES && th < 4 ? LV_THEME_NAMES[th] : "?"; }

static int CmpLvItem(const void *a, const void *b) {
    long d = ((const LvItem *)b)->mtime - ((const LvItem *)a)->mtime;   // plus récent en haut
    if (d) return (d > 0) - (d < 0);
    return strcmp(((const LvItem *)a)->path, ((const LvItem *)b)->path);
}
static void LevelsRefresh(void) {
    char keep[1024]; snprintf(keep, sizeof keep, "%s", lvN > 0 && lvSel < lvN ? lvItems[lvSel].path : "");
    lvN = 0;
    FilePathList fl = LoadDirectoryFilesEx(LvDir(), ".vniv", false);
    for (int i = 0; i < (int)fl.count && lvN < LVS_MAX; i++) {
        LvItem *it = &lvItems[lvN++];
        memset(it, 0, sizeof *it);
        snprintf(it->path, sizeof it->path, "%s", fl.paths[i]);
        it->mtime = GetFileModTime(fl.paths[i]);
        it->ok = LvLoad(&lvTmp, fl.paths[i], it->err, sizeof it->err);
        if (it->ok) {
            snprintf(it->name, sizeof it->name, "%s", lvTmp.name[0] ? lvTmp.name : GetFileNameWithoutExt(fl.paths[i]));
            it->theme = lvTmp.theme; it->npc = lvTmp.npc; it->len = LvLength(&lvTmp);
            it->hash = LvHash(&lvTmp); it->best = LevelBestTime(it->hash);
        } else {
            snprintf(it->name, sizeof it->name, "%s", GetFileNameWithoutExt(fl.paths[i]));
            if (!it->err[0]) snprintf(it->err, sizeof it->err, "fichier illisible");
            it->best = -1;
        }
    }
    UnloadDirectoryFiles(fl);
    qsort(lvItems, lvN, sizeof(LvItem), CmpLvItem);
    lvSel = 0;
    for (int i = 0; i < lvN; i++) if (keep[0] && !strcmp(lvItems[i].path, keep)) lvSel = i;
}
static void LevelsSelectPath(const char *path) {
    for (int i = 0; i < lvN; i++) if (!strcmp(lvItems[i].path, path)) { lvSel = i; return; }
}

// importe un texte de niveau : enregistré dans LvDir() sans rien écraser. Renvoie true si le niveau est dans la liste
// (nouveau ou déjà présent) ; dest reçoit son chemin. srcFile : fichier d'origine (pour le message), peut être NULL.
static bool LevelsImportText(const char *text, const char *srcFile, char *dest, int n) {
    char err[200] = "";
    dest[0] = 0;
    const char *what = srcFile ? TextFormat("%s n'est pas un niveau VITESSE", GetFileName(srcFile)) : "Le presse-papiers ne contient pas de niveau VITESSE";
    if (!text || !text[0]) { Status(srcFile ? TextFormat("%s est vide", GetFileName(srcFile)) : "Le presse-papiers est vide : copie d'abord un niveau (touche C chez ton ami)"); return false; }
    if (!strstr(text, "VITESSE-NIVEAU")) { Status(TextFormat("%s (le texte doit commencer par VITESSE-NIVEAU)", what)); return false; }
    if ((int)strlen(text) >= LV_TEXT_MAX) { Status("Niveau trop gros"); return false; }
    if (!LvParse(&lvImp, text, err, sizeof err)) { Status(TextFormat("Niveau invalide : %s", err[0] ? err : "format inconnu")); return false; }
    LevelsRefresh();
    unsigned int h = LvHash(&lvImp);
    for (int i = 0; i < lvN; i++)
        if (lvItems[i].ok && lvItems[i].hash == h && !strcmp(lvItems[i].name, lvImp.name[0] ? lvImp.name : lvItems[i].name)) {
            lvSel = i; snprintf(dest, n, "%s", lvItems[i].path);
            Status(TextFormat("Ce niveau est déjà dans ta liste : %s", lvItems[i].name));
            return true;
        }
    char base[64]; SafeFileName(lvImp.name, base, sizeof base);
    snprintf(dest, n, "%s/%s.vniv", LvDir(), base);
    for (int k = 2; FileExists(dest) && k < 1000; k++) snprintf(dest, n, "%s/%s_%d.vniv", LvDir(), base, k);
    if (FileExists(dest)) { Status("Impossible de trouver un nom de fichier libre"); dest[0] = 0; return false; }
    bool ok = LvSave(&lvImp, dest);
    if (!ok) ok = SaveFileText(dest, (char *)text);   // repli : texte tel quel (il a été validé par LvParse)
    if (!ok) { Status(TextFormat("Échec de l'enregistrement dans %s", LvDir())); dest[0] = 0; return false; }
    LevelsRefresh(); LevelsSelectPath(dest);
    if (err[0]) Status(TextFormat("Niveau importé : %s  (%s)", lvImp.name[0] ? lvImp.name : GetFileName(dest), err));
    else Status(TextFormat("Niveau importé : %s", lvImp.name[0] ? lvImp.name : GetFileName(dest)));
    return true;
}
static bool LevelsImportFile(const char *path, char *dest, int n) {
    dest[0] = 0;
    if (InDir(path, LvDir())) {   // déjà dans le dossier des niveaux
        LevelsRefresh(); LevelsSelectPath(path); snprintf(dest, n, "%s", path);
        return true;
    }
    int size = 0; unsigned char *d = LoadFileData(path, &size);
    if (!d) { Status(TextFormat("Impossible de lire %s", GetFileName(path))); return false; }
    if (size >= LV_TEXT_MAX) { UnloadFileData(d); Status(TextFormat("%s : fichier trop gros pour un niveau", GetFileName(path))); return false; }
    memcpy(lvText, d, size); lvText[size] = 0;
    UnloadFileData(d);
    return LevelsImportText(lvText, path, dest, n);
}

static void LevelsOpen(void) {
    if (curTrack < NUM_MENU) menuTrack = curTrack;
    state = ST_LEVELS; lvTime = 0; lvConfirmDel = -1; lvPreviewT = 0;
    LevelsRefresh();
    if (curLevelPath[0]) LevelsSelectPath(curLevelPath);
    // le niveau déjà chargé (retour de course / d'éditeur) sert de survol : pas de rechargement
    snprintf(lvPreviewPath, sizeof lvPreviewPath, "%s", curTrack == CUSTOM_TRACK ? curLevelPath : "");
    lvMousePrev = GetMousePosition();
}

static void LevelsPlay(int i) {
    LvItem *it = &lvItems[i];
    char err[200] = "";
    if (!it->ok || !LvLoad(&curLevel, it->path, err, sizeof err)) { Status(TextFormat("Niveau illisible : %s", err[0] ? err : it->err)); return; }
    snprintf(curLevelPath, sizeof curLevelPath, "%s", it->path);
    editorTesting = false;
    curTrack = CUSTOM_TRACK; loadedTrack = -1;   // reconstruit à coup sûr (le fichier a pu changer)
    ResetRun(true);
}
static void LevelsEdit(int i) {
    LvItem *it = &lvItems[i];
    char err[200] = "";
    if (!it->ok || !LvLoad(&curLevel, it->path, err, sizeof err)) { Status(TextFormat("Niveau illisible : %s", err[0] ? err : it->err)); return; }
    snprintf(curLevelPath, sizeof curLevelPath, "%s", it->path);
    editorTesting = false;
    EditorOpen();
}
static void LevelsNew(void) {
    LvNew(&curLevel); curLevelPath[0] = 0;
    editorTesting = false;
    EditorOpen();
}
static void LevelsCopy(int i) {
    LvItem *it = &lvItems[i];
    int n = -1;
    if (it->ok && LvLoad(&lvTmp, it->path, lvErrBuf, sizeof lvErrBuf)) n = LvSerialize(&lvTmp, lvText, sizeof lvText);
    if (n <= 0) {   // repli : le fichier tel quel
        char *t = LoadFileText(it->path);
        if (t && (int)strlen(t) < LV_TEXT_MAX) { snprintf(lvText, sizeof lvText, "%s", t); n = (int)strlen(lvText); }
        if (t) UnloadFileText(t);
    }
    if (n <= 0) { Status("Impossible de copier ce niveau"); return; }
    SetClipboardText(lvText);
    Status(TextFormat("« %s » copié dans le presse-papiers : colle-le dans un message pour le partager", it->name));
}
static void LevelsPaste(void) {
    const char *t = GetClipboardText();
    char dest[1100];
    if (t && (int)strlen(t) < LV_TEXT_MAX) { snprintf(lvText, sizeof lvText, "%s", t); LevelsImportText(lvText, NULL, dest, sizeof dest); }
    else if (t) Status("Le presse-papiers contient un texte trop long pour être un niveau");
    else LevelsImportText(NULL, NULL, dest, sizeof dest);
}
static void LevelsDelete(int i) {
    char name[LV_NAME]; snprintf(name, sizeof name, "%s", lvItems[i].name);
    if (FileRemove(lvItems[i].path) != 0) { Status("Échec de la suppression"); return; }
    if (!strcmp(curLevelPath, lvItems[i].path)) curLevelPath[0] = 0;
    LevelsRefresh();
    if (i < lvN) lvSel = i; else lvSel = lvN > 0 ? lvN - 1 : 0;
    Status(TextFormat("Niveau supprimé : %s", name));
}

// ---------- mise en page (partagée entre Update et Draw)
typedef struct { int x, w, top, rowH, rows; int keyH, keyY0, keyY1, help0; } LvLayout;
static LvLayout LvGetLayout(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    LvLayout L;
    L.w = W - 80 < 1040 ? W - 80 : 1040; L.x = W / 2 - L.w / 2;
    L.top = 150; L.rowH = 38;
    L.keyH = 30;
    L.help0 = Hh - 70;              // 2 lignes d'aide + dossier
    L.keyY1 = L.help0 - 48; L.keyY0 = L.keyY1 - 44;
    L.rows = (L.keyY0 - 50 - L.top) / L.rowH; if (L.rows < 3) L.rows = 3;
    return L;
}
static void LvClampScroll(const LvLayout *L) {
    if (lvSel < lvFirst) lvFirst = lvSel;
    if (lvSel >= lvFirst + L->rows) lvFirst = lvSel - L->rows + 1;
    if (lvFirst > lvN - L->rows) lvFirst = lvN - L->rows;
    if (lvFirst < 0) lvFirst = 0;
}

static void LevelsDoAction(int a) {
    bool has = lvN > 0 && lvSel < lvN;
    switch (a) {
    case LA_PLAY: if (has) LevelsPlay(lvSel); break;
    case LA_EDIT: if (has) LevelsEdit(lvSel); break;
    case LA_NEW: LevelsNew(); break;
    case LA_DEL: if (has) lvConfirmDel = lvSel; break;
    case LA_COPY: if (has) LevelsCopy(lvSel); break;
    case LA_PASTE: LevelsPaste(); break;
    case LA_FOLDER: OpenFolder(LvDir()); Status(TextFormat("Dossier des niveaux : %s", LvDir())); break;
    case LA_BACK: state = ST_MENU; curTrack = menuTrack; menuTime = 0; menuS = 0; break;
    }
}

static void LevelsUpdate(float dt) {
    lvTime += dt;
    LvLayout L = LvGetLayout();
    Vector2 m = GetMousePosition();
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    // confirmation de suppression : capte toutes les entrées
    if (lvConfirmDel >= 0) {
        if (lvConfirmDel >= lvN) { lvConfirmDel = -1; return; }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_Y) || (click && CheckCollisionPointRec(m, lvYes))) {
            int i = lvConfirmDel; lvConfirmDel = -1; LevelsDelete(i);
        } else if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_N) || IsKeyPressed(KEY_BACKSPACE) || (click && CheckCollisionPointRec(m, lvNo))) {
            lvConfirmDel = -1; lvTime = 0.1f;   // l'Échap qui annule ne ferme pas aussi l'écran
        }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) && lvTime > 0.25f) { LevelsDoAction(LA_BACK); return; }
    // navigation
    int prevSel = lvSel;
    if (lvN > 0) {
        if (KeyNav(KEY_UP, KEY_W, KEY_Z)) lvSel = (lvSel + lvN - 1) % lvN;
        if (KeyNav(KEY_DOWN, KEY_S, 0)) lvSel = (lvSel + 1) % lvN;
        if (IsKeyPressed(KEY_PAGE_UP)) lvSel = lvSel - L.rows < 0 ? 0 : lvSel - L.rows;
        if (IsKeyPressed(KEY_PAGE_DOWN)) lvSel = lvSel + L.rows >= lvN ? lvN - 1 : lvSel + L.rows;
        if (IsKeyPressed(KEY_HOME)) lvSel = 0;
        if (IsKeyPressed(KEY_END)) lvSel = lvN - 1;
        if (lvSel != prevSel) LvClampScroll(&L);
        float wh = GetMouseWheelMove();
        if (wh != 0) { lvFirst -= (int)(wh > 0 ? ceilf(wh) : floorf(wh)); if (lvFirst > lvN - L.rows) lvFirst = lvN - L.rows; if (lvFirst < 0) lvFirst = 0; }
        // souris : survol = sélection (seulement si la souris bouge), clic, double-clic = jouer
        bool moved = m.x != lvMousePrev.x || m.y != lvMousePrev.y;
        if (m.x >= L.x && m.x < L.x + L.w && m.y >= L.top && m.y < L.top + L.rows * L.rowH) {
            int i = lvFirst + (int)((m.y - L.top) / L.rowH);
            if (i < lvN) {
                if (moved || click) lvSel = i;
                if (click) {
                    if (lvClickIdx == i && lvTime - lvClickT < 0.4f) { lvClickIdx = -1; LevelsPlay(i); return; }
                    lvClickIdx = i; lvClickT = lvTime;
                }
            }
        }
    }
    lvMousePrev = m;
    if (click) for (int a = 0; a < LA_COUNT; a++) if (CheckCollisionPointRec(m, lvActRect[a])) { LevelsDoAction(a); return; }
    // actions clavier
    if (ctrl && IsKeyPressed(KEY_V)) { LevelsPaste(); return; }
    if (ctrl && IsKeyPressed(KEY_C)) { LevelsDoAction(LA_COPY); return; }
    if (ctrl) return;   // pas d'action simple avec Ctrl enfoncé
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE)) { LevelsDoAction(LA_PLAY); return; }
    if (IsKeyPressed(KEY_E)) { LevelsDoAction(LA_EDIT); return; }
    if (IsKeyPressed(KEY_N)) { LevelsDoAction(LA_NEW); return; }
    if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_X)) { LevelsDoAction(LA_DEL); return; }
    if (IsKeyPressed(KEY_C)) { LevelsDoAction(LA_COPY); return; }
    if (IsKeyPressed(KEY_O)) { LevelsDoAction(LA_FOLDER); return; }
    // survol en fond : le niveau sélectionné, après un court arrêt dessus (la construction coûte un peu)
    if (lvSel != prevSel) lvPreviewT = 0;
    lvPreviewT += dt;
    if (lvN > 0 && lvSel < lvN && lvItems[lvSel].ok && lvPreviewT > 0.35f && strcmp(lvPreviewPath, lvItems[lvSel].path)) {
        snprintf(lvPreviewPath, sizeof lvPreviewPath, "%s", lvItems[lvSel].path);
        if (LvLoad(&curLevel, lvItems[lvSel].path, lvErrBuf, sizeof lvErrBuf)) {
            snprintf(curLevelPath, sizeof curLevelPath, "%s", lvItems[lvSel].path);
            editorTesting = false;
            curTrack = CUSTOM_TRACK; LoadTrack(CUSTOM_TRACK); menuS = 0;
        }
    }
}

// texte réduit jusqu'à tenir dans maxw ; renvoie la taille utilisée
static int FitSize(const char *t, int size, int maxw) { while (size > 10 && MeasureTextF(t, size) > maxw) size--; return size; }
// coupe un texte (UTF-8) avec ".." pour qu'il tienne dans maxw
static const char *Ellipsize(const char *t, int size, int maxw) {
    static char b[256];
    if (MeasureTextF(t, size) <= maxw) return t;
    int n = (int)strlen(t); if (n > 240) n = 240;
    memcpy(b, t, n); b[n] = 0;
    while (n > 0) {
        n--; while (n > 0 && ((unsigned char)b[n] & 0xC0) == 0x80) n--;
        b[n] = '.'; b[n + 1] = '.'; b[n + 2] = 0;
        if (MeasureTextF(b, size) <= maxw) return b;
        b[n] = 0;
    }
    return "..";
}

static void LevelsDraw(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    LvLayout L = LvGetLayout();
    DrawRectangleGradientV(0, 0, W, Hh, (Color){ 8, 16, 34, 185 }, (Color){ 8, 16, 34, 120 });
    DrawTextCS("MES NIVEAUX", W / 2, 24, 60, WHITE);
    const char *sub = "Crée tes pistes, joue-les et partage-les";
    DrawTextCS(sub, W / 2, 92, FitSize(sub, 22, W - 40), (Color){ 210, 225, 255, 255 });
    // liste
    Color colHd = { 255, 200, 80, 255 }, dim = { 175, 190, 215, 255 };
    int cName = L.x + 16, cLen = L.x + L.w * 52 / 100, cTheme = L.x + L.w * 66 / 100, cBest = L.x + L.w * 80 / 100;
    DrawRectangleRounded((Rectangle){ (float)L.x - 8, (float)L.top - 34, (float)L.w + 16, (float)(L.rows * L.rowH + 44) }, 0.03f, 6, (Color){ 10, 14, 26, 175 });
    DrawTextF(TextFormat("NIVEAU (%d)", lvN), cName, L.top - 26, 18, colHd);
    DrawTextF("LONGUEUR", cLen, L.top - 26, 18, colHd);
    DrawTextF("THÈME", cTheme, L.top - 26, 18, colHd);
    DrawTextF("RECORD", cBest, L.top - 26, 18, colHd);
    if (lvN == 0) {
        const char *e1 = "Aucun niveau pour l'instant.";
        const char *e2 = "N : créer ton premier niveau      Ctrl+V : coller un niveau partagé par un ami";
        DrawTextCS(e1, W / 2, L.top + 40, FitSize(e1, 28, L.w - 20), WHITE);
        DrawTextCS(e2, W / 2, L.top + 84, FitSize(e2, 20, L.w - 20), dim);
    }
    for (int r = 0; r < L.rows; r++) {
        int i = lvFirst + r;
        if (i >= lvN) break;
        LvItem *it = &lvItems[i];
        int ry = L.top + r * L.rowH;
        bool sel = i == lvSel;
        if (sel) DrawRectangleRounded((Rectangle){ (float)L.x, (float)ry, (float)L.w, (float)L.rowH - 4 }, 0.2f, 6, (Color){ 255, 122, 24, 235 });
        else if (r % 2) DrawRectangle(L.x, ry, L.w, L.rowH - 4, (Color){ 255, 255, 255, 10 });
        Color c = sel ? WHITE : (Color){ 235, 240, 250, 255 };
        Color c2 = sel ? (Color){ 255, 240, 225, 255 } : dim;
        int ty = ry + (L.rowH - 4 - 22) / 2;
        if (it->ok) {
            DrawTextF(Ellipsize(it->name, 22, cLen - cName - 20), cName, ty, 22, c);
            DrawTextF(LvLengthStr(it->len), cLen, ty + 2, 20, c2);
            DrawTextF(LvThemeName(it->theme), cTheme, ty + 2, 20, c2);
            DrawTextF(it->best > 0 ? FmtTime(it->best) : "-", cBest, ty + 2, 20, it->best > 0 ? c : c2);
        } else {
            DrawTextF(Ellipsize(it->name, 22, cLen - cName - 20), cName, ty, 22, (Color){ 255, 140, 140, 255 });
            DrawTextF(Ellipsize(TextFormat("illisible : %s", it->err), 18, L.x + L.w - cLen - 10), cLen, ty + 3, 18, (Color){ 255, 160, 160, 255 });
        }
    }
    if (lvN > L.rows) {   // barre de défilement
        int bh = L.rows * L.rowH, th = bh * L.rows / lvN; if (th < 20) th = 20;
        int tyy = L.top + (bh - th) * lvFirst / (lvN - L.rows);
        DrawRectangle(L.x + L.w + 2, L.top, 4, bh, (Color){ 255, 255, 255, 30 });
        DrawRectangle(L.x + L.w + 2, tyy, 4, th, (Color){ 255, 255, 255, 140 });
    }
    // touches (2 rangées de 4), cliquables ; réduites si la fenêtre est étroite
    for (int row = 0; row < 2; row++) {
        int kh = L.keyH, fs = 20, tot;
        for (;;) {
            tot = 0;
            for (int a = row * 4; a < row * 4 + 4; a++) tot += DrawKeySeq(LV_ACTIONS[a].keys, 0, 0, kh, false) + 10 + MeasureTextF(LV_ACTIONS[a].what, fs) + 34;
            tot -= 34;
            if (tot <= W - 40 || kh <= 18) break;
            kh -= 2; fs = kh * 2 / 3;
        }
        int nx = W / 2 - tot / 2, ny = row ? L.keyY1 : L.keyY0;
        for (int a = row * 4; a < row * 4 + 4; a++) {
            bool usable = lvN > 0 || a == LA_NEW || a == LA_PASTE || a == LA_FOLDER || a == LA_BACK;
            int x0 = nx;
            nx += DrawKeySeq(LV_ACTIONS[a].keys, nx, ny, kh, true) + 10;
            Color tc = !usable ? (Color){ 140, 150, 170, 255 } : a == LA_COPY || a == LA_PASTE ? (Color){ 255, 200, 80, 255 } : WHITE;
            DrawTextF(LV_ACTIONS[a].what, nx, ny + (kh - fs) / 2, fs, tc);
            nx += MeasureTextF(LV_ACTIONS[a].what, fs);
            lvActRect[a] = (Rectangle){ (float)x0 - 4, (float)ny - 4, (float)(nx - x0 + 8), (float)kh + 10 };
            if (CheckCollisionPointRec(GetMousePosition(), lvActRect[a]) && lvConfirmDel < 0)
                DrawRectangleRoundedLinesEx(lvActRect[a], 0.3f, 6, 2, (Color){ 255, 255, 255, 120 });
            nx += 34;
        }
    }
    // aide : partager un niveau
    const char *h1 = "Partager : C copie le niveau en texte, colle-le dans un message. Ton ami le copie, puis Ctrl+V ici.";
    const char *h2 = "Ou envoie le fichier .vniv (O ouvre le dossier) : il suffit de le glisser sur la fenêtre du jeu.";
    int hs = FitSize(h1, 18, W - 40); int hs2 = FitSize(h2, 18, W - 40); if (hs2 < hs) hs = hs2;
    DrawTextCS(h1, W / 2, L.help0, hs, (Color){ 200, 220, 255, 255 });
    DrawTextCS(h2, W / 2, L.help0 + 22, hs, (Color){ 200, 220, 255, 255 });
    const char *dir = TextFormat("Dossier : %s", LvDir());
    DrawTextCS(dir, W / 2, Hh - 22, FitSize(dir, 14, W - 20), (Color){ 170, 185, 210, 255 });
    // confirmation de suppression
    if (lvConfirmDel >= 0 && lvConfirmDel < lvN) {
        DrawRectangle(0, 0, W, Hh, (Color){ 0, 0, 0, 140 });
        int bw = W - 80 < 640 ? W - 80 : 640, bh = 200, bx = W / 2 - bw / 2, by = Hh / 2 - bh / 2;
        DrawRectangleRounded((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 0.08f, 6, (Color){ 16, 22, 40, 245 });
        DrawRectangleRoundedLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 0.08f, 6, 2, (Color){ 255, 122, 24, 255 });
        DrawTextCS("Supprimer ce niveau ?", W / 2, by + 22, 30, WHITE);
        const char *nm = Ellipsize(lvItems[lvConfirmDel].name, 24, bw - 40);
        DrawTextCS(nm, W / 2, by + 64, 24, (Color){ 255, 200, 80, 255 });
        DrawTextCS("Le fichier sera effacé (son record aussi ne servira plus).", W / 2, by + 96, FitSize("Le fichier sera effacé (son record aussi ne servira plus).", 18, bw - 30), (Color){ 200, 210, 230, 255 });
        int k1 = DrawKeySeq("Entrée", 0, 0, 32, false) + 10 + MeasureTextF("supprimer", 22);
        int k2 = DrawKeySeq("Échap", 0, 0, 32, false) + 10 + MeasureTextF("annuler", 22);
        int kx = W / 2 - (k1 + 40 + k2) / 2, ky = by + bh - 56;
        lvYes = (Rectangle){ (float)kx - 6, (float)ky - 6, (float)k1 + 12, 46 };
        int w1 = DrawKeySeq("Entrée", kx, ky, 32, true) + 10;
        DrawTextF("supprimer", kx + w1, ky + 5, 22, (Color){ 255, 120, 120, 255 });
        kx += k1 + 40;
        lvNo = (Rectangle){ (float)kx - 6, (float)ky - 6, (float)k2 + 12, 46 };
        int w2 = DrawKeySeq("Échap", kx, ky, 32, true) + 10;
        DrawTextF("annuler", kx + w2, ky + 5, 22, WHITE);
    }
    DrawStatus();
}

// glisser-déposer d'un .vniv n'importe où : import (et ouverture de l'écran Mes niveaux si on n'est pas en course)
static void LevelsHandleDrop(const char *path) {
    char dest[1100];
    if (!LevelsImportFile(path, dest, sizeof dest)) return;
    bool busy = state == ST_COUNT || state == ST_RUN || state == ST_FINISH || state == ST_EDITOR || state == ST_VIEW;
    if (!busy) {
        char msg[600]; snprintf(msg, sizeof msg, "%s", statusMsg);
        LevelsOpen(); LevelsSelectPath(dest);
        Status(msg);
    }
}
