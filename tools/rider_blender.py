# Modèle 3D du rider de VITESSE, construit par script dans Blender.
#
#   blender -b --python tools/rider_blender.py -- <dossier_sortie> [rendu]
#
# Produit <dossier_sortie>/rider_model.h (maillages en C, intégrés au jeu) et, avec "rendu",
# des images de contrôle. Le personnage est fait de pièces rigides posées par le jeu le long
# d'un squelette : chaque membre est modélisé avec son articulation à l'origine et l'os selon +Y.
#
# Repère "jeu" : y vers le haut, x vers l'avant du rider (côté orteils), z le long de la planche.
# Blender est z-up : on construit en coordonnées jeu et on convertit avec G2B.
import bpy, bmesh, math, sys, os
from mathutils import Vector, Matrix

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["."]
OUT = ARGS[0]
RENDER = "rendu" in ARGS
os.makedirs(OUT, exist_ok=True)

def G2B(x, y, z): return Vector((x, -z, y))
def B2G(v): return (v.x, v.z, -v.y)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

# ------------------------------------------------------------------ matériaux
# couleur RGBA 0-255 ; alpha 250 = motif "jean" (losanges) calculé par le shader du jeu
MATS = {}
def mat(name, rgb, alpha=255):
    if name in MATS: return MATS[name]
    m = bpy.data.materials.new(name)
    lin = [(c / 255.0) ** 2.2 for c in rgb]
    m.diffuse_color = (*lin, 1.0)
    try:
        m.use_nodes = True
    except Exception:
        pass
    if m.node_tree:
        for n in m.node_tree.nodes:
            if n.type == "BSDF_PRINCIPLED":
                n.inputs["Base Color"].default_value = (*lin, 1.0)
                n.inputs["Roughness"].default_value = 0.7
    m["vit_rgba"] = list(rgb) + [alpha]
    MATS[name] = m
    return m

SKIN = mat("peau", (255, 214, 26))
TANK = mat("debardeur", (246, 246, 240))
JEAN = mat("jean", (240, 200, 30), 250)        # motif losanges dans le jeu ; jaune dans les rendus Blender
BELT = mat("ceinture", (52, 34, 22))
BOXER = mat("calecon", (90, 160, 235))
SHOE = mat("vans_rouge", (205, 32, 38))
SOLE = mat("semelle", (244, 242, 236))
LACE = mat("lacets", (250, 250, 250))
CAP = mat("casquette", (28, 92, 214))
CAPB = mat("visiere", (20, 64, 160))
BTN = mat("bouton", (230, 40, 40))
EYEW = mat("oeil", (252, 252, 252))
EYEB = mat("pupille", (20, 20, 24))
MOUTH = mat("bouche", (150, 60, 40))
BASE = mat("semelle_planche", (24, 24, 28))
EDGE = mat("carre", (150, 155, 165))
TOP1 = mat("planche_fond", (24, 30, 62))
TOP2 = mat("planche_bande", (255, 196, 28))
TOP3 = mat("planche_bande2", (40, 170, 90))
BIND = mat("fixation", (30, 30, 34))
STRAP = mat("sangle", (220, 40, 46))

def new_obj(name, bm, mats, subsurf=0, smooth=True):
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    for m in mats: me.materials.append(m)
    for p in me.polygons: p.use_smooth = smooth
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    if subsurf:
        md = ob.modifiers.new("lisse", "SUBSURF")
        md.levels = subsurf; md.render_levels = subsurf
    return ob

# ------------------------------------------------------------------ outils de forme
def loft(bm, rings, segs=24, cap0=True, cap1=True, matfn=None, mi=0):
    """Surface de révolution le long de y. rings : (y, rx, rz, cx, cz, f) ; f(theta) module le rayon."""
    vr = []
    for (y, rx, rz, cx, cz, f) in rings:
        ring = []
        for k in range(segs):
            th = 2 * math.pi * k / segs
            m = f(th) if f else 1.0
            ring.append(bm.verts.new(G2B(cx + rx * math.cos(th) * m, y, cz + rz * math.sin(th) * m)))
        vr.append(ring)
    faces = []
    for i in range(len(vr) - 1):
        for k in range(segs):
            a, b = vr[i][k], vr[i][(k + 1) % segs]
            c, d = vr[i + 1][(k + 1) % segs], vr[i + 1][k]
            fc = bm.faces.new((a, b, c, d))
            fc.material_index = matfn(i, k, segs) if matfn else mi
            faces.append(fc)
    for capi, ok in ((0, cap0), (len(vr) - 1, cap1)):
        if not ok: continue
        ring = vr[capi]
        cen = Vector((0, 0, 0))
        for v in ring: cen += v.co
        cen /= len(ring)
        c = bm.verts.new(cen)
        for k in range(segs):
            fc = bm.faces.new((ring[k], ring[(k + 1) % segs], c))
            fc.material_index = matfn(capi, k, segs) if matfn else mi
    return vr

