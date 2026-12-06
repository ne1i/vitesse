# Generates sculpted, smooth-shaded Wavefront .obj world assets for Vitesse in Blender.
#
#   blender -b --python tools/world_blender.py -- assets/models
#
# Output files use standard Wavefront OBJ (v, vn, f, usemtl) in game Y-up coordinates.
# Embedded into the executable's .rodata segment at compile time via src/game/assets.fm.
import bpy, bmesh, math, os, sys
from mathutils import Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["assets/models"]
OUT = ARGS[0]
os.makedirs(OUT, exist_ok=True)
TAU = 2.0 * math.pi


def hsh(a, b, s=0):
    h = (int(a) * 73856093) ^ (int(b) * 19349663) ^ (int(s) * 83492791)
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h >> 8) & 0xFFFF) / 65535.0


class Sculpt:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.mats = []

    def mi(self, mat):
        if mat not in self.mats:
            self.mats.append(mat)
        return self.mats.index(mat)

    def v(self, p):
        return self.bm.verts.new(Vector((p[0], p[1], p[2])))

    def face(self, vs, mat):
        try:
            f = self.bm.faces.new(vs)
            f.material_index = self.mi(mat)
            return f
        except ValueError:
            return None

    def loft(self, rings, mat_fn, closed_u=False, cap0=True, cap1=True):
        kf = mat_fn if callable(mat_fn) else (lambda i, k: mat_fn)
        V = [[self.v(p) for p in r] for r in rings]
        nu = len(V)
        nv = len(V[0])
        for i in range(nu if closed_u else nu - 1):
            i1 = (i + 1) % nu
            for k in range(nv):
                k1 = (k + 1) % nv
                self.face((V[i][k], V[i][k1], V[i1][k1], V[i1][k]), kf(i, k))
        if not closed_u:
            for idx, ok in ((0, cap0), (nu - 1, cap1)):
                if not ok:
                    continue
                r = rings[idx]
                c = self.v(tuple(sum(p[j] for p in r) / nv for j in range(3)))
                for k in range(nv):
                    a, b = V[idx][k], V[idx][(k + 1) % nv]
                    self.face((a, b, c) if idx == nu - 1 else (b, a, c), kf(min(idx, nu - 2), k))

    def tube_box(self, cx, y0, y1, cz, sx0, sz0, sx1, sz1, mat, bevel=0.22):
        """Beveled octagonal tapered prism (never a raw sharp cube)."""
        def oct_ring(y, sx, sz):
            hx, hz = sx * 0.5, sz * 0.5
            bx, bz = hx * (1.0 - bevel), hz * (1.0 - bevel)
            return [
                (cx + bx, y, cz + hz), (cx + hx, y, cz + bz),
                (cx + hx, y, cz - bz), (cx + bx, y, cz - hz),
                (cx - bx, y, cz - hz), (cx - hx, y, cz - bz),
                (cx - hx, y, cz + bz), (cx - bx, y, cz + hz),
            ]
        self.loft([oct_ring(y0, sx0, sz0), oct_ring(y1, sx1, sz1)], mat)

    def export_obj(self, path, sharp_deg=48.0):
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-5)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(bpy.data.materials.get(m) or bpy.data.materials.new(m))
        for p in me.polygons:
            p.use_smooth = True
        me.set_sharp_from_angle(angle=math.radians(sharp_deg))
        me.calc_loop_triangles()

        # Compact Wavefront OBJ writer in game Y-up coordinates (3 decimal digits for small .rodata).
        lines = [f"# Vitesse sculpted asset: {self.name}\n", f"o {self.name}\n"]
        for v in me.vertices:
            lines.append(f"v {v.co.x:.3f} {v.co.y:.3f} {v.co.z:.3f}\n")

        norm_map = {}
        norms = []
        tris_by_mat = {i: [] for i in range(len(self.mats))}
        for lt in me.loop_triangles:
            tri_idx = []
            for li in lt.loops:
                vi = me.loops[li].vertex_index + 1
                n = me.corner_normals[li].vector
                key = (round(n.x, 3), round(n.y, 3), round(n.z, 3))
                ni = norm_map.get(key)
                if ni is None:
                    ni = len(norms) + 1
                    norm_map[key] = ni
                    norms.append(key)
                tri_idx.append((vi, ni))
            tris_by_mat.setdefault(lt.material_index, []).append(tri_idx)

        for nx, ny, nz in norms:
            lines.append(f"vn {nx:.3f} {ny:.3f} {nz:.3f}\n")

        total_tris = 0
        for mi, mname in enumerate(self.mats):
            tris = tris_by_mat.get(mi, [])
            if not tris:
                continue
            lines.append(f"usemtl {mname}\n")
            for t in tris:
                (v0, n0), (v1, n1), (v2, n2) = t
                lines.append(f"f {v0}//{n0} {v1}//{n1} {v2}//{n2}\n")
                total_tris += 1

        with open(path, "w") as f:
            f.writelines(lines)
        bpy.data.meshes.remove(me)
        print(f"OBJ {self.name}: {len(norms)} normals, {total_tris} tris -> {path}")


