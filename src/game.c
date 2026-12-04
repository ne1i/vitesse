// ---------------------------------------------------------------- Game state
enum { ST_MENU, ST_COUNT, ST_RUN, ST_FINISH, ST_REPLAYS, ST_VIEW, ST_TRICKS, ST_EDITOR, ST_LEVELS };
static int state = ST_MENU;
static int curTrack = 0, loadedTrack = -1;
static float runTime = 0, countT = 0, finishTime = 0, menuS = 0, menuTime = 0;
static int cpIdx = 0;
static bool newRecord = false;
static float splitDelta = 0, splitShow = 0;
static float prevBest = -1;
static Camera3D cam;
static float camOffY = 2, fovS = 60;
static float ghostTime = 0;
static unsigned int curTrackHash = 0;
static int menuTrack = 0;                  // dernière piste choisie dans le menu (curTrack peut valoir CUSTOM_TRACK)
static unsigned int loadedLevelHash = 0;   // empreinte de curLevel quand T a été construite depuis lui
static bool editorTesting;                 // défini (initialisé) dans editor.c
static void FinalizeReplay(void);
static void StartRecording(void);
// nom affiché de la piste en cours (niveau joueur : son nom)
static const char *CurTrackName(void) { return curTrack == CUSTOM_TRACK ? curLevel.name : T.name; }

static void LoadTrack(int i) {
    if (T.loaded) {
        T.model.materials[0].shader = (Shader){ rlGetShaderIdDefault(), rlGetShaderLocsDefault() };
        UnloadModel(T.model);
        T.loaded = false;
    }
    if (i == TRAINING) { TrackTraining(); bestG.has = false; bestG.n = 0; }
    else if (i == CUSTOM_TRACK) {   // niveau joueur (curLevel) : record et fantôme propres au niveau (pas en test)
        LvBuildTrack(&curLevel); loadedLevelHash = LvHash(&curLevel);
        if (editorTesting) { bestG.has = false; bestG.n = 0; } else LoadSave(CUSTOM_TRACK);
    }
    else { TRACKS[i](); LoadSave(i); }
    loadedTrack = i;
    // empreinte grossière de la piste (arrondie : identique sous Linux et Windows)
    unsigned int h = 2166136261u;
    #define MIXH(v) do { h ^= (unsigned int)(v); h *= 16777619u; } while (0)
    MIXH(T.n); MIXH((int)T.finishS); MIXH(T.nobj); MIXH(T.nlip);
    if (T.theme != TH_SNOW || T.nresp) { MIXH(T.theme); MIXH(T.nresp); } // pistes 1-3 : empreinte inchangée
    for (int k = 0; k < T.n; k++) if (T.smp[k].kind != K_GROUND) MIXH(k * 4 + T.smp[k].kind);
    for (int k = 0; k < T.n; k += 100) { MIXH((int)lroundf(T.smp[k].h)); MIXH((int)lroundf(T.smp[k].w)); }
    for (int k = 0; k < T.nobj; k++) { MIXH(T.obj[k].type); MIXH((int)lroundf(T.obj[k].s)); MIXH((int)lroundf(T.obj[k].x)); }
    #undef MIXH
    curTrackHash = h;
    Vector3 fc = { TH->fog.r / 255.0f, TH->fog.g / 255.0f, TH->fog.b / 255.0f };
    float fd = TH->fogDen;
    if (IsWindowReady()) {
        SetShaderValue(fogShader, locFogColor, &fc, SHADER_UNIFORM_VEC3);
        SetShaderValue(fogShader, locFogDensity, &fd, SHADER_UNIFORM_FLOAT);
        SetRiderFog(fc, fd);
    }
}

static void ResetSnow(void) {
    for (int i = 0; i < NUM_SNOW; i++) {
        float s = P.s + frange(-10, 220); float hw = HW(s) + 15;
        snow[i] = TPosG(s, frange(-hw, hw), frange(0.3f, 15));
    }
}

