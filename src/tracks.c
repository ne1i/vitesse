// ---------------------------------------------------------------- Track designs
static void Track1(void) {
    B_begin("1 - INITIATION", 10, 24);
    seg(40, 0, 10, 24); T.startS = 15;
    float s0 = B_s(); seg(220, 0, 18, 24);
    pad(s0 + 120, 0); pad(s0 + 190, 0);
    float c1 = B_s(); seg(200, 40, 18, 24);
    pad(c1 + 70, 8); pad(c1 + 140, 8); rock(c1 + 100, -6, 1.2f); rock(c1 + 160, -3, 1.0f);
    float c2 = B_s(); seg(180, -45, 20, 22);
    pad(c2 + 90, -7); rock(c2 + 50, 5, 1.0f); rock(c2 + 130, 0, 1.2f);
    seg(60, 0, 20, 22);
    float k1 = B_s(); seg(40, 0, 6, 22); lip(24); seg(140, 0, 20, 22);
    pad(k1 + 22, 0);
    seg(160, 0, 18, 22);
    float r1 = B_s(); seg(30, 0, 14, 22); rollers(360, 14, 7, 90, 0);
    rock(r1 + 140, -5, 1.0f); rock(r1 + 230, 5, 1.0f); pad(r1 + 300, 0);
    float c3 = B_s(); seg(220, 70, 17, 20);
    pad(c3 + 60, 6); pad(c3 + 110, 6); pad(c3 + 160, 6); rock(c3 + 90, -2, 1.0f); rock(c3 + 180, 2, 1.0f);
    seg(120, 0, 24, 20);
    float k2 = B_s(); seg(35, 0, 8, 20); lip(28); seg(110, 0, 22, 20);
    pad(k2 + 18, 3);
    float c4 = B_s(); seg(200, -50, 18, 20);
    pad(c4 + 80, -6); pad(c4 + 150, -6);
    float sl = B_s(); seg(260, 0, 20, 20);
    for (int i = 0; i < 6; i++) rock(sl + 40 + i * 32, (i % 2) ? 3.5f : -3.5f, 1.1f);
    pad(sl + 235, 0);
    seg(40, 0, 18, 20);
    T.finishS = B_s(); seg(60, 0, 12, 22); seg(300, 0, 3, 24);
    B_finish(101);
}

static void Track2(void) {
    B_begin("2 - COULOIR", 12, 18);
    seg(40, 0, 12, 18); T.startS = 15;
    float a = B_s(); seg(150, 0, 20, 16); pad(a + 90, 0);
    float b = B_s(); seg(150, 60, 20, 16); pad(b + 50, 5); pad(b + 110, 5); rock(b + 80, -4, 1.0f);
    float c = B_s(); seg(150, -60, 22, 16); pad(c + 50, -5); pad(c + 110, -5); rock(c + 80, 4, 1.0f);
    float g = B_s(); seg(200, 0, 22, 16);
    rock(g + 30, -5, 1.0f); rock(g + 30, -1.5f, 1.0f);
    rock(g + 75, 1.5f, 1.0f); rock(g + 75, 5, 1.0f);
    rock(g + 120, -5, 1.0f); rock(g + 120, -1.5f, 1.0f); pad(g + 120, 4);
    rock(g + 165, 1.5f, 1.0f); rock(g + 165, 5, 1.0f); pad(g + 165, -4);
    float k = B_s(); seg(30, 0, 6, 16); lip(26); seg(120, 0, 24, 18); pad(k + 15, 0);
    float r = B_s(); seg(20, 0, 16, 18); rollers(400, 16, 9, 70, 30);
    rock(r + 100, 3, 1.0f); rock(r + 200, -3, 1.0f); rock(r + 300, 0, 1.2f);
    float h1 = B_s(); seg(120, -80, 18, 16); pad(h1 + 40, -5); pad(h1 + 85, -5);
    float h2 = B_s(); seg(120, 80, 18, 16); pad(h2 + 40, 5); pad(h2 + 85, 5);
    seg(100, 0, 26, 16);
    float k2 = B_s(); seg(30, 0, 10, 16); lip(30); seg(100, 0, 26, 18); pad(k2 + 15, -3);
    float f = B_s(); seg(200, 30, 20, 18);
    for (int i = 0; i < 8; i++) treeO(f + 20 + i * 22, (i % 2) ? frange(1, 6) : -frange(1, 6));
    float r2 = B_s(); seg(20, 0, 18, 18); rollers(250, 18, 8, 60, 0); pad(r2 + 150, 0);
    float c2 = B_s(); seg(150, -40, 22, 18); pad(c2 + 70, -6);
    float e = B_s(); seg(150, 0, 20, 18); pad(e + 40, 0); pad(e + 100, 0);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(202);
}

