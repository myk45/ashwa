"""The valley's animals: chital deer, zebu cow, sheep, fox, village dog, hare (all on the
shared quadruped rig the horses use, so one animator drives them all) and a myna bird
with its own small rig.

    blender -b --python assets/blender/animals.py -- <out_dir> [deer cow sheep fox dog rabbit bird]

A species is a handful of proportions (height at the withers, body length, girth, neck
and head geometry, leg thickness) plus a coat recipe and a few special features (antlers,
hump and dewlap, wool, bushy tail, long ears).
"""

import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import (MAT_COAT, MAT_HOOF, MAT_HORN, MAT_SKIN, MAT_WOOL, Blobs, MeshBuilder, Rig, Vector,  # noqa: E402
                 apply_weights, bind_and_export, bvh_of, compute_weights, join, mesh_normals, mesh_positions, mix,
                 noise, reset_scene, set_vertex_data, smoothstep, srgb)
from horse import eye, ring_mesh  # noqa: E402

MAT_FEATHER = 16

SPECIES = {
    # H: withers height, BL: body length, girth: body width/depth factor, leg: leg thickness
    "deer": dict(H=0.92, BL=0.95, girth=0.82, leg=0.75, neck_len=0.42, neck_angle=52, head_len=0.28, head_angle=50,
                 snout=0.55, ear_len=0.15, ear_dir=(1.0, 0.1, 0.55), ear_width=0.05, tail_len=0.16, tail_r=0.035,
                 tail_dir=(0, -0.4, -0.6), feet="cloven", hip=1.02),
    "cow": dict(H=1.28, BL=1.45, girth=1.25, leg=1.05, neck_len=0.45, neck_angle=28, head_len=0.48, head_angle=58,
                snout=0.7, ear_len=0.2, ear_dir=(1.0, 0.1, -0.6), ear_width=0.07, tail_len=0.85, tail_r=0.03,
                tail_dir=(0, -0.15, -1.0), feet="cloven", hip=1.0),
    "sheep": dict(H=0.68, BL=0.78, girth=1.15, leg=0.8, neck_len=0.26, neck_angle=40, head_len=0.22, head_angle=55,
                  snout=0.6, ear_len=0.11, ear_dir=(1.0, 0.0, -0.1), ear_width=0.035, tail_len=0.14, tail_r=0.04,
                  tail_dir=(0, -0.3, -1.0), feet="cloven", hip=1.0),
    "fox": dict(H=0.38, BL=0.52, girth=0.85, leg=0.7, neck_len=0.17, neck_angle=40, head_len=0.17, head_angle=20,
                snout=0.35, ear_len=0.08, ear_dir=(0.35, 0.05, 1.0), ear_width=0.035, tail_len=0.42, tail_r=0.05,
                tail_dir=(0, -0.85, -0.35), feet="paw", hip=1.0),
    "dog": dict(H=0.52, BL=0.58, girth=0.85, leg=0.8, neck_len=0.2, neck_angle=50, head_len=0.21, head_angle=22,
                snout=0.5, ear_len=0.09, ear_dir=(0.4, 0.05, 1.0), ear_width=0.04, tail_len=0.3, tail_r=0.025,
                tail_dir=(0, -0.45, 0.8), feet="paw", hip=1.0),
    "rabbit": dict(H=0.2, BL=0.28, girth=1.25, leg=1.1, neck_len=0.06, neck_angle=60, head_len=0.1, head_angle=30,
                   snout=0.7, ear_len=0.11, ear_dir=(0.25, -0.35, 1.0), ear_width=0.03, tail_len=0.04, tail_r=0.03,
                   tail_dir=(0, -0.6, 0.4), feet="paw", hip=1.3),
}