static void ResetRun(bool countdown) {
    FinalizeReplay();
    if (curTrack == CUSTOM_TRACK) {   // niveau joueur : reconstruit s'il a changé (éditeur), sinon recharge juste le record
        if (loadedTrack != curTrack || LvHash(&curLevel) != loadedLevelHash) LoadTrack(curTrack);
        else if (editorTesting) { bestG.has = false; bestG.n = 0; }
        else LoadSave(CUSTOM_TRACK);
    } else if (loadedTrack != curTrack) LoadTrack(curTrack);
    for (int i = 0; i < T.nobj; i++) T.obj[i].used = T.obj[i].passed = false;
    for (int i = 0; i < T.ntree; i++) T.tree[i].hit = false;
    memset(&P, 0, sizeof P);
    P.s = P.prevS = T.startS; P.x = 0; P.v = 18; P.meter = 0.25f;
    P.y = H(P.s);
    Sample sm = S_at(P.s);
    P.vy = -sinf(sm.theta) * P.v; P.pitch = -sm.theta;
    runTime = 0; ghostTime = 0; countT = 1.5f; cpIdx = 0; nRec = 0; newRecord = false; splitShow = 0;
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    for (int i = 0; i < 6; i++) popups[i].life = 0;
    gShake = 0; gFlash = 0;
    ResetSnow();
    camOffY = 2.0f;
    P.lastSafeS = P.s; gFalls = 0;
    gCamSnap = true;
    if (countdown) state = ST_COUNT;
    else { state = ST_RUN; countT = 0; }
    StartRecording();
}

static Input ReadInput(void) {
    Input in = { 0 };
    // Q/D tourner (A sur QWERTY), Z/S en l'air : tangage (W sur QWERTY), S au sol : aéro + collé
    in.left = IsKeyDown(KEY_A) || IsKeyDown(KEY_Q);
    in.right = IsKeyDown(KEY_D);
    in.up = IsKeyDown(KEY_W) || IsKeyDown(KEY_Z);
    in.down = IsKeyDown(KEY_S);
    in.upPressed = IsKeyPressed(KEY_SPACE);                                      // Espace : ollie
    in.boost = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);         // Maj : boost
    in.drift = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);     // Ctrl : drift
    // flèches : tricks (← Mute, ↓ Indy, ↑ spin, → flip)
    in.gH = IsKeyDown(KEY_LEFT); in.gJ = IsKeyDown(KEY_DOWN);
    in.kPressed = IsKeyPressed(KEY_UP); in.lPressed = IsKeyPressed(KEY_RIGHT);
    return in;
}

static const char *FmtTime(float t) {
    if (t < 0) return "--:--.---";
    int m = (int)(t / 60); float s = t - m * 60;
    return TextFormat("%02d:%06.3f", m, s);
}

static void DrawTextC(const char *t, int cx, int y, int size, Color c) {
    DrawTextF(t, cx - MeasureTextF(t, size) / 2, y, size, c);
}
static void DrawTextShadow(const char *t, int x, int y, int size, Color c) {
    DrawTextF(t, x + 2, y + 2, size, (Color){ 0, 0, 0, 120 });
    DrawTextF(t, x, y, size, c);
}
static void DrawTextCS(const char *t, int cx, int y, int size, Color c) {
    DrawTextShadow(t, cx - MeasureTextF(t, size) / 2, y, size, c);
}

// prédiction du point d'atterrissage (pente)
static bool PredictLanding(const Player *p, float *thetaLand) {
    float s = p->s, x = p->x, y = p->y, vh = p->vh, vy = p->vy, a = p->a;
    float dt = 1.0f / 60;
    for (int i = 0; i < 900; i++) {
        Sample sm = S_at(s);
        vy -= GRAV * dt;
        float denom = fmaxf(0.3f, 1 - sm.k * x);
        float ds = vh * cosf(a) / denom * dt;
        s += ds; x += vh * sinf(a) * dt; a -= sm.k * ds; y += vy * dt;
        if (y <= GroundY(s, x)) { *thetaLand = S_at(s).theta; return true; }
    }
    return false;
}

