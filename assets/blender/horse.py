"""Ashwa's horses: one parametric anatomy, ten breeds.

    blender -b --python assets/blender/horse.py -- <out_dir> [breed ...]

Each breed is a set of proportions plus a coat recipe. The skeleton is generated from
the proportions, the body is sculpted as an implicit surface around it, then hair
(mane, forelock, tail, leg feathering), hooves, eyes and ears are added, the coat is
painted per vertex and the mesh is skinned to a 31-bone rig shared by every quadruped.
"""

import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import (MAT_COAT, MAT_EYE, MAT_HAIR, MAT_HOOF, MAT_SKIN, Blobs, MeshBuilder, Rig, V, Vector,  # noqa: E402
                 add_ribbon, apply_weights, bind_and_export, bvh_of, compute_weights, fbm, grow_strand, join, mix,
                 mesh_normals, mesh_positions, noise, reset_scene, set_vertex_data, smoothstep, srgb)

# ----------------------------------------------------------------------------------------
# Breeds
# ----------------------------------------------------------------------------------------
BASE = dict(
    scale=1.0, leg=1.0, body_len=1.0, girth=1.0, neck_len=1.0, neck_thick=1.0, crest=1.0,
    head_len=1.0, head_width=1.0, dish=0.0, ear_len=1.0, ear_curl=0.0, tail_high=0.0,
    mane_len=1.0, mane_density=1.0, tail_len=1.0, tail_density=1.0, feather=0.0, forelock=1.0,
    bone=1.0, wave=0.0,
    # coat
    coat="#7a4a2a", belly=None, mane="#1c1512", tail=None, points=None, points_height=0.0,
    socks=(0.0, 0.0, 0.0, 0.0), face="none", muzzle="#2a2422", hoof="#2e2a27", pattern="solid",
    pattern_color="#f4f0e8", dorsal=None, sheen=1.0, feather_color=None,
)

BREEDS = {
    "marwari": dict(  # Rajasthan: lyre-shaped ears whose tips touch, dark bay with a star
        coat="#5a3220", mane="#120e0c", points="#15100d", points_height=0.42, ear_curl=1.0, ear_len=1.15,
        face="star", socks=(0.0, 0.0, 0.18, 0.0), neck_len=1.05, crest=1.1, head_len=1.02, leg=1.04,
        tail_high=0.3, bone=0.92, mane_len=0.9,
    ),
    "arabian": dict(
        coat="#cfcac2", mane="#e9e6e0", tail="#ece9e3", pattern="dapple", pattern_color="#8d8880",
        muzzle="#3b3634", dish=1.0, head_len=0.92, tail_high=1.0, neck_len=1.04, crest=1.15, bone=0.88,
        scale=0.96, body_len=0.96, hoof="#4a4440", mane_len=1.05, wave=0.25,
    ),
    "thoroughbred": dict(
        coat="#9a4f22", mane="#7a3a18", face="blaze", socks=(0.0, 0.25, 0.0, 0.32), leg=1.08,
        girth=0.94, scale=1.03, bone=0.9, neck_len=1.06, mane_len=0.75, hoof="#3c3530",
    ),
    "mustang": dict(
        coat="#b08a5a", mane="#2a2018", points="#2a1f18", points_height=0.38, dorsal="#3a2a1c",
        muzzle="#2f2924", scale=0.95, leg=0.98, girth=1.03, mane_len=1.15, wave=0.35, tail_len=1.1,
        mane_density=1.1,
    ),
    "friesian": dict(
        coat="#141210", mane="#0b0a09", muzzle="#100e0d", hoof="#1a1817", feather=1.0, feather_color="#0c0b0a",
        mane_len=1.65, mane_density=1.3, tail_len=1.3, tail_density=1.3, crest=1.3, neck_thick=1.08,
        scale=1.04, girth=1.06, bone=1.12, wave=0.5, forelock=1.5, sheen=1.3,
    ),
    "clydesdale": dict(
        coat="#6b3a1e", mane="#1a1310", points="#1a1310", points_height=0.3, face="blaze_wide",
        socks=(0.55, 0.55, 0.6, 0.6), feather=1.0, feather_color="#f2eee6", scale=1.14, girth=1.18,
        bone=1.35, neck_thick=1.18, head_len=1.08, leg=0.98, hoof="#5a5450", mane_len=0.8,
    ),
    "appaloosa": dict(
        coat="#7b4a2c", mane="#2b201a", pattern="blanket", pattern_color="#f1ece2", face="snip",
        muzzle="#6a5a55", hoof="#5e5248", socks=(0.0, 0.12, 0.0, 0.15), mane_len=0.6, tail_len=0.8,
        tail_density=0.6, girth=1.02,
    ),
    "palomino": dict(
        coat="#d9a957", mane="#f3e6c8", tail="#f1e2c0", face="blaze", socks=(0.2, 0.0, 0.26, 0.22),
        muzzle="#4a3a33", hoof="#6b6058", girth=1.06, bone=1.02, mane_len=0.95, wave=0.2,
    ),
    "pinto": dict(
        coat="#6a3b22", mane="#1d1512", tail="#f0ebe2", pattern="tobiano", pattern_color="#f4f0e8",
        face="star", socks=(0.5, 0.5, 0.5, 0.5), hoof="#6e655c", mane_len=1.0,
    ),
    "shetland": dict(
        coat="#7a5236", mane="#e4d6b8", tail="#e0d0b0", scale=0.66, leg=0.82, girth=1.22, body_len=0.92,
        neck_len=0.82, neck_thick=1.2, head_len=0.95, head_width=1.15, ear_len=0.85, mane_len=1.5,
        mane_density=1.5, tail_len=1.15, tail_density=1.4, forelock=2.0, bone=1.2, wave=0.6, feather=0.5,
        feather_color="#7a5236", face="snip",
    ),
}