# ----------------------------------------------------------------------------------------
def skeleton(s):
    H, BL, g = s["H"], s["BL"], s["girth"]
    W = 0.11 * H * g
    j = {}
    j["root"] = Vector((0, 0, H * 0.93))
    j["withers"] = Vector((0, BL * 0.45, H))
    j["croup"] = Vector((0, -BL * 0.45, H * 0.98 * s["hip"]))
    a = math.radians(s["neck_angle"])
    n0 = Vector((0, BL * 0.55, H * 0.86))
    nd = Vector((0, math.cos(a), math.sin(a)))
    j["neck0"] = n0
    j["neck1"] = n0 + nd * s["neck_len"] * 0.5
    j["poll"] = n0 + nd * s["neck_len"]
    ha = math.radians(s["head_angle"])
    j["muzzle"] = j["poll"] + Vector((0, math.cos(ha), -math.sin(ha))) * s["head_len"]
    j["tail0"] = Vector((0, -BL * 0.58, j["croup"].z - 0.03 * H))
    td = Vector(s["tail_dir"]).normalized()
    seg = s["tail_len"] / 4
    for i in range(1, 5):
        j[f"tail{i}"] = j[f"tail{i-1}"] + td * seg
        if s["tail_dir"][2] > 0:  # curled-up tails (dog)
            td = (td + Vector((0, 0.35, 0.1))).normalized()
        else:
            td = (td + Vector((0, 0.05, -0.2))).normalized()
    rabbit = s["hip"] > 1.2
    for side, sx in (("L", 1.0), ("R", -1.0)):
        x = W * sx
        j[f"scap_{side}"] = Vector((x * 0.6, BL * 0.38, H * 0.95))
        j[f"shoulder_{side}"] = Vector((x, BL * 0.55, H * 0.72))
        j[f"elbow_{side}"] = Vector((x, BL * 0.45, H * 0.52))
        j[f"knee_{side}"] = Vector((x * 0.95, BL * 0.47, H * 0.28))
        j[f"ffet_{side}"] = Vector((x * 0.95, BL * 0.49, H * 0.08))
        j[f"fhoof_{side}"] = Vector((x * 0.95, BL * 0.55, H * 0.02))
        j[f"hip_{side}"] = Vector((x, -BL * 0.42, H * 0.84 * s["hip"]))
        if rabbit:  # long folded hind legs
            j[f"stifle_{side}"] = Vector((x * 1.2, -BL * 0.18, H * 0.45))
            j[f"hock_{side}"] = Vector((x * 1.1, -BL * 0.62, H * 0.18))
            j[f"hfet_{side}"] = Vector((x * 1.1, -BL * 0.42, H * 0.05))
            j[f"hhoof_{side}"] = Vector((x * 1.1, -BL * 0.1, H * 0.02))
        else:
            j[f"stifle_{side}"] = Vector((x * 1.1, -BL * 0.30, H * 0.60))
            j[f"hock_{side}"] = Vector((x, -BL * 0.62, H * 0.33))
            j[f"hfet_{side}"] = Vector((x, -BL * 0.58, H * 0.08))
            j[f"hhoof_{side}"] = Vector((x, -BL * 0.53, H * 0.02))
    return j


def make_rig(j):
    r = Rig()
    r.bone("root", j["root"], j["root"] + Vector((0, 0.1, 0)))
    r.bone("spine_r", j["root"], j["croup"], "root")
    r.bone("spine_f", j["root"], j["withers"], "root")
    r.bone("neck1", j["neck0"], j["neck1"], "spine_f")
    r.bone("neck2", j["neck1"], j["poll"], "neck1")
    r.bone("head", j["poll"], j["muzzle"], "neck2")
    for side, sx in (("L", 1.0), ("R", -1.0)):
        base = j["ear_base_" + side]
        r.bone(f"ear_{side}", base, base + j["ear_dir_" + side] * 0.05, "head")
    for i in range(1, 5):
        r.bone(f"tail{i}", j[f"tail{i-1}"], j[f"tail{i}"], "spine_r" if i == 1 else f"tail{i-1}")
    for s in ("L", "R"):
        r.bone(f"scap_{s}", j[f"scap_{s}"], j[f"shoulder_{s}"], "spine_f")
        r.bone(f"uarm_{s}", j[f"shoulder_{s}"], j[f"elbow_{s}"], f"scap_{s}")
        r.bone(f"farm_{s}", j[f"elbow_{s}"], j[f"knee_{s}"], f"uarm_{s}")
        r.bone(f"fcan_{s}", j[f"knee_{s}"], j[f"ffet_{s}"], f"farm_{s}")
        r.bone(f"fpas_{s}", j[f"ffet_{s}"], j[f"fhoof_{s}"], f"fcan_{s}")
        r.bone(f"thigh_{s}", j[f"hip_{s}"], j[f"stifle_{s}"], "spine_r")
        r.bone(f"shin_{s}", j[f"stifle_{s}"], j[f"hock_{s}"], f"thigh_{s}")
        r.bone(f"hcan_{s}", j[f"hock_{s}"], j[f"hfet_{s}"], f"shin_{s}")
        r.bone(f"hpas_{s}", j[f"hfet_{s}"], j[f"hhoof_{s}"], f"hcan_{s}")
    return r