static void UpdateCamera3(float dt, bool snap) {
    Sample sm = S_at(P.s);
    float spd = PlayerSpeed(&P);
    float psiC = sm.psi - P.a * 0.5f;
    Vector3 dir = TDir(psiC);
    float camDist = 6.5f + spd * 0.02f;
    float camH = 4.0f + spd * 0.015f;
    Vector3 pp = PlayerPos(&P);
    Vector3 want = Vector3Add(Vector3Subtract(pp, Vector3Scale(dir, camDist)), (Vector3){ 0, camH, 0 });
    if (gCamSnap) { snap = true; gCamSnap = false; }
    // lissage de la hauteur relativement à la piste nominale (définie partout, même au-dessus du vide)
    float href = H(P.s - camDist);
    float off = want.y - href;
    if (snap) camOffY = off; else camOffY += (off - camOffY) * fminf(1, dt * 10);
    want.y = href + camOffY;
    float gH = GroundY(P.s - camDist, P.x);
    if (HasGround(gH) && want.y < gH + 0.8f) want.y = gH + 0.8f; // jamais sous le sol
    float look = 32.0f + spd * 0.12f;
    Vector3 target = Vector3Add(pp, Vector3Scale(dir, look));
    // regarde la pente devant, relativement au joueur (reste correct en l'air)
    float gp = GroundY(P.s, P.x); if (!HasGround(gp)) gp = H(P.s);
    target.y = P.y + 0.5f + (H(P.s + look) - gp) * 0.85f;
    // tremblement
    float shk = gShake * 0.12f + (spd > 50 ? (spd - 50) * 0.0012f : 0) + (P.boosting ? 0.05f : 0);
    want.x += frange(-1, 1) * shk; want.y += frange(-1, 1) * shk; want.z += frange(-1, 1) * shk;
    cam.position = want; cam.target = target; cam.up = (Vector3){ 0, 1, 0 };
    float fovT = 58 + Clamp((spd - 20) * 0.4f, 0, 42) + (P.boosting ? 8 : 0);
    if (snap) fovS = fovT; else fovS += (fovT - fovS) * fminf(1, dt * 4);
    cam.fovy = fovS; cam.projection = CAMERA_PERSPECTIVE;
}

static void UpdateEffects(float dt, bool running) {
    gShake = fmaxf(0, gShake - dt * 4);
    gFlash = fmaxf(0, gFlash - dt * 1.5f);
    for (int i = 0; i < 6; i++) popups[i].life -= dt;
    splitShow -= dt;
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        q->life -= dt; q->v.y -= 12 * dt;
        q->p = Vector3Add(q->p, Vector3Scale(q->v, dt));
    }
    // neige ambiante : recycler derrière la caméra
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    for (int i = 0; i < NUM_SNOW; i++) {
        snow[i].y += TH->partFall * dt;
        Vector3 d = Vector3Subtract(snow[i], cam.position);
        if (Vector3DotProduct(d, fwd) < -2 || Vector3Length(d) > 260) {
            float s = P.s + frange(30, 230); float hw = HW(s) + 15;
            snow[i] = TPosG(s, frange(-hw, hw), frange(0.3f, 15));
        }
    }
    if (!running) return;
    // gerbes de neige quand on carve / drift
    float spd = PlayerSpeed(&P);
    if (!RealAir(&P)) {
        float rate = fabsf(P.steer) * spd * 1.2f + (P.drift ? spd * 2.5f : 0) + (P.offTrack ? spd * 4.0f : 0);
        sprayAcc += rate * dt;
        Sample sm = S_at(P.s);
        Vector3 vel = PlayerVel(&P), r = TRight(sm.psi - P.a);
        Vector3 pos = PlayerPos(&P);
        while (sprayAcc > 1) {
            sprayAcc -= 1;
            float side = P.offTrack ? frange(-1, 1) : (P.steer > 0 ? -1.0f : 1.0f);
            Vector3 v = Vector3Add(Vector3Scale(vel, 0.75f), Vector3Scale(r, side * frange(4, 12)));
            v.y += frange(2, 6);
            Spawn(Vector3Add(pos, (Vector3){ frange(-0.3f, 0.3f), 0.1f, frange(-0.3f, 0.3f) }), v, frange(0.25f, 0.55f), frange(0.06f, 0.16f), TH->spray);
        }
    }
    if (P.boosting) {
        Sample sm = S_at(P.s);
        Vector3 vel = PlayerVel(&P), d = TDir(sm.psi - P.a);
        Vector3 pos = Vector3Add(PlayerPos(&P), (Vector3){ 0, 0.6f, 0 });
        for (int k = 0; k < 3; k++)
            Spawn(Vector3Subtract(pos, Vector3Scale(d, 0.6f)), Vector3Add(Vector3Scale(vel, 0.93f), (Vector3){ frange(-2, 2), frange(-1, 2), frange(-2, 2) }), frange(0.12f, 0.25f), frange(0.08f, 0.18f), (Color){ 0, frange(180, 255), 255, 255 });
    }
}