def ellipsoid(bm, cx, cy, cz, rx, ry, rz, segs=20, rings=12, mi=0, cut=None):
    """Ellipsoïde (option cut(y) : garde seulement une partie)."""
    rr = []
    for i in range(1, rings):
        ph = math.pi * i / rings
        y = math.cos(ph)
        rr.append((cy + ry * y, rx * math.sin(ph), rz * math.sin(ph), cx, cz, None))
    rr.reverse()
    return loft(bm, rr, segs, True, True, mi=mi)

def rbox(bm, x0, x1, y0, y1, z0, z1, mi=0):
    """Boîte (lissée ensuite par subdivision)."""
    r = bmesh.ops.create_cube(bm, size=1.0)
    for v in r["verts"]:
        gx = x0 if v.co.x < 0 else x1
        gy = y0 if v.co.z < 0 else y1
        gz = z0 if -v.co.y < 0 else z1
        v.co = G2B(gx, gy, gz)
    for f in bm.faces:
        if f.material_index == 0 and mi: pass
    for v in r["verts"]:
        for f in v.link_faces: f.material_index = mi

# ------------------------------------------------------------------ pièces
PARTS = {}
LEN = {"shin": 0.44, "thigh": 0.44, "upperarm": 0.29, "forearm": 0.26, "torso": 0.56}

def folds(amp, n, ph):
    return lambda th: 1.0 + amp * math.sin(n * th + ph) + amp * 0.5 * math.sin((n + 3) * th + ph * 1.7)

# tibia (jean très large, ourlet qui retombe sur la chaussure)
bm = bmesh.new()
rings = []
for i in range(15):
    t = i / 14
    y = -0.035 + t * (LEN["shin"] + 0.075)
    r = 0.136 - 0.016 * t + (0.008 if t < 0.25 else 0) * math.sin(t * 40)
    rings.append((y, r * 1.05, r, 0.010, 0, folds(0.045 * (1.2 - t), 5, t * 7)))
loft(bm, rings, 28, True, True, mi=0)
PARTS["shin"] = new_obj("shin", bm, [JEAN], 1)

# cuisse
bm = bmesh.new()
rings = []
for i in range(12):
    t = i / 11
    y = -0.05 + t * (LEN["thigh"] + 0.09)
    r = 0.121 + 0.022 * t
    rings.append((y, r * 1.05, r, 0.01, 0, folds(0.045, 4, t * 5 + 1)))
loft(bm, rings, 28, True, True, mi=0)
PARTS["thigh"] = new_obj("thigh", bm, [JEAN], 1)

# bassin : jean taille basse, ceinture, caleçon qui dépasse
bm = bmesh.new()
rings = []
prof = [(-0.20, 0.09, 0.15), (-0.14, 0.12, 0.19), (-0.05, 0.13, 0.20), (0.04, 0.128, 0.195), (0.07, 0.126, 0.19),
        (0.10, 0.124, 0.188), (0.11, 0.118, 0.178), (0.16, 0.112, 0.17)]
for (y, rx, rz) in prof: rings.append((y, rx, rz, -0.01, 0, None))
def pelvis_mat(i, k, segs):
    if i == 4 or i == 5: return 1       # ceinture
    if i >= 6: return 2                 # caleçon
    return 0
loft(bm, rings, 28, True, True, matfn=pelvis_mat)
PARTS["pelvis"] = new_obj("pelvis", bm, [JEAN, BELT, BOXER], 1)

