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