# ----------------------------------------------------------------------------------------
def sculpt(name, s, j):
    H, BL, g, lt = s["H"], s["BL"], s["girth"], s["leg"] * 1.45
    b = Blobs(f"{name}_body", resolution=max(0.004, H * 0.012))
    bz = (j["withers"].z + j["croup"].z) / 2 - 0.24 * H
    W = 0.11 * H * g
    # torso
    b.ellipsoid((0, 0.0, bz), (W * 1.35, BL * 0.55, 0.22 * H * g))
    b.ellipsoid((0, BL * 0.35, bz + 0.02 * H), (W * 1.25, BL * 0.25, 0.24 * H * g))     # chest
    b.ellipsoid((0, -BL * 0.38, bz + 0.04 * H * s["hip"]), (W * 1.3, BL * 0.26, 0.22 * H * g * s["hip"]))  # rump
    b.ellipsoid((0, 0.0, bz + 0.16 * H), (W * 0.9, BL * 0.45, 0.08 * H))                # back line
    for sx in (1, -1):
        b.ellipsoid((W * 0.75 * sx, -BL * 0.38, bz - 0.02 * H), (W * 0.7, BL * 0.2, 0.2 * H), direction=(0, 0.3, -1.0))
        b.limb(j[f"scap_{'L' if sx > 0 else 'R'}"], j[f"elbow_{'L' if sx > 0 else 'R'}"], 0.075 * H * lt, 0.06 * H * lt, n=4)
    # neck
    n0, n1, pl = j["neck0"], j["neck1"], j["poll"]
    steps = 8
    for i in range(steps):
        t = i / (steps - 1)
        c = n0 * (1 - t) ** 2 + (2 * n1 - 0.5 * (n0 + pl)) * 2 * t * (1 - t) + pl * t ** 2
        tangent = ((n1 - n0) * (1 - t) + (pl - n1) * t).normalized()
        r = (0.13 - 0.05 * t) * H * (g ** 0.5)
        b.ellipsoid(c, (r * 0.8, r * 0.6, r), direction=tangent)
    # head: cranium, then a snout tapering toward the muzzle
    m = j["muzzle"]
    hd = (m - pl).normalized()
    hup = Vector((0, -hd.z, hd.y))
    hl = s["head_len"]
    b.ellipsoid(pl + hd * hl * 0.15, (hl * 0.34, hl * 0.28, hl * 0.33), direction=hd)
    for i in range(5):
        t = i / 4
        c = pl + (m - pl) * (0.25 + 0.68 * t)
        w = hl * (0.25 - (0.25 - 0.25 * s["snout"]) * t)
        b.ellipsoid(c + hup * (0.02 * hl * (1 - t)), (w, hl * 0.18, w * 1.05), direction=hd)
    for sx in (1, -1):
        b.ball(pl + hd * hl * 0.22 + hup * hl * 0.12 + Vector((hl * 0.27 * sx, 0, 0)), hl * 0.06, negative=True)
    # legs
    for side in ("L", "R"):
        e, k, ff, fh = j[f"elbow_{side}"], j[f"knee_{side}"], j[f"ffet_{side}"], j[f"fhoof_{side}"]
        b.limb(e, k, 0.06 * H * lt, 0.035 * H * lt, n=4)
        b.limb(k, ff, 0.032 * H * lt, 0.03 * H * lt, n=3)
        b.limb(ff, fh + Vector((0, 0, 0.02 * H)), 0.03 * H * lt, 0.032 * H * lt, n=2)
        hp, st, hk, hf, hh = j[f"hip_{side}"], j[f"stifle_{side}"], j[f"hock_{side}"], j[f"hfet_{side}"], j[f"hhoof_{side}"]
        b.limb(hp, st, 0.09 * H * lt, 0.07 * H * lt, n=4)
        b.limb(st, hk, 0.065 * H * lt, 0.035 * H * lt, n=4)
        b.limb(hk, hf, 0.033 * H * lt, 0.03 * H * lt, n=3)
        b.limb(hf, hh + Vector((0, 0, 0.02 * H)), 0.03 * H * lt, 0.032 * H * lt, n=2)
    # tail
    pts = [j[f"tail{i}"] for i in range(5)]
    tr = s["tail_r"]
    for i in range(4):
        r0 = tr * (1.0 - 0.15 * i)
        b.limb(pts[i], pts[i + 1], r0, r0 * 0.85, n=3)
    # species features in the body
    if name == "cow":
        b.ellipsoid(j["withers"] + Vector((0, 0.02, 0.1)), (0.15, 0.2, 0.22))                      # zebu hump
        dew_a, dew_b = j["neck0"] + Vector((0, 0.05, -0.2)), j["poll"] + Vector((0, -0.05, -0.25))
        b.limb(dew_a, dew_b, 0.09, 0.05, n=5, flat=0.4)                                             # dewlap
        b.ball(j["tail4"], 0.045)                                                                   # tail switch
    if name == "sheep":
        # a fleece of overlapping lumps
        rng = random.Random(7)
        for _ in range(80):
            u = rng.uniform(-1, 1)
            ang = rng.uniform(-0.2, math.pi + 0.2)
            y = u * BL * 0.55
            r = 0.23 * H * g
            c = Vector((math.cos(ang) * W * 1.25, y, bz + math.sin(ang) * r * 0.9 - 0.03))
            b.ball(c, rng.uniform(0.07, 0.1) * H * 1.3)
        for side in ("L", "R"):  # woolly upper legs
            b.limb(j[f"hip_{side}"], j[f"stifle_{side}"], 0.12 * H, 0.1 * H, n=3)
            b.limb(j[f"shoulder_{side}"], j[f"elbow_{side}"], 0.11 * H, 0.09 * H, n=3)
    if name == "fox":
        for i in range(1, 5):
            r = s["tail_r"] * (1.4 + 0.9 * math.sin(i / 4 * math.pi * 0.9))
            b.ellipsoid((j[f"tail{i-1}"] + j[f"tail{i}"]) / 2, (r, s["tail_len"] / 4 * 0.9, r),
                        direction=(j[f"tail{i}"] - j[f"tail{i-1}"]))
        b.ball(j["tail4"], s["tail_r"] * 1.3)
    if name == "rabbit":
        b.ball(j["tail0"] + Vector((0, -0.01, 0.01)), 0.035)  # cotton tail
        for side in ("L", "R"):
            b.ellipsoid((j[f"hfet_{side}"] + j[f"hhoof_{side}"]) / 2, (0.016, 0.06, 0.014))  # big hind feet
    voxel = max(0.0035, H * 0.011)
    target = {"cow": 16000, "deer": 14000, "sheep": 12000}.get(name, 9000)
    return b.to_mesh(voxel=voxel, smooth_iters=3, target_faces=target)