BREED_ORDER = ["marwari", "arabian", "thoroughbred", "mustang", "friesian", "clydesdale", "appaloosa",
               "palomino", "pinto", "shetland"]


def params(breed):
    p = dict(BASE)
    p.update(BREEDS[breed])
    return p


# ----------------------------------------------------------------------------------------
# Skeleton
# ----------------------------------------------------------------------------------------
def skeleton(p):
    """Joint positions (creature space, before the overall scale).

    Default proportions follow classic conformation for a 1.58 m horse: body length
    (point of shoulder to buttock) about equal to the height at the withers, head about
    0.6 m, chest floor and elbow at about 60% of the height."""
    lf = p["leg"]
    L = 0.95 * lf                # elbow / chest-floor height
    dz = L - 0.95
    bl = p["body_len"]
    g = p["girth"]
    j = {}

    def body(x, f, z):
        return Vector((x, f * bl, z + dz))

    j["root"] = body(0, 0.0, 1.38)
    j["croup"] = body(0, -0.55, 1.44)
    j["withers"] = body(0, 0.42, 1.50)
    nl = p["neck_len"]
    n0 = body(0, 0.64, 1.30)
    j["neck0"] = n0
    j["neck1"] = n0 + Vector((0, 0.27, 0.27)) * nl
    j["poll"] = n0 + Vector((0, 0.50, 0.58)) * nl
    hd = Vector((0, 0.60, -0.80)).normalized()
    j["muzzle"] = j["poll"] + hd * 0.66 * p["head_len"]
    tb = body(0, -0.76, 1.47 + 0.04 * p["tail_high"])
    j["tail0"] = tb
    tdir = Vector((0, -0.55 + 0.2 * p["tail_high"], -0.45 + 0.4 * p["tail_high"])).normalized()
    for i in range(1, 5):
        j[f"tail{i}"] = j[f"tail{i-1}"] + tdir * 0.10
        tdir = (tdir + Vector((0, 0.06, -0.45 + 0.1 * p["tail_high"]))).normalized()
    for side, sx in (("L", 1.0), ("R", -1.0)):
        j[f"scap_{side}"] = body(0.13 * sx * g, 0.36, 1.44)
        j[f"shoulder_{side}"] = body(0.19 * sx * g, 0.68, 1.12)
        j[f"elbow_{side}"] = Vector((0.18 * sx * g, 0.44 * bl, L + 0.02))
        j[f"knee_{side}"] = Vector((0.16 * sx, 0.48 * bl, 0.50 * lf))
        j[f"ffet_{side}"] = Vector((0.16 * sx, 0.49 * bl, 0.16 * lf))
        j[f"fhoof_{side}"] = Vector((0.16 * sx, 0.54 * bl, 0.035))
        j[f"hip_{side}"] = body(0.17 * sx * g, -0.42, 1.26)
        j[f"stifle_{side}"] = body(0.20 * sx * g, -0.30, 0.94)
        j[f"hock_{side}"] = Vector((0.16 * sx, -0.66 * bl, 0.56 * lf))
        j[f"hfet_{side}"] = Vector((0.16 * sx, -0.61 * bl, 0.16 * lf))
        j[f"hhoof_{side}"] = Vector((0.16 * sx, -0.56 * bl, 0.035))
    return j