static void Track3(void) {
    B_begin("3 - VERTIGE", 14, 20);
    seg(40, 0, 14, 20); T.startS = 15;
    seg(120, 0, 26, 20);
    float a = B_s(); seg(160, -70, 26, 18); pad(a + 50, -5); pad(a + 100, -5); rock(a + 75, 3, 1.1f);
    seg(60, 0, 28, 18);
    float k = B_s(); seg(30, 0, 10, 18); lip(32); seg(150, 0, 26, 20); pad(k + 15, 0);
    float b = B_s(); seg(140, 90, 24, 18); pad(b + 45, 5); pad(b + 95, 5); rock(b + 70, -5, 1.2f);
    float c = B_s(); seg(140, -90, 24, 18); pad(c + 45, -5); pad(c + 95, -5); rock(c + 70, 5, 1.2f);
    float d = B_s(); seg(260, 0, 28, 18);
    scatterRocks(d + 20, d + 240, 16, 77);
    pad(d + 60, 0); pad(d + 180, 0);
    float r = B_s(); seg(20, 0, 22, 18); rollers(300, 22, 10, 65, -30); pad(r + 160, 0);
    float k2 = B_s(); seg(25, 0, 12, 18); lip(34); seg(120, 0, 28, 20); pad(k2 + 12, 0);
    float e = B_s(); seg(200, 120, 22, 20);
    for (int i = 0; i < 4; i++) pad(e + 30 + i * 42, 6);
    rock(e + 100, -3, 1.2f);
    seg(80, 0, 30, 18);
    float k3 = B_s(); seg(25, 0, 14, 18); lip(35); seg(140, 0, 24, 20); pad(k3 + 12, 0);
    float f = B_s(); seg(220, 0, 26, 16);
    for (int i = 0; i < 7; i++) treeO(f + 25 + i * 28, (i % 2) ? 3.0f : -3.0f);
    float g = B_s(); seg(120, -45, 24, 18); pad(g + 60, -5);
    seg(40, 0, 22, 18);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(303);
}

// ---- 4 : CANYON (désert) — sol classique coupé de gouffres
static void Track4(void) {
    B_begin("4 - CANYON", 10, 22); B_style(TH_CANYON, false);
    seg(40, 0, 10, 22); T.startS = 15;
    float a = B_s(); seg(180, 0, 17, 20); pad(a + 100, 0);
    float c1 = B_s(); seg(170, 45, 17, 20); pad(c1 + 60, 6); pad(c1 + 115, 6); rock(c1 + 90, -5, 1.1f);
    // gouffre 1 : simple, on plonge
    respawn(42);
    float g1 = B_s(); seg(70, 0, 16, 20); pad(g1 + 35, 0);
    seg(25, 0, 4, 20); lip(14); gap(26, 18, 14); seg(150, 0, 18, 20);
    float c2 = B_s(); seg(160, -50, 18, 18); pad(c2 + 55, -5); pad(c2 + 105, -5); rock(c2 + 80, 4, 1.0f);
    // gouffre 2 : il faut remonter, donc de la vitesse
    respawn(48);
    float g2 = B_s(); seg(90, 0, 20, 18); pad(g2 + 30, -3); pad(g2 + 60, 3);
    seg(30, 0, -8, 18); lip(-8); gap(22, -2, 16); seg(140, 0, 20, 18);
    rollers(220, 18, 7, 70, 25);
    // double gouffre avec une mesa au milieu
    respawn(45);
    float g3 = B_s(); seg(70, 0, 16, 18); pad(g3 + 40, 0);
    seg(20, 0, 5, 18); lip(14); gap(22, 18, 10); seg(45, 0, 10, 16);
    lip(16); gap(24, 22, 16); seg(160, 0, 20, 18);
    float c3 = B_s(); seg(180, 60, 18, 18); pad(c3 + 70, 6); pad(c3 + 130, 6); rock(c3 + 100, -4, 1.1f);
    seg(60, 0, 20, 18);
    T.finishS = B_s(); seg(60, 0, 12, 20); seg(300, 0, 3, 24);
    B_finish(404);
}