# ----------------------------------------------------------------------------------------
def coat(name, s, j, p, n, dom):
    H = s["H"]
    up = n.z
    belly = smoothstep(0.1, -0.5, up)
    nz = noise.noise(p * (6.0 / H))
    legs = dom[:4] in ("farm", "fcan", "fpas", "shin", "hcan", "hpas")
    head = dom in ("head", "ear_L", "ear_R")
    if name == "deer":  # chital: rufous with white spots, pale belly, dark dorsal line
        c = srgb("#a65a2a") * (0.9 + 0.1 * nz)
        c = mix(c, srgb("#e8dccb"), belly)
        spot = noise.voronoi(p * (22.0 / H), distance_metric="DISTANCE", exponent=2.0)[0][0]
        on_body = dom in ("root", "spine_f", "spine_r") or dom.startswith("thigh") or dom.startswith("scap")
        if on_body and up > -0.2 and spot < 0.09:
            c = srgb("#f1e8da")
        if abs(p.x) < 0.02 and up > 0.8:
            c = c * 0.6
        if head and (p - j["muzzle"]).length < s["head_len"] * 0.2:
            c = srgb("#3a2a22")
        if dom.startswith("tail") and n.y < 0:
            c = srgb("#f3eee6")
        return c, MAT_COAT
    if name == "cow":  # zebu: pale grey-white with a darker hump and neck
        c = mix(srgb("#d9d4ca"), srgb("#bdb8ae"), 0.5 + 0.5 * nz)
        darker = smoothstep(0.3, 0.0, (p - j["withers"]).length) * 0.4
        c = mix(c, srgb("#6e6a65"), darker)
        if head and (p - j["muzzle"]).length < s["head_len"] * 0.25:
            return srgb("#2b2522"), MAT_SKIN
        if dom == "tail4":
            c = srgb("#2a2420")
        return c, MAT_COAT
    if name == "sheep":
        if head or legs:
            return srgb("#2a221e") * (0.9 + 0.15 * nz), MAT_COAT
        return srgb("#e9e1cf") * (0.88 + 0.16 * noise.noise(p * (30.0 / H))), MAT_WOOL
    if name == "fox":
        c = srgb("#c8601e") * (0.9 + 0.12 * nz)
        c = mix(c, srgb("#f3ede4"), belly * (1.0 if dom in ("neck1", "neck2", "head", "spine_f") else 0.6))
        if legs:
            c = mix(c, srgb("#1e1612"), smoothstep(0.25, 0.12, p.z))
        if dom == "tail4" or (dom == "tail3" and (p - j["tail4"]).length < 0.05):
            c = srgb("#f5f0e8")
        if head and (p - j["muzzle"]).length < s["head_len"] * 0.1:
            c = srgb("#1a1412")
        return c, MAT_COAT
    if name == "dog":  # Indian pariah dog: fawn with a paler belly and darker muzzle
        c = srgb("#b9824a") * (0.9 + 0.1 * nz)
        c = mix(c, srgb("#e9d7b9"), belly)
        if head and (p - j["muzzle"]).length < s["head_len"] * 0.22:
            c = mix(c, srgb("#3b2a20"), 0.7)
        return c, MAT_COAT
    if name == "rabbit":  # Indian hare: brown-grey with a pale belly, black-tipped ears
        c = mix(srgb("#8a7258"), srgb("#a89077"), 0.5 + 0.5 * nz)
        c = mix(c, srgb("#e8e0d2"), belly)
        if dom == "tail1":
            c = srgb("#f2eee6")
        return c, MAT_COAT
    return srgb("#888888"), MAT_COAT


