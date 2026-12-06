# Modèle 3D low poly du rider de VITESSE, construit par script dans Blender.
#
#   blender -b --python tools/rider_blender.py -- <dossier_sortie>
#
# Produit <dossier_sortie>/rider_model.h (maillages en C) et <dossier_sortie>/rider_atlas.png
# (texture pixel art, à copier dans assets/). Le personnage est fait de pièces rigides posées par le jeu
# le long d'un squelette : chaque membre est modélisé avec son articulation à l'origine et l'os selon +Y.
#
# Style façon Half-Life 1 / PS2 : peu de polygones, ombrage lisse calculé par sommet, et tous les détails
# (losanges du jean, coutures, bouche, cheveux, logo, rayure des Vans...) peints dans une petite texture
# affichée sans filtrage (pixels visibles). Chaque face porte une "région" de texture ; la région dit comment
# projeter la face (cylindre autour de l'os, plan, ou couleur unie) et comment peindre ses pixels.
#
# Repère "jeu" : y vers le haut, x vers l'avant du rider (côté orteils), z le long de la planche.
# Blender est z-up : on construit en coordonnées jeu et on convertit avec G2B.
import bpy, bmesh, math, sys, os, zlib, struct
from mathutils import Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["."]
OUT = ARGS[0]
os.makedirs(OUT, exist_ok=True)

SHARP = 45.0
def G2B(p): return Vector((p[0], -p[2], p[1]))
def B2G(v): return (v.x, v.z, -v.y)
TAU = 2 * math.pi
clamp = lambda x, a, b: a if x < a else (b if x > b else x)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ------------------------------------------------------------------ outils de peinture
def hsh(i, j, s=0):
    h = (i * 73856093) ^ (j * 19349663) ^ (s * 83492791)
    h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
    return ((h >> 8) & 0xffff) / 65535.0
def sh(c, k): return tuple(int(clamp(round(v * k), 0, 255)) for v in c)
def grain(c, i, j, s=0, amt=0.05): return sh(c, 1.0 + (hsh(i, j, s) - 0.5) * amt)

SKIN = (255, 206, 34)
JAUNE, VERT, NOIR = (250, 204, 33), (31, 148, 69), (16, 16, 14)

# ------------------------------------------------------------------ régions de texture
REG = {}
def cyl(key, W, H, y0, y1, paint, cx=0.0, cz=0.0):
    """Projection cylindrique autour de l'axe Y local (u = angle, v = hauteur). W pixels pour un tour."""
    REG[key] = dict(mode="cyl", W=W, H=H, M=(W + 3) // 4, y0=y0, y1=y1, paint=paint, cx=cx, cz=cz)
def plan(key, W, H, proj, a0, a1, b0, b1, paint):
    REG[key] = dict(mode="plan", W=W, H=H, M=0, proj=proj, a0=a0, a1=a1, b0=b0, b1=b1, paint=paint)
def flat(key, rgb):
    REG[key] = dict(mode="flat", W=2, H=2, M=0, paint=lambda a, b, i, j, c=rgb: c)

# ------------------------------------------------------------------ construction en coordonnées jeu
class Part:
    def __init__(self, name):
        self.name, self.bm, self.keys = name, bmesh.new(), []
    def mi(self, key):
        assert key in REG, key
        if key not in self.keys: self.keys.append(key)
        return self.keys.index(key)
    def v(self, p): return self.bm.verts.new(G2B(p))
    def face(self, vs, key):
        f = self.bm.faces.new(vs); f.material_index = self.mi(key); return f
    def loft(self, rings, key, cap0=True, cap1=True):
        """rings : listes de points (même nombre) ; key : région (ou fonction (i, k) -> région)."""
        kf = key if callable(key) else (lambda i, k: key)
        V = [[self.v(p) for p in r] for r in rings]
        n = len(rings[0])
        for i in range(len(V) - 1):
            for k in range(n):
                self.face((V[i][k], V[i][(k + 1) % n], V[i + 1][(k + 1) % n], V[i + 1][k]), kf(i, k))
        for idx, ok in ((0, cap0), (len(V) - 1, cap1)):
            if not ok: continue
            r = rings[idx]
            c = self.v(tuple(sum(p[j] for p in r) / n for j in range(3)))
            for k in range(n):
                a, b = V[idx][k], V[idx][(k + 1) % n]
                self.face((a, b, c) if idx == len(V) - 1 else (b, a, c), kf(min(idx, len(V) - 2), k))
        return V
    def box(self, x0, x1, y0, y1, z0, z1, key, xf=None):
        pts = [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]
        V = [self.v(xf(p) if xf else p) for p in pts]
        for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            self.face([V[i] for i in q], key)
    def blob(self, c, r, segs, rings, key):
        R = []
        for i in range(1, rings):
            ph = math.pi * i / rings
            R.append([(c[0] + r[0] * math.sin(ph) * math.cos(TAU * k / segs), c[1] + r[1] * math.cos(ph),
                       c[2] + r[2] * math.sin(ph) * math.sin(TAU * k / segs)) for k in range(segs)])
        return self.loft(R, key)
    def sheet(self, F, nu, nv, wrap, key, inner=None, wall=None):
        """Vêtement / pièce à épaisseur : F(i, j, o) donne le point (o = 1 extérieur, 0 intérieur). Volume fermé."""
        inner, wall = inner or key, wall or key
        O = [[self.v(F(i, j, 1)) for j in range(nv)] for i in range(nu)]
        I = [[self.v(F(i, j, 0)) for j in range(nv)] for i in range(nu)]
        for i in range(nu if wrap else nu - 1):
            i1 = (i + 1) % nu
            for j in range(nv - 1):
                self.face((O[i][j], O[i1][j], O[i1][j + 1], O[i][j + 1]), key)
                self.face((I[i][j + 1], I[i1][j + 1], I[i1][j], I[i][j]), inner)
            for j in (0, nv - 1):
                self.face((O[i][j], O[i1][j], I[i1][j], I[i][j]), wall)
        if not wrap:
            for i in (0, nu - 1):
                for j in range(nv - 1):
                    self.face((O[i][j], O[i][j + 1], I[i][j + 1], I[i][j]), wall)
    def obj(self):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-6)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        self.bm.to_mesh(me); self.bm.free()
        for k in self.keys:
            me.materials.append(bpy.data.materials.get(k) or bpy.data.materials.new(k))
        for p in me.polygons: p.use_smooth = True
        me.set_sharp_from_angle(angle=math.radians(SHARP))
        ob = bpy.data.objects.new(self.name, me)
        scene.collection.objects.link(ob)
        return ob

