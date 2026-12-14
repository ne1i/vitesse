static void MenuFlyover(float dt) {
    if (curTrack != loadedTrack) { LoadTrack(curTrack); menuS = 0; }
    menuS += dt * 45;
    if (menuS > T.finishS) menuS = 0;
    float hw = HW(menuS);
    cam.position = TPosG(menuS, sinf(menuS * 0.01f) * hw * 0.6f, 7);
    cam.target = TPosG(menuS + 45, 0, 1);
    cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 65; cam.projection = CAMERA_PERSPECTIVE;
    P.s = menuS; P.x = 0; P.y = H(menuS); P.v = 45;
    UpdateEffects(dt, false);
    gWindVol = 0.08f; gWindCut = 0.04f;
}

int main(int argc, char **argv) {
    gArgv = argv;
    if (argc > 1 && !strcmp(argv[1], "--build")) { printf("%d\n", VITESSE_BUILD); return 0; } // utilisé par le lanceur NixOS
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "VITESSE");
    SetExitKey(KEY_NULL);
    SetTargetFPS(240);   // la VSync suit l'écran ; plafond si le pilote l'ignore (physique à pas fixe : sans effet sur le jeu)
    InitAudioDevice();
    AudioStream wind = { 0 };
    bool audio = IsAudioDeviceReady();
    if (audio) {
        wind = LoadAudioStream(44100, 16, 1);
        SetAudioStreamCallback(wind, WindCallback);
        PlayAudioStream(wind);
    }

    const char *vs =
        "#version 330\n"
        "in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor;\n"
        "uniform mat4 mvp;\n"
        "out vec4 fragColor; out vec3 fragPos;\n"
        "void main(){ fragColor=vertexColor; fragPos=vertexPosition; gl_Position=mvp*vec4(vertexPosition,1.0); }\n";
    const char *fs =
        "#version 330\n"
        "in vec4 fragColor; in vec3 fragPos;\n"
        "uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogDensity;\n"
        "out vec4 finalColor;\n"
        "void main(){ float d=length(fragPos-viewPos); float f=1.0-exp(-pow(d*fogDensity,2.0));\n"
        "  finalColor=vec4(mix(fragColor.rgb,fogColor,clamp(f,0.0,1.0)),fragColor.a); }\n";
    LoadRider();
    {   // icône de la fenêtre (sous Windows, l'icône vient aussi de la ressource du .exe)
        static const unsigned char ICON_PNG[] = {
#embed "../assets/icon.png"
        };
        Image ic = LoadImageFromMemory(".png", ICON_PNG, (int)sizeof ICON_PNG);
        if (ic.data) { SetWindowIcon(ic); UnloadImage(ic); }
    }
    fogShader = LoadShaderFromMemory(vs, fs);
    locViewPos = GetShaderLocation(fogShader, "viewPos");
    locFogColor = GetShaderLocation(fogShader, "fogColor");
    locFogDensity = GetShaderLocation(fogShader, "fogDensity");
    float fogDen = 1.0f / 480.0f;
    SetShaderValue(fogShader, locFogColor, &FOG_COLOR, SHADER_UNIFORM_VEC3);
    SetShaderValue(fogShader, locFogDensity, &fogDen, SHADER_UNIFORM_FLOAT);

    for (int i = 0; i < NUM_LINES; i++) slines[i].r = -1;
    RefreshBestTimes();
    LoadTrack(0);
    P.s = T.startS; P.y = H(P.s);
    ResetSnow();

    bool quit = false;
    // debug : VITESSE_SHOT=dossier -> lance une run auto et prend des captures
    const char *shotDir = getenv("VITESSE_SHOT");
    int frame = 0;
    // VITESSE_LEVEL=fichier.vniv : la run auto se fait sur ce niveau joueur ; VITESSE_SHOTFRAMES : durée (images, 1200 par défaut)
    int shotFrames = getenv("VITESSE_SHOTFRAMES") ? atoi(getenv("VITESSE_SHOTFRAMES")) : 150 * 8;
    if (shotDir) {
        curTrack = atoi(getenv("VITESSE_TRACK") ? getenv("VITESSE_TRACK") : "0");
        const char *lvf = getenv("VITESSE_LEVEL");
        char lerr[200] = "";
        if (lvf) {
            if (LvLoad(&curLevel, lvf, lerr, sizeof lerr)) { snprintf(curLevelPath, sizeof curLevelPath, "%s", lvf); curTrack = CUSTOM_TRACK; }
            else fprintf(stderr, "VITESSE_LEVEL : %s\n", lerr);
        }
        if (curTrack < 0 || curTrack > CUSTOM_TRACK) curTrack = 0;
        ResetRun(true);
    }
    // debug : VITESSE_FLYOVER=dossier -> survol caméra de toute la piste (VITESSE_LEVEL=fichier.vniv ou VITESSE_TRACK=n),
    // une image par frame à 60 i/s (f00000.png...) pour en faire une vidéo ; affiche "PIECE i frame f" au passage de chaque pièce
    const char *flyDir = getenv("VITESSE_FLYOVER");
    if (flyDir) {
        curTrack = atoi(getenv("VITESSE_TRACK") ? getenv("VITESSE_TRACK") : "0");
        const char *lvf = getenv("VITESSE_LEVEL"); char lerr[200] = "";
        if (lvf && LvLoad(&curLevel, lvf, lerr, sizeof lerr)) curTrack = CUSTOM_TRACK;
        if (curTrack < 0 || curTrack > CUSTOM_TRACK) curTrack = 0;
        LoadTrack(curTrack);
        float s = T.startS; int f = 0, lastPiece = -2;
        // si VITESSE_FLYOVER finit par .mp4 : images brutes envoyées directement à ffmpeg (bien plus rapide que des PNG)
        FILE *ff = NULL;
#ifndef _WIN32
        if (IsFileExtension(flyDir, ".mp4"))
            ff = popen(TextFormat("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r 60 -i - -c:v libx264 -preset veryfast -crf 20 -pix_fmt yuv420p '%s'",
                                  GetRenderWidth(), GetRenderHeight(), flyDir), "w");
#endif
        while (s < T.finishS + 30 && !WindowShouldClose()) {
            float k = fabsf(S_at(s + 15).k);
            s += (62.0f - Clamp(k * 2500, 0, 30)) / 60.0f;              // plus lent dans les virages serrés
            if (curTrack == CUSTOM_TRACK) {
                int pc = LvPieceAt(&curLevel, s);
                if (pc != lastPiece && pc >= 0) { printf("PIECE %d frame %d\n", pc, f); lastPiece = pc; }
            }
            cam.position = TPos(s - 18, 0, H(s - 18) + 8);
            cam.target = TPos(s + 22, 0, H(s + 22) + 1);
            cam.up = (Vector3){ 0, 1, 0 }; cam.fovy = 65; cam.projection = CAMERA_PERSPECTIVE;
            SetShaderValue(fogShader, locViewPos, &cam.position, SHADER_UNIFORM_VEC3);
            if (riderOk) SetShaderValue(riderShader, locRView, &cam.position, SHADER_UNIFORM_VEC3);
            BeginDrawing();
            ClearBackground(TH->fog);
            DrawSky();
            BeginMode3D(cam);
            DrawWorld(s, NULL, false, false, 0);
            EndMode3D();
            DrawTextF(TextFormat("%s   %4.0f m", CurTrackName(), s - T.startS), 20, 16, 24, WHITE);
            if (ff) {
                int w = GetRenderWidth(), h = GetRenderHeight();
                rlDrawRenderBatchActive();
                unsigned char *buf = rlReadScreenPixels(w, h);   // déjà remis à l'endroit
                fwrite(buf, 1, (size_t)w * h * 4, ff); f++;
                RL_FREE(buf);
            } else {
                Image im = LoadImageFromScreen();
                ExportImage(im, TextFormat("%s/f%05d.png", flyDir, f++));
                UnloadImage(im);
            }
            EndDrawing();
        }
#ifndef _WIN32
        if (ff) pclose(ff);
#endif
        CloseWindow();
        return 0;
    }
    // debug : VITESSE_RIDERSHOT=dossier -> photos du personnage au repos sous plusieurs angles, puis quitte
    const char *riderShot = getenv("VITESSE_RIDERSHOT");
    if (riderShot && riderOk) {
        RenderTexture2D rt = LoadRenderTexture(720, 900);
        struct { const char *nom; Vector3 pos; float ty, fov; } vues[] = {
            { "face", { 2.9f, 1.3f, 1.5f }, 0.75f, 39.6f }, { "profil", { 0.1f, 1.0f, 3.3f }, 0.75f, 39.6f },
            { "dos", { -2.2f, 1.6f, -2.6f }, 0.75f, 39.6f }, { "tete", { 1.3f, 1.65f, 0.9f }, 1.45f, 23.9f },
            { "pieds", { 1.0f, 0.5f, 1.1f }, 0.15f, 33.4f }, { "loin", { 7.0f, 3.0f, 3.5f }, 0.75f, 39.6f } };
        Pose ps = { 0 }; ps.crouch = 0.25f;
        SetRiderFog(V3(0.55f, 0.65f, 0.8f), 0);
        for (int v = 0; v < (int)(sizeof vues / sizeof vues[0]); v++) {
            Camera3D c = { vues[v].pos, V3(0, vues[v].ty, 0), V3(0, 1, 0), vues[v].fov, CAMERA_PERSPECTIVE };
            SetShaderValue(riderShader, locRView, &c.position, SHADER_UNIFORM_VEC3);
            BeginTextureMode(rt);
            ClearBackground((Color){ 140, 166, 204, 255 });
            BeginMode3D(c);
            rlDisableBackfaceCulling();
            DrawRider(V3(0, 0, 0), 0, 0, 0, ps, WHITE);
            rlEnableBackfaceCulling();
            EndMode3D();
            EndTextureMode();
            Image im = LoadImageFromTexture(rt.texture);
            ImageFlipVertical(&im);
            ExportImage(im, TextFormat("%s/rider_%s.png", riderShot, vues[v].nom));
            UnloadImage(im);
        }
        CloseWindow();
        return 0;
    }
    UpdStart(); // vérification des mises à jour en arrière-plan (exécutables publiés seulement)
    // vitesse fichier.vrep : ouvre directement le replay
    if (argc > 1 && IsFileExtension(argv[1], ".vrep")) OpenViewer(argv[1]);
    // vitesse fichier.vniv : importe le niveau (s'il n'est pas déjà dans Mes niveaux) et ouvre l'écran Mes niveaux dessus
    if (argc > 1 && IsFileExtension(argv[1], ".vniv") && !shotDir) {
        char dest[1100];
        if (LevelsImportFile(argv[1], dest, sizeof dest)) {
            char msg[600]; snprintf(msg, sizeof msg, "%s", statusMsg);
            LevelsOpen(); LevelsSelectPath(dest);
            if (msg[0]) Status(msg);
        } else LevelsOpen();
    }
    // debug : VITESSE_EDITORSHOT=dossier -> captures de l'éditeur (fonction fournie par editor.c)
    if (getenv("VITESSE_EDITORSHOT")) { EditorDebugShots(getenv("VITESSE_EDITORSHOT")); quit = true; }
    // plein écran (fenêtre sans bord à la taille de l'écran) dès le lancement ; F11 bascule ; pas en mode capture
    if (!quit && !shotDir && !getenv("VITESSE_WINDOWED")) ToggleBorderlessWindowed();
    float mouseIdle = 0;
    // VITESSE_VIDEO=fichier.mp4 (avec VITESSE_SHOT) : chaque frame envoyée brute à ffmpeg
    FILE *vidPipe = NULL;