def make_rig(j):
    r = Rig()
    r.bone("root", j["root"], j["root"] + Vector((0, 0.25, 0)))
    r.bone("spine_r", j["root"], j["croup"], "root")
    r.bone("spine_f", j["root"], j["withers"], "root")
    r.bone("neck1", j["neck0"], j["neck1"], "spine_f")
    r.bone("neck2", j["neck1"], j["poll"], "neck1")
    r.bone("head", j["poll"], j["muzzle"], "neck2")
    for side, sx in (("L", 1.0), ("R", -1.0)):
        base = j["poll"] + Vector((0.065 * sx, -0.02, 0.03))
        r.bone(f"ear_{side}", base, base + Vector((0.03 * sx, 0.0, 0.14)), "head")
    r.bone("tail1", j["tail0"], j["tail1"], "spine_r")
    r.bone("tail2", j["tail1"], j["tail2"], "tail1")
    r.bone("tail3", j["tail2"], j["tail3"], "tail2")
    r.bone("tail4", j["tail3"], j["tail4"], "tail3")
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
# Body sculpt
# ----------------------------------------------------------------------------------------
def sculpt(p, j):
    b = Blobs("horse_body", resolution=0.011)
    g = p["girth"]
    bn = p["bone"]
    bl = p["body_len"]
    dz = j["root"].z - 1.38

    def body(x, f, z):
        return (x, f * bl, z + dz)

    # torso
    b.ellipsoid(body(0, -0.06, 1.22), (0.29 * g, 0.52, 0.31 * g))            # barrel
    b.ellipsoid(body(0, 0.42, 1.20), (0.25 * g, 0.27, 0.32 * g))             # chest
    b.ellipsoid(body(0, 0.33, 1.43), (0.10 * g, 0.24, 0.10))                 # withers
    b.ellipsoid(body(0, -0.10, 1.37), (0.21 * g, 0.40, 0.11))                # back
    b.ellipsoid(body(0, 0.12, 0.98), (0.21 * g, 0.36, 0.10 * g))             # belly
    b.ellipsoid(body(0, -0.46, 1.44), (0.19 * g, 0.28, 0.12))                # rump top
    for sx in (1, -1):
        x = sx * g
        b.ellipsoid(body(0.12 * x, -0.46, 1.29), (0.19 * g, 0.31, 0.25))      # hindquarters
        b.ellipsoid(body(0.11 * x, -0.68, 1.27), (0.13 * g, 0.13, 0.20))      # buttock
        b.limb(body(0.13 * x, -0.68, 1.15), body(0.14 * x, -0.58, 0.80), 0.12 * g, 0.085, n=4)  # hamstring
        b.ellipsoid(body(0.19 * x, -0.30, 1.00), (0.08, 0.10, 0.12))          # stifle
        b.ellipsoid(body(0.17 * x, -0.40, 1.12), (0.13 * g, 0.20, 0.20), direction=(0, 0.3, -1.0))  # thigh
        b.ellipsoid(body(0.09 * x, 0.62, 1.12), (0.10 * g, 0.10, 0.14))       # breast
        # shoulder blade and upper arm
        b.limb(body(0.14 * x, 0.38, 1.40), body(0.19 * x, 0.66, 1.12), 0.09 * g, 0.10 * g, n=4)
        b.limb(body(0.19 * x, 0.66, 1.10), (0.18 * x, 0.46 * bl, j["elbow_L"].z + 0.03), 0.10 * g, 0.09 * g, n=3)

    # neck: tube from the chest up to the throatlatch, with a crest on its top line
    nt = p["neck_thick"]
    n0, n1, pl = j["neck0"], j["neck1"], j["poll"]
    steps = 15
    for i in range(steps):
        t = i / (steps - 1)
        # quadratic through base, mid, poll
        c = n0 * (1 - t) ** 2 + (2 * n1 - 0.5 * (n0 + pl)) * 2 * t * (1 - t) + pl * t ** 2
        c = c - Vector((0, 0.02, 0.04)) * t
        tangent = ((n1 - n0) * (1 - t) + (pl - n1) * t).normalized()
        up = Vector((0, -tangent.z, tangent.y))
        w = (0.185 - 0.075 * t) * nt * g ** 0.5
        h = (0.30 - 0.15 * t * t - 0.03 * t) * nt
        b.ellipsoid(c, (0.075, w, h), direction=tangent)
        crest = (0.05 + 0.05 * math.sin(t * math.pi)) * p["crest"] * nt
        b.ellipsoid(c + up * (h * 0.55), (0.075, w * 0.55, crest), direction=tangent)

    # head
    m = j["muzzle"]
    hd = (m - pl).normalized()
    hup = Vector((0, -hd.z, hd.y))  # toward the forehead
    hw = p["head_width"]
    b.ellipsoid(pl + hd * 0.06, (0.10, 0.09 * hw, 0.10), direction=hd)                     # poll / cranium
    for sx in (1, -1):  # big round jowls (cheeks)
        b.ellipsoid(pl + hd * 0.18 - hup * 0.08 + Vector((0.05 * sx * hw, 0, 0)), (0.13, 0.062, 0.135),
                    direction=hd)
    face_n = 7
    for i in range(face_n):
        t = i / (face_n - 1)
        c = pl + (m - pl) * (0.12 + 0.76 * t)
        dish = -p["dish"] * 0.02 * math.sin(t * math.pi)
        w = (0.092 - 0.034 * t) * hw
        h = (0.115 - 0.05 * t)
        b.ellipsoid(c + hup * (0.025 - 0.035 * t + dish), (0.08, w, h), direction=hd)
    b.ellipsoid(m - hd * 0.05, (0.075, 0.066 * hw, 0.072), direction=hd)                     # muzzle
    b.ellipsoid(m - hd * 0.09 - hup * 0.06, (0.06, 0.045 * hw, 0.03), direction=hd)          # chin
    for sx in (1, -1):  # nostrils and eye sockets
        b.ball(m - hd * 0.02 + hup * 0.015 + Vector((0.045 * sx * hw, 0, 0)), 0.02, negative=True)
        b.ball(pl + hd * 0.17 + hup * 0.05 + Vector((0.09 * sx * hw, 0, 0)), 0.024, negative=True)
        b.ball(m - hd * 0.06 - hup * 0.035 + Vector((0.0, 0, 0)), 0.012, negative=True)  # mouth line

    # legs
    for s, sx in (("L", 1), ("R", -1)):
        e, k, ff, fh = j[f"elbow_{s}"], j[f"knee_{s}"], j[f"ffet_{s}"], j[f"fhoof_{s}"]
        b.limb(e + Vector((0, 0.02, 0.0)), k + Vector((0, 0, 0.07)), 0.10 * bn, 0.058 * bn, n=5)  # forearm
        b.ellipsoid(k, (0.058 * bn, 0.065 * bn, 0.07))                                            # knee
        b.limb(k, ff, 0.044 * bn, 0.044 * bn, n=4)                                                # cannon
        b.limb(k + Vector((0, -0.035, -0.05)), ff + Vector((0, -0.035, 0.04)), 0.028 * bn, 0.028 * bn, n=4)
        b.ellipsoid(ff + Vector((0, -0.012, 0)), (0.054 * bn, 0.06 * bn, 0.054))                 # fetlock
        b.limb(ff, fh + Vector((0, 0, 0.05)), 0.043 * bn, 0.05 * bn, n=3)                       # pastern
        st, hk, hf, hh = j[f"stifle_{s}"], j[f"hock_{s}"], j[f"hfet_{s}"], j[f"hhoof_{s}"]
        b.limb(st + Vector((0, -0.08, -0.03)), hk + Vector((0, 0.03, 0.07)), 0.11 * bn, 0.06 * bn, n=5)  # gaskin
        b.ellipsoid(hk + Vector((0, -0.012, 0)), (0.055 * bn, 0.085 * bn, 0.07))                # hock
        b.limb(hk, hf, 0.046 * bn, 0.044 * bn, n=4)
        b.limb(hk + Vector((0, -0.05, -0.05)), hf + Vector((0, -0.035, 0.04)), 0.028 * bn, 0.028 * bn, n=4)
        b.ellipsoid(hf + Vector((0, -0.012, 0)), (0.054 * bn, 0.06 * bn, 0.054))
        b.limb(hf, hh + Vector((0, 0, 0.05)), 0.043 * bn, 0.05 * bn, n=3)

    # tail dock
    b.limb(j["tail0"] + Vector((0, 0.08, -0.01)), j["tail2"], 0.07, 0.042, n=4)
    return b.to_mesh(voxel=0.01, smooth_iters=3, target_faces=28000)


