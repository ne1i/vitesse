# Modèle 3D low poly du rider de VITESSE, construit par script dans Blender.
#
#   blender -b --python tools/rider_blender.py -- <dossier_sortie> [rendu]
#
# Produit <dossier_sortie>/rider_model.h (maillages en C, intégrés au jeu) et, avec "rendu",
# des images de contrôle. Le personnage est fait de pièces rigides posées par le jeu le long
# d'un squelette : chaque membre est modélisé avec son articulation à l'origine et l'os selon +Y.
# Style : low poly à facettes (normales par face), comme le reste du jeu.
#
# Repère "jeu" : y vers le haut, x vers l'avant du rider (côté orteils), z le long de la planche.
# Blender est z-up : on construit en coordonnées jeu et on convertit avec G2B.
import bpy, bmesh, math, sys, os
from mathutils import Vector, Matrix

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["."]
OUT = ARGS[0]
RENDER = "rendu" in ARGS
os.makedirs(OUT, exist_ok=True)

def G2B(p): return Vector((p[0], -p[2], p[1]))
def B2G(v): return (v.x, v.z, -v.y)
TAU = 2 * math.pi

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ------------------------------------------------------------------ matériaux (couleurs RGBA ; alpha 250 = motif jean)
MATS = {}
def mat(name, rgb, alpha=255):
    m = bpy.data.materials.new(name)
    lin = [(c / 255.0) ** 2.2 for c in rgb]
    m.diffuse_color = (*lin, 1.0)
    try: m.use_nodes = True
    except Exception: pass
    if m.node_tree:
        for n in m.node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Base Color"].default_value = (*lin, 1.0)
                n.inputs["Roughness"].default_value = 0.8
    m["vit_rgba"] = list(rgb) + [alpha]
    MATS[name] = m
    return m

C = {
    "skin": mat("peau", (255, 208, 30)), "skin2": mat("peau_ombre", (232, 178, 18)),
    "tank": mat("marcel", (246, 246, 240)), "tank2": mat("marcel_couture", (214, 214, 206)),
    "jean": mat("jean", (240, 200, 30), 250), "jeand": mat("jean_couture", (60, 56, 40)),
    "belt": mat("ceinture", (46, 30, 20)), "buckle": mat("boucle", (205, 210, 220)),
    "boxer": mat("calecon", (92, 160, 236)), "boxer2": mat("calecon_bande", (250, 250, 250)),
    "shoe": mat("vans", (206, 30, 38)), "sole": mat("semelle", (244, 240, 230)), "soleb": mat("semelle_dessous", (60, 40, 34)),
    "lace": mat("lacets", (252, 252, 252)), "black": mat("noir", (22, 22, 26)),
    "cap1": mat("casquette", (26, 86, 210)), "cap2": mat("casquette2", (18, 60, 160)), "under": mat("sous_visiere", (32, 150, 70)),
    "btn": mat("bouton", (230, 44, 44)), "logo": mat("logo", (40, 170, 80)),
    "eyew": mat("oeil", (252, 252, 252)), "eyeb": mat("pupille", (18, 18, 22)), "mouth": mat("bouche", (120, 40, 34)),
    "brow": mat("sourcil", (70, 40, 20)), "band": mat("poignet", (40, 170, 80)), "hair": mat("cheveux", (92, 56, 28)),
    "lens1": mat("verre_haut", (30, 26, 64)), "lens2": mat("verre_bas", (120, 76, 196)), "frame": mat("monture", (16, 16, 20)),
    "base": mat("semelle_planche", (24, 24, 30)), "edge": mat("carre", (160, 166, 176)), "side": mat("chant", (250, 196, 30)),
    "top1": mat("planche_fond", (26, 32, 70)), "top2": mat("planche_jaune", (255, 196, 28)), "top3": mat("planche_vert", (40, 170, 90)),
    "bind": mat("fixation", (32, 32, 38)), "bind2": mat("fixation_gris", (90, 94, 104)), "strap": mat("sangle", (220, 40, 46)),
}