# torse : débardeur blanc, épaules et cou nus
bm = bmesh.new()
prof = [(0.06, 0.115, 0.170), (0.16, 0.118, 0.172), (0.28, 0.122, 0.180), (0.38, 0.125, 0.188), (0.44, 0.120, 0.186),
        (0.48, 0.105, 0.17), (0.51, 0.075, 0.12), (0.52, 0.050, 0.055), (0.60, 0.048, 0.050)]
rings = [(y, rx, rz, 0, 0, None) for (y, rx, rz) in prof]
def torso_mat(i, k, segs):
    th = 2 * math.pi * k / segs
    x, z = math.cos(th), math.sin(th)
    if i >= 7: return 1                                   # cou
    if i >= 4:
        strap = abs(abs(z) - 0.62) < 0.2                  # bretelles du marcel
        front_scoop = x > 0.55 and i >= 5                 # encolure
        back_scoop = x < -0.7 and i >= 6
        if abs(z) > 0.82 or front_scoop or back_scoop: return 1
        return 0 if strap or i == 4 else 1
    return 0
loft(bm, rings, 28, True, True, matfn=torso_mat)
PARTS["torso"] = new_obj("torso", bm, [TANK, SKIN], 1)

# tête (origine : haut du cou), yeux, nez, oreilles, grande casquette
bm = bmesh.new()
ellipsoid(bm, 0.0, 0.135, 0.0, 0.112, 0.142, 0.104, 24, 14, mi=0)
for s in (-1, 1):
    ellipsoid(bm, 0.088, 0.165, s * 0.040, 0.034, 0.036, 0.034, 14, 8, mi=1)     # yeux globuleux
    ellipsoid(bm, 0.119, 0.166, s * 0.044, 0.008, 0.012, 0.010, 8, 6, mi=2)      # pupilles
    ellipsoid(bm, -0.005, 0.130, s * 0.106, 0.022, 0.030, 0.012, 10, 6, mi=0)    # oreilles
ellipsoid(bm, 0.118, 0.118, 0.0, 0.030, 0.020, 0.020, 10, 6, mi=0)                # nez
ellipsoid(bm, 0.090, 0.062, 0.0, 0.020, 0.008, 0.045, 10, 6, mi=5)                # bouche
# calotte, un peu trop grande
rings = []
for i in range(8):
    ph = (math.pi / 2) * i / 7
    rings.append((0.205 + 0.125 * math.sin(ph), 0.140 * math.cos(ph) + 0.001, 0.131 * math.cos(ph) + 0.001, -0.008, 0, None))
loft(bm, rings, 24, True, True, mi=3)
# visière large (un peu ridicule), légèrement relevée
vs = []
NX, NZ = 7, 13
for i in range(NX + 1):
    row = []
    for j in range(NZ + 1):
        u, w = i / NX, j / NZ
        z = (w - 0.5) * 0.29 * (1 - 0.35 * u)
        x = 0.11 + u * 0.24 * (1 - 0.75 * ((w - 0.5) * 2) ** 2) ** 0.5
        y = 0.212 + 0.030 * u - 0.022 * ((w - 0.5) * 2) ** 2
        row.append((x, y, z))
    vs.append(row)
top = [[bm.verts.new(G2B(*p)) for p in row] for row in vs]
bot = [[bm.verts.new(G2B(p[0], p[1] - 0.014, p[2])) for p in row] for row in vs]
for i in range(NX):
    for j in range(NZ):
        for L, rev in ((top, False), (bot, True)):
            q = (L[i][j], L[i + 1][j], L[i + 1][j + 1], L[i][j + 1])
            f = bm.faces.new(q[::-1] if rev else q); f.material_index = 4
for j in range(NZ):  # bord de la visière
    f = bm.faces.new((top[NX][j], top[NX][j + 1], bot[NX][j + 1], bot[NX][j])); f.material_index = 4
for i in range(NX):
    for j, r in ((0, False), (NZ, True)):
        q = (top[i][j], bot[i][j], bot[i + 1][j], top[i + 1][j])
        f = bm.faces.new(q[::-1] if r else q); f.material_index = 4
ellipsoid(bm, -0.008, 0.332, 0, 0.018, 0.010, 0.018, 8, 5, mi=6)                    # bouton
PARTS["head"] = new_obj("head", bm, [SKIN, EYEW, EYEB, CAP, CAPB, MOUTH, BTN], 1)