def species_ears(name, s, j, body):
    """Positions ear bases on the skull surface and returns their directions."""
    bvh = bvh_of(body)
    pl, m = j["poll"], j["muzzle"]
    hd = (m - pl).normalized()
    hl = s["head_len"]
    for side, sx in (("L", 1), ("R", -1)):
        ed = Vector(s["ear_dir"])
        d = Vector((ed.x * sx, ed.y, ed.z)).normalized()
        guess = pl + hd * hl * 0.05 + Vector((hl * 0.22 * sx, 0, hl * 0.18))
        hit = bvh.ray_cast(guess + d * 0.3, -d)[0] or guess
        j["ear_base_" + side] = hit - d * 0.005
        j["ear_dir_" + side] = d


def leaf_ear(mb, base, d, length, width, outer, inner, tip, weights):
    """A cupped ear along direction d."""
    side = d.cross(Vector((0, 1, 0)))
    if side.length < 1e-3:
        side = Vector((1, 0, 0))
    side.normalize()
    front = side.cross(d).normalized()
    if front.y < 0:
        front = -front
    rings = []
    segs = 6
    for k in range(segs + 1):
        t = k / segs
        c = base + d * length * t
        w = width * (1 - t ** 1.8) * (1 + 0.3 * math.sin(t * math.pi)) + 0.001
        dp = width * 0.45 * (1 - t ** 1.4) + 0.001
        ring = []
        for i in range(10):
            a = i / 10 * 2 * math.pi
            f = math.sin(a) * dp
            if f > 0:
                f *= 0.25
            ring.append(c + side * math.cos(a) * w + front * f)
        rings.append(ring)
    ids = []
    for k, ring in enumerate(rings):
        row = []
        for i, pt in enumerate(ring):
            t = k / segs
            col = inner if math.sin(i / 10 * 2 * math.pi) > 0.3 and t < 0.85 else outer
            col = mix(col, tip, smoothstep(0.6, 1.0, t))
            row.append(mb.vert(pt, col, MAT_COAT, weights=weights))
        ids.append(row)
    for r in range(len(ids) - 1):
        for i in range(10):
            mb.face(ids[r][i], ids[r][(i + 1) % 10], ids[r + 1][(i + 1) % 10], ids[r + 1][i])
    mb.face(*ids[-1])


