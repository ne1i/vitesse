// ---------------------------------------------------------------- Player
typedef struct { int spins, flips; bool flipFirst; int dir; int grab; float grabTime; } TUnit;
#define MAX_UNITS 8
typedef struct {
    float s, prevS, x, y, v, vh, vy, a, pitch, steer, lean;
    bool air; float airTime;
    float meter; bool boosting, tuck, drift; float wobble;
    bool zLock;
    float dsdt;
    bool offTrack; float offTime;
    float takeoffPitch, pitchHold;
    float driftTime; int driftDir;
    float fallT, lastSafeS;   // chute dans le vide en cours (s), dernier s où l'on touchait le sol
    float squash, squashV, animT, airK, tuckK, boostK; bool animPrevAir; // animation (ressorts, transitions)
    // tricks
    int tq[4], tqDir[4], tqn;            // file d'actions (0 = spin 180, 1 = flip)
    int tCur, tCurDir; float tT, tDur; bool tActive, unitOpen;
    bool tEin, tEout, tChain;                    // animation : accélère au début / freine à la fin (sinon enchaîne sans s'arrêter)
    TUnit units[MAX_UNITS]; int nu;
    float spinBase, spinVis, flipVis; bool flipDiag;
    int grabNow, grabVis; float grabBlend, crouch;
} Player;
typedef struct { bool left, right, up, down, boost, drift, upPressed; bool gH, gJ, kPressed, lPressed; } Input;

static Player P;
static float sprayAcc = 0;

static float PlayerSpeed(const Player *p) { return p->air ? sqrtf(p->vh * p->vh + p->vy * p->vy) : p->v; }
static bool RealAir(const Player *p) { return p->air && p->airTime > 0.1f; }
static Vector3 PlayerVel(const Player *p) {
    Sample sm = S_at(p->s);
    Vector3 d = TDir(sm.psi - p->a);
    float vh = p->air ? p->vh : p->v * cosf(sm.theta);
    return (Vector3){ d.x * vh, p->vy, d.z * vh };
}
static Vector3 PlayerPos(const Player *p) { return TPos(p->s, p->x, p->y); }

static void LandBurst(const Player *p, int n) {
    Vector3 pos = PlayerPos(p), vel = PlayerVel(p);
    for (int i = 0; i < n; i++)
        Spawn(pos, (Vector3){ vel.x * 0.8f + frange(-8, 8), frange(2, 7), vel.z * 0.8f + frange(-8, 8) }, frange(0.3f, 0.6f), frange(0.06f, 0.18f), WHITE);
}

// ---------------------------------------------------------------- Atterrissage
#define LAND_PERFECT 8.0f
#define LAND_GOOD 16.0f
#define LAND_MEH 28.0f
// écart (deg) entre la planche et la pente, + cap au-delà de 8° de tolérance
static float LandErr(float pitch, float a, float tl) {
    return fabsf(pitch + tl) / DEG + 0.4f * fmaxf(0, fabsf(a) / DEG - 8.0f);
}
static Color LandColor(float err) {
    return err < LAND_PERFECT ? (Color){ 80, 255, 120, 255 } : err < LAND_GOOD ? (Color){ 220, 255, 100, 255 } : err < LAND_MEH ? (Color){ 255, 200, 60, 255 } : (Color){ 255, 70, 70, 255 };
}

// ---------------------------------------------------------------- Tricks
#define SPIN_DUR 0.28f
#define FLIP_DUR 0.45f
static const char *GRAB_NAMES[4] = { "", "Mute", "Indy", "Truck Driver" };