static void DrawSpeedFX(float dt, float spd, bool boosting) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    Vector2 c = { W * 0.5f, Hh * 0.42f };
    float R = sqrtf((float)(W * W + Hh * Hh)) * 0.5f;
    float inten = Clamp((spd - 40) / 70.0f, 0, 1) + (boosting ? 0.4f : 0);
    for (int i = 0; i < NUM_LINES; i++) {
        SpeedLine *l = &slines[i];
        l->r += dt * (0.3f + spd * 0.035f) * l->r;
        if (l->r > 1.4f || l->r <= 0) { l->r = frange(0.15f, 0.5f); l->ang = frange(0, 2 * PI); l->len = frange(0.05f, 0.25f); l->w = frange(1, 3.5f); }
        if (inten <= 0.01f) continue;
        Vector2 d = { cosf(l->ang), sinf(l->ang) };
        float r0 = l->r * R, r1 = (l->r + l->len * (spd / 80.0f)) * R;
        Color col = boosting ? (Color){ 150, 230, 255, 255 } : WHITE;
        col.a = (unsigned char)(Clamp(inten * 160 * Clamp(l->r * 1.5f, 0, 1), 0, 255));
        DrawLineEx((Vector2){ c.x + d.x * r0, c.y + d.y * r0 }, (Vector2){ c.x + d.x * r1, c.y + d.y * r1 }, l->w, col);
    }
    // vignette
    float v = Clamp((spd - 50) / 80.0f, 0, 0.7f);
    Color vc = boosting ? (Color){ 0, 120, 255, 0 } : (Color){ 10, 20, 40, 0 };
    unsigned char va = (unsigned char)(v * 200 + (boosting ? 60 : 0));
    Color vs = vc; vs.a = va;
    int e = W / 6;
    DrawRectangleGradientH(0, 0, e, Hh, vs, vc);
    DrawRectangleGradientH(W - e, 0, e, Hh, vc, vs);
    DrawRectangleGradientV(0, 0, W, Hh / 6, vs, vc);
    DrawRectangleGradientV(0, Hh - Hh / 6, W, Hh / 6, vc, vs);
    if (gFlash > 0) { Color f = gFlashCol; f.a = (unsigned char)(gFlash * 255 * 0.5f); DrawRectangle(0, 0, W, Hh, f); }
}

static void DrawPopups(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    for (int i = 0; i < 6; i++) {
        Popup *q = &popups[i];
        if (q->life <= 0) continue;
        float a = Clamp(q->life / 0.3f, 0, 1);
        float k = 1 - q->life / q->max;
        int size = (int)(46 - i * 6 + (k < 0.1f ? (0.1f - k) * 200 : 0));
        while (size > 14 && MeasureTextF(q->text, size) > W - 40) size -= 2;
        Color c = q->col; c.a = (unsigned char)(255 * a);
        DrawTextCS(q->text, W / 2, (int)(Hh * 0.22f + i * 46 - k * 20), size, c);
    }
}

