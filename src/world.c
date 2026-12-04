static void Quad3(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    DrawTriangle3D(a, b, c, col); DrawTriangle3D(a, c, d, col);
}

static void DrawGate(float s, Color c1, Color c2, bool checker) {
    float hw = HW(s) + 0.5f, h = H(s);
    DrawCylinder(TPos(s, -hw, h), 0.25f, 0.25f, 7.5f, 6, c1);
    DrawCylinder(TPos(s, hw, h), 0.25f, 0.25f, 7.5f, 6, c1);
    int n = checker ? 12 : 1;
    for (int i = 0; i < n; i++) {
        float x0 = -hw + 2 * hw * i / n, x1 = -hw + 2 * hw * (i + 1) / n;
        Color c = (checker && (i % 2)) ? c2 : c1;
        Quad3(TPos(s, x0, h + 6), TPos(s, x1, h + 6), TPos(s, x1, h + 7.5f), TPos(s, x0, h + 7.5f), c);
    }
    if (!checker) Quad3(TPos(s, -hw, h + 6.4f), TPos(s, hw, h + 6.4f), TPos(s, hw, h + 7.1f), TPos(s, -hw, h + 7.1f), c2);
}

static void DrawDecor(const Tree *t) {
    float sc = t->scale; Vector3 p = t->pos;
    switch (t->kind) {
    case DEC_CACTUS: {
        Color c = t->col, c2 = { (unsigned char)(c.r * 0.8f), (unsigned char)(c.g * 0.8f), (unsigned char)(c.b * 0.8f), 255 };
        DrawCylinder(p, 0.32f * sc, 0.38f * sc, 3.6f * sc, 7, c);
        DrawCylinderEx(Vector3Add(p, (Vector3){ 0, 1.6f * sc, 0 }), Vector3Add(p, (Vector3){ 0.9f * sc, 1.9f * sc, 0 }), 0.2f * sc, 0.2f * sc, 6, c2);
        DrawCylinder(Vector3Add(p, (Vector3){ 0.9f * sc, 1.9f * sc, 0 }), 0.2f * sc, 0.2f * sc, 1.1f * sc, 6, c2);
        DrawCylinderEx(Vector3Add(p, (Vector3){ 0, 2.3f * sc, 0 }), Vector3Add(p, (Vector3){ -0.8f * sc, 2.5f * sc, 0.2f * sc }), 0.18f * sc, 0.18f * sc, 6, c2);
        DrawCylinder(Vector3Add(p, (Vector3){ -0.8f * sc, 2.5f * sc, 0.2f * sc }), 0.18f * sc, 0.18f * sc, 0.9f * sc, 6, c2);
    } break;
    case DEC_MESA: {
        Color c2 = { (unsigned char)(t->col.r * 0.85f), (unsigned char)(t->col.g * 0.85f), (unsigned char)(t->col.b * 0.85f), 255 };
        DrawCylinder(p, 8 * sc, 11 * sc, 24 * sc, 7, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 24 * sc, 0 }), 7 * sc, 8 * sc, 3 * sc, 7, c2);
    } break;
    case DEC_ISLET: {
        DrawCylinder(Vector3Add(p, (Vector3){ 0, -6 * sc, 0 }), 4 * sc, 0, 6 * sc, 7, THEMES[TH_SKY].under);
        DrawCylinder(p, 4 * sc, 4 * sc, 0.8f * sc, 7, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 1.2f * sc, 0.8f * sc, 0.5f * sc }), 0, 1.2f * sc, 2.8f * sc, 6, (Color){ 40, 110, 70, 255 });
    } break;
    case DEC_CRYSTAL: {
        DrawCylinder(p, 0, sc, 3.2f * sc, 5, t->col);
        DrawCylinder(Vector3Add(p, (Vector3){ 0, -2.2f * sc, 0 }), sc, 0, 2.2f * sc, 5, (Color){ (unsigned char)(t->col.r * 0.75f), (unsigned char)(t->col.g * 0.75f), (unsigned char)(t->col.b * 0.75f), 255 });
    } break;
    case DEC_PILLAR: {
        DrawCylinder(p, 0.8f, 0.8f, sc, 6, (Color){ 26, 8, 44, 255 });
        DrawCylinderWires(p, 0.85f, 0.85f, sc, 6, t->col);
        DrawCube(Vector3Add(p, (Vector3){ 0, sc, 0 }), 1.6f, 0.4f, 1.6f, t->col);
    } break;
    default: { // sapin
        DrawCylinder(p, 0.2f * sc, 0.3f * sc, 1.2f * sc, 5, (Color){ 90, 60, 40, 255 });
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 1.0f * sc, 0 }), 0, 2.4f * sc, 4.5f * sc, 7, t->col);
        Color c2 = { (unsigned char)(t->col.r + 15), (unsigned char)(t->col.g + 20), (unsigned char)(t->col.b + 15), 255 };
        DrawCylinder(Vector3Add(p, (Vector3){ 0, 3.4f * sc, 0 }), 0, 1.7f * sc, 3.5f * sc, 7, c2);
    } break;
    }
}

