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
// records des niveaux joueurs : un fichier par niveau, nommé d'après son empreinte (LvHash), même format
static const char *LevelSavePath(unsigned int hash) {
    static char dir[1100] = { 0 };
    if (!dir[0]) { snprintf(dir, sizeof dir, "%s/records-niveaux", SaveDir()); MakeDirectory(dir); }
    return TextFormat("%s/%08x.sav", dir, hash);
}
static const char *SavePath(int t) {
    if (t == CUSTOM_TRACK) return LevelSavePath(LvHash(&curLevel));
    return TextFormat("%s/piste%d.sav", SaveDir(), t + 1);
}
// record enregistré pour un niveau joueur (-1 si aucun)
static float LevelBestTime(unsigned int hash) {
    float b = -1;
    FILE *f = fopen(LevelSavePath(hash), "rb");
    if (!f) return -1;
    int magic = 0;
    if (!(fread(&magic, 4, 1, f) == 1 && magic == 0x56545331 && fread(&b, 4, 1, f) == 1 && b > 0)) b = -1;
    fclose(f);
    return b;
}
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