// touche dessinée façon clavier ; renvoie sa largeur
static int DrawKey(const char *label, int x, int y, int h) {
    int fs = h * 52 / 100;
    int w = MeasureTextF(label, fs) + h * 6 / 10;
    if (w < h) w = h;
    DrawRectangleRounded((Rectangle){ (float)x, (float)y + 3, (float)w, (float)h }, 0.25f, 6, (Color){ 120, 130, 150, 255 });
    DrawRectangleRounded((Rectangle){ (float)x, (float)y, (float)w, (float)h }, 0.25f, 6, (Color){ 244, 246, 250, 255 });
    DrawTextF(label, x + (w - MeasureTextF(label, fs)) / 2, y + (h - fs) / 2 - 1, fs, (Color){ 28, 32, 44, 255 });
    return w;
}
// une touche ; jetons spéciaux HAUT BAS GAUCHE DROITE : flèches dessinées. draw = false : largeur seulement
static int DrawKeyTok(const char *tok, int x, int y, int h, bool draw) {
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
// suite de touches : "HAUT HAUT", "GAUCHE + BAS", "HAUT > DROITE" ; renvoie la largeur
static int DrawKeySeq(const char *seq, int x, int y, int h, bool draw) {
    char buf[64]; snprintf(buf, sizeof buf, "%s", seq);
    int cx = x;
    for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
        if (!strcmp(tok, "+") || !strcmp(tok, ">")) {
            const char *sep = tok[0] == '>' ? "puis" : "+";
            int fs = h * 45 / 100;
            if (draw) DrawTextF(sep, cx + 4, y + (h - fs) / 2, fs, (Color){ 220, 230, 250, 255 });
            cx += MeasureTextF(sep, fs) + 10;
        } else {
            int w = DrawKeyTok(tok, cx, y, h, draw);
            cx += w + 6;
        }
    }
    return cx - x;
}