def ring(y, rx, rz, n, cx=0.0, cz=0.0, shape=None):
    """Anneau de n points ; shape(theta) -> facteur de rayon."""
    pts = []
    for k in range(n):
        th = TAU * k / n
        s = shape(th) if shape else 1.0
        pts.append((cx + rx * s * math.cos(th), y, cz + rz * s * math.sin(th)))
    return pts
def interp(tab, y):
    """tab : liste de tuples (y, a, b, ...) triée ; interpolation linéaire des colonnes suivantes."""
    if y <= tab[0][0]: return tab[0][1:]
    for A, B in zip(tab, tab[1:]):
        if A[0] <= y <= B[0]:
            t = (y - A[0]) / (B[0] - A[0])
            return tuple(a + (b - a) * t for a, b in zip(A[1:], B[1:]))
    return tab[-1][1:]

PARTS = {}
LEN = {"shin": 0.44, "thigh": 0.44, "upperarm": 0.29, "forearm": 0.26, "torso": 0.56}

# ================================================================== JEAN : losanges continus de la hanche à la cheville
def jean_px(i, s_px, j_fold=1.0):
    """i : colonne (12 px par losange, 0 = arrière), s_px : distance depuis la hanche en pixels (1 cm)."""
    du = ((i + 6.5) % 12) - 6.0
    dv = (s_px % 16) - 8.0
    d = abs(du) / 6.0 + abs(dv) / 8.0
    c = VERT if d < 0.62 else (NOIR if d < 0.84 else JAUNE)
    return c
def jean_paint(s_of_y, W, extra=None):
    def paint(th, y, i, j):
        s = s_of_y(y)
        c = jean_px(i * 72.0 / W, math.floor(s / 0.01) + 0.5)
        if abs(abs(th) - math.pi / 2) < math.pi / W and (j % 2): c = sh(c, 0.84)          # couture latérale
        if extra: c = extra(th, y, i, j, c)
        return grain(c, i, j, 1, 0.07)
    return paint
