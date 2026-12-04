// ================================================================ Replays
// Format .vrep (portable) : en-tête little-endian écrit octet par octet + données compressées (DEFLATE).
//   "VREP" | u16 version | u8 piste | u8 drapeaux | f32 temps final | f32 durée | u32 empreinte piste
//   | i64 date (unix) | u8 images/s | u32 nb images | u32 nb événements | u32 taille brute | u32 taille compressée
//   | u32 somme de contrôle (FNV-1a des données brutes) | données
// Données : images (33 octets en v3, 28 en v1/v2, valeurs quantifiées) puis événements (f32 t, rgb, u8 len, texte).
// v4 (niveaux des joueurs seulement ; les pistes officielles s'écrivent toujours en v3) : drapeau 4 = niveau joueur
//   (octet piste = 255), en-tête suivi de u8 longueur + nom du niveau (UTF-8), et données suivies de
//   u32 longueur + texte du niveau (.vniv, LvSerialize) : le replay est autonome (niveau modifié, supprimé ou partagé).
#define REP_HZ 30
#define REP_MAX (REP_HZ * 600)          // 10 minutes max par replay
#define REP_MAX_EV 2048
#define REP_KEEP 10                      // dernières courses conservées
#define REP_VERSION 4                    // v2 : 6 pistes (l'entraînement passe de l'indice 3 à 6)
                                         // v3 : + état lissé de l'animation (tuckK, airK, boostK, squash) : pose 1:1
                                         // v4 : niveaux des joueurs (texte du niveau embarqué)
#define REP_VERSION_OFFICIAL 3           // version écrite pour les pistes officielles (lisibles par les anciens jeux)
#define REP_FL_CUSTOM 4
#define REP_FRAME_BYTES_V2 28
#define REP_FRAME_BYTES 33
static const char *TRACK_TITLES[NUM_MENU] = { "1 - INITIATION", "2 - COULOIR", "3 - VERTIGE", "4 - CANYON", "5 - ARCHIPEL", "6 - NEON", "ENTRAINEMENT" };
static const char *TRACK_FILE[NUM_MENU] = { "Piste1", "Piste2", "Piste3", "Piste4", "Piste5", "Piste6", "Entrainement" };

typedef struct { float s, x, y, a, pitch, lean, spin, flip, speed, meter, crouch, grabBlend, steer; unsigned char grab, flags;
                 float tuckK, airK, boostK, squash; } RFrame; // v3 : animation telle qu'affichée en jeu
enum { RF_TUCK = 1, RF_BOOST = 2, RF_DRIFT = 4, RF_AIR = 8, RF_FLIPDIAG = 16, RF_OFF = 32 };
typedef struct { float t; Color c; char text[48]; } REvent;
typedef struct { int track; bool finished; float finishTime, duration; unsigned int trackHash; long long date; int nframes, nevents; int version;
                 char levelName[LV_NAME]; } RHeader;   // levelName : niveau joueur (track == CUSTOM_TRACK)
// titre / préfixe de fichier de la piste d'un replay (protège les tableaux de taille NUM_MENU)
static const char *TrackTitle(const RHeader *h) {
    if (h->track == CUSTOM_TRACK) return h->levelName[0] ? h->levelName : "Niveau sans nom";
    return h->track >= 0 && h->track < NUM_MENU ? TRACK_TITLES[h->track] : "?";
}
// nom de fichier sûr (Windows : pas de <>:"/\|?*, ni de caractère de contrôle ; ASCII seulement)
static void SafeFileName(const char *in, char *out, int n) {
    int k = 0;
    for (const unsigned char *c = (const unsigned char *)in; *c && k < n - 1; c++) {
        unsigned char ch = *c;
        if (ch == 0xC3 && c[1] >= 0x80 && c[1] < 0xC0) {   // lettre accentuée latine (é, à, ç...) : lettre sans accent
            static const char L1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo_ouuuuyty";
            ch = (unsigned char)L1[c[1] - 0x80]; c++;
        }
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-') out[k++] = (char)ch;
        else if (ch >= 0x80 && (ch & 0xC0) == 0x80) continue;          // suite d'un caractère UTF-8 : ignorée
        else if (k > 0 && out[k - 1] != '_') out[k++] = '_';
    }
    while (k > 0 && out[k - 1] == '_') k--;
    out[k] = 0;
    if (!k) snprintf(out, n, "niveau");
}
static const char *TrackFileTag(const RHeader *h) {
    static char b[64];
    if (h->track != CUSTOM_TRACK) return h->track >= 0 && h->track < NUM_MENU ? TRACK_FILE[h->track] : "Piste";
    char s[40]; SafeFileName(h->levelName, s, sizeof s);
    snprintf(b, sizeof b, "Niveau-%s", s);
    return b;
}