# ------------------------------------------------------------------ construction en coordonnées jeu
class Part:
    def __init__(self, name):
        self.name, self.bm, self.mats = name, bmesh.new(), []
    def mi(self, key):
        m = C[key]
        if m not in self.mats: self.mats.append(m)
        return self.mats.index(m)
    def v(self, p): return self.bm.verts.new(G2B(p))
    def face(self, vs, key):
        f = self.bm.faces.new(vs); f.material_index = self.mi(key); return f
    def loft(self, rings, matfn, cap0=True, cap1=True):
        """rings : listes de points (même nombre) ; matfn(i, k) -> clé matériau."""
        V = [[self.v(p) for p in r] for r in rings]
        n = len(rings[0])
        for i in range(len(V) - 1):
            for k in range(n):
                self.face((V[i][k], V[i][(k + 1) % n], V[i + 1][(k + 1) % n], V[i + 1][k]), matfn(i, k))
        for idx, ok in ((0, cap0), (len(V) - 1, cap1)):
            if not ok: continue
            r = rings[idx]
            c = self.v(tuple(sum(p[j] for p in r) / n for j in range(3)))
            for k in range(n):
                a, b = V[idx][k], V[idx][(k + 1) % n]
                self.face((a, b, c) if idx == len(V) - 1 else (b, a, c), matfn(min(idx, len(V) - 2), k))
        return V
    def box(self, x0, x1, y0, y1, z0, z1, key, xf=None, taper=0.0):
        """Boîte (option taper : le dessus rétréci, pour des formes biseautées)."""
        pts = []
        for (x, y, z) in [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)]:
            if y == y1 and taper:
                cx, cz = (x0 + x1) / 2, (z0 + z1) / 2
                x, z = cx + (x - cx) * (1 - taper), cz + (z - cz) * (1 - taper)
            pts.append(xf((x, y, z)) if xf else (x, y, z))
        V = [self.v(p) for p in pts]
        for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            self.face([V[i] for i in q], key)
    def blob(self, c, r, segs, rings, key, rot=0.0, matfn=None):
        """Sphère low poly (ellipsoïde) ; r = (rx, ry, rz)."""
        R = []
        for i in range(1, rings):
            ph = math.pi * i / rings
            y = c[1] + r[1] * math.cos(ph)
            R.append([(c[0] + r[0] * math.sin(ph) * math.cos(TAU * k / segs + rot), y, c[2] + r[2] * math.sin(ph) * math.sin(TAU * k / segs + rot)) for k in range(segs)])
        return self.loft(R, matfn or (lambda i, k: key))
    def obj(self):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        self.bm.to_mesh(me); self.bm.free()
        for m in self.mats: me.materials.append(m)
        for p in me.polygons: p.use_smooth = False
        ob = bpy.data.objects.new(self.name, me)
        scene.collection.objects.link(ob)
        return ob

def ring(y, rx, rz, n, cx=0.0, cz=0.0, rot=0.0, shape=None):
    """Anneau de n points ; shape(theta) -> facteur de rayon (bosses, aplatissements)."""
    pts = []
    for k in range(n):
        th = TAU * k / n + rot
        s = shape(th) if shape else 1.0
        pts.append((cx + rx * s * math.cos(th), y, cz + rz * s * math.sin(th)))
    return pts

PARTS = {}
LEN = {"shin": 0.44, "thigh": 0.44, "upperarm": 0.29, "forearm": 0.26, "torso": 0.56}

# ================================================================== TÊTE + CASQUETTE (origine : haut du cou)
P = Part("head")
n = 10
head_rings = [  # y, rx (avant-arrière), rz (largeur), décalage avant (menton)
    (0.000, 0.050, 0.050, 0.000), (0.030, 0.080, 0.070, 0.022), (0.080, 0.104, 0.092, 0.016),
    (0.140, 0.116, 0.106, 0.004), (0.205, 0.114, 0.106, -0.004), (0.255, 0.098, 0.094, -0.008),
]
P.loft([ring(y, rx, rz, n, cx=cx, rot=math.pi / n) for (y, rx, rz, cx) in head_rings], lambda i, k: "skin", True, True)
def front_x(y, z):  # surface avant du visage (pour coller lunettes et bouche)
    for (ya, ra, za, ca), (yb, rb, zb, cb) in zip(head_rings, head_rings[1:]):
        if ya <= y <= yb:
            t = (y - ya) / (yb - ya)
            rx, rz, cx = ra + (rb - ra) * t, za + (zb - za) * t, ca + (cb - ca) * t
            return cx + rx * math.sqrt(max(0.0, 1 - (z / rz) ** 2)) * math.cos(math.pi / n)
    return 0.1