static bool UnitValid(const TUnit *u) { return u->spins > 0 || u->flips > 0 || (u->grab && u->grabTime >= 0.25f); }
static void UnitName(const TUnit *u, char *out, int n) {
    char rot[48] = "";
    int s = u->spins, f = u->flips;
    if (f == 0 && s > 0) snprintf(rot, sizeof rot, "%s %d", u->dir < 0 ? "BS" : "FS", 180 * s);
    else if (s == 0 && f > 0) snprintf(rot, sizeof rot, "%s", f == 1 ? "Backflip" : f == 2 ? "Double Backflip" : "Triple Backflip");
    else if (f == 1) snprintf(rot, sizeof rot, "%s %d", u->flipFirst ? "Misty" : "Rodeo", 180 * s + 360);
    else if (f >= 2) snprintf(rot, sizeof rot, "%s Cork %d", f == 2 ? "Double" : "Triple", 180 * s + 180 * f + 180);
    bool g = u->grab && u->grabTime >= 0.25f;
    if (rot[0] && g) snprintf(out, n, "%s %s", rot, GRAB_NAMES[u->grab]);
    else if (rot[0]) snprintf(out, n, "%s", rot);
    else if (g) snprintf(out, n, "%s", GRAB_NAMES[u->grab]);
    else out[0] = 0;
}
static float UnitScore(const TUnit *u) {
    float b = 100.0f * u->spins + 250.0f * u->flips;
    if (u->spins && u->flips) b *= 1.5f;              // rotations désaxées : plus dur
    if (u->grab && u->grabTime >= 0.25f) b += 60 + 120 * fminf(u->grabTime, 2.0f) + (u->grab == 3 ? 40 : 0);
    return b;
}
static float ComboScore(const Player *p) {
    float sc = 0; int nv = 0;
    for (int i = 0; i < p->nu; i++) if (UnitValid(&p->units[i])) { sc += UnitScore(&p->units[i]); nv++; }
    if (nv > 1) sc *= 1 + 0.25f * (nv - 1);              // multiplicateur de combo
    return sc;
}
static void ComboName(const Player *p, char *out, int n) {
    out[0] = 0;
    for (int i = 0; i < p->nu; i++) {
        if (!UnitValid(&p->units[i])) continue;
        char u[64]; UnitName(&p->units[i], u, sizeof u);
        if (out[0]) strncat(out, " + ", n - strlen(out) - 1);
        strncat(out, u, n - strlen(out) - 1);
    }
}
// vitesse gagnée : seulement pour un gros combo
static float ComboBonus(float score) { return Clamp((score - 300) / 2500.0f, 0, 0.40f); }
static void TrickResetAir(Player *p) { p->pitchHold = 0; p->tqn = 0; p->tActive = false; p->tChain = false; p->unitOpen = false; p->nu = 0; p->flipVis = 0; }
static TUnit *OpenUnit(Player *p) {
    if (!p->unitOpen) {
        if (p->nu >= MAX_UNITS) return NULL;
        memset(&p->units[p->nu++], 0, sizeof(TUnit));
        p->unitOpen = true;
    }
    return &p->units[p->nu - 1];
}
// courbe d'une rotation (0..1 -> 0..1) : deux arcs d'Hermite raccordés à mi-course avec une vitesse 1 ;
// début à vitesse 0 (ein) ou 1 (enchaîné), fin à vitesse 0 (eout) ou 1 : les rotations enchaînées ne s'arrêtent pas
static float TrickEase(float k, bool ein, bool eout) {
    float p0, p1, m0, m1, u;
    if (k < 0.5f) { u = k * 2; p0 = 0; p1 = 0.5f; m0 = ein ? 0 : 1; m1 = 1; }
    else { u = (k - 0.5f) * 2; p0 = 0.5f; p1 = 1; m0 = 1; m1 = eout ? 0 : 1; }
    float u2 = u * u, u3 = u2 * u, h = 0.5f;
    return (2 * u3 - 3 * u2 + 1) * p0 + (u3 - 2 * u2 + u) * h * m0 + (-2 * u3 + 3 * u2) * p1 + (u3 - u2) * h * m1;
}
static void UpdateTricks(Player *p, Input in, float dt) {
    bool real = p->air && p->airTime > 0.1f;
    int g = 0;
    if (real) {
        if (in.kPressed && p->tqn < 4) { p->tq[p->tqn] = 0; p->tqDir[p->tqn] = in.left ? -1 : 1; p->tqn++; }
        if (in.lPressed && p->tqn < 4) { p->tq[p->tqn] = 1; p->tqDir[p->tqn] = 1; p->tqn++; }
        g = (in.gH && in.gJ) ? 3 : in.gJ ? 2 : in.gH ? 1 : 0;
    }
    p->grabNow = g;
    if (g) p->grabVis = g;
    // démarrer l'action suivante
    if (!p->tActive && p->tqn > 0) {
        int a = p->tq[0], d = p->tqDir[0];
        for (int i = 1; i < p->tqn; i++) { p->tq[i - 1] = p->tq[i]; p->tqDir[i - 1] = p->tqDir[i]; }
        p->tqn--;
        TUnit *u = OpenUnit(p);
        if (u) {
            if (u->spins == 0 && u->flips == 0) { u->flipFirst = (a == 1); u->dir = d; }
            if (a == 0) u->spins++; else u->flips++;
            if (a == 1) p->flipDiag = u->spins > 0; // flip après un spin = désaxé (rodeo / cork)
        }
        // enchaînement : si l'action précédente n'a pas freiné, celle-ci repart à pleine vitesse
        p->tEin = !(p->tChain && p->tCur == a && p->tCurDir == d);
        p->tCur = a; p->tCurDir = d; p->tT = 0; p->tDur = a == 0 ? SPIN_DUR : FLIP_DUR; p->tActive = true; p->tEout = true;
    }
    p->tChain = false;
    if (g && real) {
        TUnit *u = OpenUnit(p);
        if (u) { u->grabTime += dt; if (g > u->grab) u->grab = g; }
    }
    if (p->tActive) {
        p->tT += dt;
        float k = Clamp(p->tT / p->tDur, 0, 1);
        // tant qu'on est dans la première moitié, on décide si la fin freine : pas si la même rotation suit
        if (k < 0.5f) p->tEout = !(p->tqn > 0 && p->tq[0] == p->tCur && p->tqDir[0] == p->tCurDir);
        float sm = TrickEase(k, p->tEin, p->tEout);
        if (p->tCur == 0) p->spinVis = p->spinBase + p->tCurDir * 180 * sm;
        else p->flipVis = 360 * sm;
        if (p->tT >= p->tDur) {
            if (p->tCur == 0) { p->spinBase += p->tCurDir * 180; p->spinVis = p->spinBase; }
            else p->flipVis = 0;
            p->tActive = false;
            p->tChain = !p->tEout;
        }
    }
    if (p->unitOpen && !p->tActive && p->tqn == 0 && !g) p->unitOpen = false;
    // au sol : "revert" vers l'orientation normale
    if (!p->air) {
        float target = roundf(p->spinBase / 360.0f) * 360.0f;
        float d = target - p->spinBase, st = 900 * dt;
        p->spinBase += Clamp(d, -st, st);
        p->spinVis = p->spinBase;
        p->flipVis = 0;
    }
    // pose
    // en flip on se groupe (genoux remontés), sans se déplier entre deux flips enchaînés
    bool flipping = real && ((p->tActive && p->tCur == 1) || (p->tqn > 0 && p->tq[0] == 1));
    float ct = p->tuck ? 0.85f : g ? 1.0f : flipping ? 0.95f : real ? 0.45f : 0.25f;
    p->crouch += (ct - p->crouch) * fminf(1, dt * 12);
    p->grabBlend += ((g ? 1.0f : 0.0f) - p->grabBlend) * fminf(1, dt * 16);
}