# 1. ROCK ARCH: continuous organic sculpted granite & snow cathedral span (ZERO rectangular blocks!)
def build_rock_arch():
    s = Sculpt("rock_arch")
    nu, nv = 22, 10
    span, height = 39.0, 37.0
    rings = []
    for i in range(nu + 1):
        u = i / nu
        a = math.pi * u
        cx = -math.cos(a) * span
        cy = math.sin(a) * height - 6.0
        # Radial outward normal of the arch curve
        rx_dir = -math.cos(a)
        ry_dir = math.sin(a)
        # Massive flared stone pillars at the bases, sculpted organic arch keystone at the crown
        base_flare = 1.0 + 1.15 * (1.0 - math.sin(a)) ** 2
        rad_r = 3.8 * base_flare
        rad_z = 6.2 * (0.85 + 0.35 * (1.0 - math.sin(a)))
        ring = []
        for k in range(nv):
            th = TAU * k / nv
            # Organic craggy rock profile + flattened snowy ridge crest on top
            crag = 1.0 + 0.14 * math.sin(th * 3.0 + u * 9.0) + 0.08 * (hsh(i, k, 11) - 0.5)
            dr = math.cos(th) * rad_r * crag
            dz = math.sin(th) * rad_z * crag
            px = cx + rx_dir * dr
            py = cy + ry_dir * dr
            pz = dz
            ring.append((px, py, pz))
        rings.append(ring)

    def arch_mat(i, k):
        u = (i + 0.5) / nu
        th = TAU * (k + 0.5) / nv
        # Snow blanket draped across the upper crown!
        if math.sin(math.pi * u) > 0.42 and math.cos(th) > 0.25:
            return "snow"
        return "granite_hi" if (i + k) % 3 == 0 else "granite"

    s.loft(rings, arch_mat, closed_u=False, cap0=True, cap1=True)
    s.export_obj(os.path.join(OUT, "rock_arch.obj"), sharp_deg=54.0)


# 2. FESTIVAL ARCH: sleek angled SSX street-racing A-frame gate with curved neon banner & streamers
def build_festival_arch():
    s = Sculpt("festival_arch")
    # Angled twin steel A-frame pylons leaning dramatically inward
    for side in (-1.0, 1.0):
        for leg_z in (-2.2, 2.2):
            rings = []
            for j in range(6):
                t = j / 5.0
                y = -3.0 + t * 21.0
                x = side * (19.0 - t * 2.8)
                z = leg_z * (1.0 - t * 0.72)
                r = 0.75 * (1.15 - 0.35 * t)
                rings.append([(x + r * math.cos(TAU * k / 8), y, z + r * math.sin(TAU * k / 8)) for k in range(8)])
            s.loft(rings, lambda i, k: "neon_orange" if i == 2 else ("neon_cyan" if i == 3 else "steel"))

    # Curved overarching neon banner beam (graceful upward arc!)
    nb = 16
    b_rings = []
    for i in range(nb + 1):
        u = i / nb
        x = -18.2 + u * 36.4
        arc = math.sin(math.pi * u) * 2.6
        y0 = 14.2 + arc
        y1 = 17.8 + arc
        z0 = -0.85
        z1 = 0.85
        # Chamfered sleek hex banner profile
        b_rings.append([
            (x, y0 + 0.35, z1), (x, y1 - 0.35, z1),
            (x, y1, z1 * 0.45), (x, y1, z0 * 0.45),
            (x, y1 - 0.35, z0), (x, y0 + 0.35, z0),
            (x, y0, z0 * 0.45), (x, y0, z1 * 0.45),
        ])
    s.loft(b_rings, lambda i, k: "gold" if k in (2, 3) else ("neon_cyan" if k in (6, 7) else "neon_orange"))

    # Fluttering triangular street-festival pennants strung beneath the arch
    for p in range(11):
        u = (p + 0.5) / 11.0
        px = -14.5 + u * 29.0
        py = 14.1 + math.sin(math.pi * u) * 2.5
        mat = "gold" if p % 2 == 0 else "neon_cyan"
        v0 = s.v((px - 0.95, py, 0.25))
        v1 = s.v((px + 0.95, py, 0.25))
        v2 = s.v((px, py - 2.4, 0.55 if p % 2 == 0 else -0.35))
        v3 = s.v((px - 0.95, py, -0.25))
        v4 = s.v((px + 0.95, py, -0.25))
        s.face((v0, v1, v2), mat)
        s.face((v4, v3, v2), mat)
    s.export_obj(os.path.join(OUT, "festival_arch.obj"), sharp_deg=42.0)