# ----------------------------------------------------------------------------------------
# Hooves, eyes, ears
# ----------------------------------------------------------------------------------------
def ring_mesh(mb, rings, color, mat, cap_bottom=True, cap_top=False, weights=None):
    """rings: list of lists of points (same count). Builds a tube; optional caps."""
    n = len(rings[0])
    ids = [[mb.vert(pt, color, mat, weights=weights) for pt in ring] for ring in rings]
    for r in range(len(rings) - 1):
        for i in range(n):
            a, b_ = ids[r][i], ids[r][(i + 1) % n]
            c, d = ids[r + 1][(i + 1) % n], ids[r + 1][i]
            mb.face(a, b_, c, d)
    if cap_bottom:
        mb.face(*reversed(ids[0]))
    if cap_top:
        mb.face(*ids[-1])
    return ids


def hoof(mb, base, size, color, weights):
    rings = []
    for k, (z, r, fwd) in enumerate(((0.0, 1.0, 0.012), (0.012, 1.02, 0.01), (0.06, 0.86, -0.004),
                                     (0.095, 0.76, -0.016))):
        ring = []
        for i in range(18):
            a = i / 18 * 2 * math.pi
            x = math.cos(a) * 0.066 * r * size
            f = math.sin(a) * 0.072 * r * size
            if f < 0:
                f *= 0.8  # flatter heel
            ring.append(base + Vector((x, f + fwd * size, z * size)))
        rings.append(ring)
    ring_mesh(mb, rings, color, MAT_HOOF, cap_bottom=True, cap_top=True, weights=weights)


