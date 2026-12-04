// ---------------------------------------------------------------- Audio (vent)
static volatile float gWindVol = 0, gWindCut = 0.05f;
static void WindCallback(void *buf, unsigned int frames) {
    short *d = (short *)buf;
    static float l1 = 0, l2 = 0, vol = 0, cut = 0.05f;
    static unsigned int seed = 12345;
    for (unsigned int i = 0; i < frames; i++) {
        vol += (gWindVol - vol) * 0.0005f; cut += (gWindCut - cut) * 0.0005f;
        seed = seed * 1664525u + 1013904223u;
        float w = ((seed >> 9) / 4194304.0f) * 2 - 1;
        l1 += cut * (w - l1); l2 += cut * (l1 - l2);
        float o = l2 * vol * (1.2f / sqrtf(cut));
        o = Clamp(o, -1, 1);
        d[i] = (short)(o * 30000);
    }
}