# 3. BOOST RING: sleek beveled 20-sided glowing turbine hoop with aerodynamic outer fins
def build_boost_ring():
    s = Sculpt("boost_ring")
    nu, nv = 20, 8
    r_maj = 4.65
    r_min = 0.62
    rings = []
    for i in range(nu):
        a = TAU * i / nu
        ca, sa = math.cos(a), math.sin(a)
        ring = []
        for k in range(nv):
            b = TAU * k / nv
            # Sleek chamfered hexagonal-oval cross-section
            rr = r_maj + math.cos(b) * r_min * 1.15
            zz = math.sin(b) * r_min * 0.85
            ring.append((ca * rr, sa * rr, zz))
        rings.append(ring)
    s.loft(rings, lambda i, k: "gold" if (i % 2) == 0 else "neon_cyan", closed_u=True)

    # 4 sculpted aerodynamic outer stabilizer fins
    for f in range(4):
        a = TAU * f / 4.0 + math.pi / 4.0
        ca, sa = math.cos(a), math.sin(a)
        tx, ty = -sa, ca
        fin_rings = []
        for j, (rad, half_t, half_z) in enumerate(((r_maj + 0.45, 0.55, 0.36), (r_maj + 1.55, 0.18, 0.12))):
            fin_rings.append([
                (ca * rad + tx * half_t, sa * rad + ty * half_t, half_z),
                (ca * rad - tx * half_t, sa * rad - ty * half_t, half_z),
                (ca * rad - tx * half_t, sa * rad - ty * half_t, -half_z),
                (ca * rad + tx * half_t, sa * rad + ty * half_t, -half_z),
            ])
        s.loft(fin_rings, "neon_orange")
    s.export_obj(os.path.join(OUT, "boost_ring.obj"), sharp_deg=44.0)


# 4. CHALET: sculpted alpine lodge with pitched snow roof, chimney, veranda & glowing windows
def build_chalet():
    s = Sculpt("chalet")
    # Stone foundation & beveled timber lodge body
    s.tube_box(0.0, -0.8, 1.0, 0.0, 7.6, 8.6, 7.4, 8.4, "granite", bevel=0.14)
    s.tube_box(0.0, 1.0, 4.6, 0.0, 7.0, 7.8, 7.2, 8.0, "wood", bevel=0.12)
    # Steep overhanging alpine gable roof + thick sculpted snow mantle
    for layer, (y_off, th, ov, mat) in enumerate(((0.0, 0.55, 1.3, "roof"), (0.55, 0.48, 1.1, "snow"))):
        z0, z1 = -4.0 - ov, 4.0 + ov
        w = 3.6 + ov
        eave = 4.35 + y_off
        peak = 8.45 + y_off
        r0 = [(-w, eave, z0), (0.0, peak, z0), (w, eave, z0), (w, eave + th, z0), (0.0, peak + th, z0), (-w, eave + th, z0)]
        r1 = [(-w, eave, z1), (0.0, peak, z1), (w, eave, z1), (w, eave + th, z1), (0.0, peak + th, z1), (-w, eave + th, z1)]
        s.loft([r0, r1], mat)
    # Tapered stone chimney
    s.tube_box(2.1, 5.2, 9.6, -1.6, 1.35, 1.35, 1.05, 1.05, "granite_hi", bevel=0.22)
    # Glowing warm sunset windows on front & sides
    for wx in (-1.7, 1.7):
        s.tube_box(wx, 2.0, 3.6, 4.05, 1.45, 0.35, 1.45, 0.35, "warm_glow", bevel=0.18)
    s.tube_box(0.0, 5.4, 6.8, 4.05, 1.75, 0.35, 1.45, 0.35, "warm_glow", bevel=0.18)
    s.export_obj(os.path.join(OUT, "chalet.obj"), sharp_deg=44.0)