static RFrame recR[REP_MAX]; static int nRecR = 0;
static REvent recE[REP_MAX_EV]; static int nRecE = 0;
static bool recActive = false, recFinished = false;
static float repTime = 0, recFinishTime = 0;
static int recTrackIdx = 0; static unsigned int recHash = 0;
static char recLevelText[LV_TEXT_MAX]; static int recLevelLen = 0;   // niveau joueur enregistré (texte .vniv)
static char recLevelName[LV_NAME] = "";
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

// lvText/lvLen : texte du niveau joueur (h->track == CUSTOM_TRACK) ; ignorés pour les pistes officielles
static bool WriteReplayFile(const char *path, const RHeader *h, const RFrame *fr, const REvent *ev, const char *lvText, int lvLen) {
    Buf pl = { 0 }, out = { 0 };
    bool custom = h->track == CUSTOM_TRACK;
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
    if (custom) { if (lvLen < 0 || !lvText) lvLen = 0; BU32(&pl, (unsigned)lvLen); if (lvLen) BBytes(&pl, lvText, lvLen); }
    int clen = 0;
    unsigned char *comp = CompressData(pl.d, pl.n, &clen);
    bool ok = false;
    if (comp) {
        BBytes(&out, "VREP", 4); BU16(&out, custom ? REP_VERSION : REP_VERSION_OFFICIAL); BU8(&out, custom ? 255 : h->track);
        BU8(&out, (h->finished ? 1 : 0) | (h->track == TRAINING ? 2 : 0) | (custom ? REP_FL_CUSTOM : 0));
        BF32(&out, h->finishTime); BF32(&out, h->duration); BU32(&out, h->trackHash); BI64(&out, h->date);
        BU8(&out, REP_HZ); BU32(&out, h->nframes); BU32(&out, h->nevents); BU32(&out, pl.n); BU32(&out, clen);
        BU32(&out, Fnv1a(pl.d, pl.n));
        if (custom) { int nl = (int)strlen(h->levelName); if (nl > LV_NAME - 1) nl = LV_NAME - 1; BU8(&out, nl); BBytes(&out, h->levelName, nl); }
        BBytes(&out, comp, clen);
        ok = SaveFileData(path, out.d, out.n);
        MemFree(comp);
    }
    MemFree(pl.d); MemFree(out.d);
    return ok;
}