def horn_tube(mb, pts, r0, r1, color, weights, tip=None):
    rings = []
    n = len(pts)
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]).normalized()
        a = d.cross(Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0))).normalized()
        b = d.cross(a).normalized()
        r = r0 + (r1 - r0) * i / (n - 1)
        rings.append([p + (a * math.cos(k / 8 * 2 * math.pi) + b * math.sin(k / 8 * 2 * math.pi)) * r for k in range(8)])
    ids = []
    for i, ring in enumerate(rings):
        col = mix(color, tip or color, i / (n - 1))
        ids.append([mb.vert(q, col, MAT_HORN, weights=weights) for q in ring])
    for i in range(n - 1):
        for k in range(8):
            mb.face(ids[i][k], ids[i][(k + 1) % 8], ids[i + 1][(k + 1) % 8], ids[i + 1][k])
    mb.face(*ids[-1])


def antlers(mb, j, weights):
    pl = j["poll"]
    for sx in (1, -1):
        base = pl + Vector((0.035 * sx, 0.02, 0.05))
        main = [base]
        d = Vector((0.35 * sx, -0.35, 1.0)).normalized()
        for i in range(6):
            d = (d + Vector((0.0, 0.12, 0.0))).normalized()
            main.append(main[-1] + d * 0.085)
        horn_tube(mb, main, 0.018, 0.006, srgb("#6b5640"), weights, srgb("#d8ccb4"))
        # brow tine and one upper tine (chital have three tines per antler)
        horn_tube(mb, [main[1], main[1] + Vector((0.02 * sx, 0.12, 0.04))], 0.011, 0.004, srgb("#6b5640"), weights,
                  srgb("#d8ccb4"))
        horn_tube(mb, [main[4], main[4] + Vector((-0.03 * sx, -0.02, 0.12))], 0.01, 0.004, srgb("#6b5640"), weights,
                  srgb("#d8ccb4"))


def cow_horns(mb, j, weights):
    pl = j["poll"]
    for sx in (1, -1):
        base = pl + Vector((0.07 * sx, 0.0, 0.05))
        pts = [base, base + Vector((0.08 * sx, 0.0, 0.05)), base + Vector((0.12 * sx, 0.02, 0.14)),
               base + Vector((0.11 * sx, 0.05, 0.24))]
        horn_tube(mb, pts, 0.03, 0.008, srgb("#c9b996"), weights, srgb("#3a3028"))


def feet(mb, s, j):
    H = s["H"]
    for side in ("L", "R"):
        for key, bone in ((f"fhoof_{side}", f"fpas_{side}"), (f"hhoof_{side}", f"hpas_{side}")):
            base = Vector((j[key].x, j[key].y, 0.0))
            if s["feet"] == "cloven":
                for sx in (1, -1):
                    r = 0.022 * H / 0.9 * (1.4 if H > 1 else 1.0)
                    rings = []
                    for z, k in ((0.0, 1.0), (0.012, 1.0), (0.045, 0.8)):
                        rings.append([base + Vector((sx * r * 0.55 + math.cos(a) * r * 0.5 * k,
                                                     r * 0.3 + math.sin(a) * r * k, z * H / 0.9))
                                      for a in [i / 10 * 2 * math.pi for i in range(10)]])
                    ring_mesh(mb, rings, srgb("#2a2420"), MAT_HOOF, cap_bottom=True, cap_top=True, weights={bone: 1.0})


