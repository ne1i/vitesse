// ================================================================ Écran des tricks : démos animées en 3D
typedef struct { char key; float t0, t1; } DemoEv;   // 'K' spin (↑), 'B' spin backside (Q+↑), 'L' flip (→), 'H' (←) / 'J' (↓) grab tenu de t0 à t1
typedef struct { const char *name, *keys, *desc; float air; DemoEv ev[6]; int nev; } TrickDemo;
static const TrickDemo DEMOS[] = {
    { "Mute", "GAUCHE", "Main avant sur la carre. Garde la flèche gauche appuyée.", 1.7f, { { 'H', 0.15f, 1.35f } }, 1 },
    { "Indy", "BAS", "Main arrière sur la carre. Garde la flèche bas appuyée.", 1.7f, { { 'J', 0.15f, 1.35f } }, 1 },
    { "Truck Driver", "GAUCHE + BAS", "Les deux mains en même temps.", 1.7f, { { 'H', 0.15f, 1.35f }, { 'J', 0.15f, 1.35f } }, 2 },
    { "360", "HAUT HAUT", "Chaque flèche haut = 180°. Avec Q : backside.", 1.6f, { { 'K', 0.15f, 0 }, { 'K', 0.21f, 0 } }, 2 },
    { "Backflip", "DROITE", "Un flip arrière, bien droit.", 1.6f, { { 'L', 0.15f, 0 } }, 1 },
    { "Rodeo 540", "HAUT > DROITE", "Rotation puis flip : désaxé.", 1.7f, { { 'K', 0.15f, 0 }, { 'L', 0.21f, 0 } }, 2 },
    { "Misty 540", "DROITE > HAUT", "Flip puis rotation.", 1.7f, { { 'L', 0.15f, 0 }, { 'K', 0.21f, 0 } }, 2 },
    { "Double Cork 1080", "HAUT HAUT HAUT DROITE DROITE", "Le gros morceau : il faut un grand saut.", 2.05f,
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