# 5. LIFT CABIN: sleek rounded panoramic alpine gondola + curved steel hanger arm
def build_lift_cabin():
    s = Sculpt("lift_cabin")
    # Rounded capsule gondola cabin lofted along Y
    prof = [
        (0.00, 0.72, 0.95, "steel"),
        (0.25, 1.18, 1.52, "cabin_red"),
        (1.05, 1.32, 1.70, "cabin_red"),
        (1.20, 1.30, 1.66, "glass"),
        (2.25, 1.24, 1.58, "glass"),
        (2.45, 1.18, 1.48, "cabin_red"),
        (2.85, 0.78, 1.02, "snow"),
        (3.00, 0.28, 0.36, "steel"),
    ]
    n = 12
    rings = []
    mats = []
    for y, rx, rz, m in prof:
        rings.append([(rx * math.cos(TAU * k / n), y, rz * math.sin(TAU * k / n)) for k in range(n)])
        mats.append(m)
    s.loft(rings, lambda i, k: mats[min(i + 1, len(mats) - 1)])
    # Curved hanger arm reaching up to the lift cable
    arm_rings = []
    for j in range(6):
        t = j / 5.0
        y = 2.95 + t * 2.15
        x = math.sin(math.pi * t) * 0.48
        r = 0.14 * (1.1 - 0.25 * t)
        arm_rings.append([(x + r * math.cos(TAU * k / 8), y, r * math.sin(TAU * k / 8)) for k in range(8)])
    s.loft(arm_rings, "steel")
    s.export_obj(os.path.join(OUT, "lift_cabin.obj"), sharp_deg=50.0)


# 6. PINE: organic sculpted alpine conifer with drooping scalloped boughs & snow-dusted tips
def build_pine():
    s = Sculpt("pine")
    # Tapered organic trunk
    tr_rings = [
        [(0.34 * math.cos(TAU * k / 8), 0.0, 0.34 * math.sin(TAU * k / 8)) for k in range(8)],
        [(0.22 * math.cos(TAU * k / 8), 2.1, 0.22 * math.sin(TAU * k / 8)) for k in range(8)],
        [(0.08 * math.cos(TAU * k / 8), 6.2, 0.08 * math.sin(TAU * k / 8)) for k in range(8)],
    ]
    s.loft(tr_rings, "wood")
    # 4 lush scalloped drooping foliage tiers with snow-dusted upper slopes
    tiers = [
        (1.45, 3.85, 2.25, 0.35),
        (3.05, 5.40, 1.78, 1.10),
        (4.55, 6.75, 1.30, 2.05),
        (5.90, 7.85, 0.80, 3.10),
    ]
    n = 12
    for idx, (y0, y1, r_bot, ph) in enumerate(tiers):
        ym = y0 + (y1 - y0) * 0.38
        r_rings = []
        for j, (y, rad, droop) in enumerate(((y0 - 0.18, r_bot * 0.72, 0.0), (y0, r_bot, 0.26), (ym, r_bot * 0.62, 0.10), (y1, 0.06, 0.0))):
            ring = []
            for k in range(n):
                a = TAU * k / n + ph
                scallop = 1.0 + (0.20 if (k % 2) == 0 else -0.14) * (1.0 if j in (1, 2) else 0.2)
                dy = -droop * (1.0 if (k % 2) == 0 else 0.2)
                ring.append((rad * scallop * math.cos(a), y + dy, rad * scallop * math.sin(a)))
            r_rings.append(ring)
        s.loft(r_rings, lambda i, k, idx=idx: "snow" if (i >= 2 and (k % 2 == 0 or idx == 3)) else "pine")
    s.export_obj(os.path.join(OUT, "pine.obj"), sharp_deg=48.0)


build_rock_arch()
build_festival_arch()
build_boost_ring()
build_chalet()
build_lift_cabin()
build_pine()
print("All sculpted .obj world assets generated.")
