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