// lit l'en-tête (et optionnellement les données) ; tout est vérifié, un fichier abîmé est refusé proprement
// lvOut (facultatif, avec frOut) : texte du niveau joueur embarqué (v4), à libérer avec MemFree ; NULL sinon
static bool ParseReplay(const unsigned char *data, int size, RHeader *h, RFrame **frOut, REvent **evOut, char **lvOut) {
    Rd r = { data, size, 0, false };
    if (lvOut) *lvOut = NULL;
    if (size < 49 || memcmp(data, "VREP", 4) != 0) return false;
    r.p = 4;
    unsigned ver = RU16(&r);
    if (ver < 1 || ver > REP_VERSION) return false;
    h->version = (int)ver;
    h->levelName[0] = 0;
    unsigned fbytes = ver >= 3 ? REP_FRAME_BYTES : REP_FRAME_BYTES_V2;
    h->track = RU8(&r); unsigned fl = RU8(&r); h->finished = fl & 1;
    if (fl & 2) h->track = TRAINING; // drapeau "entraînement" : vaut pour v1 (indice 3) comme pour v2
    bool custom = ver >= 4 && (fl & REP_FL_CUSTOM);
    if (custom) h->track = CUSTOM_TRACK;
    h->finishTime = RF32(&r); h->duration = RF32(&r); h->trackHash = RU32(&r); h->date = RI64(&r);
    unsigned hz = RU8(&r); h->nframes = (int)RU32(&r); h->nevents = (int)RU32(&r);
    unsigned raw = RU32(&r), clen = RU32(&r), sum = RU32(&r);
    if (custom) {   // nom du niveau (caractères de contrôle remplacés)
        unsigned nl = RU8(&r); if (nl > LV_NAME - 1) return false;
        for (unsigned k = 0; k < nl; k++) { unsigned ch = RU8(&r); h->levelName[k] = ch < 32 || ch == 127 ? '?' : (char)ch; }
        h->levelName[nl] = 0;
    }
    if (r.err || (h->track >= NUM_MENU && !custom) || hz != REP_HZ || h->nframes < 2 || h->nframes > REP_MAX || h->nevents < 0 || h->nevents > REP_MAX_EV) return false;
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
    char *lv = NULL;
    if (custom && !p.err) {   // texte du niveau embarqué
        unsigned ln = RU32(&p);
        if (p.err || ln > LV_TEXT_MAX || ln > (unsigned)(p.n - p.p)) p.err = true;
        else {
            lv = MemAlloc(ln + 1);
            memcpy(lv, p.d + p.p, ln); lv[ln] = 0; p.p += ln;
        }
    }
    MemFree(dec);
    if (p.err) { MemFree(fr); MemFree(ev); if (lv) MemFree(lv); return false; }
    *frOut = fr; *evOut = ev;
    if (lvOut) *lvOut = lv; else if (lv) MemFree(lv);
    return true;
}
static bool ReadReplayHeader(const char *path, RHeader *h) {
    int size = 0; unsigned char *d = LoadFileData(path, &size);
    if (!d) return false;
    bool ok = ParseReplay(d, size, h, NULL, NULL, NULL);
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
    const char *tag = TrackFileTag(h);
    if (h->finished) { int m = (int)(h->finishTime / 60); snprintf(out, n, "%s_%02dm%06.3fs_%s", tag, m, h->finishTime - m * 60, date); }
    else if (h->track == TRAINING) snprintf(out, n, "%s_%s", tag, date);
    else snprintf(out, n, "%s_abandon_%s", tag, date);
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
    recTrackIdx = curTrack; recHash = curTrackHash; recActive = !editorTesting;   // pas de replay pendant un test d'éditeur
    lastReplayPath[0] = 0;
    recLevelLen = 0; recLevelName[0] = 0;
    if (curTrack == CUSTOM_TRACK && recActive) {   // le niveau est figé au départ : le replay reste juste si on l'édite ensuite
        recLevelLen = LvSerialize(&curLevel, recLevelText, sizeof recLevelText);
        if (recLevelLen < 0) recLevelLen = 0;
        snprintf(recLevelName, sizeof recLevelName, "%s", curLevel.name);
    }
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
    if (recTrackIdx == CUSTOM_TRACK) {
        if (recLevelLen <= 0) return;   // niveau non sérialisable : replay impossible à relire, on n'écrit rien
        snprintf(h.levelName, sizeof h.levelName, "%s", recLevelName);
    }
    // nom horodaté + compteur à 3 chiffres qui ne fait qu'augmenter (jamais de réutilisation d'un
    // numéro libéré par la purge) : l'ordre alphabétique est toujours l'ordre chronologique
    static long long seqTs = -1; static int seq = 0;
    if (h.date != seqTs) { seqTs = h.date; seq = 0; }
    char path[1200];
    do { snprintf(path, sizeof path, "%s/run_%012lld_%03d.vrep", ReplayDir(0), h.date, seq++); } while (FileExists(path) && seq < 1000);
    if (WriteReplayFile(path, &h, recR, recE, recLevelText, recLevelLen)) { snprintf(lastReplayPath, sizeof lastReplayPath, "%s", path); PruneRecent(); }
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
    RHeader h; RFrame *fr = NULL; REvent *ev = NULL; char *lv = NULL;
    bool ok = d && ParseReplay(d, size, &h, &fr, &ev, &lv);
    if (d) UnloadFileData(d);
    if (!ok) { Status(TextFormat("Replay illisible : %s", GetFileName(path))); return false; }
    if (h.track == CUSTOM_TRACK) {   // niveau joueur : on reconstruit la piste à partir du texte embarqué
        static Level tmp; char err[200] = "";
        bool lok = lv && LvParse(&tmp, lv, err, sizeof err);
        if (lv) MemFree(lv);
        if (!lok) { MemFree(fr); MemFree(ev); Status(TextFormat("Niveau du replay illisible%s%s", err[0] ? " : " : "", err)); return false; }
        curLevel = tmp;
        loadedTrack = -1;   // reconstruction forcée
    } else if (lv) MemFree(lv);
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
    char tb[40]; snprintf(tb, sizeof tb, "%s", TrackTitle(h));
    if (h->track == CUSTOM_TRACK && strlen(tb) > 22) {   // nom long : coupé sur une frontière de caractère UTF-8
        int k = 20; while (k > 0 && ((unsigned char)tb[k] & 0xC0) == 0x80) k--;
        tb[k] = 0; strcat(tb, "..");
    }
    return TextFormat("%-16s  %-10s   %s   (%d:%02d)", tb, resb, date, m, s);
}
static void DrawStatus(void) {
    if (statusT <= 0 || !statusMsg[0]) return;
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    int sz = 20; while (sz > 12 && MeasureTextF(statusMsg, sz) > W - 40) sz -= 2;
    int w = MeasureTextF(statusMsg, sz) + 30, y = state == ST_REPLAYS ? Hh - 112 : state == ST_LEVELS ? Hh - 200 : 118;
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
    {   // nom de niveau joueur possiblement long : police réduite pour rester dans le cadre
        const char *hl = TextFormat("%s   %s   %s", TrackTitle(&vH), vH.finished ? FmtTime(vH.finishTime) : (vH.track == TRAINING ? "libre" : "abandon"), date);
        int hs = 18; while (hs > 10 && MeasureTextF(hl, hs) > 540) hs--;
        DrawTextShadow(hl, 22, 54 + (18 - hs) / 2, hs, (Color){ 220, 230, 255, 255 });
    }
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