def build_quadruped(name, out_dir):
    reset_scene()
    s = SPECIES[name]
    j = skeleton(s)
    body = sculpt(name, s, j)
    species_ears(name, s, j, body)
    rig = make_rig(j)
    belly = j["root"].z - 0.35 * s["H"]

    front = {sd: [f"scap_{sd}", f"uarm_{sd}", f"farm_{sd}", f"fcan_{sd}", f"fpas_{sd}"] for sd in ("L", "R")}
    hind = {sd: [f"thigh_{sd}", f"shin_{sd}", f"hcan_{sd}", f"hpas_{sd}"] for sd in ("L", "R")}

    def cand(p):
        sd = "L" if p.x >= 0 else "R"
        names = ["root", "spine_r", "spine_f", "neck1", "neck2", "head", "tail1", "tail2", "tail3", "tail4"]
        if p.z < belly + 0.12 * s["H"]:
            names += front[sd] if p.y > j["root"].y else hind[sd]
        else:
            if p.y > j["root"].y + 0.2 * s["BL"]:
                names += front[sd][:2]
            elif p.y < j["root"].y - 0.2 * s["BL"]:
                names += hind[sd][:1]
        if p.z < belly - 0.05 * s["H"]:
            names = [nm for nm in names if nm not in ("root", "spine_r", "spine_f", "neck1", "neck2", "head")]
        return names

    pos = mesh_positions(body)
    nrm = mesh_normals(body)
    wts = compute_weights(pos, rig, cand, power=6.0)
    colors, uvs = [], []
    for i in range(len(pos)):
        dom = max(wts[i].items(), key=lambda kv: kv[1])[0] if wts[i] else "root"
        c, mat = coat(name, s, j, pos[i], nrm[i], dom)
        colors.append(c)
        uvs.append((mat, 0.0))
    set_vertex_data(body, colors, uvs)
    apply_weights(body, wts)

    xb = MeshBuilder()
    feet(xb, s, j)
    pl, m = j["poll"], j["muzzle"]
    hd = (m - pl).normalized()
    hl = s["head_len"]
    bvh = bvh_of(body)
    for sx in (1, -1):
        target = pl + hd * hl * 0.22 + Vector((0, 0, hl * 0.1))
        hit = bvh.ray_cast(target + Vector((0.3 * sx, 0, 0)), Vector((-sx, 0, 0)))[0] or target
        out = Vector((sx, 0.35 if name in ("fox", "dog") else 0.15, 0.1)).normalized()
        eye(xb, hit - out * hl * 0.02, hl * 0.075, out, {"head": 1.0})
    ear_cols = {"deer": (srgb("#9a5528"), srgb("#e6d6c4"), srgb("#3a2a20")),
                "cow": (srgb("#cfc9be"), srgb("#d8a99a"), srgb("#bdb8ae")),
                "sheep": (srgb("#2a221e"), srgb("#5a4038"), srgb("#2a221e")),
                "fox": (srgb("#c8601e"), srgb("#f3ede4"), srgb("#1a1412")),
                "dog": (srgb("#b9824a"), srgb("#d9b48f"), srgb("#5b3e28")),
                "rabbit": (srgb("#8a7258"), srgb("#d8b4a8"), srgb("#1a1412"))}[name]
    for side in ("L", "R"):
        leaf_ear(xb, j["ear_base_" + side], j["ear_dir_" + side], s["ear_len"], s["ear_width"], *ear_cols,
                 {f"ear_{side}": 1.0})
    if name == "deer":
        antlers(xb, j, {"head": 1.0})
    if name == "cow":
        cow_horns(xb, j, {"head": 1.0})
    extra = xb.build("extras", recalc_normals=True)
    apply_weights(extra, xb.weights_hint)
    obj = join([body, extra], name)
    arm = rig.build("rig")
    bind_and_export(obj, arm, os.path.join(out_dir, f"{name}.glb"))