for s in (-1, 1):
    P.blob((-0.004, 0.132, s * 0.106), (0.026, 0.034, 0.012), 6, 4, "skin2")               # oreilles
# lunettes de soleil enveloppantes : verres miroir (deux tons), monture, branches jusqu'aux oreilles
for s in (-1, 1):
    zs = [s * 0.008, s * 0.030, s * 0.060, s * 0.086, s * 0.100]
    top = [0.184, 0.192, 0.192, 0.186, 0.174]
    mid = [0.158, 0.160, 0.160, 0.157, 0.152]
    bot = [0.140, 0.124, 0.120, 0.126, 0.140]
    for j in range(4):
        for (ya0, ya1, yb0, yb1, key) in ((top[j], top[j + 1], mid[j], mid[j + 1], "lens1"), (mid[j], mid[j + 1], bot[j], bot[j + 1], "lens2")):
            q = [(front_x(ya0, zs[j]) + 0.012, ya0, zs[j]), (front_x(ya1, zs[j + 1]) + 0.012, ya1, zs[j + 1]),
                 (front_x(yb1, zs[j + 1]) + 0.012, yb1, zs[j + 1]), (front_x(yb0, zs[j]) + 0.012, yb0, zs[j])]
            P.face([P.v(p) for p in (q if s > 0 else q[::-1])], key)
            P.face([P.v((p[0] - 0.004, p[1], p[2])) for p in (q[::-1] if s > 0 else q)], "frame")
        P.box(front_x(top[j], zs[j]) + 0.006, front_x(top[j], zs[j]) + 0.016, top[j] - 0.004, top[j] + 0.008,
              min(zs[j], zs[j + 1]), max(zs[j], zs[j + 1]), "frame")                          # monture haute
    P.box(-0.010, front_x(0.18, 0.09) + 0.008, 0.172, 0.182, s * 0.096, s * 0.106, "frame")  # branche
P.box(front_x(0.17, 0) + 0.004, front_x(0.17, 0) + 0.018, 0.160, 0.176, -0.012, 0.012, "frame")   # pont
P.loft([ring(0.128, 0.020, 0.018, 6, cx=0.112), ring(0.120, 0.016, 0.015, 6, cx=0.150)], lambda i, k: "skin2", True, True)  # nez
# bouche en coin (smirk) : relevée d'un côté, petit pli de joue
mz = [-0.044, -0.022, 0.000, 0.020, 0.036, 0.048]
my = [0.070, 0.066, 0.066, 0.071, 0.082, 0.096]
th = [0.004, 0.006, 0.007, 0.007, 0.006, 0.004]
fx = lambda y, z: max(front_x(y, z), front_x(y + 0.01, z), front_x(y - 0.01, z)) + 0.007
U = [P.v((fx(my[j], mz[j]), my[j] + th[j], mz[j])) for j in range(6)]      # bande continue (sommets partagés)
D = [P.v((fx(my[j], mz[j]), my[j] - th[j], mz[j])) for j in range(6)]
for j in range(5): P.face((U[j + 1], U[j], D[j], D[j + 1]), "mouth")
# mèches qui dépassent de la casquette (nuque, tempes)
for (z, y, l) in ((-0.07, 0.205, 0.05), (-0.03, 0.198, 0.06), (0.01, 0.196, 0.065), (0.05, 0.198, 0.06), (0.085, 0.205, 0.05)):
    base = [(-0.112, y + 0.020, z - 0.022), (-0.112, y + 0.020, z + 0.022), (-0.100, y + 0.024, z)]
    tip = P.v((-0.125 - l * 0.4, y - l, z * 1.05))
    B = [P.v(p) for p in base]
    for a, b in ((0, 1), (1, 2), (2, 0)): P.face((B[a], B[b], tip), "hair")
    P.face(B[::-1], "hair")
for zs_ in (-1, 1):  # pattes près des oreilles
    base = [(0.050, 0.205, zs_ * 0.112), (0.020, 0.205, zs_ * 0.112), (0.035, 0.208, zs_ * 0.100)]
    tip = P.v((0.040, 0.150, zs_ * 0.112))
    B = [P.v(p) for p in base]
    for a, b in ((0, 1), (1, 2), (2, 0)): P.face((B[a], B[b], tip), "hair")