def eye(mb, center, radius, out_dir, weights):
    # A slightly flattened sphere; the iris colour is darkest at the front.
    rings, n_r, n_s = [], 7, 14
    axis = out_dir.normalized()
    t1 = axis.cross(Vector((0, 0, 1))).normalized()
    t2 = axis.cross(t1).normalized()
    pts = []
    for r in range(1, n_r):
        th = r / n_r * math.pi
        ring = []
        for s in range(n_s):
            ph = s / n_s * 2 * math.pi
            d = axis * math.cos(th) + (t1 * math.cos(ph) * 1.15 + t2 * math.sin(ph) * 0.9) * math.sin(th)
            ring.append(center + d * radius)
        rings.append(ring)
    ids = []
    for ring_i, ring in enumerate(rings):
        row = []
        for pt in ring:
            front = (pt - center).normalized().dot(axis)
            c = mix(srgb("#3a2116"), srgb("#050403"), smoothstep(0.2, 0.9, front))
            row.append(mb.vert(pt, c, MAT_EYE, weights=weights))
        ids.append(row)
    top = mb.vert(center + axis * radius, srgb("#030202"), MAT_EYE, weights=weights)
    bot = mb.vert(center - axis * radius, srgb("#2a1a12"), MAT_EYE, weights=weights)
    for r in range(len(ids) - 1):
        for i in range(n_s):
            mb.face(ids[r][i], ids[r][(i + 1) % n_s], ids[r + 1][(i + 1) % n_s], ids[r + 1][i])
    for i in range(n_s):
        mb.face(top, ids[0][(i + 1) % n_s], ids[0][i])
        mb.face(bot, ids[-1][i], ids[-1][(i + 1) % n_s])


def ear(mb, base, side, length, curl, coat, inner, tip_color, weights):
    """A cupped leaf: rings that taper to a point, open toward the front."""
    rings = []
    segs = 7
    up = Vector((0.18 * side, 0.12, 1.0)).normalized()
    for k in range(segs + 1):
        t = k / segs
        # lyre-shaped Marwari ears curl inward at the tip
        bend = Vector((-side * curl * 0.10 * t ** 2.2, 0.015 * t, 0))
        c = base + up * length * t + bend * length * 5
        w = 0.042 * (1 - t ** 1.6) * (1 + 0.25 * math.sin(t * math.pi)) + 0.002
        d = 0.022 * (1 - t ** 1.4) + 0.001
        ring = []
        for i in range(10):
            a = i / 10 * 2 * math.pi
            x = math.cos(a) * w
            f = math.sin(a) * d
            if f > 0:
                f *= 0.25  # the open, cupped front
            ring.append(c + Vector((x, f, 0)))
        rings.append(ring)
    ids = []
    for k, ring in enumerate(rings):
        row = []
        for i, pt in enumerate(ring):
            front = math.sin(i / 10 * 2 * math.pi) > 0.3
            t = k / segs
            col = inner if front and t < 0.8 else coat
            col = mix(col, tip_color, smoothstep(0.55, 1.0, t))
            row.append(mb.vert(pt, col, MAT_COAT, weights=weights))
        ids.append(row)
    for r in range(len(ids) - 1):
        for i in range(10):
            mb.face(ids[r][i], ids[r][(i + 1) % 10], ids[r + 1][(i + 1) % 10], ids[r + 1][i])
    mb.face(*ids[-1])