static int FirstObj(float s) {
    int lo = 0, hi = T.nobj;
    while (lo < hi) { int m = (lo + hi) / 2; if (T.obj[m].s < s) lo = m + 1; else hi = m; }
    return lo;
}

static void AnimUpdate(Player *p, float dt); // animation du personnage (défini plus bas)
static bool gCamSnap = false; // la caméra doit se replacer d'un coup (reprise après chute)
static int gFalls = 0;
static void StartFall(Player *p) {
    p->fallT = 0.0001f; gFalls++;
    AddPopup("DANS LE VIDE !", (Color){ 255, 70, 70, 255 }); Flash(RED, 0.3f);
}
// reprise au dernier point de reprise déjà atteint, avec une vitesse qui permet de repartir
static void Respawn(Player *p) {
    float rs = T.startS, rv = 18;
    for (int i = 0; i < T.nresp; i++) if (T.respS[i] <= p->lastSafeS + 0.5f) { rs = T.respS[i]; rv = T.respV[i]; }
    float meter = p->meter;
    memset(p, 0, sizeof *p);
    Sample sm = S_at(rs);
    p->s = p->prevS = p->lastSafeS = rs; p->v = rv; p->meter = meter;
    p->y = GroundY(rs, 0); p->vy = -sinf(sm.theta) * rv; p->pitch = -sm.theta;
    gCamSnap = true;
    AddPopup("REPRISE", (Color){ 255, 220, 120, 255 });
}