# casquette : calotte à 6 panneaux de deux bleus, un peu trop grande
ns = 12
cap = [ring(0.218 + 0.115 * math.sin(math.pi / 2 * t), 0.132 * math.cos(math.pi / 2 * t) + 0.004, 0.126 * math.cos(math.pi / 2 * t) + 0.004,
            ns, cx=-0.006) for t in (0.0, 0.35, 0.65, 0.88)]
P.loft(cap + [ring(0.336, 0.004, 0.004, ns, cx=-0.006)], lambda i, k: "cap1" if (k // 2) % 2 == 0 else "cap2", True, False)
P.blob((-0.006, 0.338, 0.0), (0.018, 0.010, 0.018), 6, 3, "btn")                          # bouton
for (x, h, key) in ((0.113, 0.030, "black"), (0.116, 0.021, "logo")):                       # écusson : losange
    yc = 0.272
    P.face([P.v((x - 0.012 * (dy / h), yc + dy, dz)) for (dy, dz) in ((-h, 0), (0, -h * 0.8), (h, 0), (0, h * 0.8))], key)
# visière large, bombée, dessous vert
bv = 7
top, bot = [], []
for j in range(bv + 1):
    a = -math.pi / 2 + math.pi * j / bv
    for (lst, dy) in ((top, 0.0), (bot, -0.014)):
        lst.append(((0.06 + 0.075 * math.cos(a) * 0.4, 0.226 + dy, 0.128 * math.sin(a)),
                    (0.11 + 0.21 * math.cos(a) ** 0.8, 0.205 + 0.02 * math.cos(a) + dy - 0.03 * abs(math.sin(a)), 0.150 * math.sin(a))))
Vt = [(P.v(i), P.v(o)) for (i, o) in top]
Vb = [(P.v(i), P.v(o)) for (i, o) in bot]
for j in range(bv):
    P.face((Vt[j][0], Vt[j][1], Vt[j + 1][1], Vt[j + 1][0]), "cap2")
    P.face((Vb[j + 1][0], Vb[j + 1][1], Vb[j][1], Vb[j][0]), "under")
    P.face((Vt[j][1], Vb[j][1], Vb[j + 1][1], Vt[j + 1][1]), "cap2")
for j in (0, bv):
    P.face((Vt[j][0], Vb[j][0], Vb[j][1], Vt[j][1]), "cap2")
PARTS["head"] = P.obj()

# ================================================================== TORSE + MARCEL (origine : centre des hanches, cou à y = 0.56)
P = Part("torso")
n = 12
def chest(th):  # torse plus plat devant/derrière, pecs, omoplates
    c, s = math.cos(th), math.sin(th)
    return 1.0 + 0.06 * max(0, c) * (1 - abs(s)) - 0.04 * abs(c)
tr = [(0.04, 0.098, 0.150), (0.15, 0.106, 0.158), (0.27, 0.118, 0.178), (0.36, 0.122, 0.192), (0.43, 0.110, 0.200),
      (0.485, 0.082, 0.150), (0.515, 0.054, 0.060), (0.60, 0.050, 0.054)]
def tank(i, k):
    side = k in (2, 3, 4, 8, 9, 10)
    if i <= 1: return "tank2" if i == 0 else "tank"       # bas du marcel (couture)
    if i == 2: return "tank"
    if i == 3: return "skin" if k in (3, 9) else "tank"   # emmanchures
    if i == 4: return "tank" if k in (1, 5, 7, 11) else "skin"   # bretelles
    return "skin"
P.loft([ring(y, rx, rz, n, shape=chest) for (y, rx, rz) in tr], tank, True, True)
PARTS["torso"] = P.obj()

# ================================================================== BASSIN : jean qui tombe, ceinture, caleçon (origine : hanches)
P = Part("pelvis")
n = 10
pr = [(-0.21, 0.080, 0.130), (-0.16, 0.118, 0.180), (-0.07, 0.132, 0.198), (0.02, 0.128, 0.192), (0.050, 0.126, 0.188),
      (0.090, 0.124, 0.186), (0.100, 0.112, 0.172), (0.130, 0.108, 0.166), (0.150, 0.104, 0.160)]
def pelv(i, k):
    if i == 4: return "belt"
    if i == 6: return "boxer2"
    if i >= 5: return "boxer"
    return "jean"
P.loft([ring(y, rx, rz, n, rot=math.pi / n) for (y, rx, rz) in pr], pelv, True, True)
P.box(0.118, 0.140, 0.052, 0.088, -0.03, 0.03, "buckle")
PARTS["pelvis"] = P.obj()

# ================================================================== JAMBES : jean baggy à plis anguleux
FOLD = [1.0, 0.92, 1.03, 0.95, 1.01, 0.93, 1.04, 0.96]   # plis verticaux (8 côtés)
def jean_leg(name, length, r0, r1, stack):
    P = Part(name)
    n = 8
    R = []
    ys = [-0.04, 0.0, 0.05, 0.09, 0.14, 0.26, 0.38, length + 0.04] if stack else [-0.04, 0.12, 0.26, 0.38, length + 0.04]
    for i, y in enumerate(ys):
        t = (y + 0.04) / (length + 0.08)
        r = r0 + (r1 - r0) * t
        if stack and i in (1, 3): r += 0.018      # plis empilés sur la chaussure
        R.append([(0.006 + r * 1.04 * FOLD[k] * math.cos(TAU * k / n + math.pi / n), y, r * FOLD[k] * math.sin(TAU * k / n + math.pi / n)) for k in range(n)])
    P.loft(R, lambda i, k: "jean", True, True)
    return P.obj()
PARTS["shin"] = jean_leg("shin", LEN["shin"], 0.128, 0.112, True)
PARTS["thigh"] = jean_leg("thigh", LEN["thigh"], 0.112, 0.134, False)

# ================================================================== BRAS
P = Part("upperarm")
n = 7
P.loft([ring(-0.03, 0.040, 0.040, n), ring(0.0, 0.056, 0.054, n), ring(0.10, 0.054, 0.048, n, shape=lambda th: 1 + 0.12 * max(0, math.cos(th))),
        ring(0.20, 0.046, 0.044, n), ring(0.29, 0.042, 0.040, n), ring(0.32, 0.020, 0.020, n)], lambda i, k: "skin", True, True)
PARTS["upperarm"] = P.obj()
P = Part("forearm")
P.loft([ring(-0.02, 0.030, 0.030, n), ring(0.0, 0.043, 0.042, n), ring(0.08, 0.044, 0.040, n), ring(0.17, 0.036, 0.033, n),
        ring(0.19, 0.040, 0.037, n), ring(0.24, 0.040, 0.037, n), ring(0.26, 0.031, 0.029, n), ring(0.28, 0.015, 0.015, n)],
       lambda i, k: "band" if i in (4,) else "skin", True, True)
PARTS["forearm"] = P.obj()
P = Part("hand")  # poing : paume, rangée de doigts repliés, pouce
P.box(-0.032, 0.032, 0.000, 0.070, -0.040, 0.040, "skin", taper=0.1)
P.box(-0.036, 0.036, 0.060, 0.108, -0.044, 0.040, "skin", taper=0.25)
P.box(0.026, 0.050, 0.030, 0.090, -0.036, 0.030, "skin2", taper=0.3)
P.box(-0.012, 0.024, 0.020, 0.075, 0.034, 0.062, "skin", taper=0.3)
PARTS["hand"] = P.obj()

# ================================================================== CHAUSSURE façon Vans (origine : cheville)
P = Part("shoe")
def outline(x0, x1, w, y, inset=0.0, toe=0.9):
    """Contour en plan d'une chaussure (talon arrondi, bout arrondi), 12 points."""
    pts = []
    for k in range(12):
        a = TAU * k / 12
        c, s = math.cos(a), math.sin(a)
        L = (x1 - x0) / 2 - inset
        x = (x0 + x1) / 2 + L * (abs(c) ** 0.8) * (1 if c >= 0 else -1)
        z = (w - inset) * s * (toe if c > 0.3 else 1.0)
        pts.append((x, y, z))
    return pts
sole = [outline(-0.110, 0.215, 0.064, -0.170, 0.004), outline(-0.112, 0.218, 0.066, -0.150), outline(-0.112, 0.218, 0.066, -0.128)]
P.loft(sole, lambda i, k: "soleb" if i == 0 else "sole", True, False)
up = [outline(-0.104, 0.208, 0.058, -0.128), outline(-0.100, 0.196, 0.055, -0.090, toe=0.85),
      outline(-0.096, 0.150, 0.052, -0.055, toe=0.8), outline(-0.090, 0.060, 0.050, -0.010, toe=0.9)]
def shoe_mat(i, k):
    a = TAU * k / 12
    if i == 0 and math.cos(a) > 0.75: return "sole"                    # bout renforcé blanc
    if i == 1 and abs(math.sin(a)) > 0.8 and math.cos(a) < 0.3: return "sole"   # bande latérale
    return "shoe"
P.loft(up, shoe_mat, False, True)
for i in range(4):  # lacets
    x = 0.035 + i * 0.030
    P.box(x, x + 0.012, -0.060 - i * 0.010, -0.050 - i * 0.010, -0.032, 0.032, "lace")
P.box(-0.098, -0.060, -0.120, -0.040, -0.050, 0.050, "black", taper=0.15)                  # contrefort du talon
PARTS["shoe"] = P.obj()

# ================================================================== PLANCHE + FIXATIONS (origine : sol sous le centre)
P = Part("board")
L, NS = 1.56, 22
def hw_at(z):
    a = abs(z)
    if a <= 0.60: return 0.124 + 0.022 * (a / 0.60) ** 2
    u = (a - 0.60) / (L / 2 - 0.60)
    return 0.146 * math.sqrt(max(0.0, 1 - u ** 2.4))
def y_at(z):
    a = abs(z)
    return 0.024 + (0.075 * ((a - 0.58) / (L / 2 - 0.58)) ** 2 if a > 0.58 else 0)
zs = [-L / 2 + L * (0.5 - 0.5 * math.cos(math.pi * i / NS)) for i in range(NS + 1)]  # plus de tranches aux extrémités
cols = [-1.0, -0.82, -0.3, 0.3, 0.82, 1.0]
T, B = [], []
for z in zs:
    hw, y = max(hw_at(z), 0.003), y_at(z)
    T.append([P.v((c * hw * (0.93 if abs(c) == 1 else 1), y + 0.018, z)) for c in cols])   # dessus (chants biseautés)
    B.append([P.v((c * hw, y, z)) for c in cols])
def deco(i, j, z):
    if abs(z) > 0.62: return "top3"            # pointes vertes
    if j == 2: return "top2"                   # bande jaune centrale
    if j in (0, 4): return "top3"              # liserés verts
    return "top1"
for i in range(NS):
    zc = (zs[i] + zs[i + 1]) / 2
    for j in range(len(cols) - 1):
        P.face((T[i][j], T[i][j + 1], T[i + 1][j + 1], T[i + 1][j]), deco(i, j, zc))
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
    P.box(-0.110, 0.112, 0.042, 0.054, zc - 0.070, zc + 0.070, "bind2", xf=xf)              # plateau
    P.box(-0.130, -0.104, 0.050, 0.250, zc - 0.068, zc + 0.068, "bind", xf=xf, taper=0.18)  # dossier
    P.box(-0.128, -0.100, 0.120, 0.140, zc - 0.070, zc + 0.070, "strap", xf=xf)            # liseré du dossier
    for (x0, x1, h) in ((-0.050, -0.006, 0.150), (0.088, 0.120, 0.100)):                    # sangles cheville / orteils
        P.box(x0, x1, 0.054, h, zc - 0.074, zc - 0.060, "bind", xf=xf)
        P.box(x0, x1, 0.054, h, zc + 0.060, zc + 0.074, "bind", xf=xf)
        P.box(x0, x1, h - 0.020, h, zc - 0.074, zc + 0.074, "strap", xf=xf)
        P.box(x0 + 0.008, x1 - 0.008, h - 0.006, h + 0.006, zc + 0.020, zc + 0.050, "buckle", xf=xf)
PARTS["board"] = P.obj()

# ------------------------------------------------------------------ export C (normales par face : rendu à facettes)
ORDER = ["board", "shoe", "shin", "thigh", "pelvis", "torso", "head", "upperarm", "forearm", "hand"]
dg = bpy.context.evaluated_depsgraph_get()

def export_part(name):
    ob = PARTS[name]
    me = ob.evaluated_get(dg).to_mesh()
    me.calc_loop_triangles()
    verts, cols, idx, seen = [], [], [], {}
    for lt in me.loop_triangles:
        rgba = list(me.materials[lt.material_index]["vit_rgba"])
        n = B2G(lt.normal)
        for li in lt.loops:
            p = B2G(me.vertices[me.loops[li].vertex_index].co)
            u = v = 0.0
            if rgba[3] == 250:  # motif du jean : coordonnées cylindriques autour de l'os
                u = math.atan2(p[2], p[0]) / TAU * 6.0
                v = p[1] / 0.17
            key = (round(p[0], 4), round(p[1], 4), round(p[2], 4), round(n[0], 3), round(n[1], 3), round(n[2], 3), tuple(rgba), round(u, 3), round(v, 3))
            if key not in seen:
                seen[key] = len(verts); verts.append((p, n, (u, v))); cols.append(rgba)
            idx.append(seen[key])
    ob.evaluated_get(dg).to_mesh_clear()
    return verts, cols, idx

def fmt(x):
    s = ("%.4f" % x).rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s

lines = ["// Généré par tools/rider_blender.py (Blender " + bpy.app.version_string + ") : ne pas modifier à la main.",
         "#ifndef RIDER_MODEL_H", "#define RIDER_MODEL_H",
         "typedef struct { int nv, ni; const float *v; const unsigned char *c; const unsigned short *idx; } RiderPartData;",
         "// v : x y z nx ny nz u v (repère jeu) ; c : rgba (alpha 250 = motif jean)"]
enum, total = [], 0
for name in ORDER:
    verts, cols, idx = export_part(name)
    total += len(idx) // 3
    N = name.upper(); enum.append("RP_" + N)
    lines.append("static const float RP_%s_V[] = {" % N)
    for (p, nn, uv) in verts: lines.append(",".join(fmt(a) for a in (*p, *nn, *uv)) + ",")
    lines.append("};")
    lines.append("static const unsigned char RP_%s_C[] = {" % N)
    for i in range(0, len(cols), 8): lines.append(",".join(str(int(a)) for c in cols[i:i + 8] for a in c) + ",")
    lines.append("};")
    lines.append("static const unsigned short RP_%s_I[] = {" % N)
    for i in range(0, len(idx), 24): lines.append(",".join(str(a) for a in idx[i:i + 24]) + ",")
    lines.append("};")
    print("PIECE", name, len(verts), "sommets", len(idx) // 3, "triangles")
lines.append("enum { " + ", ".join(enum) + ", RP_COUNT };")
lines.append("static const RiderPartData RIDER_PARTS[RP_COUNT] = {")
for name in ORDER:
    N = name.upper()
    lines.append("    { (int)(sizeof RP_%s_V / sizeof(float) / 8), (int)(sizeof RP_%s_I / sizeof(unsigned short)), RP_%s_V, RP_%s_C, RP_%s_I }," % (N, N, N, N, N))
lines.append("};")
for k, val in LEN.items(): lines.append("#define RIG_%s %.3ff" % (k.upper(), val))
lines.append("#endif")
open(os.path.join(OUT, "rider_model.h"), "w").write("\n".join(lines) + "\n")
print("TOTAL", total, "triangles")

# ------------------------------------------------------------------ rendus de contrôle (même pose que le jeu au repos)
if RENDER:
    Cv = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))  # jeu -> blender
    def basis(a, b, hint, rest):
        y = (b - a); ln = y.length; y.normalize()
        x = hint - y * hint.dot(y); x.normalize()
        z = x.cross(y)
        M = Matrix.Identity(4)
        for r in range(3): M[r][0], M[r][1], M[r][2], M[r][3] = x[r], y[r] * ln / rest, z[r], a[r]
        return M
    G = lambda x, y, z: Vector((x, y, z))
    def place(name, Mg):
        ob = PARTS[name].copy(); ob.data = PARTS[name].data; ob.hide_render = False
        scene.collection.objects.link(ob); ob.matrix_world = Cv @ Mg @ Cv.inverted()
    def ik(a, c, l1, l2, hint):
        d = c - a; Ld = min(d.length, l1 + l2 - 1e-3); dn = d.normalized()
        x = (Ld * Ld + l1 * l1 - l2 * l2) / (2 * Ld); h = math.sqrt(max(l1 * l1 - x * x, 0))
        hn = hint - dn * hint.dot(dn); hn.normalize()
        return a + dn * x + hn * h
    img = bpy.data.images.new("losanges", 256, 256)
    px = []
    for yy in range(256):
        for xx in range(256):
            fx, fy = abs((xx + 0.5) / 256 - 0.5), abs((yy + 0.5) / 256 - 0.5)
            d = fx + fy
            c = (0.12, 0.58, 0.27) if d < 0.34 else ((0.04, 0.04, 0.04) if d < 0.42 else (0.98, 0.80, 0.13))
            px += [ch ** 2.2 for ch in c] + [1.0]
    img.pixels = px
    mj = C["jean"]
    if mj.node_tree:
        nt = mj.node_tree
        tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = img; tex.interpolation = "Closest"
        bsdf = [n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"][0]
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    for name in ("shin", "thigh", "pelvis"):
        me = PARTS[name].data
        uvl = me.uv_layers.new(name="motif")
        for poly in me.polygons:
            for li in poly.loop_indices:
                p = B2G(me.vertices[me.loops[li].vertex_index].co)
                uvl.data[li].uv = (math.atan2(p[2], p[0]) / TAU * 6.0, p[1] / 0.17)
    for o in list(PARTS.values()): o.hide_render = True
    place("board", Matrix.Identity(4))
    c = 0.25
    hip = G(-0.04 - 0.05 * c, 1.0 - 0.30 * c, 0)
    for s, yaw in ((1, -0.22), (-1, 0.12)):
        ank = G(0, 0.17, s * 0.25); hp = hip + G(0, 0, s * 0.10)
        kn = ik(hp, ank, LEN["thigh"], LEN["shin"], G(1, 0, 0.25))
        place("shoe", Matrix.Translation(ank) @ Matrix.Rotation(yaw, 4, "Y"))
        place("shin", basis(ank, kn, G(1, 0, 0), LEN["shin"]))
        place("thigh", basis(kn, hp, G(1, 0, 0), LEN["thigh"]))
    bend = 0.18 + 0.42 * c
    tdir = G(math.sin(bend), math.cos(bend), 0)
    pup = (G(0, 1, 0).lerp(tdir, 0.35)).normalized()
    place("pelvis", basis(hip, hip + pup * 0.2, G(1, 0, 0), 0.2))
    neck = hip + tdir * LEN["torso"]
    th = G(math.cos(0.35), 0, math.sin(0.35))
    place("torso", basis(hip, neck, th, LEN["torso"]))
    place("head", Matrix.Translation(neck) @ Matrix.Rotation(-0.85, 4, "Y") @ Matrix.Rotation(-0.12, 4, "Z"))
    tx = (th - tdir * th.dot(tdir)).normalized(); tz = tx.cross(tdir)
    chest = hip + tdir * (LEN["torso"] - 0.10)
    for s in (1, -1):
        sh = chest + tz * (0.19 * s)
        hand = sh + (G(0.16, -0.34, 0.20) if s > 0 else G(0.06, -0.36, -0.18))
        el = ik(sh, hand, LEN["upperarm"], LEN["forearm"], G(-0.4, -1, 0.7 * s))
        fd = (hand - el).normalized(); wr = el + fd * LEN["forearm"]
        place("upperarm", basis(sh, el, G(1, 0, 0), LEN["upperarm"]))
        place("forearm", basis(el, wr, G(1, 0, 0), LEN["forearm"]))
        place("hand", basis(wr, wr + fd * 0.1, G(0, 0, s), 0.1))
    scene.render.engine = "CYCLES"; scene.cycles.device = "CPU"; scene.cycles.samples = 32
    scene.render.resolution_x, scene.render.resolution_y = 720, 900
    scene.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("ciel"); scene.world = w
    try: w.use_nodes = True
    except Exception: pass
    if w.node_tree:
        w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.65, 0.8, 1)
        w.node_tree.nodes["Background"].inputs[1].default_value = 0.9
    sun = bpy.data.objects.new("soleil", bpy.data.lights.new("soleil", "SUN")); sun.data.energy = 3.2
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(30)); scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
    for nm, pos, tgt, lens in (("face", (2.9, -1.5, 1.3), 0.75, 50), ("profil", (0.1, -3.3, 1.0), 0.75, 50),
                               ("dos", (-2.2, 2.6, 1.6), 0.75, 50), ("tete", (1.3, -0.9, 1.65), 1.45, 85), ("pieds", (1.0, -1.1, 0.5), 0.15, 60)):
        cam.location = pos; cam.data.lens = lens
        d = Vector((0, 0, tgt)) - cam.location
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(OUT, "rider_" + nm + ".png")
        bpy.ops.render.render(write_still=True)
    print("RENDUS OK")