static void DrawWorld(float sView, const Player *p, bool drawPlayer, bool drawGhost, float ghostT) {
    rlDisableBackfaceCulling();
    DrawModel(T.model, (Vector3){ 0 }, 1.0f, WHITE);
    BeginShaderMode(fogShader);
    float s0 = sView - 30, s1 = sView + 750;
    // arbres de décor
    int lo = 0, hi = T.ntree;
    while (lo < hi) { int m = (lo + hi) / 2; if (T.tree[m].s < s0) lo = m + 1; else hi = m; }
    for (int i = lo; i < T.ntree && T.tree[i].s < s1; i++) DrawDecor(&T.tree[i]);
    // arches néon au-dessus de la piste
    if (TH->arches) {
        for (float s = ceilf(fmaxf(s0, 0) / 120) * 120; s < s1 && s < T.n - 2; s += 120) {
            if (T.smp[(int)s].kind != K_PLATFORM) continue;
            float hw = HW(s) + 1.5f, h = H(s);
            Color c = ((int)(s / 120) % 2) ? TH->obst1 : TH->obst2;
            for (int side = -1; side <= 1; side += 2) {
                DrawCylinder(TPos(s, side * hw, h - 25), 0.35f, 0.35f, 35, 6, (Color){ 30, 10, 50, 255 });
                DrawCylinderWires(TPos(s, side * hw, h - 25), 0.4f, 0.4f, 35, 6, c);
            }
            DrawCylinderEx(TPos(s, -hw, h + 10), TPos(s, hw, h + 10), 0.45f, 0.45f, 6, c);
        }
    }
    // portes
    DrawGate(T.startS + 3, (Color){ 40, 40, 50, 255 }, (Color){ 255, 255, 255, 255 }, true);
    for (int i = 0; i < NUM_CP; i++) if (T.cpS[i] > s0 && T.cpS[i] < s1) DrawGate(T.cpS[i], (Color){ 255, 200, 0, 255 }, (Color){ 255, 120, 0, 255 }, false);
    if (T.finishS > s0 && T.finishS < s1) DrawGate(T.finishS, (Color){ 20, 20, 25, 255 }, WHITE, true);
    // lèvres de tremplin : bande orange
    for (int i = 0; i < T.nlip; i++) {
        float ls = T.lipS[i];
        if (ls < s0 || ls > s1) continue;
        float hw = HW(ls);
        Quad3(TPosG(ls - 1.5f, -hw, 0.05f), TPosG(ls - 1.5f, hw, 0.05f), TPosG(ls, hw, 0.05f), TPosG(ls, -hw, 0.05f), (Color){ 255, 130, 20, 255 });
    }
    // cage (mode entraînement) : poteaux + grillage
    if (T.cage) {
        Color fc = { 60, 70, 90, 255 };
        float st = 8;
        for (float s = floorf(fmaxf(s0, 0) / st) * st; s < s1 && s + st < T.n - 2; s += st) {
            for (int side = -1; side <= 1; side += 2) {
                float x0 = side * (HW(s) + OFFW), x1 = side * (HW(s + st) + OFFW);
                float g0 = GroundY(s, x0), g1 = GroundY(s + st, x1);
                DrawCylinder(TPos(s, x0, g0), 0.12f, 0.12f, 5.0f, 5, fc);
                for (int r = 1; r <= 3; r++) DrawLine3D(TPos(s, x0, g0 + r * 1.6f), TPos(s + st, x1, g1 + r * 1.6f), fc);
                DrawLine3D(TPos(s, x0, g0), TPos(s + st, x1, g1 + 4.8f), fc);
                DrawLine3D(TPos(s, x0, g0 + 4.8f), TPos(s + st, x1, g1), fc);
            }
        }
    }
    // objets
    float tnow = (float)GetTime();
    for (int i = FirstObj(s0); i < T.nobj && T.obj[i].s < s1; i++) {
        Obj *o = &T.obj[i];
        if (o->type == OBJ_PAD) {
            Color base = o->used ? (Color){ 120, 160, 190, 255 } : (Color){ 0, 200, 255, 255 };
            Quad3(TPosG(o->s - 3, o->x - 1.6f, 0.03f), TPosG(o->s - 3, o->x + 1.6f, 0.03f), TPosG(o->s + 3, o->x + 1.6f, 0.03f), TPosG(o->s + 3, o->x - 1.6f, 0.03f), base);
            for (int c = 0; c < 3; c++) {
                float off = -2 + c * 1.6f;
                float ph = 0.5f + 0.5f * sinf(tnow * 12 - c * 1.5f);
                Color cc = o->used ? (Color){ 180, 200, 220, 255 } : (Color){ 255, 255, (unsigned char)(150 + 105 * ph), 255 };
                DrawTriangle3D(TPosG(o->s + off + 1.2f, o->x, 0.06f), TPosG(o->s + off - 0.2f, o->x - 1.2f, 0.06f), TPosG(o->s + off - 0.2f, o->x + 1.2f, 0.06f), cc);
            }
        } else if (o->type == OBJ_ROCK) {
            if (T.theme == TH_NEON) { // bloc lumineux
                Vector3 b = TPosG(o->s, o->x, o->r * 0.65f);
                DrawCube(b, o->r * 1.3f, o->r * 1.3f, o->r * 1.3f, (Color){ 40, 6, 32, 255 });
                DrawCubeWires(b, o->r * 1.3f, o->r * 1.3f, o->r * 1.3f, TH->rock);
            } else {
                Vector3 b = TPosG(o->s, o->x, -0.2f);
                DrawCylinder(b, o->r * 0.5f, o->r, o->r * 1.3f, 6, TH->rock);
                DrawCylinderWires(b, o->r * 0.5f, o->r, o->r * 1.3f, 6, TH->rockLine);
            }
        } else {
            Tree ob = { o->s, o->x, TPosG(o->s, o->x, 0), 1.4f, TH->obst1, false, DEC_PINE };
            if (T.theme == TH_CANYON) { ob.kind = DEC_CACTUS; ob.scale = 1.8f; ob.col = TH->obst2; }
            else if (T.theme == TH_SKY) { ob.kind = DEC_CRYSTAL; ob.scale = 1.6f; }
            else if (T.theme == TH_NEON) { ob.kind = DEC_PILLAR; ob.scale = 7; ob.col = TH->obst1; }
            if (ob.kind == DEC_PINE) {
                Vector3 b = ob.pos;
                DrawCylinder(b, 0.3f, 0.4f, 1.5f, 6, (Color){ 90, 60, 40, 255 });
                DrawCylinder(Vector3Add(b, (Vector3){ 0, 1.2f, 0 }), 0, 2.6f, 6.0f, 8, TH->obst1);
                DrawCylinder(Vector3Add(b, (Vector3){ 0, 4.2f, 0 }), 0, 1.9f, 4.5f, 8, TH->obst2);
            } else DrawDecor(&ob);
        }
    }
    // particules de neige ambiantes (traînées)
    if (p) {
        Vector3 vel = PlayerVel(p);
        Vector3 tail = Vector3Scale(vel, 0.022f);
        for (int i = 0; i < NUM_SNOW; i++) DrawLine3D(snow[i], Vector3Add(snow[i], tail), TH->part);
    }
    // gerbes
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        float sz = q->size * (q->life / q->max);
        DrawCube(q->p, sz, sz, sz, q->c);
    }
    // joueur
    if (p && drawPlayer) {
        Sample sm = S_at(p->s);
        Color tint = p->boosting ? (Color){ 215, 245, 255, 255 } : WHITE;
        DrawRider(PlayerPos(p), sm.psi - p->a, p->pitch, p->lean, PlayerPose(p), tint);
        // ombre
        float gy = GroundY(p->s, p->x);
        float hA = p->y - gy;
        if (HasGround(gy) && hA > 0.2f) {
            float r = Clamp(0.9f - hA * 0.02f, 0.3f, 0.9f);
            Vector3 c = TPos(p->s, p->x, gy + 0.05f);
            DrawCylinder(c, r, r, 0.02f, 10, (Color){ 0, 0, 0, 70 });
        }
    }
    if (drawGhost) {
        GFrame g;
        if (GhostAt(ghostT, &g)) {
            Sample sm = S_at(g.s);
            Pose ps = { 0.3f, 0, 0, false, 0, 0, false, 0, 0, 0, 0, 0, 0, 0 };
            DrawRider(TPos(g.s, g.x, g.y), sm.psi - g.a, g.pitch, 0, ps, (Color){ 130, 200, 255, 95 });
        }
    }
    EndShaderMode();
}