# ----------------------------------------------------------------------------------------
# Hair
# ----------------------------------------------------------------------------------------
def hair(p, j, body_obj, rng):
    bvh = bvh_of(body_obj)
    mb = MeshBuilder()
    mane_c = srgb(p["mane"])
    tail_c = srgb(p["tail"] or p["mane"])
    n0, pl = j["neck0"], j["poll"]
    nd = (pl - n0).normalized()
    up = Vector((0, -nd.z, nd.y))
    side = Vector((-1, 0, 0))  # the mane falls to the right (-x)

    def var(c, amount=0.12):
        k = 1.0 + (rng.random() - 0.5) * 2 * amount
        return c * k

    # mane: roots along the crest from poll to withers
    count = int(420 * p["mane_density"])
    for i in range(count):
        t = rng.random()
        axis_pt = n0 + (pl - n0) * t + Vector((0, -0.12 * (1 - t) ** 2, -0.02))
        origin = axis_pt + up * 0.6 + Vector(((rng.random() - 0.5) * 0.04, 0, 0))
        root, nrm = bvh.ray_cast(origin, -up)[:2]
        if root is None:
            continue
        root = root - nrm * 0.006
        profile = 0.55 + 0.45 * math.sin(min(1.0, t * 1.1 + 0.05) * math.pi * 0.85)
        length = 0.36 * p["mane_len"] * profile * (0.75 + 0.5 * rng.random()) * p["scale"] ** -0.2
        fall = (up * 0.45 + side * (1.0 + 0.3 * rng.random()) + nd * 0.08).normalized()
        pts = grow_strand(bvh, root, fall, length, 10, gravity=1.0, rng=rng, stiffness=0.66,
                          clearance=0.012 + 0.02 * rng.random(), wave=p["wave"] * 0.6)
        c = var(mane_c)
        add_ribbon(mb, pts, 0.022, 0.006, c * 0.8, c * 1.12, nrm)

    # forelock over the forehead
    hd = (j["muzzle"] - pl).normalized()
    hup = Vector((0, -hd.z, hd.y))
    for i in range(int(45 * p["forelock"])):
        root = pl + Vector(((rng.random() - 0.5) * 0.07, -0.02 + rng.random() * 0.04, 0.0))
        hit, nrm = bvh.ray_cast(root + Vector((0, 0.05, 0.25)), Vector((0, -0.2, -1)))[:2]
        if hit is None:
            continue
        length = 0.16 * p["forelock"] ** 0.7 * (0.7 + 0.6 * rng.random()) * p["mane_len"] ** 0.5
        pts = grow_strand(bvh, hit, (hd + hup * 0.6).normalized(), length, 7, gravity=0.5, rng=rng,
                          stiffness=0.75, clearance=0.008, wave=p["wave"] * 0.4)
        c = var(mane_c)
        add_ribbon(mb, pts, 0.016, 0.005, c * 0.85, c * 1.1, nrm)

    # tail: strands from the dock, falling with a little spread
    tcount = int(420 * p["tail_density"])
    t0, t2 = j["tail0"], j["tail2"]
    for i in range(tcount):
        t = rng.random() ** 0.7
        c0 = t0 + (t2 - t0) * t
        a = rng.random() * 2 * math.pi
        rootdir = Vector((math.cos(a), 0.15, math.sin(a))).normalized()
        hit = bvh.ray_cast(c0 + rootdir * 0.2, -rootdir)[0]
        if hit is None:
            hit = c0
        length = (0.85 + 0.2 * p["tail_high"]) * p["tail_len"] * (0.8 + 0.35 * rng.random()) * (1.0 - 0.25 * t)
        length = min(length, hit.z - 0.08)
        start = (Vector((0, -0.6 + 0.4 * p["tail_high"], -0.2 + 0.5 * p["tail_high"])) + rootdir * 0.3).normalized()
        pts = grow_strand(bvh, hit, start, length, 12, gravity=1.0, rng=rng, stiffness=0.62,
                          clearance=0.012, wave=0.15 + p["wave"] * 0.5)
        c = var(tail_c)
        add_ribbon(mb, pts, 0.024, 0.008, c * 0.85, c * 1.1, Vector((0, -1, 0)))

    # feathering: long hair from the back of the cannons over the hooves
    if p["feather"] > 0:
        fc = srgb(p["feather_color"] or p["mane"])
        for s in ("L", "R"):
            for top, bot in ((j[f"knee_{s}"], j[f"ffet_{s}"]), (j[f"hock_{s}"], j[f"hfet_{s}"])):
                for i in range(int(70 * p["feather"])):
                    t = 0.35 + 0.65 * rng.random()
                    c0 = top + (bot - top) * t
                    a = rng.random() * 2 * math.pi
                    d = Vector((math.cos(a), math.sin(a) * 0.6 - 0.4, 0)).normalized()
                    hit = bvh.ray_cast(c0 + d * 0.15, -d)[0]
                    if hit is None:
                        continue
                    length = min(hit.z - 0.01, 0.16 * p["feather"] * (0.7 + 0.6 * rng.random()) + 0.04)
                    pts = grow_strand(bvh, hit, (d + Vector((0, 0, -0.6))).normalized(), length, 6, gravity=0.8,
                                      rng=rng, stiffness=0.6, clearance=0.012, wave=0.3)
                    c = var(fc)
                    add_ribbon(mb, pts, 0.02, 0.008, c * 0.9, c * 1.08, d)
    return mb