static void StepPlayer(Player *p, Input in, float dt) {
    AnimUpdate(p, dt);
    if (p->fallT > 0) { // chute dans le vide : on continue de tomber, puis reprise
        p->fallT += dt;
        p->vy -= GRAV * dt; p->y += p->vy * dt;
        Sample fs = S_at(p->s);
        float denom = fmaxf(0.3f, 1 - fs.k * p->x);
        p->prevS = p->s; p->dsdt = p->vh * cosf(p->a) / denom;
        p->s += p->dsdt * dt; p->x += p->vh * sinf(p->a) * dt; p->a -= fs.k * p->dsdt * dt;
        if (p->s > T.n - 3) p->s = T.n - 3;
        if (p->fallT > 0.9f) Respawn(p);
        return;
    }
    Sample sm = S_at(p->s);
    float th = sm.theta, k = sm.k;
    float target = (in.right ? 1.0f : 0.0f) - (in.left ? 1.0f : 0.0f);
    p->steer += (target - p->steer) * fminf(1, dt * 18);
    float sp01 = Clamp(p->v / 100.0f, 0, 1);
    p->tuck = in.down && !RealAir(p);
    p->drift = in.drift && !RealAir(p) && fabsf(p->steer) > 0.2f;
    float maxTurn = Lerp(1.9f, 1.15f, sp01);
    if (p->tuck) maxTurn *= 0.65f;
    if (p->drift) maxTurn *= 1.7f;
    maxTurn *= 1.0f - 0.6f * p->wobble;
    bool boostOn = in.boost && p->meter > 0.0f;
    p->boosting = boostOn;
    if (boostOn) { p->meter -= 0.38f * dt; if (p->meter < 0) p->meter = 0; }
    p->wobble = fmaxf(0, p->wobble - dt * 1.2f);
    if (!in.up) p->zLock = false;
    p->prevS = p->s;
    UpdateTricks(p, in, dt);
    p->lean += ((RealAir(p) ? 0 : p->steer * (0.25f + 0.35f * sp01) * (p->drift ? 1.5f : 1.0f)) - p->lean) * fminf(1, dt * 10);

    if (!p->air) {
        float turn = p->steer * maxTurn;
        p->a += turn * dt;
        float c = p->tuck ? 0.0009f : 0.0016f;
        float acc = GRAV * sinf(th) * cosf(p->a) - c * p->v * p->v - 0.5f;
        acc -= fabsf(turn) * p->v * 0.042f;                       // carver coûte de la vitesse
        if (p->drift) {
            acc -= p->v * 0.08f;
            // la charge exige un drift tenu dans le même sens (le gauche-droite ne rapporte rien),
            // et on ne charge pas en boostant : le gain max (0.30/s) reste sous la conso du boost (0.38/s)
            int dir = p->steer > 0 ? 1 : -1;
            if (dir != p->driftDir) { p->driftDir = dir; p->driftTime = 0; }
            p->driftTime += dt;
            if (!boostOn && p->driftTime > 0.35f)
                p->meter += fabsf(p->steer) * Clamp(p->v / 60.0f, 0, 1.0f) * 0.30f * dt;
        } else p->driftTime = 0;
        float edge = fabsf(p->x) - sm.w * 0.5f;
        if (edge > 0) {                                   // HORS PISTE : neige profonde
            acc -= p->v * 0.2f + 1.5f;                  // plafonne vers 80-90 km/h
            p->meter -= 0.25f * dt;
            p->wobble = fmaxf(p->wobble, 0.35f);
        } else if (edge > -2.5f) acc -= p->v * 0.10f;      // bord de piste : léger frein
        if (boostOn) acc += 30.0f;
        p->v += acc * dt;
        if (p->v < 3) p->v = 3;
        float vh = p->v * cosf(th);
        float denom = fmaxf(0.3f, 1 - k * p->x);
        p->dsdt = vh * cosf(p->a) / denom;
        // vitesse verticale si on continuait sur la pente actuelle, à la vitesse actuelle
        float vyPrev = -tanf(th) * p->dsdt;
        p->s += p->dsdt * dt;
        p->x += vh * sinf(p->a) * dt;
        p->a -= k * p->dsdt * dt;
        float hn = GroundY(p->s, p->x);
        bool stick = in.down && HasGround(hn); // S : collé au sol, aucun décollage possible (sauf s'il n'y a plus de sol)
        if (in.upPressed && !stick) { // ollie
            p->air = true; p->airTime = 0; p->vh = vh * 0.97f; p->vy = vyPrev + 7.5f; p->y += p->vy * dt;
            p->pitch = -th; p->zLock = true; p->takeoffPitch = p->pitch; TrickResetAir(p);
            p->squashV -= 2.0f; // extension de l'ollie
            LandBurst(p, 10);
        } else {
            float yb = p->y + vyPrev * dt - 0.5f * GRAV * dt * dt;
            float thN = S_at(p->s).theta;
            if (!HasGround(hn) || (yb > hn + 0.0005f && !stick)) {
                p->air = true; p->airTime = 0; p->vh = vh; p->vy = vyPrev - GRAV * dt; p->y = yb; p->pitch = -th; p->takeoffPitch = p->pitch; TrickResetAir(p);
            } else if (yb > hn + 0.0005f) {
                // collé au sol alors que la pente casse sous nous : absorption.
                // rediriger l'élan coûte cos(cassure) : ~0 sur une bosse douce, ~-25% sur une grosse lèvre
                float d = thN - th;
                if (d > 0) {
                    p->v *= cosf(d);
                    if (d > 0.08f) { gShake += d * 3; LandBurst(p, (int)(d * 60)); }
                }
                p->y = hn; p->pitch = -thN;
                p->vy = -tanf(thN) * p->dsdt;    // vitesse verticale cohérente avec la pente (pas de pic)
            } else {
                p->vy = (hn - p->y) / dt; p->y = hn; p->pitch = -thN;
            }
        }
    } else {
        p->airTime += dt;
        bool real = RealAir(p);
        float g = GRAV;
        if (real) {
            // tapoter = réglage fin (~40°/s), maintenir = accélère jusqu'à ~110°/s
            bool zUp = in.up && !p->zLock;
            if (zUp || in.down) p->pitchHold += dt; else p->pitchHold = 0;
            float prate = 1.9f * fminf(1.0f, 0.37f + p->pitchHold * 2.2f);
            if (zUp) { p->pitch -= prate * dt; g *= 1.7f; }
            if (in.down) { p->pitch += prate * dt; g *= 0.85f; }
        }
        p->vy -= g * dt;
        float c = in.down ? 0.0009f : 0.0016f;
        p->vh -= c * p->vh * p->vh * dt * 0.6f;
        if (boostOn) p->vh += 30.0f * dt;
        float turn = real ? p->steer * 0.8f : p->steer * maxTurn;
        p->a += turn * dt;
        float denom = fmaxf(0.3f, 1 - k * p->x);
        p->dsdt = p->vh * cosf(p->a) / denom;
        float xPrev = p->x;
        p->s += p->dsdt * dt;
        p->x += p->vh * sinf(p->a) * dt;
        p->a -= k * p->dsdt * dt;
        p->y += p->vy * dt;
        float hn = GroundY(p->s, p->x);
        // flanc d'une plateforme : le sol "apparaît" plus haut que nous (on arrive par le côté ou par-dessous)
        float hPrev = GroundY(p->prevS, xPrev);
        if (HasGround(hn) && (!HasGround(hPrev) || hPrev < hn - 1.0f) && p->y < hn - 1.2f) { // tolérance : on se rattrape au bord jusqu'à 1,2 m sous le niveau
            p->s = p->prevS; p->x = xPrev;              // on reste devant la paroi
            if (p->vh > 8) { AddPopup("CONTRE LA PAROI !", (Color){ 255, 90, 60, 255 }); gShake += 2.0f; Flash(RED, 0.3f); }
            p->vh *= 0.1f; if (p->vy > 0) p->vy = 0;
            hn = NO_GROUND;
        }
        // S juste après un décollage (micro-saut, < 0.1 s et < 30 cm) : on se recolle au sol
        bool reStick = in.down && p->airTime < 0.1f && HasGround(hn) && p->y - hn < 0.3f;
        if ((HasGround(hn) && p->y <= hn) || reStick) { // atterrissage
            float tl = S_at(p->s).theta;
            float vAlong = p->vh * cosf(tl) - p->vy * sinf(tl);
            float impact = -(p->vh * sinf(tl) + p->vy * cosf(tl));       // vitesse d'enfoncement dans la pente
            p->squashV += Clamp(impact * 0.07f, 0, 3.2f);                // les genoux amortissent
            p->v = fmaxf(vAlong, 3);
            // atterrir de travers : dérapage, perte de vitesse (sans changer brusquement de cap)
            float side = fabsf(sinf(p->a));
            if (side > 0.15f) { p->v *= 1 - 0.6f * (side - 0.15f); p->wobble = fmaxf(p->wobble, Clamp(side * 1.5f, 0, 1)); }
            bool midTrick = p->tActive || p->tqn > 0;
            float combo = ComboScore(p);
            char cname[160]; ComboName(p, cname, sizeof cname);
            if (midTrick) {
                tricksCrashed++;
                // atterri en pleine rotation : chute
                p->v *= 0.5f; p->wobble = 1.0f; p->meter = fmaxf(0, p->meter - 0.2f);
                AddPopup("CHUTE ! -50%", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.45f); gShake += 2.5f;
                p->spinBase = roundf(p->spinVis / 180.0f) * 180.0f; p->spinVis = p->spinBase;
                LandBurst(p, 50);
            } else if (p->grabNow && combo > 0) {
                p->v *= 0.75f; p->wobble = 0.7f; tricksCrashed++;
                AddPopup("GRAB PAS LACHE ! -25%", (Color){ 255, 110, 60, 255 }); Flash(RED, 0.3f); gShake += 1.5f;
                LandBurst(p, 30);
            } else if (p->airTime > 0.35f || combo > 0) {
                float err = LandErr(p->pitch, p->a, tl);
                lastLandErr = err;
                if (combo > 0) {
                    if (err < LAND_GOOD) {
                        tricksLanded++;
                        snprintf(lastComboName, sizeof lastComboName, "%s", cname); lastComboScore = combo;
                        if (combo > bestComboScore) { bestComboScore = combo; snprintf(bestComboName, sizeof bestComboName, "%s", cname); }
                        float b = ComboBonus(combo);
                        p->v *= 1 + b; p->meter += fminf(0.5f, combo / 3000.0f);
                        char t[200];
                        if (b > 0) snprintf(t, sizeof t, "%s  %d pts  +%d%%", cname, (int)combo, (int)(b * 100 + 0.5f));
                        else snprintf(t, sizeof t, "%s  %d pts", cname, (int)combo);
                        AddPopup(t, b > 0 ? (Color){ 255, 120, 255, 255 } : (Color){ 230, 200, 255, 255 });
                        if (b > 0) Flash((Color){ 255, 120, 255, 255 }, 0.25f);
                    } else { tricksCrashed++; AddPopup("COMBO PERDU", (Color){ 255, 90, 90, 255 }); }
                }
                // un saut "facile" (court, même pente au départ et à l'arrivée) ne rapporte rien
                float rot = fabsf(-tl - p->takeoffPitch) / DEG;
                bool worthy = p->airTime > 1.0f || rot > 8.0f;
                if (err < LAND_GOOD && !worthy) { /* atterrissage propre mais trivial : ni bonus ni pénalité */ }
                else if (err < LAND_PERFECT) { p->v *= 1.10f; p->meter += 0.25f; AddPopup("PARFAIT ! +10%", (Color){ 80, 255, 120, 255 }); Flash((Color){ 80, 255, 120, 255 }, 0.25f); gShake += 0.4f; }
                else if (err < LAND_GOOD) { p->meter += 0.10f; AddPopup("BIEN", (Color){ 200, 255, 120, 255 }); gShake += 0.5f; }
                else if (err < LAND_MEH) { p->v *= 0.90f; p->wobble = 0.4f; AddPopup("MOYEN -10%", (Color){ 255, 200, 60, 255 }); gShake += 0.9f; }
                else { p->v *= 0.5f; p->wobble = 1.0f; AddPopup("RATE ! -50%", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.35f); gShake += 2.0f; }
                LandBurst(p, 30);
            }
            TrickResetAir(p);
            p->air = false; p->y = hn; p->pitch = -tl;
            p->vy = -sinf(tl) * p->v * cosf(p->a);
        }
    }

    // limites : grillage de la cage (entraînement), sinon bord du terrain modélisé
    Sample wsm = S_at(p->s);
    int wi = (int)Clamp(p->s, 0, T.n - 1);
    for (int side = -1; side <= 1 && !T.floating; side += 2) {
        float F = side < 0 ? T.smp[wi].farL : T.smp[wi].farR;
        float lim = wsm.w * 0.5f + OFFW + (T.cage ? 0 : fmaxf(0, F - 1.5f));
        if (p->x * side > lim) {
            p->x = lim * side;
            if (!T.cage) { if (p->a * side > 0) p->a *= 0.3f; continue; } // glisse le long du bord
            if (p->a * side > 0) {
                float im = fabsf(sinf(p->a));
                float sc = 1 - 0.75f * im;
                p->v *= sc; p->vh *= sc; p->a = -p->a * 0.25f;
                if (im > 0.05f) { gShake += im * 3; if (im > 0.15f) AddPopup("MUR", (Color){ 255, 120, 60, 255 }); }
            }
        }
    }

    // objets
    float hAbove = p->y - GroundY(p->s, p->x);
    float spd = PlayerSpeed(p);
    // sapins du hors-piste
    if (!T.floating && fabsf(p->x) > wsm.w * 0.5f + OFFW - 1) {
        int lo = 0, hi = T.ntree;
        while (lo < hi) { int m = (lo + hi) / 2; if (T.tree[m].s < p->prevS - 2) lo = m + 1; else hi = m; }
        for (int i = lo; i < T.ntree && T.tree[i].s < p->s + 2; i++) {
            Tree *t = &T.tree[i];
            if (t->kind == DEC_MESA) continue;
            float r = 0.45f + 0.35f * t->scale;
            bool crossed = p->prevS <= t->s + r && p->s >= t->s - r;
            if (!t->hit && crossed && fabsf(p->x - t->x) < r + 0.3f && p->y - t->pos.y < 5.5f * t->scale) {
                t->hit = true;
                p->v *= 0.5f; p->vh *= 0.5f; p->wobble = 1.0f;
                p->x += (p->x >= t->x ? 1 : -1) * 0.25f; p->a += (p->x >= t->x ? 1 : -1) * 0.12f;
                gShake += 2.0f; Flash(RED, 0.35f);
                AddPopup(t->kind == DEC_CACTUS ? "CACTUS ! -50%" : "SAPIN ! -50%", (Color){ 255, 80, 60, 255 });
                LandBurst(p, 40);
            } else if (!t->hit && p->prevS < t->s && p->s >= t->s && fabsf(p->x - t->x) - r < 1.5f && spd > 35 && p->y - t->pos.y < 5.5f * t->scale) {
                t->hit = true; // pas de double comptage
                p->meter += 0.08f;
                AddPopup("FROLE ! +BOOST", (Color){ 255, 230, 80, 255 });
            }
        }
    }
    for (int i = FirstObj(p->prevS - 4); i < T.nobj && T.obj[i].s < p->s + 4; i++) {
        Obj *o = &T.obj[i];
        if (o->type == OBJ_PAD) {
            if (!o->used && p->s > o->s - 3 && p->prevS < o->s + 3 && fabsf(p->x - o->x) < 1.8f && hAbove < 0.6f) {
                o->used = true;
                if (p->air) p->vh += 14; else p->v += 14;
                p->meter += 0.05f;
                AddPopup("BOOST +50", (Color){ 0, 220, 255, 255 }); Flash((Color){ 0, 200, 255, 255 }, 0.2f); gShake += 0.5f;
            }
            continue;
        }
        float hgt = o->type == OBJ_ROCK ? o->r * 1.1f : 9.0f;
        if (!o->used && p->prevS <= o->s + o->r && p->s >= o->s - o->r && fabsf(p->x - o->x) < o->r + 0.35f && hAbove < hgt) {
            o->used = true;
            p->v *= 0.45f; p->vh *= 0.45f;
            p->x += (p->x >= o->x ? 1 : -1) * 0.25f; p->a += (p->x >= o->x ? 1 : -1) * 0.12f;
            p->meter = fmaxf(0, p->meter - 0.15f);
            p->wobble = 1.0f;
            gShake += 2.5f; Flash(RED, 0.4f);
            AddPopup("IMPACT -55%", (Color){ 255, 60, 60, 255 });
            LandBurst(p, 40);
        }
        if (!o->used && !o->passed && p->prevS < o->s && p->s >= o->s) {
            o->passed = true;
            float dx = fabsf(p->x - o->x) - o->r;
            if (dx < 1.8f && spd > 35 && hAbove < hgt + 2) {
                p->meter += 0.12f;
                AddPopup("FROLE ! +BOOST", (Color){ 255, 230, 80, 255 });
            }
        }
    }
    p->meter = Clamp(p->meter, 0, 1);
    // au sol, la hauteur suit toujours le terrain (même après un décalage latéral : choc, bord)
    if (!p->air) {
        float g = GroundY(p->s, p->x);
        if (HasGround(g)) { p->y = g; p->lastSafeS = p->s; }
        else { // poussé hors de la plateforme : on part dans le vide
            Sample gs = S_at(p->s);
            p->air = true; p->airTime = 0; p->vh = p->v * cosf(gs.theta); p->vy = -sinf(gs.theta) * p->v; TrickResetAir(p);
        }
    }
    // tombé sous la piste : c'est la chute
    if (p->air && p->y < S_at(p->s).h - 22) StartFall(p);
    bool off = !RealAir(p) && HasGround(GroundY(p->s, p->x)) && fabsf(p->x) > S_at(p->s).w * 0.5f; // hors piste = dans la neige/le sable, pas au-dessus du vide
    if (off && !p->offTrack) { AddPopup("HORS PISTE !", (Color){ 255, 60, 60, 255 }); Flash(RED, 0.3f); }
    p->offTrack = off;
    p->offTime = off ? p->offTime + dt : 0;
    if (off) gShake = fmaxf(gShake, 0.8f);
    if (p->s > T.n - 3) { p->s = T.n - 3; p->v = 0; p->vh = 0; }
}