def knee_folds(th, y, i, j, c, y0, y1):
    if y0 < y < y1 and math.cos(th) > 0.2 and hsh(i // 3, j, 7) > 0.66: return sh(c, 0.88)
    return c

# ================================================================== TÊTE + CASQUETTE (origine : haut du cou)
HEAD = [(0.000, 0.050, 0.050, 0.000), (0.022, 0.068, 0.062, 0.018), (0.045, 0.088, 0.077, 0.022), (0.075, 0.103, 0.091, 0.016),
        (0.110, 0.112, 0.101, 0.008), (0.150, 0.117, 0.106, 0.000), (0.190, 0.115, 0.106, -0.006), (0.225, 0.104, 0.099, -0.010),
        (0.255, 0.083, 0.081, -0.012), (0.276, 0.050, 0.050, -0.012)]
def head_shape(th, y): return 1.0 + (0.05 * max(0.0, -math.cos(th)) ** 2 if y > 0.06 else 0.0)   # arrière du crâne
def head_pt(th, y, off=0.0):
    rx, rz, cx = interp(HEAD, y)
    s = head_shape(th, y)
    return (cx + (rx * s + off) * math.cos(th), y, (rz * s + off) * math.sin(th))
def gl_top(th): return 0.192 - 0.012 * (th / 1.2) ** 2
def gl_bot(th): return 0.130 + 0.020 * math.exp(-(th / 0.16) ** 2) + 0.022 * (th / 1.2) ** 4

def face_paint(th, y, i, j):
    c = SKIN
    rz = interp(HEAD, y)[1]
    z = rz * math.sin(th)
    front = math.cos(th)
    # cheveux : nuque irrégulière, au-dessus des oreilles, pattes
    a = abs(th)
    hair = (a > 1.95 and y > 0.150 + 0.006 * (hsh(i // 2, 0, 3) > 0.5) + 0.004 * ((i // 3) % 2)) or \
           (1.62 < a <= 1.95 and y > 0.172) or (1.22 < a <= 1.62 and y > 0.128 + 0.010 * (a - 1.22))
    if hair:
        c = (92, 56, 28) if (i + j // 2) % 3 else (64, 38, 18)
        return grain(c, i, j, 2, 0.08)
    if y < 0.035 and front > 0: c = sh(c, 0.80)                               # ombre sous la mâchoire
    elif y < 0.05 and front > 0.3: c = sh(c, 0.92)
    if front > 0.5:
        # bouche fermée en coin : trait d'un pixel, relevé côté +z
        if -0.031 < z < 0.035:
            ym = 0.067 + (0.011 * ((z - 0.008) / 0.027) ** 2 if z > 0.008 else 0.0015 * (z / 0.031) ** 2)
            if abs(y - ym) < 0.0026: c = (92, 44, 22)
            elif 0 < ym - y < 0.0076 and -0.02 < z < 0.02: c = sh(SKIN, 0.90)    # lèvre inférieure
        if 0.036 < z < 0.046 and 0.076 < y < 0.090: c = sh(SKIN, 0.86)          # pli du sourire
        if 0.106 < y < 0.116 and abs(z) < 0.016: c = sh(SKIN, 0.80)             # ombre sous le nez
        if 0.03 < y < 0.045 and abs(z) < 0.014: c = sh(SKIN, 1.05)              # menton
        if 0.088 < y < 0.112 and 0.045 < abs(z) < 0.075: c = sh(c, 1.04)       # pommettes
    return grain(c, i, j, 4, 0.04)
cyl("face", 136, 56, 0.0, 0.28, face_paint)
flat("ear", (238, 186, 24))

def glasses_paint(z, y, i, j):
    th = math.asin(clamp(z / 0.118, -1, 1))
    t, b = gl_top(th), gl_bot(th)
    if abs(z) < 0.011 or abs(z) > 0.104 or y > t - 0.0075 or y < b + 0.004: return grain((22, 22, 26), i, j, 5, 0.1)
    k = clamp((t - y) / max(t - b, 0.01), 0, 1)
    c0, c1 = (36, 22, 84), (214, 96, 196)
    k2 = k + (0.12 if (i + j) % 2 else 0.0) * (0.25 < k < 0.85)                # tramage
    c = tuple(int(c0[n] + (c1[n] - c0[n]) * clamp(k2, 0, 1)) for n in range(3))
    if (i + (15 - j)) % 13 in (0, 1) and 0.15 < k < 0.75: c = (236, 220, 255)  # reflet
    return c
plan("glasses", 50, 16, lambda p: (p[2], p[1]), -0.125, 0.125, 0.120, 0.200, glasses_paint)
flat("frame", (20, 20, 24))

CAPY0, CAPY1 = 0.196, 0.330
def cap_paint(th, y, i, j):
    c = (26, 86, 210) if (int((th + math.pi / 6) // (math.pi / 3)) % 2 == 0) else (20, 70, 186)
    seam = min(abs(((th + math.pi / 6) % (math.pi / 3))), abs(((th + math.pi / 6) % (math.pi / 3)) - math.pi / 3))
    if seam < math.pi / 168 and y < 0.33: c = (12, 40, 120)
    elif seam < 2 * math.pi / 168 and y < 0.33 and j % 2: c = (70, 130, 236)  # surpiqûre
    if y < 0.206: c = sh(c, 0.75)                                               # bandeau
    du = th * 168 / TAU; dv = (y - 0.258) / ((CAPY1 - CAPY0) / 26)
    d = abs(du) / 5.0 + abs(dv) / 5.0
    if d < 0.85: c = (44, 184, 86) if d < 0.62 else NOIR                       # écusson losange
    for k in range(6):                                                         # œillets
        ta = -math.pi + k * math.pi / 3
        if abs(math.atan2(math.sin(th - ta), math.cos(th - ta))) < 0.03 and abs(y - 0.306) < 0.003: c = (10, 30, 90)
    return grain(c, i, j, 6, 0.05)
cyl("cap", 168, 26, CAPY0, CAPY1, cap_paint, cx=-0.008)
def visor_paint(x, z, i, j):
    e = math.hypot((x - 0.06) / 0.265, z / 0.152)
    c = (20, 66, 176)
    if 0.84 < e < 0.88 and (i + j) % 2: c = (80, 140, 240)
    return grain(sh(c, 0.95 + 0.1 * e), i, j, 8, 0.05)
plan("visor", 34, 32, lambda p: (p[0], p[2]), 0.0, 0.34, -0.16, 0.16, visor_paint)
flat("under", (34, 140, 70))
flat("cap2", (14, 52, 150))
flat("btn", (26, 86, 210))

P = Part("head")
n = 16
P.loft([[head_pt(TAU * k / n, y) for k in range(n)] for (y, *_r) in HEAD], "face", True, True)
for s in (-1, 1):  # oreilles
    P.loft([ring(y, 0.030 * f, 0.012, 8, cx=-0.006, cz=s * 0.104) for (y, f) in ((0.098, 0.4), (0.110, 0.9), (0.136, 1.0), (0.160, 0.8), (0.170, 0.3))], "ear")
fx0 = lambda y: head_pt(0, y)[0]
P.loft([ring(0.150, 0.010, 0.011, 8, cx=fx0(0.150) - 0.006), ring(0.134, 0.018, 0.016, 8, cx=fx0(0.134) - 0.001),
        ring(0.119, 0.014, 0.019, 8, cx=fx0(0.119) + 0.005)], "face")                     # nez
# lunettes de soleil enveloppantes : bandeau courbe avec épaisseur, verres peints
def gl_F(i, j, o, nu=13, nv=3):
    th = -1.2 + 2.4 * i / (nu - 1)
    y = gl_bot(th) + (gl_top(th) - gl_bot(th)) * j / (nv - 1)
    return head_pt(th, y, 0.010 + 0.005 * o)
P.sheet(gl_F, 13, 3, False, "glasses", inner="frame", wall="frame")
for s in (-1, 1):  # branches
    p = head_pt(s * 1.2, 0.178, 0.012)
    P.box(-0.020, p[0] + 0.004, 0.172, 0.182, s * 0.110 - 0.004, s * 0.110 + 0.004, "frame")
# casquette un peu trop grande : calotte, bouton, visière
ns = 24
P.loft([ring(CAPY0 + 0.006 + 0.122 * math.sin(math.pi / 2 * t), 0.118 * math.cos(math.pi / 2 * t) ** 0.8 + 0.004,
             0.109 * math.cos(math.pi / 2 * t) ** 0.8 + 0.004, ns, cx=-0.008) for t in (0.0, 0.2, 0.38, 0.54, 0.68, 0.80, 0.90, 0.97)],
       "cap", True, True)
P.blob((-0.008, 0.329, 0.0), (0.016, 0.008, 0.016), 8, 4, "btn")
def visor_F(i, j, o, nu=11):
    a = -math.pi / 2 + math.pi * i / (nu - 1)
    if j == 0: x, y, z = 0.05 + 0.06 * math.cos(a), 0.214, 0.108 * math.sin(a)
    else: x, y, z = 0.11 + 0.21 * math.cos(a) ** 0.8, 0.197 + 0.02 * math.cos(a) - 0.024 * abs(math.sin(a)), 0.150 * math.sin(a)
    return (x, y - 0.012 * (1 - o), z)
P.sheet(visor_F, 11, 2, False, "visor", inner="under", wall="cap2")
PARTS["head"] = P.obj()

# ================================================================== TORSE (peau) + MARCEL (vêtement à épaisseur)
TORSO = [(0.00, 0.100, 0.150), (0.10, 0.096, 0.142), (0.20, 0.104, 0.154), (0.30, 0.116, 0.172), (0.38, 0.118, 0.186),
         (0.44, 0.110, 0.198), (0.48, 0.098, 0.200), (0.51, 0.084, 0.182), (0.532, 0.068, 0.134), (0.55, 0.057, 0.078), (0.57, 0.051, 0.055), (0.62, 0.048, 0.050)]
def torso_shape(th, y):
    c = math.cos(th)
    pec = clamp(1 - abs(y - 0.36) / 0.10, 0, 1)
    d = abs(abs(math.atan2(math.sin(th), c)) - math.pi / 2)
    delt = math.exp(-(d / 0.50) ** 2) * math.exp(-((y - 0.452) / 0.050) ** 2)
    return 1.0 + 0.07 * pec * max(0.0, c) ** 2 - 0.03 * max(0.0, -c) + 0.17 * delt
def torso_pt(th, y, off=0.0):
    rx, rz = interp(TORSO, y)
    s = torso_shape(th, y)
    return ((rx * s + off) * math.cos(th), y, (rz * s + off) * math.sin(th))
def torso_paint(th, y, i, j):
    c = SKIN
    z = 0.18 * math.sin(th)
    if math.cos(th) > 0.3:
        if abs(y - (0.487 - 0.10 * abs(z))) < 0.005 and 0.03 < abs(z) < 0.10: c = sh(SKIN, 0.94)   # clavicules
        if 0.27 < y < 0.285 and 0.03 < abs(z) < 0.11: c = sh(SKIN, 0.88)                         # sous les pecs
    if y > 0.56: c = sh(c, 0.86)
    return grain(c, i, j, 9, 0.04)
cyl("torso", 96, 62, 0.0, 0.62, torso_paint)
P = Part("torso")
n = 16
n = 20
TYS = sorted(set([t[0] for t in TORSO] + [0.41, 0.425, 0.46, 0.495]))
P.loft([[torso_pt(TAU * k / n, y) for k in range(n)] for y in TYS], "torso", True, True)
PARTS["torso"] = P.obj()

TOP = [(0, 0.395), (22, 0.447), (38, 0.478), (52, 0.452), (70, 0.372), (90, 0.336), (110, 0.372), (128, 0.452),
       (142, 0.478), (158, 0.460), (180, 0.432)]
def tank_top(th):
    d = abs(math.degrees(math.atan2(math.sin(th), math.cos(th))))
    for (a0, y0), (a1, y1) in zip(TOP, TOP[1:]):
        if a0 <= d <= a1:
            t = (d - a0) / (a1 - a0); t = t * t * (3 - 2 * t)
            return y0 + (y1 - y0) * t
    return TOP[-1][1]
def tank_paint(th, y, i, j):
    c = (246, 246, 240)
    if i % 2: c = sh(c, 0.965)                                                   # côtes du tricot
    if y < 0.02: c = sh(c, 0.90 if j % 2 else 0.95)                             # ourlet
    top = tank_top(th)
    if top - 0.011 < y < top + 0.002: c = (222, 222, 214) if (i + j) % 3 else (200, 200, 192)   # biais des bords
    if 0.05 < y < 0.20 and abs(abs(th) - math.pi / 2) < 0.5 and hsh(i // 2, j // 3, 11) > 0.7: c = sh(c, 0.90)  # plis
    return grain(c, i, j, 12, 0.03)
cyl("tank", 96, 54, -0.01, 0.53, tank_paint)
flat("tank_in", (214, 214, 206))
P = Part("tank")
NU, NV = 32, 8
def body_F(i, j, o):
    th = TAU * i / NU
    y = 0.0 + (tank_top(th) - 0.0) * j / (NV - 1)
    return torso_pt(th, y, 0.003 + 0.007 * o)
P.sheet(body_F, NU, NV, True, "tank", inner="tank_in", wall="tank_in")
for sg in (-1, 1):  # bretelles qui passent par-dessus les épaules
    def strap_F(i, j, o, sg=sg, nu=11):
        t = i / (nu - 1)
        th = math.radians(38 + 104 * t) * sg
        y = 0.462 + 0.066 * math.sin(math.pi * t)
        rx, rz = interp(TORSO, y)
        r = math.hypot(rx * math.cos(th), rz * math.sin(th))
        dth, dy = r * math.radians(104), 0.066 * math.pi * math.cos(math.pi * t)
        L = math.hypot(dth, dy)
        w = (j - 0.5) * 0.036
        return torso_pt(th + sg * (-dy / L) * w / r, y + (dth / L) * w, 0.004 + 0.0085 * o)
    P.sheet(strap_F, 11, 2, False, "tank", inner="tank_in", wall="tank_in")
PARTS["tank"] = P.obj()

# ================================================================== BASSIN : jean, ceinture, caleçon (origine : hanches)
def pelvis_extra(th, y, i, j, c):
    a = abs(th)
    if a > 2.4 and -0.12 < y < -0.02:                                                     # poches arrière
        if abs(a - 2.75) < 0.03 or abs(y + 0.12) < 0.006 or abs(y + 0.025) < 0.006 or abs(a - 2.42) < 0.03:
            c = sh(c, 0.62) if 2.42 <= a <= 2.75 or abs(y + 0.025) < 0.006 else c
    if math.cos(th) > 0.9 and -0.11 < y < 0.06 and abs(th - 0.09) < 0.035: c = sh(c, 0.66)  # braguette
    return c
cyl("jean_p", 96, 28, -0.21, 0.07, jean_paint(lambda y: (0.07 - y), 96, pelvis_extra))
def belt_paint(th, y, i, j):
    c = (46, 30, 20)
    if j in (0, 3) and i % 2: c = (110, 76, 46)                                         # surpiqûres
    if abs(th) < 0.16:                                                                 # boucle
        c = (205, 210, 220) if (abs(th) > 0.11 or j in (0, 3)) else (40, 40, 44)
    elif 1.0 < abs(th) < 1.3 and i % 6 == 0: c = (20, 12, 8)                           # trous
    return c
cyl("belt", 96, 4, 0.045, 0.085, belt_paint)
cyl("boxer", 96, 6, 0.085, 0.115, lambda th, y, i, j: (250, 250, 250) if i % 8 == 0 else grain((92, 160, 236), i, j, 13))
cyl("boxer2", 96, 5, 0.115, 0.140, lambda th, y, i, j: (40, 40, 44) if (j == 2 and i % 4 != 3) else (250, 250, 250))
P = Part("pelvis")
n = 20
def pelvis_shape(th, y):
    # Subtle anatomical glute volume at back (-X) with center cleft, flatter front (+X), athletic hip curve
    back = max(0.0, -math.cos(th))
    front = max(0.0, math.cos(th))
    glute_band = math.exp(-((y + 0.085) / 0.078) ** 2)
    cheeks = (back ** 1.6) * (0.65 + 0.45 * (math.sin(th) ** 2))
    cleft = math.exp(-((abs(th) - math.pi) / 0.24) ** 2)
    return 1.0 + 0.16 * glute_band * cheeks - 0.07 * glute_band * cleft - 0.04 * (front ** 2)
PR = [
    (-0.205, 0.072, 0.114, -0.008),
    (-0.155, 0.118, 0.180, -0.018),
    (-0.085, 0.132, 0.202, -0.022),
    (-0.015, 0.128, 0.196, -0.012),
    ( 0.045, 0.124, 0.188, -0.004),
    ( 0.070, 0.122, 0.184,  0.000),
]
P.loft([ring(y, rx, rz, n, cx=cx, shape=lambda th, y=y: pelvis_shape(th, y)) for (y, rx, rz, cx) in PR], "jean_p", True, True)
P.loft([ring(y, 0.126, 0.188, n) for y in (0.045, 0.085)], "belt", True, True)
P.loft([ring(y, 0.114, 0.174, n) for y in (0.085, 0.115)], "boxer", False, False)
P.loft([ring(y, 0.112, 0.172, n) for y in (0.115, 0.140)], "boxer2", False, True)
PARTS["pelvis"] = P.obj()

# ================================================================== JAMBES : jean sculpté (cuisse, genou pincé, mollet, plis sur chaussure)
RK = 0.094
leg_sh = lambda th: 1.0 + 0.04 * math.cos(th) + 0.025 * math.cos(2 * th) + 0.018 * math.cos(3 * th + 0.5)
def dome(yc, r, sgn, n, cx=0.0):
    """Demi-sphère (anneaux) centrée en yc, vers +y (sgn=1) ou -y (sgn=-1), sans le pôle."""
    return [ring(yc + sgn * r * math.sin(math.radians(a)), r * 1.04 * math.cos(math.radians(a)), r * math.cos(math.radians(a)), n, cx=cx, shape=leg_sh)
            for a in (80, 58, 32)][:: -sgn if sgn < 0 else 1][::-1 if sgn > 0 else 1]
cyl("jean_t", 72, 62, -0.12, 0.50, jean_paint(lambda y: 0.44 - y, 72, lambda th, y, i, j, c: knee_folds(th, y, i, j, c, -0.12, 0.07)))
def shin_extra(th, y, i, j, c):
    c = knee_folds(th, y, i, j, c, 0.38, 0.56)
    if y < 0.085:                                                                        # bas qui s'empile : plis
        k = 0.5 + 0.5 * math.cos((y + 0.045) / 0.030 * TAU + 0.8 * math.sin(3 * th))
        c = sh(c, 0.80 + 0.22 * k)
    return c
cyl("jean_s", 72, 64, -0.08, 0.56, jean_paint(lambda y: 0.88 - y, 72, shin_extra))
flat("jean_in", (120, 96, 20))

P = Part("thigh")
n = 14
def thigh_shape(th, y):
    # Quad fullness in front (+X), subtle hamstring back (-X), pinched toward knee
    t = clamp(y / 0.46, 0.0, 1.0)
    quad = 0.08 * math.sin(math.pi * t) * max(0.0, math.cos(th)) ** 1.5
    ham = 0.06 * (t ** 0.8) * max(0.0, -math.cos(th)) ** 1.5
    return 1.0 + quad + ham + 0.02 * math.cos(3 * th + 0.5)
rings = dome(0.0, RK, -1, n, cx=0.010)
thigh_prof = [
    (0.00, 0.098, 0.092,  0.010),  # articulated knee joint
    (0.08, 0.106, 0.098,  0.014),  # lower quad taper
    (0.18, 0.122, 0.112,  0.014),  # mid-thigh quad contour
    (0.30, 0.130, 0.120,  0.004),  # upper thigh fullness
    (0.40, 0.126, 0.116, -0.008),  # hip/glute transition tucked cleanly inside pelvis
    (0.45, 0.112, 0.104, -0.006),
]
rings += [ring(y, rx, rz, n, cx=cx, shape=lambda th, y=y: thigh_shape(th, y)) for (y, rx, rz, cx) in thigh_prof]
P.loft(rings, "jean_t", True, True)
PARTS["thigh"] = P.obj()

P = Part("shin")
def shin_shape(th, y):
    # Calf muscle fullness at rear (-X) around y=0.28, tapered lower ankle
    calf = math.exp(-((y - 0.28) / 0.09) ** 2)
    return 1.0 + 0.12 * calf * max(0.0, -math.cos(th)) ** 1.6 + 0.03 * max(0.0, math.cos(th)) + 0.018 * math.cos(3 * th + 0.5)
bunch = [(-0.040, 0.114, 0.0), (-0.024, 0.126, 0.3), (-0.002, 0.118, 1.6), (0.022, 0.124, 2.7), (0.046, 0.112, 4.0), (0.070, 0.108, 5.1)]
rings = [ring(-0.044, 0.092, 0.088, n)]                                                  # ourlet retourné vers l'intérieur
rings += [ring(y, r * 1.04, r, n, cx=0.004, shape=lambda th, ph=ph: 1.0 + 0.035 * math.cos(3 * th + ph)) for (y, r, ph) in bunch]
shin_prof = [
    (0.12, 0.094, 0.090, -0.004),  # slimmed ankle taper
    (0.20, 0.102, 0.096, -0.012),  # lower calf rise
    (0.29, 0.114, 0.106, -0.016),  # sculpted calf muscle bulge
    (0.37, 0.102, 0.096, -0.004),  # below-knee taper
    (0.44, 0.098, 0.092,  0.010),  # articulated knee cap
]
rings += [ring(y, rx, rz, n, cx=cx, shape=lambda th, y=y: shin_shape(th, y)) for (y, rx, rz, cx) in shin_prof]
rings += dome(0.44, RK, 1, n, cx=0.010)
P.loft(rings, lambda i, k: "jean_in" if i == 0 else "jean_s", True, True)
PARTS["shin"] = P.obj()

# ================================================================== BRAS : épaule arrondie, biceps, coude, avant-bras, poignet
def arm_paint(top_y):
    def paint(th, y, i, j):
        c = SKIN
        if y > top_y: c = sh(c, 1.04)
        return grain(c, i, j, 14, 0.05)
    return paint
cyl("arm_u", 40, 40, -0.066, 0.334, arm_paint(-0.02))
cyl("arm_f", 32, 32, -0.034, 0.286, arm_paint(1.0))
cyl("band", 24, 5, 0.168, 0.218, lambda th, y, i, j: (250, 250, 250) if j == 2 else sh((40, 170, 80), 0.9 if i % 2 else 1.0))
bic = lambda th: 1.0 + 0.10 * max(0.0, math.cos(th)) ** 2
P = Part("upperarm")
n = 12
P.loft([ring(y, r, r * 0.96, n, shape=bic if 0.04 < y < 0.2 else None) for (y, r) in
        ((-0.056, 0.020), (-0.046, 0.042), (-0.026, 0.056), (0.000, 0.060), (0.030, 0.061), (0.068, 0.060), (0.125, 0.057),
         (0.190, 0.050), (0.250, 0.045), (0.290, 0.043), (0.314, 0.032), (0.330, 0.013))], "arm_u")
PARTS["upperarm"] = P.obj()
P = Part("forearm")
P.loft([ring(y, r, r * 0.94, n) for (y, r) in ((-0.032, 0.016), (-0.020, 0.037), (0.000, 0.046), (0.050, 0.051), (0.120, 0.045),
                                               (0.190, 0.036), (0.240, 0.031), (0.268, 0.030), (0.283, 0.015))], "arm_f")
P.loft([ring(y, 0.040, 0.038, n) for y in (0.170, 0.216)], "band")
PARTS["forearm"] = P.obj()

def hand_paint(z, y, i, j):
    c = SKIN
    if y > 0.062 and min(abs(z + 0.023), abs(z), abs(z - 0.023)) < 0.0028: c = sh(SKIN, 0.74)   # séparation des doigts
    if abs(y - 0.072) < 0.003: c = sh(SKIN, 1.06)                                              # jointures
    if y > 0.112: c = sh(SKIN, 0.92)
    return grain(c, i, j, 15, 0.05)
plan("hand", 26, 31, lambda p: (p[2], p[1]), -0.065, 0.065, -0.02, 0.135, hand_paint)
P = Part("hand")  # poing façon PS2 : bloc arrondi, doigts peints, pouce
rr = lambda th: 1.0 / ((abs(math.cos(th)) ** 3 + abs(math.sin(th)) ** 3) ** (1 / 3)) * 0.9
P.loft([ring(y, rx, rz, 12, cx=cx, shape=rr) for (y, rx, rz, cx) in
        ((-0.012, 0.022, 0.028, 0.0), (0.012, 0.029, 0.039, 0.0), (0.042, 0.032, 0.045, 0.002), (0.072, 0.036, 0.047, 0.006),
         (0.100, 0.036, 0.045, 0.008), (0.118, 0.029, 0.038, 0.006), (0.128, 0.014, 0.020, 0.004))], "hand")
P.loft([ring(y, r, r, 8, cx=cx, cz=cz) for (y, r, cx, cz) in
        ((0.012, 0.014, 0.008, 0.036), (0.040, 0.015, 0.022, 0.043), (0.066, 0.013, 0.033, 0.036), (0.078, 0.007, 0.036, 0.030))], "hand")
PARTS["hand"] = P.obj()

# ================================================================== CHAUSSURE façon Vans (origine : cheville ; semelle posée sur la fixation)
SCX = 0.045
def outline(x0, x1, w, y, inset=0.0, toe=0.9, n=16):
    pts = []
    for k in range(n):
        a = TAU * k / n
        c, s = math.cos(a), math.sin(a)
        L = (x1 - x0) / 2 - inset
        x = (x0 + x1) / 2 + L * (abs(c) ** 0.8) * (1 if c >= 0 else -1)
        z = (w - inset) * s * (toe if c > 0.3 else 1.0)
        pts.append((x, y, z))
    return pts
def shoe_paint(th, y, i, j):
    c = (206, 30, 38)
    a = abs(th)
    if a < 0.42 and y > -0.060:                                                          # languette, œillets, lacets croisés
        c = (176, 24, 32)
        if a < 0.20 and (j % 4 in (0, 1)) and ((i + j) % 4 in (0, 1)): c = (250, 250, 250)
        elif 0.20 <= a < 0.28 and j % 4 == 0: c = (40, 40, 44)
    elif a < 0.62 and y < -0.068: c = (246, 242, 232) if y < -0.072 else (200, 196, 188)  # bout caoutchouc blanc
    t = (a - 1.05) / 1.75
    if 0.0 < t < 0.97:                                                                   # rayure latérale (vague), sur les côtés
        yc = -0.076 + 0.026 * (1 - t) ** 1.3
        d = abs(y - yc)
        if d < 0.0045: c = (250, 250, 250)
        elif d < 0.0085: c = NOIR
    if y > -0.012: c = sh(c, 0.8)                                                        # col rembourré
    return grain(c, i, j, 16, 0.06)
cyl("shoe", 96, 18, -0.090, -0.004, shoe_paint, cx=SCX)
cyl("sole", 96, 6, -0.117, -0.087, lambda th, y, i, j: NOIR if (j == 3 and abs(th) > 0.62) else ((70, 56, 50) if j == 0 else grain((246, 242, 232), i, j, 17, 0.03)), cx=SCX)
flat("soleb", (70, 52, 44))
P = Part("shoe")
P.loft([outline(-0.122, 0.220, 0.068, -0.117, 0.006), outline(-0.124, 0.222, 0.070, -0.110), outline(-0.124, 0.222, 0.070, -0.088)],
       lambda i, k: "sole", False, False)
P.loft([outline(-0.122, 0.220, 0.068, -0.117, 0.006)] * 1 + [outline(-0.122, 0.220, 0.068, -0.117, 0.006)], "soleb", True, False) if False else None
P.loft([outline(-0.122, 0.220, 0.068, -0.117, 0.006), outline(-0.122, 0.220, 0.068, -0.117, 0.0065)], "soleb", True, False)
P.loft([outline(-0.120, 0.218, 0.066, -0.088), outline(-0.118, 0.208, 0.064, -0.064, toe=0.88), outline(-0.112, 0.160, 0.059, -0.036, toe=0.82),
        outline(-0.100, 0.080, 0.054, -0.008, toe=0.9)], "shoe", False, True)
PARTS["shoe"] = P.obj()

# ================================================================== PLANCHE + FIXATIONS (origine : sol sous le centre)
L, NS = 1.56, 22
def hw_at(z):
    a = abs(z)
    if a <= 0.60: return 0.124 + 0.022 * (a / 0.60) ** 2
    u = (a - 0.60) / (L / 2 - 0.60)
    return 0.146 * math.sqrt(max(0.0, 1 - u ** 2.4))
def y_at(z):
    a = abs(z)
    return 0.024 + (0.075 * ((a - 0.58) / (L / 2 - 0.58)) ** 2 if a > 0.58 else 0)
def deck_paint(z, x, i, j):
    hw = hw_at(z)
    c = (26, 32, 70)
    if abs(z) > 0.62: c = (40, 170, 90)
    elif abs(x) > 0.93 * hw - 0.016: c = (40, 170, 90)
    elif abs(x) < 0.034: c = (255, 196, 28)
    d = abs(z) / 0.07 + abs(x) / 0.06                                                    # logo losange
    if d < 1.0: c = (40, 170, 90) if d < 0.7 else NOIR
    if abs(abs(z) - 0.62) < 0.006: c = (255, 196, 28)
    return grain(c, i, j, 18, 0.04)
plan("deck", 156, 30, lambda p: (p[2], p[0]), -0.78, 0.78, -0.15, 0.15, deck_paint)
def base_paint(z, x, i, j):
    # Fiery pixel-art Darkslide base graphic (matches PS2 deck style)
    hw = hw_at(z)
    c = (24, 24, 34)
    chev = ((abs(z) * 5.5 - abs(x) * 6.0) % 1.0)
    if abs(z) > 0.60: c = (255, 102, 32)
    elif chev < 0.38: c = (255, 118, 36) if abs(z) < 0.42 else (255, 204, 42)
    elif abs(x) > 0.90 * hw - 0.012: c = (255, 204, 42)
    d = abs(z) / 0.11 + abs(x) / 0.08
    if d < 1.0: c = (40, 210, 120) if d < 0.65 else NOIR
    return grain(c, i, j, 19, 0.05)
plan("base", 156, 30, lambda p: (p[2], p[0]), -0.78, 0.78, -0.15, 0.15, base_paint)
flat("side", (250, 196, 30))
flat("bind", (32, 32, 38)); flat("bind2", (90, 94, 104)); flat("strap", (220, 40, 46)); flat("buckle", (205, 210, 220))
P = Part("board")
zs = [-L / 2 + L * (0.5 - 0.5 * math.cos(math.pi * i / NS)) for i in range(NS + 1)]
cols = [-1.0, -0.82, -0.3, 0.3, 0.82, 1.0]
T, B = [], []
for z in zs:
    hw, y = max(hw_at(z), 0.003), y_at(z)
    T.append([P.v((c * hw * (0.93 if abs(c) == 1 else 1), y + 0.018, z)) for c in cols])
    B.append([P.v((c * hw, y, z)) for c in cols])
for i in range(NS):
    for j in range(len(cols) - 1):
        P.face((T[i][j], T[i][j + 1], T[i + 1][j + 1], T[i + 1][j]), "deck")
        P.face((B[i][j], B[i + 1][j], B[i + 1][j + 1], B[i][j + 1]), "base")
    for j, rev in ((0, True), (len(cols) - 1, False)):
        q = (T[i][j], B[i][j], B[i + 1][j], T[i + 1][j])
        P.face(q[::-1] if rev else q, "side")
for i, rev in ((0, False), (NS, True)):
    for j in range(len(cols) - 1):
        q = (T[i][j], T[i][j + 1], B[i][j + 1], B[i][j])
        P.face(q[::-1] if rev else q, "side")
for s, yaw in ((1, -0.22), (-1, 0.12)):  # fixations orientées comme les pieds (mêmes angles que dans le jeu)
    zc = s * 0.25
    def xf(p, zc=zc, yaw=yaw):
        x, z = p[0], p[2] - zc
        return (x * math.cos(yaw) + z * math.sin(yaw), p[1], -x * math.sin(yaw) + z * math.cos(yaw) + zc)
    P.box(-0.128, 0.120, 0.042, 0.054, zc - 0.074, zc + 0.074, "bind2", xf=xf)              # plateau
    def hb_F(i, j, o, zc=zc, xf=xf, nu=9, nv=3):                                           # dossier (highback) courbe
        a = math.radians(118 + 124 * i / (nu - 1))
        yy = 0.054 + 0.10 * j / (nv - 1)
        r = 0.010 * o
        x = 0.005 + (0.118 + r) * math.cos(a) - 0.03 * (yy - 0.054) / 0.1
        z = zc + (0.080 + r) * (1 - 0.15 * j / (nv - 1)) * math.sin(a)
        return xf((x, yy, z))
    P.sheet(hb_F, 9, 3, False, "bind")
    for (x0, x1, h, key) in ((-0.020, 0.025, 0.112, "bind"), (0.118, 0.152, 0.074, "strap")):  # sangles en arche
        def st_F(i, j, o, x0=x0, x1=x1, h=h, zc=zc, xf=xf, nu=9):
            zz = -0.078 + 0.156 * i / (nu - 1)
            e = math.sqrt(max(0.0, 1 - (zz / 0.078) ** 2))
            return xf((x0 + (x1 - x0) * j, 0.054 + (h + 0.010 * o) * e ** 0.6, zc + zz * (1 + 0.12 * o)))
        P.sheet(st_F, 9, 2, False, key, wall="bind")
        P.box(x0 + 0.008, x1 - 0.008, 0.054 + h * 0.62, 0.054 + h * 0.62 + 0.016, zc + 0.058, zc + 0.084, "buckle", xf=xf)
PARTS["board"] = P.obj()

# ------------------------------------------------------------------ atlas : rangement des régions et peinture
AW = 512
x = y = rowh = 0
for key, R in sorted(REG.items(), key=lambda kv: -(kv[1]["H"] + 2)):
    w, h = R["W"] + R["M"] + 2, R["H"] + 2
    if x + w > AW: x, y, rowh = 0, y + rowh, 0
    R["x"], R["y"] = x, y
    x += w; rowh = max(rowh, h)
AH = 1
while AH < y + rowh: AH *= 2
pix = [[(255, 0, 255)] * AW for _ in range(AH)]
for key, R in REG.items():
    W, H, M = R["W"], R["H"], R["M"]
    for jj in range(-1, H + 1):
        jc = clamp(jj, 0, H - 1)
        for ii in range(-1, W + M + 1):
            ic = clamp(ii, 0, W + M - 1)
            if R["mode"] == "cyl":
                th = (ic % W + 0.5) / W * TAU - math.pi
                col = R["paint"](th, R["y0"] + (jc + 0.5) / H * (R["y1"] - R["y0"]), ic % W, jc)
            elif R["mode"] == "plan":
                col = R["paint"](R["a0"] + (ic + 0.5) / W * (R["a1"] - R["a0"]), R["b0"] + (jc + 0.5) / H * (R["b1"] - R["b0"]), ic, jc)
            else:
                col = R["paint"](0, 0, 0, 0)
            pix[R["y"] + 1 + jj][R["x"] + 1 + ii] = col
def write_png(path, w, h, rows):
    raw = b"".join(b"\x00" + bytes(v for c in r for v in c) for r in rows)
    def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
write_png(os.path.join(OUT, "rider_atlas.png"), AW, AH, pix)
print("ATLAS", AW, "x", AH)

def uvs(R, pts):
    """Coordonnées de texture des 3 coins d'un triangle (repère jeu, local à la pièce)."""
    if R["mode"] == "flat": return [((R["x"] + 2) / AW, (R["y"] + 2) / AH)] * 3
    if R["mode"] == "plan":
        out = []
        for p in pts:
            a, b = R["proj"](p)
            u = clamp((a - R["a0"]) / (R["a1"] - R["a0"]), 0, 1) * R["W"]
            v = clamp((b - R["b0"]) / (R["b1"] - R["b0"]), 0, 1) * R["H"]
            out.append(((R["x"] + 1 + u) / AW, (R["y"] + 1 + v) / AH))
        return out
    th, rad = [], []
    for p in pts:
        dx, dz = p[0] - R["cx"], p[2] - R["cz"]
        th.append(math.atan2(dz, dx)); rad.append(math.hypot(dx, dz))
    ok = [t for t, r in zip(th, rad) if r > 1e-5]
    if ok and max(ok) - min(ok) > math.pi: th = [t + TAU if t < 0 else t for t in th]
    ok = [t for t, r in zip(th, rad) if r > 1e-5]
    th = [t if r > 1e-5 else sum(ok) / max(len(ok), 1) for t, r in zip(th, rad)]          # pôle : angle moyen
    out = []
    for t, p in zip(th, pts):
        u = (t + math.pi) / TAU * R["W"]
        v = clamp((p[1] - R["y0"]) / (R["y1"] - R["y0"]), 0, 1) * R["H"]
        out.append(((R["x"] + 1 + u) / AW, (R["y"] + 1 + v) / AH))
    return out

# ------------------------------------------------------------------ export C (normales lissées par coin)
ORDER = ["board", "shoe", "shin", "thigh", "pelvis", "torso", "tank", "head", "upperarm", "forearm", "hand"]
def export_part(name):
    me = PARTS[name].data
    me.calc_loop_triangles()
    cn = me.corner_normals
    verts, idx, seen = [], [], {}
    for lt in me.loop_triangles:
        R = REG[me.materials[lt.material_index].name]
        pts = [B2G(me.vertices[me.loops[li].vertex_index].co) for li in lt.loops]
        for li, p, uv in zip(lt.loops, pts, uvs(R, pts)):
            nn = B2G(cn[li].vector)
            key = (round(p[0], 4), round(p[1], 4), round(p[2], 4), round(nn[0], 3), round(nn[1], 3), round(nn[2], 3), round(uv[0], 5), round(uv[1], 5))
            if key not in seen:
                seen[key] = len(verts); verts.append((p, nn, uv))
            idx.append(seen[key])
    return verts, idx
def fmt(x):
    s = ("%.5f" % x).rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s
lines = ["// Généré par tools/rider_blender.py (Blender " + bpy.app.version_string + ") : ne pas modifier à la main.",
         "#ifndef RIDER_MODEL_H", "#define RIDER_MODEL_H",
         "typedef struct { int nv, ni; const float *v; const unsigned short *idx; } RiderPartData;",
         "// v : x y z nx ny nz u v (repère jeu) ; u v dans assets/rider_atlas.png (%dx%d)" % (AW, AH)]
enum, total = [], 0
for name in ORDER:
    verts, idx = export_part(name)
    total += len(idx) // 3
    N = name.upper(); enum.append("RP_" + N)
    lines.append("static const float RP_%s_V[] = {" % N)
    for (p, nn, uv) in verts: lines.append(",".join(fmt(a) for a in (*p, *nn, *uv)) + ",")
    lines.append("};")
    lines.append("static const unsigned short RP_%s_I[] = {" % N)
    for i in range(0, len(idx), 24): lines.append(",".join(str(a) for a in idx[i:i + 24]) + ",")
    lines.append("};")
    print("PIECE", name, len(verts), "sommets", len(idx) // 3, "triangles")
lines.append("enum { " + ", ".join(enum) + ", RP_COUNT };")
lines.append("static const RiderPartData RIDER_PARTS[RP_COUNT] = {")
for name in ORDER:
    N = name.upper()
    lines.append("    { (int)(sizeof RP_%s_V / sizeof(float) / 8), (int)(sizeof RP_%s_I / sizeof(unsigned short)), RP_%s_V, RP_%s_I }," % (N, N, N, N))
lines.append("};")
for k, val in LEN.items(): lines.append("#define RIG_%s %.3ff" % (k.upper(), val))
lines.append("#endif")
open(os.path.join(OUT, "rider_model.h"), "w").write("\n".join(lines) + "\n")
print("TOTAL", total, "triangles")