# bras, avant-bras, main
bm = bmesh.new()
rings = [(-0.035, 0.03, 0.03, 0, 0, None), (-0.02, 0.054, 0.054, 0, 0, None), (0.04, 0.052, 0.050, 0, 0, None),
         (0.15, 0.047, 0.045, 0, 0, None), (0.26, 0.043, 0.041, 0, 0, None), (0.30, 0.040, 0.040, 0, 0, None), (0.32, 0.02, 0.02, 0, 0, None)]
loft(bm, rings, 16, True, True, mi=0)
PARTS["upperarm"] = new_obj("upperarm", bm, [SKIN], 1)
bm = bmesh.new()
rings = [(-0.02, 0.03, 0.03, 0, 0, None), (0.0, 0.044, 0.042, 0, 0, None), (0.10, 0.043, 0.040, 0, 0, None),
         (0.22, 0.035, 0.032, 0, 0, None), (0.27, 0.030, 0.028, 0, 0, None), (0.285, 0.015, 0.015, 0, 0, None)]
loft(bm, rings, 16, True, True, mi=0)
PARTS["forearm"] = new_obj("forearm", bm, [SKIN], 1)
bm = bmesh.new()
ellipsoid(bm, 0.0, 0.055, 0.0, 0.040, 0.058, 0.050, 14, 10, mi=0)
ellipsoid(bm, 0.030, 0.045, 0.030, 0.016, 0.030, 0.016, 8, 6, mi=0)               # pouce
PARTS["hand"] = new_obj("hand", bm, [SKIN], 1)

# chaussure façon Vans : toile rouge, semelle blanche, lacets
bm = bmesh.new()
rbox(bm, -0.105, 0.205, -0.170, -0.130, -0.058, 0.058, mi=1)                        # semelle
rbox(bm, -0.098, 0.195, -0.140, -0.060, -0.054, 0.054, mi=0)                        # empeigne
rbox(bm, -0.098, 0.040, -0.070, 0.010, -0.052, 0.052, mi=0)                         # col autour de la cheville
rbox(bm, 0.105, 0.197, -0.140, -0.085, -0.050, 0.050, mi=1)                         # bout blanc
for i in range(4):
    x = 0.025 + i * 0.03
    rbox(bm, x, x + 0.014, -0.065 + i * -0.005, -0.052 + i * -0.005, -0.03, 0.03, mi=2)  # lacets
PARTS["shoe"] = new_obj("shoe", bm, [SHOE, SOLE, LACE], 2)

# planche : nez et talon relevés, déco aux couleurs du jean, fixations
bm = bmesh.new()
L, NS = 1.56, 48
def board_hw(z):
    a = abs(z)
    hw = 0.124 + 0.020 * (a / 0.62) ** 2 if a <= 0.62 else 0
    if a > 0.62:
        u = (a - 0.62) / (L / 2 - 0.62)
        hw = 0.144 * math.sqrt(max(0.0, 1 - u ** 2.2))
    return max(hw, 0.004)
def board_y(z):
    a = abs(z)
    return 0.022 + (0.07 * ((a - 0.60) / (L / 2 - 0.60)) ** 2 if a > 0.60 else 0)
NW = 8
top, bot = [], []
for i in range(NS + 1):
    z = -L / 2 + L * i / NS
    hw, y = board_hw(z), board_y(z)
    top.append([bm.verts.new(G2B((j / NW * 2 - 1) * hw, y + 0.018, z)) for j in range(NW + 1)])
    bot.append([bm.verts.new(G2B((j / NW * 2 - 1) * hw, y, z)) for j in range(NW + 1)])
def deco(i, j):
    z = -L / 2 + L * (i + 0.5) / NS
    x = abs((j + 0.5) / NW * 2 - 1)
    if abs(z) > 0.64: return 6 if x < 0.5 else 4      # nez / talon : pointe verte
    if x < 0.26: return 5                             # bande jaune centrale
    if x > 0.74: return 6                             # liserés verts
    return 4
for i in range(NS):
    for j in range(NW):
        f = bm.faces.new((top[i][j], top[i][j + 1], top[i + 1][j + 1], top[i + 1][j])); f.material_index = deco(i, j)
        f = bm.faces.new((bot[i][j], bot[i + 1][j], bot[i + 1][j + 1], bot[i][j + 1])); f.material_index = 0
    for j, r in ((0, True), (NW, False)):
        q = (top[i][j], bot[i][j], bot[i + 1][j], top[i + 1][j])
        f = bm.faces.new(q[::-1] if r else q); f.material_index = 1