# ----------------------------------------------------------------------------------------
# Bird: a common myna (brown body, black head, yellow beak and eye patch, white wing flash)
def build_bird(out_dir):
    reset_scene()
    r = Rig()
    body_c = Vector((0, 0, 0.11))
    r.bone("body", body_c, body_c + Vector((0, 0.08, 0)))
    r.bone("head", body_c + Vector((0, 0.06, 0.05)), body_c + Vector((0, 0.12, 0.08)), "body")
    r.bone("wing_L", body_c + Vector((0.03, 0.02, 0.03)), body_c + Vector((0.16, -0.02, 0.03)), "body")
    r.bone("wing_R", body_c + Vector((-0.03, 0.02, 0.03)), body_c + Vector((-0.16, -0.02, 0.03)), "body")
    r.bone("tail", body_c + Vector((0, -0.07, 0.0)), body_c + Vector((0, -0.15, -0.01)), "body")
    b = Blobs("bird_body", resolution=0.004)
    b.ellipsoid(body_c, (0.045, 0.075, 0.05), direction=(0, 1, 0.25))
    b.ball(body_c + Vector((0, 0.075, 0.055)), 0.035)
    b.limb(body_c + Vector((0, -0.05, 0.0)), body_c + Vector((0, -0.14, -0.01)), 0.025, 0.02, n=3, flat=0.35)
    body = b.to_mesh(voxel=0.004, smooth_iters=2, target_faces=3000)
    pos = mesh_positions(body)
    nrm = mesh_normals(body)
    head_c = body_c + Vector((0, 0.075, 0.055))
    colors, uvs, wts = [], [], []
    for p, n in zip(pos, nrm):
        if (p - head_c).length < 0.045:
            colors.append(srgb("#1b1714"))
            wts.append({"head": 1.0})
        else:
            c = srgb("#6e4a32") if n.z > -0.3 else srgb("#a88a70")
            if p.y < -0.05:
                c = srgb("#2b221c")
                wts.append({"tail": 1.0})
            else:
                wts.append({"body": 1.0})
            colors.append(c)
        uvs.append((MAT_FEATHER, 0.0))
    set_vertex_data(body, colors, uvs)
    apply_weights(body, wts)
    xb = MeshBuilder()
    # beak and eye patches
    beak_base = head_c + Vector((0, 0.03, -0.005))
    horn_tube(xb, [beak_base, beak_base + Vector((0, 0.035, -0.008))], 0.009, 0.001, srgb("#f2c21b"), {"head": 1.0})
    for sx in (1, -1):
        eye(xb, head_c + Vector((0.027 * sx, 0.012, 0.008)), 0.007, Vector((sx, 0.3, 0.1)), {"head": 1.0})
        # wing: a feathered fan, folded along the body at rest
        root = body_c + Vector((0.035 * sx, 0.02, 0.025))
        ids_prev = None
        for i in range(6):
            t = i / 5
            span = root + Vector((0.13 * sx * t, -0.03 * t, 0.0))
            chord = 0.07 * (1 - 0.45 * t)
            col = srgb("#f2efe8") if 0.5 < t < 0.8 else srgb("#4a3424")
            a = xb.vert(span + Vector((0, 0.01, 0.003)), col, MAT_FEATHER, weights={f"wing_{'L' if sx > 0 else 'R'}": 1.0})
            c = xb.vert(span + Vector((0, -chord, -0.003)), col * 0.8, MAT_FEATHER,
                        weights={f"wing_{'L' if sx > 0 else 'R'}": 1.0})
            if ids_prev:
                if sx > 0:
                    xb.face(ids_prev[0], ids_prev[1], c, a)
                    xb.face(a, c, ids_prev[1], ids_prev[0])
                else:
                    xb.face(ids_prev[0], a, c, ids_prev[1])
                    xb.face(ids_prev[1], c, a, ids_prev[0])
            ids_prev = (a, c)
        # legs
        hip = body_c + Vector((0.015 * sx, 0.0, -0.04))
        horn_tube(xb, [hip, hip + Vector((0, 0.005, -0.07)), hip + Vector((0, 0.025, -0.07))], 0.004, 0.003,
                  srgb("#d8b21a"), {"body": 1.0})
    extra = xb.build("extras", recalc_normals=False)
    apply_weights(extra, xb.weights_hint)
    obj = join([body, extra], "bird")
    arm = r.build("rig")
    bind_and_export(obj, arm, os.path.join(out_dir, "bird.glb"))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = argv[0] if argv else "assets/models"
    names = argv[1:] or list(SPECIES) + ["bird"]
    for n in names:
        if n == "bird":
            build_bird(out_dir)
        else:
            build_quadruped(n, out_dir)


if __name__ == "__main__":
    main()