# ----------------------------------------------------------------------------------------
# Coat painting
# ----------------------------------------------------------------------------------------
def coat_color(p, j, pos, nrm, dominant):
    base = srgb(p["coat"])
    c = base.copy()
    z = pos.z
    side_shade = 1.0 + 0.06 * nrm.z  # sun-bleached topline, slightly darker belly
    c *= side_shade
    if p["belly"]:
        c = mix(c, srgb(p["belly"]), smoothstep(0.1, -0.6, nrm.z))
    # fine coat variation
    c *= 1.0 + 0.06 * fbm(pos * 14.0, 3)

    pat = p["pattern"]
    pc = srgb(p["pattern_color"])
    if pat == "dapple":
        # dark legs and head shading, light rings on the body (dapple grey)
        dist = noise.voronoi(pos * 9.0)[0][0]
        ring = smoothstep(0.25, 0.6, dist)
        c = mix(c, pc, 0.35 * ring * smoothstep(0.75, 1.1, z))
        c = mix(c, pc * 0.85, smoothstep(0.75, 0.25, z))
    elif pat == "blanket":
        # appaloosa: white blanket over the hindquarters with dark oval spots
        f = pos.y - j["root"].y
        n = fbm(pos * 3.0, 3) * 0.12
        blanket = smoothstep(0.15, -0.05, f + n) * smoothstep(j["root"].z - 0.35, j["root"].z - 0.15, z)
        spot_n = noise.voronoi(Vector((pos.x * 9, pos.y * 7, pos.z * 9)))[0][0]
        spot = 1.0 - smoothstep(0.25, 0.33, spot_n)
        coat_spots = 1.0 - smoothstep(0.12, 0.18, spot_n)
        c = mix(c, pc, blanket)
        c = mix(c, base * 0.7, spot * blanket)
        c = mix(c, pc * 0.9, coat_spots * (1 - blanket) * 0.6)
    elif pat == "tobiano":
        n = fbm(pos * 2.2 + Vector((3.1, 0.7, 1.3)), 4)
        white = smoothstep(0.02, 0.08, n + 0.05 * math.sin(pos.y * 4.0))
        if dominant.startswith(("neck", "head", "ear")):
            white *= 0.15
        c = mix(c, pc, white)

    # dun dorsal stripe
    if p["dorsal"]:
        stripe = smoothstep(0.05, 0.015, abs(pos.x)) * smoothstep(-0.3, 0.7, nrm.z)
        stripe *= smoothstep(j["root"].z - 0.1, j["root"].z, z)
        c = mix(c, srgb(p["dorsal"]), stripe * 0.85)

    # points: dark lower legs
    if p["points"]:
        ph = p["points_height"] * p["leg"] + 0.04 * fbm(pos * 9.0, 2)
        if dominant[:4] in ("farm", "fcan", "fpas", "shin", "hcan", "hpas", "uarm"):
            c = mix(c, srgb(p["points"]), smoothstep(ph + 0.06, ph - 0.04, z))
    # socks
    legs = {"L": (0, 2), "R": (1, 3)}
    for s, (fi, hi) in legs.items():
        if dominant in (f"fcan_{s}", f"fpas_{s}", f"farm_{s}"):
            h = p["socks"][fi]
        elif dominant in (f"hcan_{s}", f"hpas_{s}", f"shin_{s}"):
            h = p["socks"][hi]
        else:
            continue
        if h > 0:
            edge = h * p["leg"] + 0.025 * noise.noise(pos * 40.0)
            c = mix(c, srgb("#f3efe7"), smoothstep(edge + 0.015, edge - 0.015, z))
    # face markings and muzzle
    if dominant == "head":
        pl, m = j["poll"], j["muzzle"]
        hd = (m - pl).normalized()
        s = (pos - pl).dot(hd) / (m - pl).length
        front = nrm.dot(Vector((0, -hd.z, hd.y)))  # facing the forehead side
        lateral = abs(pos.x)
        mark = 0.0
        face = p["face"]
        if face == "star":
            mark = smoothstep(0.035, 0.02, math.hypot(lateral, (s - 0.28) * 0.6)) * smoothstep(0.2, 0.6, front)
        elif face in ("blaze", "blaze_wide"):
            w = (0.022 + 0.012 * s) * (1.8 if face == "blaze_wide" else 1.0)
            mark = smoothstep(w + 0.006, w - 0.006, lateral) * smoothstep(0.15, 0.22, s) * smoothstep(0.1, 0.5, front)
        elif face == "snip":
            mark = smoothstep(0.022, 0.01, math.hypot(lateral, (s - 0.83) * 0.5)) * smoothstep(0.1, 0.5, front)
        c = mix(c, srgb("#f5f1ea"), mark)
        c = mix(c, srgb(p["muzzle"]), smoothstep(0.80, 0.93, s) * (1 - mark * 0.6))
    if dominant.startswith("ear"):
        pass
    return c


def dominant_bone(wd):
    return max(wd.items(), key=lambda kv: kv[1])[0] if wd else "root"


def candidates_for(j):
    legs_front = {s: [f"scap_{s}", f"uarm_{s}", f"farm_{s}", f"fcan_{s}", f"fpas_{s}"] for s in ("L", "R")}
    legs_hind = {s: [f"thigh_{s}", f"shin_{s}", f"hcan_{s}", f"hpas_{s}"] for s in ("L", "R")}
    root = j["root"]
    belly = root.z - 0.42

    def fn(p):
        s = "L" if p.x >= 0 else "R"
        names = ["root", "spine_r", "spine_f", "neck1", "neck2", "head", "tail1", "tail2", "tail3", "tail4"]
        if p.z < belly + 0.25:
            if p.y > root.y:
                names += legs_front[s]
                if abs(p.x) < 0.04 and p.z < belly:
                    names += legs_front["R" if s == "L" else "L"]
            else:
                names += legs_hind[s]
        else:
            if p.y > root.y + 0.25:
                names += legs_front[s][:2]
            elif p.y < root.y - 0.2:
                names += legs_hind[s][:1]
        if p.z < belly - 0.1:  # well below the belly only legs move the skin
            names = [n for n in names if n not in ("root", "spine_r", "spine_f", "neck1", "neck2", "head") or
                     False]
        return names

    return fn