for i, r in ((0, False), (NS, True)):
    for j in range(NW):
        q = (top[i][j], top[i][j + 1], bot[i][j + 1], bot[i][j])
        f = bm.faces.new(q[::-1] if r else q); f.material_index = 1
for s in (-1, 1):  # fixations : plateau, dossier (côté talons), sangles
    zc = s * 0.25
    rbox(bm, -0.105, 0.105, 0.040, 0.058, zc - 0.075, zc + 0.075, mi=2)
    rbox(bm, -0.125, -0.095, 0.050, 0.255, zc - 0.070, zc + 0.070, mi=2)
    rbox(bm, -0.040, 0.000, 0.058, 0.130, zc - 0.072, zc + 0.072, mi=3)
    rbox(bm, 0.090, 0.120, 0.058, 0.100, zc - 0.068, zc + 0.068, mi=3)
PARTS["board"] = new_obj("board", bm, [BASE, EDGE, BIND, STRAP, TOP1, TOP2, TOP3], 0, smooth=False)

# ------------------------------------------------------------------ export C
ORDER = ["board", "shoe", "shin", "thigh", "pelvis", "torso", "head", "upperarm", "forearm", "hand"]
dg = bpy.context.evaluated_depsgraph_get()

def export_part(name):
    ob = PARTS[name]
    ev = ob.evaluated_get(dg)
    me = ev.to_mesh()
    me.calc_loop_triangles()
    cn = me.corner_normals
    verts, cols, idx, seen = [], [], [], {}
    for lt in me.loop_triangles:
        m = me.materials[lt.material_index]
        rgba = list(m["vit_rgba"])
        for li in lt.loops:
            vi = me.loops[li].vertex_index
            p = B2G(me.vertices[vi].co)
            n = B2G(cn[li].vector)
            u = v = 0.0
            if rgba[3] == 250:  # motif du jean : coordonnées cylindriques autour de l'os
                u = math.atan2(p[2], p[0]) / (2 * math.pi) * 6.0
                v = p[1] / 0.17
            key = (round(p[0], 4), round(p[1], 4), round(p[2], 4), round(n[0], 2), round(n[1], 2), round(n[2], 2), tuple(rgba), round(u, 3), round(v, 3))
            if key not in seen:
                seen[key] = len(verts)
                verts.append((p, n, (u, v)))
                cols.append(rgba)
            idx.append(seen[key])
    ev.to_mesh_clear()
    return verts, cols, idx

def fmt(x): return ("%.4f" % x).rstrip("0").rstrip(".").replace("-0", "-0") if x != 0 else "0"

lines = ["// Généré par tools/rider_blender.py (Blender " + bpy.app.version_string + ") : ne pas modifier à la main.",
         "#ifndef RIDER_MODEL_H", "#define RIDER_MODEL_H",
         "typedef struct { int nv, ni; const float *v; const unsigned char *c; const unsigned short *idx; } RiderPartData;",
         "// v : x y z nx ny nz u v (repère jeu) ; c : rgba (alpha 250 = motif jean)"]