// ---- 5 : ARCHIPEL — îles flottantes au coucher du soleil
static void Track5(void) {
    B_begin("5 - ARCHIPEL", 10, 18); B_style(TH_SKY, true);
    seg(50, 0, 10, 18); T.startS = 15;
    float a = B_s(); seg(160, 0, 15, 18); pad(a + 90, 0);
    seg(25, 0, 4, 18); lip(16); gap(22, 24, 15);
    // île 2 : en virage
    respawn(40);
    float i2 = B_s(); seg(170, 35, 15, 18); pad(i2 + 70, 4); pad(i2 + 120, 4);
    seg(25, 0, 3, 16); lip(15); gap(24, 24, 15);
    // île 3 : se rétrécit en pont, puis saut vers le haut
    respawn(42);
    float i3 = B_s(); seg(110, 0, 16, 14); rock(i3 + 60, -3, 1.0f);
    seg(60, 0, 17, 10);
    float r3 = B_s(); seg(50, 0, 12, 14); pad(r3 + 10, 0); pad(r3 + 35, 0);
    seg(28, 0, -7, 14); lip(-7); gap(18, -2, 14);
    // île 4 : longue courbe puis lacets
    respawn(46);
    float i4 = B_s(); seg(180, -60, 15, 18); pad(i4 + 60, -4); pad(i4 + 120, -4);
    seg(130, 55, 14, 16); rock(B_s() - 60, 3, 1.0f);
    seg(30, 0, 3, 16); lip(20); gap(30, 28, 18);
    // île 5 : bosses suspendues
    respawn(44);
    float i5 = B_s(); seg(120, 0, 15, 18); pad(i5 + 50, 0);
    rollers(180, 14, 5, 60, 0);
    seg(25, 0, 4, 18); lip(16); gap(22, 26, 14);
    // île finale
    respawn(44);
    seg(140, 0, 14, 20);
    T.finishS = B_s(); seg(60, 0, 8, 20); seg(200, 0, 3, 20);
    B_finish(505);
}

// ---- 6 : NEON — rails lumineux dans le vide, très rapide
static void Track6(void) {
    B_begin("6 - NEON", 14, 20); B_style(TH_NEON, true);
    seg(40, 0, 14, 20); T.startS = 15;
    float a = B_s(); seg(200, 0, 22, 20); pad(a + 80, 0); pad(a + 150, 0);
    seg(20, 0, 8, 20); lip(24); gap(30, 30, 22);
    // rail en courbe
    respawn(55);
    float b = B_s(); seg(150, 0, 22, 18); pad(b + 70, 0);
    seg(150, 70, 20, 16); rock(B_s() - 70, -3, 1.0f);
    // trous en rythme
    respawn(55);
    seg(60, 0, 20, 14);
    for (int i = 0; i < 4; i++) { gap(14, 28, 20); seg(36, 0, 20, 14); }
    // grand saut montant, avec boost
    respawn(55);
    float c = B_s(); seg(80, 0, 18, 18); pad(c + 25, 0); pad(c + 55, 0);
    seg(30, 0, -10, 18); lip(-10); gap(28, -4, 18);
    respawn(58);
    float d = B_s(); seg(200, -45, 22, 18); pad(d + 90, -4); rock(d + 140, 3, 1.1f);
    // rail étroit puis dernier vide
    seg(120, 0, 22, 10);
    seg(20, 0, 8, 12); lip(26); gap(32, 36, 22);
    respawn(58);
    seg(160, 0, 18, 20);
    T.finishS = B_s(); seg(60, 0, 10, 20); seg(200, 0, 3, 20);
    B_finish(606);
}

static void (*TRACKS[NUM_TRACKS])(void) = { Track1, Track2, Track3, Track4, Track5, Track6 };

// cage d'entraînement : large, fermée, tremplins de taille croissante, boucle infinie
static void TrackTraining(void) {
    B_begin("ENTRAINEMENT", 8, 36);
    seg(60, 0, 8, 36); T.startS = 15;
    // tremplin S (~1.2 s de vol)
    seg(80, 0, 8, 36); seg(25, 0, -2, 36); lip(20); seg(100, 0, 20, 36); seg(60, 0, 8, 36);
    seg(80, 0, 8, 36);
    // tremplin M (~2 s)
    seg(30, 0, -6, 36); lip(24); seg(140, 0, 24, 36); seg(80, 0, 8, 36); seg(80, 0, 8, 36);
    // bosses
    seg(20, 0, 8, 36); rollers(280, 8, 7, 70, 0); seg(60, 0, 8, 36);
    // tremplin L (~2.6 s)
    float c = B_s(); seg(60, 0, 8, 36); pad(c + 30, 0);
    seg(35, 0, -12, 36); lip(26); seg(170, 0, 26, 36); seg(100, 0, 8, 36); seg(80, 0, 8, 36);
    // tremplin géant (3.5 s et plus : Double Cork 1080)
    float d = B_s(); seg(60, 0, 8, 36); pad(d + 20, 0); pad(d + 40, 0); pad(d + 20, -8); pad(d + 20, 8);
    seg(40, 0, -10, 36); lip(28); seg(320, 0, 28, 36); seg(120, 0, 8, 36);
    seg(60, 0, 8, 36);
    T.finishS = B_s(); seg(150, 0, 6, 36);
    T.cage = true;
    B_finish(404);
}