# ----------------------------------------------------------------------------------------
def build_horse(breed, out_dir):
    reset_scene()
    p = params(breed)
    rng = random.Random(hash(breed) & 0xFFFF)
    j = skeleton(p)
    rig = make_rig(j)
    body = sculpt(p, j)
    cand = candidates_for(j)

    # weights + coat for the body
    pos = mesh_positions(body)
    nrm = mesh_normals(body)
    wts = compute_weights(pos, rig, cand, power=6.0)
    colors, uvs = [], []
    for i in range(len(pos)):
        dom = dominant_bone(wts[i])
        colors.append(coat_color(p, j, pos[i], nrm[i], dom))
        hm = j["muzzle"]
        is_skin = dom == "head" and (pos[i] - hm).length < 0.09
        uvs.append((MAT_SKIN if is_skin else MAT_COAT, 0.0))
    set_vertex_data(body, colors, uvs)
    apply_weights(body, wts)

    # hair
    hb = hair(p, j, body, rng)
    hair_obj = hb.build("hair")
    hpos = [Vector(v) for v in hb.verts]
    # Hair follows the bone nearest its root; compute per vertex with restricted candidates.
    mane_bones = ["neck1", "neck2", "head", "spine_f"]
    tail_bones = ["tail1", "tail2", "tail3", "tail4"]

    def hair_cand(q):
        if q.y < j["root"].y - 0.5 and q.z > 0.25 and abs(q.x) < 0.3:
            return tail_bones + ["spine_r"]
        if q.y > j["root"].y + 0.45 and q.z > j["root"].z - 0.2:
            return mane_bones
        return cand(q)
    apply_weights(hair_obj, compute_weights(hpos, rig, hair_cand, power=4.0))

    # hooves, eyes, ears
    xb = MeshBuilder()
    for s in ("L", "R"):
        for key, bone in ((f"fhoof_{s}", f"fpas_{s}"), (f"hhoof_{s}", f"hpas_{s}")):
            base = Vector((j[key].x, j[key].y, 0.0))
            sock = p["socks"][("L", "R").index(s) + (0 if key[0] == "f" else 2)] > 0
            col = srgb("#8c7f6e") if sock and p["hoof"] == BASE["hoof"] else srgb(p["hoof"])
            hoof(xb, base, p["bone"] ** 0.6, col, {bone: 1.0})
    bvh = bvh_of(body)
    pl, m = j["poll"], j["muzzle"]
    hd = (m - pl).normalized()
    hup = Vector((0, -hd.z, hd.y))
    for sx in (1, -1):
        target = pl + hd * 0.16 + hup * 0.045
        hit = bvh.ray_cast(target + Vector((0.3 * sx, 0, 0)), Vector((-sx, 0, 0)))[0] or target
        out = Vector((sx, 0.25, 0.1)).normalized()
        eye(xb, hit - out * 0.012, 0.026, out, {"head": 1.0})
    coat = srgb(p["coat"]) if p["pattern"] != "dapple" else srgb(p["pattern_color"])
    tip = srgb(p["points"]) if p["points"] else coat * 0.6
    for s, sx in (("L", 1), ("R", -1)):
        base = pl + Vector((0.058 * sx * p["head_width"], -0.01, 0.0))
        hit = bvh.ray_cast(base + Vector((0, 0, 0.3)), Vector((0, 0, -1)))[0] or base
        ear(xb, hit - Vector((0, 0, 0.015)), sx, 0.16 * p["ear_len"], p["ear_curl"], coat * 0.95,
            srgb("#2a201c"), tip, {f"ear_{s}": 1.0})
    extra = xb.build("extras", recalc_normals=True)
    ew = []
    for h in xb.weights_hint:
        ew.append(h)
    apply_weights(extra, ew)

    horse = join([body, hair_obj, extra], f"horse_{breed}")
    # overall scale (Shetland, Clydesdale...) baked into mesh and skeleton
    sc = p["scale"]
    if sc != 1.0:
        for v in horse.data.vertices:
            v.co *= sc
        for name in rig.order:
            h, t, par = rig.bones[name]
            rig.bones[name] = (h * sc, t * sc, par)
    arm = rig.build("rig")
    bind_and_export(horse, arm, os.path.join(out_dir, f"horse_{breed}.glb"))
    return horse, arm


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = argv[0] if argv else "assets/models"
    breeds = argv[1:] or BREED_ORDER
    for b in breeds:
        build_horse(b, out_dir)


if __name__ == "__main__":
    main()