static void DrawHUD(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    float spd = PlayerSpeed(&P);
    // vitesse
    const char *st = TextFormat("%d", (int)(spd * 3.6f));
    Color sc = P.boosting ? (Color){ 0, 230, 255, 255 } : (spd * 3.6f > 250 ? (Color){ 255, 220, 60, 255 } : WHITE);
    int sw = MeasureTextF(st, 80);
    DrawTextShadow(st, 28, Hh - 140, 80, sc);
    DrawTextShadow("km/h", 28 + sw + 10, Hh - 100, 30, WHITE);
    // jauge de boost
    int bw = 340, bx = 28, by = Hh - 50;
    DrawRectangle(bx - 3, by - 3, bw + 6, 24, (Color){ 0, 0, 0, 140 });
    Color mc = P.meter >= 0.999f ? ((int)(GetTime() * 8) % 2 ? (Color){ 0, 255, 255, 255 } : WHITE) : (Color){ 0, 190, 255, 255 };
    DrawRectangle(bx, by, (int)(bw * P.meter), 18, mc);
    for (int i = 1; i < 4; i++) DrawRectangle(bx + bw * i / 4 - 1, by, 2, 18, (Color){ 0, 0, 0, 120 });
    DrawTextShadow("BOOST [MAJ]", bx, by - 22, 18, WHITE);
    if (P.drift) {
        bool charging = !P.boosting && P.driftTime > 0.35f;
        const char *dt_ = charging ? "DRIFT - CHARGE" : "DRIFT";
        DrawTextShadow(dt_, bx + bw - MeasureTextF(dt_, 18), by - 22, 18, charging ? (Color){ 255, 200, 60, 255 } : (Color){ 200, 180, 140, 255 });
    }
    else if (P.tuck) DrawTextShadow("AERO + COLLE", bx + bw - MeasureTextF("AERO + COLLE", 18), by - 22, 18, (Color){ 150, 255, 150, 255 });
    if (curTrack == TRAINING) {
        int x = 18, y = 16, lh = 24;
        DrawRectangle(x - 8, y - 6, 470, 12 * lh + 14, (Color){ 0, 0, 0, 130 });
        DrawTextShadow("ENTRAINEMENT", x, y, 30, (Color){ 255, 220, 60, 255 }); y += 38;
        DrawTextShadow(TextFormat("Ralenti [T] : %s", slowmo ? "ON" : "OFF"), x, y, 20, slowmo ? (Color){ 120, 255, 160, 255 } : WHITE); y += lh;
        DrawTextShadow(TextFormat("Dernier : %s (%d)", lastComboName[0] ? lastComboName : "-", (int)lastComboScore), x, y, 18, WHITE); y += lh;
        DrawTextShadow(TextFormat("Meilleur : %s (%d)", bestComboName[0] ? bestComboName : "-", (int)bestComboScore), x, y, 18, (Color){ 255, 150, 255, 255 }); y += lh;
        DrawTextShadow(TextFormat("Reussis : %d    Chutes : %d", tricksLanded, tricksCrashed), x, y, 18, WHITE); y += lh;
        if (lastLandErr >= 0) DrawTextShadow(TextFormat("Dernier atterrissage : %.0f deg", lastLandErr), x, y, 18, LandColor(lastLandErr));
        y += lh + 8;
        static const char *help[4][6] = {   // paires touches / nom, par ligne
            { "GAUCHE", "Mute", "BAS", "Indy", "GAUCHE + BAS", "Truck Driver" },
            { "HAUT", "spin 180", "Q + HAUT", "backside", "DROITE", "flip" },
            { "HAUT DROITE", "Rodeo", "DROITE HAUT", "Misty", "HAUT HAUT", "360" },
            { "HAUT HAUT DROITE DROITE", "Cork 900", "HAUT HAUT HAUT DROITE DROITE", "1080", NULL, NULL },
        };
        for (int r = 0; r < 4; r++, y += lh) {
            int hx = x;
            for (int k = 0; k < 6 && help[r][k]; k += 2) {
                hx += DrawKeySeq(help[r][k], hx, y - 1, 20, true) + 2;
                DrawTextShadow(help[r][k + 1], hx, y, 18, (Color){ 200, 220, 255, 255 });
                hx += MeasureTextF(help[r][k + 1], 18) + 16;
            }
        }
        DrawTextShadow("Z/S en l'air : aligner avec la pente", x, y, 18, (Color){ 200, 220, 255, 255 });
    } else {
    // chrono
    float t = state == ST_FINISH ? finishTime : runTime;
    DrawTextShadow(FmtTime(t), 20, 16, 44, WHITE);
    if (editorTesting) DrawTextShadow("TEST DU NIVEAU   (ECHAP : retour a l'editeur)", 22, 64, 20, (Color){ 255, 200, 80, 255 });
    else DrawTextShadow(TextFormat("RECORD %s", bestG.has ? FmtTime(bestG.best) : "--:--.---"), 22, 64, 20, (Color){ 220, 230, 255, 255 });
    if (splitShow > 0) {
        Color c = splitDelta <= 0 ? (Color){ 80, 255, 120, 255 } : (Color){ 255, 80, 80, 255 };
        DrawTextShadow(TextFormat("%+.3f", splitDelta), 22, 90, 32, c);
    }
    // progression
    int pw = 420, px = W / 2 - pw / 2, py = 20;
    DrawRectangle(px, py, pw, 8, (Color){ 0, 0, 0, 120 });
    float prog = Clamp((P.s - T.startS) / (T.finishS - T.startS), 0, 1);
    DrawRectangle(px, py, (int)(pw * prog), 8, (Color){ 255, 120, 20, 255 });
    for (int i = 0; i < NUM_CP; i++) {
        float f = (T.cpS[i] - T.startS) / (T.finishS - T.startS);
        DrawRectangle(px + (int)(pw * f) - 1, py - 3, 3, 14, (Color){ 255, 200, 0, 255 });
    }
    GFrame g;
    if (GhostAt(ghostTime, &g)) {
        float gf = Clamp((g.s - T.startS) / (T.finishS - T.startS), 0, 1);
        DrawCircle(px + (int)(pw * gf), py + 4, 6, (Color){ 120, 200, 255, 220 });
    }
    DrawCircle(px + (int)(pw * prog), py + 4, 7, WHITE);
    DrawTextCS(CurTrackName(), W / 2, py + 14, 16, (Color){ 230, 235, 255, 220 });
    }
    if (P.offTrack) {
        float bl = 0.5f + 0.5f * sinf((float)GetTime() * 18);
        Color r0 = { 255, 30, 30, (unsigned char)(90 + 80 * bl) }, r1 = { 255, 30, 30, 0 };
        int e = W / 5;
        DrawRectangleGradientH(0, 0, e, Hh, r0, r1);
        DrawRectangleGradientH(W - e, 0, e, Hh, r1, r0);
        DrawTextCS("HORS PISTE", W / 2, Hh - 200, 34, (Color){ 255, 70, 70, (unsigned char)(150 + 105 * bl) });
    }
    // combo en cours
    if (P.air && P.nu > 0) {
        char cn[160]; ComboName(&P, cn, sizeof cn);
        float sc = ComboScore(&P);
        if (cn[0]) {
            int sz = 30; while (sz > 14 && MeasureTextF(cn, sz) > W - 60) sz -= 2;
            DrawTextCS(cn, W / 2, 62, sz, (Color){ 255, 150, 255, 255 });
            float b = ComboBonus(sc);
            const char *t = b > 0 ? TextFormat("%d pts   +%d%% a l'atterrissage", (int)sc, (int)(b * 100 + 0.5f)) : TextFormat("%d pts   (gros combo = vitesse)", (int)sc);
            DrawTextCS(t, W / 2, 62 + sz + 4, 20, b > 0 ? (Color){ 120, 255, 160, 255 } : (Color){ 230, 230, 255, 220 });
        }
        if (P.tActive || P.tqn > 0) DrawTextCS("EN ROTATION - PAS D'ATTERRISSAGE !", W / 2, Hh - 230, 22, (Color){ 255, 200, 60, 255 });
    }
    DrawPopups();
    // indicateur d'atterrissage
    if (RealAir(&P) && P.airTime > 0.15f) {
        float tl;
        if (PredictLanding(&P, &tl)) {
            Vector2 c = { W - 140.0f, Hh - 150.0f };
            float R = 80;
            DrawCircleV(c, R + 10, (Color){ 0, 0, 0, 120 });
            float err = LandErr(P.pitch, P.a, tl);
            Color bc = LandColor(err);
            DrawLineEx((Vector2){ c.x - cosf(tl) * R, c.y - sinf(tl) * R }, (Vector2){ c.x + cosf(tl) * R, c.y + sinf(tl) * R }, 4, (Color){ 255, 255, 255, 200 });
            Vector2 b0 = { c.x - cosf(P.pitch) * R * 0.75f, c.y + sinf(P.pitch) * R * 0.75f };
            Vector2 b1 = { c.x + cosf(P.pitch) * R * 0.75f, c.y - sinf(P.pitch) * R * 0.75f };
            DrawLineEx(b0, b1, 9, bc);
            DrawCircleV(b1, 7, bc);
            DrawTextCS("ATTERRISSAGE", (int)c.x, (int)(c.y + R + 14), 16, WHITE);
            DrawTextCS(TextFormat("%.0f deg", err), (int)c.x, (int)(c.y - R - 34), 20, bc);
            if (fabsf(P.a) > 10 * DEG) DrawTextCS("CAP !", (int)c.x, (int)(c.y - 10), 20, (Color){ 255, 120, 60, 255 });
        }
    }
}