#ifndef _WIN32
    if (shotDir && getenv("VITESSE_VIDEO") && IsFileExtension(getenv("VITESSE_VIDEO"), ".mp4"))
        vidPipe = popen(TextFormat("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r 60 -i - -c:v libx264 -preset veryfast -crf 20 -pix_fmt yuv420p '%s'",
                                   GetRenderWidth(), GetRenderHeight(), getenv("VITESSE_VIDEO")), "w");
#endif
    while (!WindowShouldClose() && !quit) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        // curseur : toujours caché en course ; ailleurs, caché après 2 s sans bouger la souris (jamais dans l'éditeur)
        Vector2 md = GetMouseDelta();
        if (md.x != 0 || md.y != 0 || IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || GetMouseWheelMove() != 0) mouseIdle = 0;
        else mouseIdle += GetFrameTime();
        bool hideCur = state == ST_COUNT || state == ST_RUN || (state != ST_EDITOR && mouseIdle > 2.0f);
        if (hideCur && !IsCursorHidden()) HideCursor();
        else if (!hideCur && IsCursorHidden()) ShowCursor();
        Input in = ReadInput();
        if (shotDir) {
            dt = 1.0f / 60; frame++;
            in.boost = (frame / 120) % 4 == 3;
            in.down = !in.boost;
            float e = Clamp(-P.x * 0.04f, -0.3f, 0.3f) + S_at(P.s + 20).k * 25 - P.a;
            in.right = e > 0.02f; in.left = e < -0.02f;
            static int nshot = 0, airF = 0;
            if (RealAir(&P)) {
                airF++;
                in.gJ = (airF / 30) % 2 == 0;
                in.kPressed = airF % 30 == 1; in.lPressed = airF % 60 == 15;
                if (airF % 9 == 0 && nshot < 24) TakeScreenshot(TextFormat("air%03d.png", nshot++));
            } else airF = 0;
            if (frame % 150 == 0) TakeScreenshot(TextFormat("shot%03d.png", frame / 150)); // enregistré dans le dossier courant
            static int video = -1; if (video < 0) video = getenv("VITESSE_VIDEO") != NULL && !vidPipe;
            if (video) TakeScreenshot(TextFormat("v%05d.png", frame));   // une image par frame (60 i/s de jeu) pour une vidéo
            if (frame > shotFrames) quit = true;
        }

        statusT -= dt;
        // import : glisser un ou plusieurs .vrep sur la fenêtre
        if (IsFileDropped()) {
            FilePathList fl = LoadDroppedFiles();
            char last[1200] = ""; int nimp = 0;
            for (int i = 0; i < (int)fl.count; i++) {
                char dest[1200];
                if (IsFileExtension(fl.paths[i], ".vniv")) { LevelsHandleDrop(fl.paths[i]); continue; }   // niveau : import
                if (!IsFileExtension(fl.paths[i], ".vrep")) { Status(TextFormat("Ni replay (.vrep) ni niveau (.vniv) : %s", GetFileName(fl.paths[i]))); continue; }
                if (ImportReplay(fl.paths[i], dest, sizeof dest)) { snprintf(last, sizeof last, "%s", dest); nimp++; }
            }
            UnloadDroppedFiles(fl);
            if (nimp > 0 && OpenViewer(last)) Status(nimp > 1 ? TextFormat("%d replays importes", nimp) : TextFormat("Replay importe : %s", GetFileName(last)));
        }

        if (state == ST_TRICKS) {
            MenuFlyover(dt);
            tricksTime += dt;
            UpdateDemos(dt);
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_T) || IsKeyPressed(KEY_BACKSPACE)) { state = ST_MENU; menuTime = 0; }
        } else if (state == ST_REPLAYS) {
            MenuFlyover(dt);
            UpdateBrowser(dt);
        } else if (state == ST_VIEW) {
            UpdateViewer(dt);
        } else if (state == ST_EDITOR) {
            EditorUpdate(dt);
            if (state == ST_MENU || state == ST_LEVELS) LevelsOpen();   // quitter l'éditeur ramène à Mes niveaux (liste rafraîchie)
            if (state != ST_EDITOR && state != ST_COUNT && state != ST_RUN) loadedTrack = -1;   // T a pu être reconstruite par l'éditeur
        } else if (state == ST_LEVELS) {
            MenuFlyover(dt);
            LevelsUpdate(dt);
        } else if (state == ST_MENU) {
            if (curTrack >= NUM_MENU) curTrack = menuTrack;   // retour d'un niveau joueur
            if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_LEFT)) curTrack = (curTrack + NUM_MENU - 1) % NUM_MENU;
            if (IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) curTrack = (curTrack + 1) % NUM_MENU;
            menuTrack = curTrack;
            menuTime += dt;
            // délai : l'appui sur Echap qui ramène au menu ne doit pas aussi quitter le jeu
            if (IsKeyPressed(KEY_ESCAPE) && menuTime > 0.3f) quit = true;
            MenuFlyover(dt);
            UpdateUpdater();
            if (updRestart) quit = true;
            if (IsKeyPressed(KEY_TAB)) { RefreshReplayList(); selItem = 0; state = ST_REPLAYS; browserTime = 0; }
            else if (IsKeyPressed(KEY_T)) { state = ST_TRICKS; tricksTime = 0; }
            else if (IsKeyPressed(KEY_N)) LevelsOpen();
            // en dernier : sinon le survol du menu écrase la position de départ
            else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) ResetRun(true);  // entrée sur la piste : 3-2-1
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            FinalizeReplay();
            if (curTrack == CUSTOM_TRACK && editorTesting) EditorReturnFromTest();   // test lancé depuis l'éditeur
            else if (curTrack == CUSTOM_TRACK) LevelsOpen();                         // niveau joueur : retour à Mes niveaux
            else { state = ST_MENU; RefreshBestTimes(); menuS = 0; menuTime = 0; } // pas de 'continue' : l'image doit se terminer
        } else if (state == ST_FINISH && editorTesting && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER))) {
            EditorReturnFromTest();
        } else if (state == ST_FINISH && !editorTesting && (IsKeyPressed(KEY_V) || IsKeyPressed(KEY_F))) {
            bool view = IsKeyPressed(KEY_V);
            FinalizeReplay();
            if (!lastReplayPath[0]) Status("Pas de replay pour cette course");
            else if (view) OpenViewer(lastReplayPath);
            else { char dest[1200]; KeepReplay(lastReplayPath, dest, sizeof dest); }
        } else {
            if (IsKeyPressed(KEY_R)) ResetRun(false);  // relance immédiate, sans compte à rebours
            bool training = curTrack == TRAINING;
            if (training && IsKeyPressed(KEY_T)) slowmo = !slowmo;
            float pdt = (training && slowmo) ? dt * 0.35f : dt;
            if (state == ST_COUNT) {
                countT -= dt;
                if (countT <= 0) { state = ST_RUN; AddPopup("GO !", (Color){ 80, 255, 120, 255 }); }
                UpdateCamera3(dt, true);
            } else {
                int nsub = (int)ceilf(pdt / (1.0f / 240.0f));
                if (nsub < 1) nsub = 1;
                float sd = pdt / nsub;
                for (int k = 0; k < nsub; k++) {
                    Input pin = in;
                    if (k > 0) { pin.upPressed = false; pin.kPressed = false; pin.lPressed = false; }
                    if (state == ST_FINISH) { memset(&pin, 0, sizeof pin); }
                    StepPlayer(&P, pin, sd);
                    if (recActive) { repTime += sd; RecordFrames(); }
                    if (state == ST_FINISH && recActive && repTime > recFinishTime + 2.5f) FinalizeReplay(); // glissade d'arrivée incluse
                    if (state == ST_RUN && training) {
                        if (P.s >= T.finishS) { // boucle : retour en haut en gardant la vitesse
                            float dy = P.y - H(P.s);
                            P.s = T.startS + (P.s - T.finishS); P.prevS = P.s; P.y = H(P.s) + dy;
                            for (int i = 0; i < T.nobj; i++) T.obj[i].used = T.obj[i].passed = false;
                            for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
                            ResetSnow();
                        }
                    } else if (state == ST_RUN) {
                        runTime += sd; ghostTime = runTime;
                        while (nRec < MAX_GHOST && runTime >= nRec / (float)GHOST_HZ)
                            rec[nRec++] = (GFrame){ P.s, P.x, P.y, P.a, P.pitch };
                        if (cpIdx < NUM_CP && P.s >= T.cpS[cpIdx]) {
                            curSplits[cpIdx] = runTime;
                            if (bestG.has) { splitDelta = runTime - bestG.splits[cpIdx]; splitShow = 3; }
                            cpIdx++;
                        }
                        if (P.s >= T.finishS) {
                            finishTime = runTime - (P.s - T.finishS) / fmaxf(5, P.dsdt);
                            state = ST_FINISH;
                            recFinished = true; recFinishTime = repTime - (runTime - finishTime);
                            prevBest = bestG.has ? bestG.best : -1;
                            if (!editorTesting && (!bestG.has || finishTime < bestG.best)) {   // test d'éditeur : ni record ni fantôme
                                newRecord = true;
                                bestG.has = true; bestG.best = finishTime;
                                memcpy(bestG.splits, curSplits, sizeof curSplits);
                                bestG.n = nRec; memcpy(bestG.f, rec, sizeof(GFrame) * nRec);
                                WriteSave(curTrack);
                            }
                            AddPopup(newRecord ? "NOUVEAU RECORD !" : "ARRIVEE", newRecord ? (Color){ 255, 220, 60, 255 } : WHITE);
                        }
                    } else {
                        ghostTime += sd;
                        P.v *= 1 - 1.2f * sd; P.vh *= 1 - 1.2f * sd;
                    }
                }
                UpdateCamera3(dt, false);
            }
            UpdateEffects(pdt, state != ST_COUNT);
            float spd = PlayerSpeed(&P);
            gWindVol = Clamp(powf(Clamp((spd - 5) / 110.0f, 0, 1), 1.3f) * 0.55f + (P.boosting ? 0.12f : 0), 0, 0.8f);
            gWindCut = 0.015f + 0.2f * Clamp(spd / 120.0f, 0, 1);
        }

        if (state == ST_TRICKS) RenderDemos();
        SetShaderValue(fogShader, locViewPos, &cam.position, SHADER_UNIFORM_VEC3);
        if (riderOk) SetShaderValue(riderShader, locRView, &cam.position, SHADER_UNIFORM_VEC3);

        BeginDrawing();
        if (state == ST_EDITOR) {   // l'éditeur dessine tout lui-même (3D + interface)
            EditorDraw();
            DrawStatus();
            EndDrawing();
            continue;
        }
        ClearBackground(TH->fog);
        DrawSky();
        BeginMode3D(cam);
        bool inGame = state == ST_COUNT || state == ST_RUN || state == ST_FINISH;
        bool withPlayer = inGame || state == ST_VIEW;
        DrawWorld(withPlayer ? P.s : menuS, withPlayer ? &P : NULL, withPlayer, inGame && state != ST_COUNT && curTrack != TRAINING, ghostTime);
        EndMode3D();
        int W = GetScreenWidth(), Hh = GetScreenHeight();
        static float fade = 0;
        fade = P.fallT > 0 ? Clamp(P.fallT / 0.9f, 0, 1) : fmaxf(0, fade - dt * 3);
        if (fade > 0 && (inGame || state == ST_VIEW)) DrawRectangle(0, 0, W, Hh, Fade(TH->abyss, fade * 0.9f));
        if (inGame) {
            DrawSpeedFX(dt, PlayerSpeed(&P), P.boosting);
            DrawHUD();
            if (state == ST_COUNT) {
                int n = (int)ceilf(countT / 0.5f);
                DrawTextCS(TextFormat("%d", n), W / 2, Hh / 2 - 100, 140, WHITE);
            }
            if (state == ST_FINISH) {
                bool custom = curTrack == CUSTOM_TRACK;
                const char *keys = editorTesting ? "R : recommencer    ENTREE / ECHAP : retour a l'editeur"
                                 : custom ? "R : recommencer    V : revoir    F : garder le replay    ECHAP : mes niveaux"
                                 : "R : recommencer    V : revoir    F : garder le replay    ECHAP : menu";
                int bw = MeasureTextF(keys, 20) + 40; if (bw < 600) bw = 600;
                int top = custom ? 34 : 0;   // niveau joueur : son nom au-dessus du temps
                DrawRectangle(W / 2 - bw / 2, Hh / 2 - 110 - top, bw, 200 + top, (Color){ 0, 0, 0, 170 });
                if (custom) {
                    const char *nm = curLevel.name[0] ? curLevel.name : "Niveau sans nom";
                    int ns = 26; while (ns > 12 && MeasureTextF(nm, ns) > bw - 30) ns--;
                    DrawTextCS(nm, W / 2, Hh / 2 - 110 - top + 12, ns, (Color){ 255, 200, 80, 255 });
                }
                DrawTextCS(FmtTime(finishTime), W / 2, Hh / 2 - 90, 70, newRecord ? (Color){ 255, 220, 60, 255 } : WHITE);
                if (editorTesting) DrawTextCS("TEST TERMINE (aucun record enregistre)", W / 2, Hh / 2 - 10, 26, (Color){ 200, 220, 255, 255 });
                else if (newRecord && prevBest > 0) DrawTextCS(TextFormat("%+.3f  NOUVEAU RECORD", finishTime - prevBest), W / 2, Hh / 2 - 10, 26, (Color){ 80, 255, 120, 255 });
                else if (newRecord) DrawTextCS("PREMIER TEMPS ENREGISTRE", W / 2, Hh / 2 - 10, 26, (Color){ 80, 255, 120, 255 });
                else DrawTextCS(TextFormat("%+.3f  (record %s)", finishTime - bestG.best, FmtTime(bestG.best)), W / 2, Hh / 2 - 10, 26, (Color){ 255, 100, 100, 255 });
                DrawTextCS(keys, W / 2, Hh / 2 + 40, 20, (Color){ 220, 230, 255, 255 });
            }
            DrawStatus();
        } else if (state == ST_VIEW) {
            DrawSpeedFX(dt, P.v, P.boosting);
            DrawViewerHUD();
        } else if (state == ST_REPLAYS) {
            DrawBrowser();
        } else if (state == ST_TRICKS) {
            DrawTricksScreen();
        } else if (state == ST_LEVELS) {
            LevelsDraw();
        } else {
            DrawMenu();
            DrawUpdater();
            DrawStatus();
        }
        DrawFPS(W - 90, 10);
        if (vidPipe) {
            rlDrawRenderBatchActive();
            unsigned char *buf = rlReadScreenPixels(GetRenderWidth(), GetRenderHeight());
            fwrite(buf, 1, (size_t)GetRenderWidth() * GetRenderHeight() * 4, vidPipe);
            RL_FREE(buf);
        }
        EndDrawing();
    }
#ifndef _WIN32
    if (vidPipe) pclose(vidPipe);
#endif

    FinalizeReplay(); // la course en cours est gardée dans les récents
    if (vF) MemFree(vF);
    if (vE) MemFree(vE);
    if (audio) { UnloadAudioStream(wind); CloseAudioDevice(); }
    CloseWindow();
    if (updRestart) UpdRestartNow(); // lance le nouvel exécutable (Linux : remplace ce processus)
    return 0;
}