enum = []
total = 0
for name in ORDER:
    verts, cols, idx = export_part(name)
    assert len(verts) < 65535, name
    total += len(idx) // 3
    N = name.upper()
    enum.append("RP_" + N)
    lines.append("static const float RP_%s_V[] = {" % N)
    for (p, n, uv) in verts:
        lines.append(",".join(fmt(a) for a in (*p, *n, *uv)) + ",")
    lines.append("};")
    lines.append("static const unsigned char RP_%s_C[] = {" % N)
    for i in range(0, len(cols), 8):
        lines.append(",".join(str(int(a)) for c in cols[i:i + 8] for a in c) + ",")
    lines.append("};")
    lines.append("static const unsigned short RP_%s_I[] = {" % N)
    for i in range(0, len(idx), 24):
        lines.append(",".join(str(a) for a in idx[i:i + 24]) + ",")
    lines.append("};")
    print("PIECE", name, len(verts), "sommets", len(idx) // 3, "triangles")
lines.append("enum { " + ", ".join(enum) + ", RP_COUNT };")
lines.append("static const RiderPartData RIDER_PARTS[RP_COUNT] = {")
for name in ORDER:
    N = name.upper()
    lines.append("    { (int)(sizeof RP_%s_V / sizeof(float) / 8), (int)(sizeof RP_%s_I / sizeof(unsigned short)), RP_%s_V, RP_%s_C, RP_%s_I }," % (N, N, N, N, N))
lines.append("};")
for k, v in LEN.items(): lines.append("#define RIG_%s %.3ff" % (k.upper(), v))
lines.append("#endif")
open(os.path.join(OUT, "rider_model.h"), "w").write("\n".join(lines) + "\n")
print("TOTAL", total, "triangles")

# ------------------------------------------------------------------ rendus de contrôle (pose de repos)
if RENDER:
    def basis(a, b, hint, rest):
        y = (b - a); ln = y.length; y.normalize()
        x = hint - y * hint.dot(y); x.normalize()
        z = x.cross(y)
        M = Matrix.Identity(4)
        for r in range(3):
            M[r][0], M[r][1], M[r][2], M[r][3] = x[r], y[r] * ln / rest, z[r], a[r]
        return M
    G = lambda x, y, z: Vector((x, y, z))
    def place(name, Mg):
        ob = PARTS[name].copy(); ob.data = PARTS[name].data; ob.hide_render = False; scene.collection.objects.link(ob)
        C = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))  # jeu -> blender
        ob.matrix_world = C @ Mg @ C.inverted()
    for o in list(PARTS.values()): o.hide_render = True
    place("board", Matrix.Identity(4))
    def ik(a, c, l1, l2, hint):
        d = c - a; L = min(d.length, l1 + l2 - 1e-3); dn = d.normalized()
        x = (L * L + l1 * l1 - l2 * l2) / (2 * L); h = math.sqrt(max(l1 * l1 - x * x, 0))
        hn = hint - dn * hint.dot(dn); hn.normalize()
        return a + dn * x + hn * h
    hip = G(-0.05, 0.86, 0)
    for s in (-1, 1):
        ank = G(0, 0.17, s * 0.25)
        hp = hip + G(0, 0, s * 0.11)
        kn = ik(hp, ank, LEN["thigh"], LEN["shin"], G(1, 0, s * 0.3))
        place("shoe", Matrix.Translation(ank))
        place("shin", basis(ank, kn, G(1, 0, 0), LEN["shin"]))
        place("thigh", basis(kn, hp, G(1, 0, 0), LEN["thigh"]))
    place("pelvis", Matrix.Translation(hip))
    neck = hip + G(0.10, LEN["torso"], 0)
    place("torso", basis(hip, neck, G(1, 0, 0), LEN["torso"]))
    place("head", Matrix.Translation(neck) @ Matrix.Rotation(-0.6, 4, "Y"))
    for s in (-1, 1):
        sh = hip + G(0.09, 0.47, s * 0.19)
        hand = sh + G(0.12, -0.42, s * 0.22)
        el = ik(sh, hand, LEN["upperarm"], LEN["forearm"], G(-1, -0.3, s * 0.6))
        place("upperarm", basis(sh, el, G(1, 0, 0), LEN["upperarm"]))
        place("forearm", basis(el, hand, G(1, 0, 0), LEN["forearm"]))
        place("hand", basis(hand, hand + (hand - el).normalized() * 0.1, G(1, 0, 0), 0.1))
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 40
    scene.render.resolution_x, scene.render.resolution_y = 720, 900
    scene.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("ciel"); scene.world = w
    try:
        w.use_nodes = True
    except Exception:
        pass
    if w.node_tree:
        w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.65, 0.8, 1)
        w.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("soleil", bpy.data.lights.new("soleil", "SUN")); sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(30)); scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); scene.collection.objects.link(cam); scene.camera = cam
    cam.data.lens = 50
    for nm, pos in (("face", (3.0, -1.6, 1.4)), ("profil", (0.1, -3.4, 1.1)), ("dos", (-2.2, 2.6, 1.6))):
        cam.location = pos
        d = Vector((0, 0, 0.75)) - cam.location
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(OUT, "rider_" + nm + ".png")
        bpy.ops.render.render(write_still=True)
    print("RENDUS OK")