static void DrawMenu(void) {
    int W = GetScreenWidth(), Hh = GetScreenHeight();
    DrawRectangleGradientV(0, 0, W, Hh, (Color){ 8, 16, 34, 170 }, (Color){ 8, 16, 34, 90 });
    DrawTextCS("VITESSE", W / 2, 28, 96, WHITE);
    DrawTextCS("Choisis ta piste avec Q / D", W / 2, 132, 22, (Color){ 210, 225, 255, 255 });
    for (int i = 0; i < NUM_MENU; i++) {
        int row = i < 4 ? 0 : 1, col = i < 4 ? i : i - 4, nrow = row ? NUM_MENU - 4 : 4;
        int x = W / 2 - (nrow * 228 - 20) / 2 + col * 228, y = 172 + row * 100;
        bool sel = i == curTrack;
        Rectangle r = { (float)x, (float)y, 208, 88 };
        DrawRectangleRounded(r, 0.14f, 6, sel ? (Color){ 255, 122, 24, 240 } : (Color){ 10, 14, 26, 170 });
        if (sel) DrawRectangleRoundedLinesEx(r, 0.14f, 6, 3, WHITE);
        static const char *names[NUM_MENU] = { "Initiation", "Couloir", "Vertige", "Canyon", "Archipel", "Néon", "Entraînement" };
        Color sub = sel ? (Color){ 255, 240, 225, 255 } : (Color){ 175, 190, 215, 255 };
        DrawTextC(i == TRAINING ? "MODE LIBRE" : TextFormat("PISTE %d", i + 1), x + 104, y + 10, 16, sub);
        DrawTextC(names[i], x + 104, y + 31, 28, WHITE);
        DrawTextC(i == TRAINING ? "tricks, sans chrono" : bestTimes[i] > 0 ? TextFormat("record %s", FmtTime(bestTimes[i])) : "pas encore de temps", x + 104, y + 64, 16, sub);
    }
    // touches de base
    int px = W / 2 - 470, py = 382, pw = 940, ph = 196;
    DrawRectangleRounded((Rectangle){ (float)px, (float)py, (float)pw, (float)ph }, 0.08f, 6, (Color){ 10, 14, 26, 175 });
    DrawTextF("Contrôles", px + 24, py + 14, 22, (Color){ 255, 200, 80, 255 });
    struct { const char *keys, *what; } ctl[6] = {
        { "Q D", "tourner" }, { "Espace", "sauter (ollie)" }, { "S", "position aéro, collé au sol" },
        { "Ctrl", "drift : charge le boost" }, { "Maj", "boost" }, { "R", "recommencer" },
    };
    for (int i = 0; i < 6; i++) {
        int cx = px + 24 + (i % 2) * 460, cy = py + 50 + (i / 2) * 46;
        int w = DrawKeySeq(ctl[i].keys, cx, cy, 34, true);
        DrawTextF(ctl[i].what, cx + w + 14, cy + 6, 22, WHITE);
    }
    // navigation
    struct { const char *k, *what; } nav[5] = { { "Entrée", "jouer" }, { "T", "tricks et figures" }, { "Tab", "replays" }, { "N", "mes niveaux" }, { "Échap", "quitter" } };
    int tot = 0;
    for (int i = 0; i < 5; i++) tot += DrawKeySeq(nav[i].k, 0, 0, 34, false) + 12 + MeasureTextF(nav[i].what, 22) + 40;
    int nx = W / 2 - (tot - 40) / 2, ny = Hh - 62;
    for (int i = 0; i < 5; i++) {
        nx += DrawKeySeq(nav[i].k, nx, ny, 34, true) + 12;
        DrawTextF(nav[i].what, nx, ny + 6, 22, i == 1 ? (Color){ 255, 200, 80, 255 } : WHITE);
        nx += MeasureTextF(nav[i].what, 22) + 40;
    }
}
