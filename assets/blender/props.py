"""Scenery for Ashwa: trees (three LODs each), rocks, water plants, buildings, ruins and
village clutter. Every model is built procedurally from primitives in creature space
(x = left, f = forward, z = up; see lib.py) with per-vertex colour and a material id.

UV.y carries a per-vertex parameter whose meaning depends on the material:
  * foliage / reeds / flags: wind sway weight (0 = rigid, 1 = free tip)
  * glow (windows, embers):  emissive strength / 8

Usage:
  blender -b --python assets/blender/props.py -- <out_dir> [names...]
"""

import math
import os
import random
import sys

import bpy
from mathutils import Matrix, Vector, noise

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import MeshBuilder, export_static, mix, reset_scene, smoothstep, srgb  # noqa: E402

MAT_SKIN, MAT_CLOTH = 4, 6
MAT_LEAF, MAT_BARK, MAT_STONE, MAT_WOOD, MAT_GLOW, MAT_METAL, MAT_PETAL, MAT_ROUGH = 8, 9, 10, 11, 12, 13, 14, 15


# ----------------------------------------------------------------------------------------
# primitives (all append to a MeshBuilder)

def frame_from(axis):
    """Two unit vectors perpendicular to `axis`."""
    axis = axis.normalized()
    up = Vector((0, 0, 1)) if abs(axis.z) < 0.9 else Vector((1, 0, 0))
    a = axis.cross(up).normalized()
    b = axis.cross(a).normalized()
    return a, b


def tube(mb, pts, radii, sides, color_fn, mat, sway_fn=lambda p: 0.0, cap=True, wobble=0.0, seed=0):
    """Generalised cylinder through `pts` with per-point radius. color_fn(p, n, t) -> rgb."""
    rings = []
    n = len(pts)
    for i, (p, r) in enumerate(zip(pts, radii)):
        p = Vector(p)
        d = (Vector(pts[min(i + 1, n - 1)]) - Vector(pts[max(i - 1, 0)])).normalized()
        a, b = frame_from(d)
        ring = []
        for k in range(sides):
            ang = 2.0 * math.pi * k / sides
            nrm = a * math.cos(ang) + b * math.sin(ang)
            rr = r * (1.0 + wobble * noise.noise(p * 3.0 + nrm * 1.7 + Vector((seed, 0, 0))))
            q = p + nrm * rr
            t = i / max(n - 1, 1)
            ring.append(mb.vert(q, color_fn(q, nrm, t), mat, sway_fn(q)))
        rings.append(ring)
    for i in range(n - 1):
        for k in range(sides):
            a0, a1 = rings[i][k], rings[i][(k + 1) % sides]
            b0, b1 = rings[i + 1][k], rings[i + 1][(k + 1) % sides]
            mb.face(a0, a1, b1, b0)
    if cap:
        for ring, end in ((rings[0], 0), (rings[-1], n - 1)):
            p = Vector(pts[end])
            c = mb.vert(p, color_fn(p, Vector((0, 0, 1)), end / max(n - 1, 1)), mat, sway_fn(p))
            for k in range(sides):
                if end == 0:
                    mb.face(c, ring[(k + 1) % sides], ring[k])
                else:
                    mb.face(c, ring[k], ring[(k + 1) % sides])
    return rings


def cylinder(mb, base, height, radius, sides, color, mat, top_radius=None, v=0.0, axis=None):
    axis = Vector(axis) if axis else Vector((0, 0, 1))
    top = Vector(base) + axis.normalized() * height
    tube(mb, [base, top], [radius, radius if top_radius is None else top_radius], sides,
         lambda p, n, t: color, mat, lambda p: v)


def box(mb, center, size, color, mat, rot=0.0, v=0.0, color_fn=None, tilt=None):
    """Axis-aligned box rotated by `rot` about z (and optionally `tilt` Matrix)."""
    c = Vector(center)
    hx, hy, hz = size[0] / 2, size[1] / 2, size[2] / 2
    R = Matrix.Rotation(rot, 3, "Z")
    if tilt is not None:
        R = R @ tilt
    # 6 faces with their own vertices so normals stay sharp
    faces = [((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, -1, 0), (0, 0, 1)),
             ((0, 1, 0), (-1, 0, 0), (0, 0, 1)), ((0, -1, 0), (1, 0, 0), (0, 0, 1)),
             ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0))]
    h = Vector((hx, hy, hz))
    for nrm, u, w in faces:
        nrm, u, w = Vector(nrm), Vector(u), Vector(w)
        idx = []
        for su, sw in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            local = Vector((nrm.x * h.x + u.x * su * h.x + w.x * sw * h.x,
                            nrm.y * h.y + u.y * su * h.y + w.y * sw * h.y,
                            nrm.z * h.z + u.z * su * h.z + w.z * sw * h.z))
            p = c + R @ local
            col = color_fn(p, R @ nrm) if color_fn else color
            idx.append(mb.vert(p, col, mat, v, normal=None))
        mb.face(*idx)


def icosphere_points(subdiv):
    """Unit icosphere (vertices, triangles)."""
    t = (1.0 + math.sqrt(5.0)) / 2.0
    verts = [Vector(v).normalized() for v in [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t),
                                               (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    tris = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
            (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7),
            (9, 8, 1)]
    for _ in range(subdiv):
        cache = {}

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in cache:
                verts.append(((verts[a] + verts[b]) / 2).normalized())
                cache[key] = len(verts) - 1
            return cache[key]
        new = []
        for a, b, c in tris:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            new += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        tris = new
    return verts, tris


def blob(mb, center, radii, subdiv, color_fn, mat, displace=0.0, freq=1.0, seed=0, flat_bottom=None, sway_fn=None,
         smooth_normals=True):
    """Displaced ellipsoid. color_fn(p, n) -> rgb, n is the outward direction."""
    verts, tris = icosphere_points(subdiv)
    c = Vector(center)
    r = Vector(radii)
    off = Vector((seed * 7.1, seed * 3.3, seed * 1.7))
    idx = []
    for v in verts:
        d = 1.0 + displace * noise.noise(v * freq + off) + 0.5 * displace * noise.noise(v * freq * 2.3 + off)
        p = c + Vector((v.x * r.x, v.y * r.y, v.z * r.z)) * d
        if flat_bottom is not None and p.z < flat_bottom:
            p.z = flat_bottom - 0.02 * (flat_bottom - p.z)
        n = Vector((v.x / r.x, v.y / r.y, v.z / r.z)).normalized()
        idx.append(mb.vert(p, color_fn(p, n), mat, sway_fn(p) if sway_fn else 0.0,
                           normal=None if smooth_normals else None))
    for a, b, cc in tris:
        mb.face(idx[a], idx[b], idx[cc])


def leaf_cluster(mb, rng, center, radii, count, size, palette, sway_fn, shape="leaf", normal_bias=0.75,
                 droop=0.0, elong=1.0):
    """Small leaf cards scattered through an ellipsoid. Normals point out of the cluster
    (blended with the card normal) so the canopy shades like a soft volume."""
    c = Vector(center)
    r = Vector(radii)
    for _ in range(count):
        # bias toward the surface of the ellipsoid
        while True:
            d = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
            if d.length <= 1.0:
                break
        d = d.normalized() * (rng.random() ** 0.35)
        p = c + Vector((d.x * r.x, d.y * r.y, d.z * r.z))
        out = Vector((d.x / r.x, d.y / r.y, d.z / r.z))
        out = out.normalized() if out.length > 1e-4 else Vector((0, 0, 1))
        # random card orientation
        a = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.3, 0.3) - droop)).normalized()
        b = a.cross(out).normalized()
        if b.length < 0.1:
            b = a.cross(Vector((0, 0, 1))).normalized()
        s = size * rng.uniform(0.7, 1.3)
        depth = 0.5 + 0.5 * d.length  # interior leaves are darker
        base_col = palette[rng.randrange(len(palette))]
        col = base_col * (0.55 + 0.45 * depth) * rng.uniform(0.85, 1.15)
        nrm = (out * normal_bias + a.cross(b).normalized() * (1 - normal_bias)).normalized()
        sw = sway_fn(p)
        if shape == "clump":
            # a jagged fan of leaves: centre + 7 rim points
            centre = mb.vert(p, col * 0.85, MAT_LEAF, sw, normal=nrm)
            rim = []
            for k in range(7):
                ang = 2.0 * math.pi * k / 7 + rng.uniform(-0.2, 0.2)
                rr = s * (0.5 if k % 2 == 0 else 0.33) * rng.uniform(0.8, 1.2)
                q = p + (a * math.cos(ang) + b * math.sin(ang)) * rr
                q.z -= droop * rr * 0.4
                rim.append(mb.vert(q, col * rng.uniform(0.95, 1.12), MAT_LEAF, sw, normal=nrm))
            for k in range(7):
                mb.face(centre, rim[k], rim[(k + 1) % 7])
            continue
        if shape == "needle":
            pts = [p - a * s * 0.5 * elong, p + b * s * 0.08, p + a * s * 0.5 * elong, p - b * s * 0.08]
        else:
            pts = [p - a * s * 0.5 * elong, p + b * s * 0.32, p + a * s * 0.5 * elong, p - b * s * 0.32]
        ids = [mb.vert(q, col, MAT_LEAF, sw, normal=nrm) for q in pts]
        mb.face(*ids)


def bark_color(base, dark, seed=0.0):
    def fn(p, n, t):
        k = 0.5 + 0.5 * noise.noise(Vector((p.x * 6.0, p.y * 6.0, p.z * 1.2 + seed)))
        return mix(dark, base, k)
    return fn


# ----------------------------------------------------------------------------------------
# trees

def grow_branches(rng, start, direction, length, radius, depth, out, spread=0.7, up_bias=0.25, children=(2, 3),
                  shrink=0.68, segs=5, gnarl=0.25):
    """Recursive branch skeleton. Appends (points, radii, depth) to `out`; returns tips."""
    pts, rads = [Vector(start)], [radius]
    d = Vector(direction).normalized()
    p = Vector(start)
    for i in range(1, segs + 1):
        d = (d + Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.5, 0.8))) * gnarl * 0.35 +
             Vector((0, 0, up_bias * 0.2))).normalized()
        p = p + d * (length / segs)
        pts.append(p.copy())
        rads.append(radius * (1.0 - 0.55 * i / segs))
    out.append((pts, rads, depth))
    if depth == 0:
        return [(p, d)]
    tips = []
    n = rng.randint(*children)
    for k in range(n):
        at = rng.uniform(0.55, 1.0)
        idx = min(int(at * segs), segs)
        base = pts[idx]
        ang = 2.0 * math.pi * (k / n) + rng.uniform(-0.6, 0.6)
        a, b = frame_from(d)
        nd = (d * (1.0 - spread) + (a * math.cos(ang) + b * math.sin(ang)) * spread).normalized()
        tips += grow_branches(rng, base, nd, length * shrink * rng.uniform(0.85, 1.1), rads[idx] * 0.75, depth - 1, out,
                              spread, up_bias, children, shrink, max(3, segs - 1), gnarl)
    return tips


def tree_lods(name, build_fn, out_dir):
    """build_fn(mb, lod) for lod 0..2 -> exports name, name_lod1, name_lod2."""
    for lod in range(3):
        reset_scene()
        mb = MeshBuilder()
        build_fn(mb, lod)
        obj = mb.build(name if lod == 0 else f"{name}_lod{lod}")
        suffix = "" if lod == 0 else f"_lod{lod}"
        export_static([obj], os.path.join(out_dir, f"{name}{suffix}.glb"))


def broadleaf(mb, lod, seed, height, trunk_r, crown, leaf_palette, bark, bark_dark, children=(2, 3), depth=3,
              leaves_per_tip=60, leaf_size=0.32, cluster_r=1.3, spread=0.65, up_bias=0.3, fruit=None,
              white_bark=False):
    rng = random.Random(seed)
    top = height

    def sway(p):
        return max(0.0, min(1.0, (max(p.z, 0.0) / top) ** 1.4 + 0.15 * math.hypot(p.x, p.y) / max(crown, 1)))

    trunk_len = height * 0.38
    branches = []
    tips = grow_branches(rng, (0, 0, 0), (0, 0, 1), trunk_len, trunk_r, 0, branches, segs=6, gnarl=0.12)
    _, trunk_dir = tips[0]
    trunk_top = branches[0][0][-1]
    # limbs from the top of the trunk
    limbs = []
    n_limbs = rng.randint(3, 5)
    for k in range(n_limbs):
        ang = 2 * math.pi * k / n_limbs + rng.uniform(-0.4, 0.4)
        dirn = Vector((math.cos(ang) * spread, math.sin(ang) * spread, 1.0 - spread * 0.5)).normalized()
        start = branches[0][0][rng.randint(4, 6)]
        limbs += grow_branches(rng, start, dirn, (height - trunk_len) * 0.55, trunk_r * 0.62, depth - 1 if lod == 0 else 1,
                               branches, spread=spread, up_bias=up_bias, children=children, shrink=0.66,
                               segs=5 if lod == 0 else 3)
    bark_fn = bark_color(bark, bark_dark, seed)
    if white_bark:
        def bark_fn(p, n, t, _b=bark, _d=bark_dark):
            k = noise.noise(Vector((p.x * 3.0, p.y * 3.0, p.z * 9.0 + seed)))
            return _d if k > 0.35 else _b * (0.9 + 0.1 * noise.noise(p * 5.0))
    min_r = {0: 0.012, 1: 0.05, 2: 0.12}[lod]
    sides = {0: 7, 1: 5, 2: 4}[lod]
    for pts, rads, dep in branches:
        if rads[0] < min_r:
            continue
        rr = [max(r, min_r * 0.7) for r in rads]
        # root flare on the trunk
        if pts[0].z == 0.0:
            rr[0] *= 1.45
        tube(mb, pts, rr, sides if rads[0] > 0.08 else max(4, sides - 2), bark_fn, MAT_BARK, sway, cap=False,
             wobble=0.08 if lod == 0 else 0.0, seed=seed)
    # foliage
    if lod == 0:
        for p, d in limbs:
            c = p + d * 0.4 + Vector((0, 0, 0.2))
            leaf_cluster(mb, rng, c, (cluster_r * rng.uniform(0.9, 1.25), cluster_r * rng.uniform(0.9, 1.25),
                                       cluster_r * rng.uniform(0.6, 0.85)),
                         leaves_per_tip, leaf_size, leaf_palette, sway, shape="clump")
        # a few fill clusters inside the crown so it reads as one mass
        centre = Vector((0, 0, height * 0.68))
        for _ in range(6):
            c = centre + Vector((rng.uniform(-1, 1) * crown * 0.4, rng.uniform(-1, 1) * crown * 0.4, rng.uniform(-0.5, 1.0)))
            leaf_cluster(mb, rng, c, (crown * 0.5, crown * 0.5, crown * 0.34), leaves_per_tip, leaf_size, leaf_palette,
                         sway, shape="clump")
    else:
        # far LODs: fewer, larger clumps keep the same silhouette and colouring
        tips_used = limbs if lod == 1 else limbs[::max(1, len(limbs) // 8)]
        count = 9 if lod == 1 else 7
        size = leaf_size * (2.1 if lod == 1 else 3.4)
        grow = 1.0 if lod == 1 else 1.35
        for p, d in tips_used:
            c = p + d * 0.4 + Vector((0, 0, 0.2))
            leaf_cluster(mb, rng, c, (cluster_r * grow, cluster_r * grow, cluster_r * 0.75 * grow), count, size, leaf_palette,
                         sway, shape="clump")
        centre = Vector((0, 0, height * 0.68))
        for _ in range(3 if lod == 1 else 2):
            c = centre + Vector((rng.uniform(-1, 1) * crown * 0.3, rng.uniform(-1, 1) * crown * 0.3, rng.uniform(-0.3, 0.6)))
            leaf_cluster(mb, rng, c, (crown * 0.5, crown * 0.5, crown * 0.34), count * 2, size, leaf_palette, sway,
                         shape="clump")
    if fruit and lod < 2:
        for p, d in limbs:
            for _ in range(rng.randint(2, 4) if lod == 0 else 1):
                q = p + Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-0.8, 0.2))) * cluster_r * 0.9
                blob(mb, q, (0.07, 0.07, 0.07), 1, lambda pp, n: fruit * (0.8 + 0.3 * max(n.z, 0)), MAT_SKIN,
                     sway_fn=sway)


def oak(mb, lod):
    broadleaf(mb, lod, seed=11, height=11.0, trunk_r=0.42, crown=5.5,
              leaf_palette=[srgb("#35561e"), srgb("#41652a"), srgb("#4c7130"), srgb("#2b4a1a")],
              bark=srgb("#5a4a3a"), bark_dark=srgb("#2e251c"), children=(2, 3), depth=3, leaves_per_tip=60,
              leaf_size=0.85, cluster_r=1.6, spread=0.75)


def birch(mb, lod):
    broadleaf(mb, lod, seed=23, height=12.5, trunk_r=0.2, crown=3.0,
              leaf_palette=[srgb("#6a8a36"), srgb("#7d9a42"), srgb("#8ea64e"), srgb("#5c7c2e")],
              bark=srgb("#e6e2d8"), bark_dark=srgb("#24211e"), children=(2, 3), depth=3, leaves_per_tip=45,
              leaf_size=0.6, cluster_r=1.1, spread=0.45, up_bias=0.6, white_bark=True)


def apple(mb, lod):
    broadleaf(mb, lod, seed=37, height=5.5, trunk_r=0.2, crown=3.2,
              leaf_palette=[srgb("#4e7f2c"), srgb("#5f9134"), srgb("#3f6c24")],
              bark=srgb("#5e4a3b"), bark_dark=srgb("#33281f"), children=(2, 3), depth=3, leaves_per_tip=50,
              leaf_size=0.65, cluster_r=1.1, spread=0.8, fruit=srgb("#b8241a"))


def banyan(mb, lod):
    rng = random.Random(53)
    height, crown = 13.0, 12.0
    bark, dark = srgb("#6b5f52"), srgb("#3a3129")

    def sway(p):
        return max(0.0, min(1.0, max(p.z, 0.0) / height)) ** 1.6 * 0.6

    bark_fn = bark_color(bark, dark, 3.0)
    # a cluster of fused trunks
    for k in range(5 if lod == 0 else 3):
        ang = k * 1.3
        off = Vector((math.cos(ang), math.sin(ang), 0)) * 0.6
        pts = [off * 1.6 + Vector((0, 0, 0)), off + Vector((0, 0, 2.0)), off * 0.5 + Vector((0, 0, 5.0)),
               off * 0.8 + Vector((0, 0, 7.0))]
        tube(mb, pts, [0.75, 0.6, 0.5, 0.4], 8 if lod == 0 else 5, bark_fn, MAT_BARK, sway, cap=False,
             wobble=0.15 if lod == 0 else 0.0, seed=k)
    # long horizontal limbs
    tips = []
    branches = []
    for k in range(7):
        ang = 2 * math.pi * k / 7 + rng.uniform(-0.3, 0.3)
        d = Vector((math.cos(ang), math.sin(ang), 0.35)).normalized()
        tips += grow_branches(rng, (0, 0, 6.5), d, crown * 0.75, 0.35, 2 if lod == 0 else 1, branches, spread=0.5,
                              up_bias=0.0, children=(2, 2), shrink=0.6, segs=5, gnarl=0.2)
    for pts, rads, dep in branches:
        if rads[0] < (0.03 if lod == 0 else 0.1):
            continue
        tube(mb, pts, rads, 6 if lod == 0 else 4, bark_fn, MAT_BARK, sway, cap=False)
    # aerial roots hanging from the limbs (prop roots reaching the ground)
    if lod < 2:
        for pts, rads, dep in branches[:14]:
            for q in pts[3::3]:
                if q.z < 4.0:
                    continue
                n_roots = 1
                for _ in range(n_roots):
                    base = q + Vector((rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), 0))
                    reach = rng.random() < 0.3
                    end_z = 0.0 if reach else base.z * rng.uniform(0.3, 0.7)
                    kink = Vector((rng.uniform(-0.25, 0.25), rng.uniform(-0.25, 0.25), 0))
                    rp = [base, Vector((base.x, base.y, (base.z + end_z) / 2)) + kink, Vector((base.x + 0.1, base.y, end_z)) + kink * 0.5]
                    r0 = 0.1 if reach else 0.03
                    tube(mb, rp, [r0, r0 * 1.1, r0 * (1.6 if reach else 0.5)], 4, bark_fn, MAT_BARK, lambda p: 0.0,
                         cap=False)
    palette = [srgb("#2f5a1d"), srgb("#3c6a22"), srgb("#4a7a2a")]
    if lod == 0:
        for p, d in tips:
            leaf_cluster(mb, rng, p + Vector((0, 0, 0.6)), (2.4, 2.4, 1.3), 60, 1.0, palette, sway, shape="clump")
        for _ in range(10):
            c = Vector((rng.uniform(-1, 1) * crown * 0.55, rng.uniform(-1, 1) * crown * 0.55, height * 0.8))
            leaf_cluster(mb, rng, c, (3.2, 3.2, 1.5), 60, 1.0, palette, sway, shape="clump")
    else:
        for p, d in tips[::1 if lod == 1 else 2]:
            leaf_cluster(mb, rng, p + Vector((0, 0, 0.6)), (2.6, 2.6, 1.4), 8 if lod == 1 else 6, 2.4 if lod == 1 else 3.6,
                         palette, sway, shape="clump")
        for _ in range(6 if lod == 1 else 3):
            c = Vector((rng.uniform(-1, 1) * crown * 0.55, rng.uniform(-1, 1) * crown * 0.55, height * 0.8))
            leaf_cluster(mb, rng, c, (3.2, 3.2, 1.5), 10, 2.6 if lod == 1 else 3.8, palette, sway, shape="clump")


def pine(mb, lod):
    rng = random.Random(71)
    height = 16.0
    bark, dark = srgb("#5b4334"), srgb("#2c1f17")

    def sway(p):
        return max(0.0, min(1.0, max(p.z, 0.0) / height)) ** 1.5

    pts = [Vector((0, 0, z)) for z in [0.0, 2.0, 5.0, 9.0, 13.0, height]]
    tube(mb, pts, [0.36, 0.3, 0.24, 0.16, 0.08, 0.02], 7 if lod == 0 else 4, bark_color(bark, dark, 7.0), MAT_BARK, sway,
         cap=False, wobble=0.05 if lod == 0 else 0.0)
    palette = [srgb("#1f3d22"), srgb("#28492a"), srgb("#2f5531"), srgb("#1a3420")]
    tiers = 9 if lod == 0 else (6 if lod == 1 else 4)
    for i in range(tiers):
        t = i / (tiers - 1)
        z = mix(3.0, height - 0.4, t)
        reach = mix(3.0, 0.5, t ** 0.9)
        if lod == 0:
            n_br = int(mix(8, 4, t))
            for k in range(n_br):
                ang = 2 * math.pi * k / n_br + i * 0.7 + rng.uniform(-0.3, 0.3)
                d = Vector((math.cos(ang), math.sin(ang), 0.0))
                tip = Vector((0, 0, z)) + d * reach + Vector((0, 0, -0.35 * reach))
                tube(mb, [Vector((0, 0, z)), (Vector((0, 0, z)) + tip) / 2 + Vector((0, 0, 0.1)), tip], [0.05, 0.035, 0.01],
                     3, lambda p, n, tt: dark, MAT_BARK, sway, cap=False)
                # needle sprays along the branch
                for s in range(3):
                    c = Vector((0, 0, z)).lerp(tip, 0.4 + 0.3 * s) + Vector((0, 0, 0.05))
                    leaf_cluster(mb, rng, c, (reach * 0.4, reach * 0.4, 0.3), 26, 0.9, palette, sway,
                                 shape="needle", normal_bias=0.7, droop=0.3, elong=1.4)
        else:
            avg = sum(palette, Vector((0, 0, 0))) / len(palette) * 1.25
            # one skirt cone per tier; the far LOD overlaps them into a full cone
            rings = 9 if lod == 1 else 7
            reach_k = 1.0 if lod == 1 else 1.25
            top = mb.vert(Vector((0, 0, z + 1.3 * (1.0 - t * 0.5) + (1.2 if lod == 2 else 0.0))), avg * 1.1, MAT_LEAF,
                          sway(Vector((0, 0, z + 1))))
            ring = []
            for k in range(rings):
                ang = 2 * math.pi * k / rings + i
                rr = reach * reach_k * (1.0 + 0.15 * math.sin(ang * 3 + i))
                q = Vector((math.cos(ang) * rr, math.sin(ang) * rr, z - 0.5 * reach * 0.6))
                ring.append(mb.vert(q, avg * 0.8, MAT_LEAF, sway(q)))
            for k in range(rings):
                mb.face(top, ring[k], ring[(k + 1) % rings])
            bottom = mb.vert(Vector((0, 0, z - 0.2)), avg * 0.45, MAT_LEAF, sway(Vector((0, 0, z))))
            for k in range(rings):
                mb.face(bottom, ring[(k + 1) % rings], ring[k])


def bush(mb, lod):
    rng = random.Random(91)
    palette = [srgb("#3d6a24"), srgb("#4b7a2c"), srgb("#5a8833")]

    def sway(p):
        return min(1.0, p.z / 1.4) * 0.8

    for k in range(5):
        ang = k * 1.26
        c = Vector((math.cos(ang) * 0.5, math.sin(ang) * 0.5, 0.55 + 0.15 * (k % 2)))
        if lod == 0:
            leaf_cluster(mb, rng, c, (0.75, 0.75, 0.55), 45, 0.45, palette, sway, shape="clump")
        else:
            leaf_cluster(mb, rng, c, (0.75, 0.75, 0.55), 8, 1.0, palette, sway, shape="clump")
    if lod == 0:
        # small white and pink blossoms
        for _ in range(40):
            d = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(0.2, 1))).normalized()
            p = Vector((d.x * 1.1, d.y * 1.1, 0.5 + d.z * 0.65))
            col = srgb("#f2efe6") if rng.random() < 0.6 else srgb("#e48aa8")
            blob(mb, p, (0.04, 0.04, 0.03), 0, lambda q, n, _c=col: _c, MAT_PETAL, sway_fn=sway)


# ----------------------------------------------------------------------------------------
# rocks

def rock_color(p, n, seed=0.0):
    base = mix(srgb("#6f6b64"), srgb("#8a857b"), 0.5 + 0.5 * noise.noise(p * 1.7 + Vector((seed, 0, 0))))
    base *= 0.8 + 0.25 * noise.noise(p * 7.0)
    moss = smoothstep(0.45, 0.85, n.z + 0.25 * noise.noise(p * 3.0))
    lichen = smoothstep(0.55, 0.75, noise.noise(p * 4.0 + Vector((5, 1, 2))) * 0.5 + 0.5) * 0.5
    c = mix(base, srgb("#4d6328"), moss * 0.85)
    c = mix(c, srgb("#b8a55e"), lichen * (1 - moss) * 0.5)
    return c


def boulder(mb, lod):
    blob(mb, (0, 0, 0.55), (1.3, 1.0, 0.95), 3 if lod == 0 else 2, lambda p, n: rock_color(p, n, 1.0), MAT_STONE,
         displace=0.28, freq=1.2, seed=3, flat_bottom=-0.25)


def rock(mb, lod):
    blob(mb, (0, 0, 0.2), (0.6, 0.45, 0.38), 3, lambda p, n: rock_color(p, n, 2.0), MAT_STONE, displace=0.3,
         freq=1.6, seed=5, flat_bottom=-0.1)


def rock_flat(mb, lod):
    blob(mb, (0, 0, 0.05), (1.4, 1.1, 0.28), 3, lambda p, n: rock_color(p, n, 3.0), MAT_STONE, displace=0.18,
         freq=1.3, seed=9, flat_bottom=-0.1)


def standing_stone(mb, lod):
    blob(mb, (0, 0, 1.6), (0.55, 0.35, 1.9), 4, lambda p, n: rock_color(p, n, 4.0) * 0.9, MAT_STONE, displace=0.12,
         freq=1.5, seed=13, flat_bottom=-0.3)


# ----------------------------------------------------------------------------------------
# water plants

def reeds(mb, lod):
    rng = random.Random(101)
    for _ in range(46):
        x, y = rng.uniform(-1.0, 1.0), rng.uniform(-1.0, 1.0)
        h = rng.uniform(1.2, 2.2)
        lean = Vector((rng.uniform(-0.2, 0.2), rng.uniform(-0.2, 0.2), 0))
        base = Vector((x, y, -0.3))
        col = mix(srgb("#4d6b2a"), srgb("#8a8a45"), rng.random() * 0.6)
        w = 0.025
        a = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)).normalized()
        ids = []
        for s in range(5):
            t = s / 4
            p = base + Vector((0, 0, h * t)) + lean * t * t
            ww = w * (1 - 0.85 * t)
            ids.append((mb.vert(p - a * ww, col * (0.6 + 0.5 * t), MAT_LEAF, t), mb.vert(p + a * ww, col * (0.6 + 0.5 * t),
                                                                                           MAT_LEAF, t)))
        for s in range(4):
            mb.face(ids[s][0], ids[s][1], ids[s + 1][1], ids[s + 1][0])
        if rng.random() < 0.3:  # cattail
            top = base + Vector((0, 0, h * 0.85)) + lean * 0.7
            tube(mb, [top, top + Vector((0, 0, 0.22))], [0.03, 0.03], 5, lambda p, n, t: srgb("#4a3021"), MAT_ROUGH,
                 lambda p: 0.85)


def lilypad(mb, lod):
    rng = random.Random(111)
    for k in range(4):
        c = Vector((rng.uniform(-0.7, 0.7), rng.uniform(-0.7, 0.7), 0.0))
        r = rng.uniform(0.22, 0.4)
        notch = rng.uniform(0, 2 * math.pi)
        centre = mb.vert(c, srgb("#3f6d2a"), MAT_LEAF, 0.0, normal=(0, 0, 1))
        ring = []
        n = 14
        for i in range(n + 1):
            ang = notch + 0.35 + (2 * math.pi - 0.7) * i / n
            q = c + Vector((math.cos(ang), math.sin(ang), 0)) * r
            ring.append(mb.vert(q + Vector((0, 0, 0.01)), mix(srgb("#4f7d2c"), srgb("#6b8a35"), rng.random()), MAT_LEAF, 0.0,
                                normal=(0, 0, 1)))
        for i in range(n):
            mb.face(centre, ring[i], ring[i + 1])
    # a lotus flower
    c = Vector((0.1, 0.0, 0.02))
    for layer, (count, length, lift) in enumerate([(8, 0.16, 0.5), (6, 0.12, 0.9)]):
        for i in range(count):
            ang = 2 * math.pi * i / count + layer * 0.4
            d = Vector((math.cos(ang), math.sin(ang), 0))
            side = Vector((-d.y, d.x, 0))
            base = c
            tip = c + d * length * (1 - lift * 0.4) + Vector((0, 0, length * lift))
            mid = (base + tip) / 2 + Vector((0, 0, 0.02))
            col_base, col_tip = srgb("#f5e3ea"), srgb("#e0628f")
            ids = [mb.vert(base, col_base, MAT_PETAL, 0.0), mb.vert(mid + side * 0.045, mix(col_base, col_tip, 0.5), MAT_PETAL),
                   mb.vert(tip, col_tip, MAT_PETAL), mb.vert(mid - side * 0.045, mix(col_base, col_tip, 0.5), MAT_PETAL)]
            mb.face(*ids)
    blob(mb, c + Vector((0, 0, 0.04)), (0.035, 0.035, 0.025), 1, lambda p, n: srgb("#e8c547"), MAT_PETAL)


def sunflower(mb, lod):
    rng = random.Random(121)
    for k in range(3):
        base = Vector((rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4), 0.0))
        h = rng.uniform(1.6, 2.1)
        top = base + Vector((0.05, 0.1, h))

        def sway(p, _h=h):
            return min(1.0, p.z / _h)
        tube(mb, [base, base + Vector((0.02, 0.03, h * 0.5)), top], [0.025, 0.02, 0.015], 5,
             lambda p, n, t: srgb("#4f7a28"), MAT_LEAF, sway, cap=False)
        # big leaves
        for i in range(4):
            z = h * (0.3 + 0.15 * i)
            ang = i * 2.4 + k
            d = Vector((math.cos(ang), math.sin(ang), 0.2))
            side = Vector((-d.y, d.x, 0))
            p0 = base + Vector((0, 0, z))
            ids = [mb.vert(p0, srgb("#3e6b21"), MAT_LEAF, sway(p0)),
                   mb.vert(p0 + d * 0.18 + side * 0.09, srgb("#41652a"), MAT_LEAF, sway(p0)),
                   mb.vert(p0 + d * 0.35 - Vector((0, 0, 0.06)), srgb("#41652a"), MAT_LEAF, sway(p0)),
                   mb.vert(p0 + d * 0.18 - side * 0.09, srgb("#41652a"), MAT_LEAF, sway(p0))]
            mb.face(*ids)
        # flower head facing forward and a little up
        face = Vector((0, 1, 0.35)).normalized()
        a, b = frame_from(face)
        disc_c = top + face * 0.02
        centre = mb.vert(disc_c + face * 0.03, srgb("#3a2414"), MAT_ROUGH, 1.0, normal=tuple(face))
        ring = []
        n = 16
        for i in range(n):
            ang = 2 * math.pi * i / n
            q = disc_c + (a * math.cos(ang) + b * math.sin(ang)) * 0.13
            ring.append(mb.vert(q, srgb("#5a3a1c"), MAT_ROUGH, 1.0, normal=tuple(face)))
        for i in range(n):
            mb.face(centre, ring[i], ring[(i + 1) % n])
        for i in range(22):
            ang = 2 * math.pi * i / 22 + (0.07 if i % 2 else 0)
            d = a * math.cos(ang) + b * math.sin(ang)
            sd = a * math.cos(ang + math.pi / 2) + b * math.sin(ang + math.pi / 2)
            r0, r1 = 0.12, 0.25 + 0.03 * (i % 2)
            col = srgb("#f2b705") if i % 2 else srgb("#e8a400")
            ids = [mb.vert(disc_c + d * r0 + sd * 0.025, col, MAT_PETAL, 1.0, normal=tuple(face)),
                   mb.vert(disc_c + d * r1 - face * 0.03, col, MAT_PETAL, 1.0, normal=tuple(face)),
                   mb.vert(disc_c + d * r0 - sd * 0.025, col, MAT_PETAL, 1.0, normal=tuple(face))]
            mb.face(*ids)


# ----------------------------------------------------------------------------------------
# wood and village

WOOD = srgb("#7a5a3c")
WOOD_DARK = srgb("#4a3424")
PLASTER = srgb("#e3d6bd")
THATCH = srgb("#b69657")
STONE = srgb("#8f877a")
WINDOW = srgb("#ffbe6a")


def wood_fn(base):
    def fn(p, n, t=0.0):
        return base * (0.8 + 0.25 * noise.noise(Vector((p.x * 0.6, p.y * 0.6, p.z * 14.0))))
    return fn


def log(mb, lod):
    pts = [Vector((-1.6, 0, 0.3)), Vector((-0.5, 0.05, 0.32)), Vector((0.6, -0.04, 0.3)), Vector((1.6, 0.02, 0.27))]

    def col(p, n, t):
        c = bark_color(srgb("#5a4a3a"), srgb("#2e251c"))(p, n, t)
        return mix(c, srgb("#4b6a2a"), smoothstep(0.3, 0.9, n.z) * 0.8)
    tube(mb, pts, [0.3, 0.29, 0.28, 0.26], 9, col, MAT_BARK, cap=False, wobble=0.06)
    for end, r in ((pts[0], 0.3), (pts[-1], 0.26)):
        d = Vector((-1, 0, 0)) if end is pts[0] else Vector((1, 0, 0))
        a, b = frame_from(d)
        c = mb.vert(end, srgb("#c9a57a"), MAT_WOOD)
        ring = [mb.vert(end + (a * math.cos(2 * math.pi * k / 9) + b * math.sin(2 * math.pi * k / 9)) * r,
                        srgb("#9b7a55"), MAT_WOOD) for k in range(9)]
        for k in range(9):
            if end is pts[0]:
                mb.face(c, ring[(k + 1) % 9], ring[k])
            else:
                mb.face(c, ring[k], ring[(k + 1) % 9])


def plank(mb, a, b, w, h, color, rot_up=None):
    """A beam between points a and b with width w (horizontal) and height h."""
    a, b = Vector(a), Vector(b)
    d = b - a
    L = d.length
    yaw = math.atan2(d.y, d.x)
    pitch = math.atan2(d.z, math.hypot(d.x, d.y))
    tilt = Matrix.Rotation(-pitch, 3, "Y")
    box(mb, (a + b) / 2, (L, w, h), color, MAT_WOOD, rot=yaw, tilt=tilt, color_fn=lambda p, n: wood_fn(color)(p, n))


def fence(mb, lod):
    for x in (-1.5, 1.5):
        box(mb, (x, 0, 0.6), (0.14, 0.14, 1.25), WOOD_DARK, MAT_WOOD, color_fn=lambda p, n: wood_fn(WOOD_DARK)(p, n))
    for z in (0.45, 0.95):
        plank(mb, (-1.6, 0, z), (1.6, 0, z + 0.04), 0.07, 0.12, WOOD)


def gable_roof(mb, center, width, depth, height, overhang, color, mat=MAT_ROUGH, thickness=0.18):
    """A pitched roof: two slabs meeting at a ridge along x."""
    cx, cy, cz = center
    hw = width / 2 + overhang
    hd = depth / 2 + overhang
    slope = math.atan2(height, depth / 2)
    slab_len = math.hypot(height, depth / 2) + overhang * 1.2

    def rough(p, n):
        k = 0.85 + 0.25 * noise.noise(Vector((p.x * 3.0, p.y * 9.0, p.z * 9.0)))
        return color * k
    for side in (-1, 1):
        tilt = Matrix.Rotation(-side * slope, 3, "X")
        mid = Vector((cx, cy + side * (depth / 4 + overhang * 0.3), cz + height / 2 - overhang * 0.25))
        box(mb, mid, (hw * 2, slab_len, thickness), color, mat, tilt=tilt, color_fn=rough)
    # ridge beam
    box(mb, (cx, cy, cz + height + 0.02), (hw * 2 + 0.1, 0.22, 0.2), color * 0.7, mat)
    # gable ends (triangles)
    for x in (-width / 2, width / 2):
        a = mb.vert((cx + x, cy - depth / 2, cz), PLASTER * 0.9, MAT_ROUGH)
        b = mb.vert((cx + x, cy + depth / 2, cz), PLASTER * 0.9, MAT_ROUGH)
        c = mb.vert((cx + x, cy, cz + height), PLASTER * 0.9, MAT_ROUGH)
        if x > 0:
            mb.face(a, b, c)
        else:
            mb.face(b, a, c)


def window(mb, center, facing, w=0.6, h=0.8, glow=0.45):
    """Recessed glowing window with a wooden frame on a wall facing `facing` (+-x or +-y)."""
    c = Vector(center)
    f = Vector(facing)
    rot = math.atan2(f.y, f.x)
    box(mb, c + f * 0.02, (0.06, w, h), WINDOW, MAT_GLOW, rot=rot, v=glow / 1.0)
    for dz in (-h / 2, h / 2):
        box(mb, c + f * 0.05 + Vector((0, 0, dz)), (0.08, w + 0.12, 0.08), WOOD_DARK, MAT_WOOD, rot=rot)
    side = Vector((-f.y, f.x, 0))
    for s in (-1, 1):
        box(mb, c + f * 0.05 + side * s * w / 2, (0.08, 0.08, h), WOOD_DARK, MAT_WOOD, rot=rot)
    box(mb, c + f * 0.05, (0.06, 0.05, h), WOOD_DARK, MAT_WOOD, rot=rot)  # mullion


def plaster_fn(p, n):
    return PLASTER * (0.88 + 0.15 * noise.noise(p * 2.5)) * (1.0 - 0.25 * smoothstep(0.6, 0.0, p.z))


def cottage(mb, lod):
    W, D, H = 7.0, 5.0, 2.9
    # stone footing and plaster walls
    box(mb, (0, 0, 0.25), (W + 0.2, D + 0.2, 0.6), STONE, MAT_STONE, color_fn=lambda p, n: rock_color(p, n) * 1.1)
    box(mb, (0, 0, 0.55 + H / 2), (W, D, H), PLASTER, MAT_ROUGH, color_fn=plaster_fn)
    # half-timber beams
    for x in (-W / 2, -W / 6, W / 6, W / 2):
        for y in (-D / 2 - 0.03, D / 2 + 0.03):
            box(mb, (x, y, 0.55 + H / 2), (0.18, 0.1, H), WOOD_DARK, MAT_WOOD)
    for y in (-D / 2 - 0.03, D / 2 + 0.03):
        box(mb, (0, y, 0.55 + H - 0.08), (W, 0.1, 0.16), WOOD_DARK, MAT_WOOD)
        box(mb, (0, y, 0.6), (W, 0.1, 0.14), WOOD_DARK, MAT_WOOD)
    gable_roof(mb, (0, 0, 0.55 + H), W, D, 2.4, 0.5, THATCH)
    # door at the front (+y) and windows
    box(mb, (0.6, D / 2 + 0.04, 0.55 + 1.0), (1.0, 0.1, 2.0), WOOD * 0.8, MAT_WOOD,
        color_fn=lambda p, n: wood_fn(WOOD * 0.8)(p, n))
    box(mb, (0.6 + 0.35, D / 2 + 0.11, 1.5), (0.08, 0.06, 0.08), srgb("#3b3b3b"), MAT_METAL)
    for x in (-2.2, 2.4):
        window(mb, (x, D / 2, 1.8), (0, 1, 0))
    for x in (-2.0, 1.5):
        window(mb, (x, -D / 2, 1.8), (0, -1, 0))
    window(mb, (W / 2, 0, 1.8), (1, 0, 0))
    # chimney
    box(mb, (-W / 2 + 0.8, -0.8, 0.55 + H + 1.6), (0.7, 0.7, 2.6), STONE, MAT_STONE,
        color_fn=lambda p, n: rock_color(p, n) * 1.05)
    # flower boxes
    for x in (-2.2, 2.4):
        box(mb, (x, D / 2 + 0.18, 1.3), (0.8, 0.25, 0.18), WOOD, MAT_WOOD)
        for i in range(6):
            blob(mb, (x - 0.32 + i * 0.13, D / 2 + 0.2, 1.45), (0.07, 0.07, 0.07), 0,
                 lambda p, n, _i=i: srgb("#e34b2f") if _i % 2 else srgb("#f0c419"), MAT_PETAL)


def hut(mb, lod):
    R, H = 2.4, 2.2

    def mud(p, n, t=0.0):
        k = 0.85 + 0.2 * noise.noise(p * 2.0)
        band = 1.0 - 0.2 * smoothstep(0.35, 0.3, abs(p.z - 0.4))
        return srgb("#a5774b") * k * band
    tube(mb, [Vector((0, 0, 0)), Vector((0, 0, H))], [R, R * 0.97], 20, mud, MAT_ROUGH, cap=False)
    # white painted pattern band (Rajasthani mandana)
    for i in range(20):
        ang = 2 * math.pi * i / 20
        p = Vector((math.cos(ang) * R * 1.005, math.sin(ang) * R * 1.005, 0.9))
        box(mb, p, (0.04, 0.18, 0.18), srgb("#f1ece0"), MAT_ROUGH, rot=ang, tilt=Matrix.Rotation(math.pi / 4, 3, "X"))
    # conical thatch roof with an overhang
    rings = []
    for z, r in ((H - 0.25, R + 0.7), (H + 0.9, R * 0.65), (H + 2.1, 0.12)):
        rings.append((z, r))
    pts = [Vector((0, 0, z)) for z, r in rings]
    tube(mb, pts, [r for z, r in rings], 20, lambda p, n, t: THATCH * (0.8 + 0.3 * noise.noise(p * 5.0)), MAT_ROUGH,
         cap=True, wobble=0.04)
    # doorway (dark) and frame
    box(mb, (0, R - 0.02, 0.9), (0.9, 0.12, 1.7), srgb("#1a120c"), MAT_ROUGH)
    box(mb, (0, R + 0.05, 1.78), (1.1, 0.12, 0.12), WOOD_DARK, MAT_WOOD)
    # a glowing lamp inside the door
    blob(mb, (0.3, R - 0.15, 1.0), (0.07, 0.07, 0.09), 1, lambda p, n: WINDOW, MAT_GLOW)


def well(mb, lod):
    def st(p, n, t=0.0):
        return rock_color(p, n) * 1.1
    tube(mb, [Vector((0, 0, 0)), Vector((0, 0, 0.9))], [1.0, 1.0], 16, st, MAT_STONE, cap=False, wobble=0.04)
    tube(mb, [Vector((0, 0, 0.9)), Vector((0, 0, 0.1))], [0.8, 0.8], 16, st, MAT_STONE, cap=False)
    # water inside
    tube(mb, [Vector((0, 0, 0.35)), Vector((0, 0, 0.36))], [0.8, 0.8], 16, lambda p, n, t: srgb("#1d3a42"), MAT_METAL)
    box(mb, (0, 0, 0.95), (2.1, 0.25, 0.12), STONE, MAT_STONE)
    for x in (-0.95, 0.95):
        box(mb, (x, 0, 1.6), (0.14, 0.14, 1.5), WOOD_DARK, MAT_WOOD)
    gable_roof(mb, (0, 0, 2.3), 2.0, 1.4, 0.6, 0.15, WOOD, MAT_WOOD, thickness=0.08)
    plank(mb, (-1.0, 0, 2.0), (1.0, 0, 2.0), 0.1, 0.1, WOOD)
    tube(mb, [Vector((0.2, 0, 2.0)), Vector((0.2, 0, 1.3))], [0.01, 0.01], 3, lambda p, n, t: srgb("#b49a6a"), MAT_ROUGH)
    tube(mb, [Vector((0.2, 0, 1.05)), Vector((0.2, 0, 1.3))], [0.13, 0.15], 8, lambda p, n, t: WOOD, MAT_WOOD)


def wheel(mb, center, radius, axis_y=True):
    c = Vector(center)
    n = 16
    pts = []
    for i in range(n + 1):
        ang = 2 * math.pi * i / n
        pts.append(c + Vector((math.cos(ang) * radius, 0, math.sin(ang) * radius)))
    tube(mb, pts, [0.05] * len(pts), 5, lambda p, n_, t: WOOD_DARK, MAT_WOOD, cap=False)
    for i in range(8):
        ang = 2 * math.pi * i / 8
        plank(mb, c, c + Vector((math.cos(ang) * radius, 0, math.sin(ang) * radius)), 0.04, 0.04, WOOD)
    blob(mb, c, (0.1, 0.12, 0.1), 1, lambda p, n_: WOOD_DARK, MAT_WOOD)


def cart(mb, lod):
    box(mb, (0, 0, 0.9), (2.2, 1.3, 0.12), WOOD, MAT_WOOD, color_fn=lambda p, n: wood_fn(WOOD)(p, n))
    for y in (-0.65, 0.65):
        box(mb, (0, y, 1.15), (2.2, 0.08, 0.4), WOOD, MAT_WOOD, color_fn=lambda p, n: wood_fn(WOOD)(p, n))
    for x in (-1.1, 1.1):
        box(mb, (x, 0, 1.15), (0.08, 1.3, 0.4), WOOD, MAT_WOOD)
    # the wheels' axle runs along y; wheels stand in the x-z plane at each side
    for y in (-0.78, 0.78):
        c = Vector((0.2, y, 0.62))
        n = 16
        pts = [c + Vector((math.cos(2 * math.pi * i / n) * 0.6, 0, math.sin(2 * math.pi * i / n) * 0.6)) for i in range(n + 1)]
        tube(mb, pts, [0.05] * len(pts), 5, lambda p, n_, t: WOOD_DARK, MAT_WOOD, cap=False)
        for i in range(8):
            ang = 2 * math.pi * i / 8
            plank(mb, c, c + Vector((math.cos(ang) * 0.6, 0, math.sin(ang) * 0.6)), 0.04, 0.04, WOOD)
        blob(mb, c, (0.1, 0.14, 0.1), 1, lambda p, n_: WOOD_DARK, MAT_WOOD)
    box(mb, (0.2, 0, 0.62), (0.1, 1.7, 0.1), WOOD_DARK, MAT_WOOD)
    # shafts
    for y in (-0.45, 0.45):
        plank(mb, (1.1, y, 0.9), (3.0, y * 0.8, 0.5), 0.07, 0.07, WOOD)
    # hay load
    blob(mb, (0, 0, 1.3), (1.0, 0.6, 0.4), 2, lambda p, n: THATCH * (0.85 + 0.25 * noise.noise(p * 6.0)), MAT_ROUGH,
         displace=0.15, freq=4.0)


def haystack(mb, lod):
    blob(mb, (0, 0, 0.9), (1.4, 1.4, 1.6), 3, lambda p, n: THATCH * (0.75 + 0.35 * noise.noise(Vector((p.x * 5, p.y * 5, p.z * 14)))),
         MAT_ROUGH, displace=0.08, freq=3.0, flat_bottom=0.0)
    tube(mb, [Vector((0, 0, 2.2)), Vector((0, 0, 2.9))], [0.05, 0.03], 4, lambda p, n, t: WOOD_DARK, MAT_WOOD)


def signpost(mb, lod):
    box(mb, (0, 0, 1.2), (0.14, 0.14, 2.4), WOOD_DARK, MAT_WOOD, color_fn=lambda p, n: wood_fn(WOOD_DARK)(p, n))
    for i, (z, ang) in enumerate([(2.0, 0.3), (1.65, 2.2), (1.3, -1.4)]):
        d = Vector((math.cos(ang), math.sin(ang), 0))
        box(mb, Vector((0, 0, z)) + d * 0.5, (1.0, 0.05, 0.22), WOOD, MAT_WOOD, rot=ang,
            color_fn=lambda p, n: wood_fn(WOOD)(p, n))
        tip = Vector((0, 0, z)) + d * 1.05
        side = Vector((-d.y, d.x, 0))
        for s in (1, -1):
            a = mb.vert(tip - d * 0.1 + Vector((0, 0, 0.11)) + side * 0.026 * s, WOOD, MAT_WOOD)
            b = mb.vert(tip - d * 0.1 - Vector((0, 0, 0.11)) + side * 0.026 * s, WOOD, MAT_WOOD)
            c = mb.vert(tip + d * 0.1 + side * 0.026 * s, WOOD, MAT_WOOD)
            mb.face(a, b, c) if s > 0 else mb.face(b, a, c)
    blob(mb, (0, 0, 2.42), (0.1, 0.1, 0.06), 1, lambda p, n: WOOD_DARK, MAT_WOOD)


def campfire(mb, lod):
    rng = random.Random(131)
    for i in range(9):
        ang = 2 * math.pi * i / 9
        blob(mb, (math.cos(ang) * 0.6, math.sin(ang) * 0.6, 0.1), (0.17, 0.14, 0.13), 1,
             lambda p, n: rock_color(p, n) * 0.8, MAT_STONE, displace=0.2, seed=i)
    for i in range(5):
        ang = 2 * math.pi * i / 5 + 0.3
        a = Vector((math.cos(ang) * 0.45, math.sin(ang) * 0.45, 0.05))
        b = Vector((math.cos(ang) * 0.05, math.sin(ang) * 0.05, 0.45))
        tube(mb, [a, b], [0.07, 0.05], 6, lambda p, n, t: mix(srgb("#3a2a1e"), srgb("#120c08"), t), MAT_BARK)
    # glowing embers
    for i in range(14):
        p = Vector((rng.uniform(-0.25, 0.25), rng.uniform(-0.25, 0.25), 0.05))
        blob(mb, p, (0.07, 0.07, 0.04), 0, lambda q, n: srgb("#ff6a1a"), MAT_GLOW, sway_fn=lambda q: 0.6)


def tent(mb, lod):
    cloth = srgb("#c95b3a")
    stripe = srgb("#e9d7b2")
    L, W, H = 3.2, 2.6, 2.1

    def col(p, n):
        return stripe if int((p.x + 10) * 2.0) % 2 == 0 else cloth
    for side in (-1, 1):
        a = mb.vert((-L / 2, side * W / 2, 0.0), col(Vector((-L / 2, 0, 0)), None), MAT_CLOTH)
        b = mb.vert((L / 2, side * W / 2, 0.0), col(Vector((L / 2, 0, 0)), None), MAT_CLOTH)
        c = mb.vert((L / 2, 0, H), col(Vector((L / 2, 0, 0)), None), MAT_CLOTH)
        d = mb.vert((-L / 2, 0, H), col(Vector((-L / 2, 0, 0)), None), MAT_CLOTH)
        # subdivide along x for stripes
        n = 8
        prev_lo = prev_hi = None
        for i in range(n + 1):
            x = -L / 2 + L * i / n
            cc = stripe if i % 2 == 0 else cloth
            lo = mb.vert((x, side * W / 2, 0.0), cc, MAT_CLOTH)
            hi = mb.vert((x, 0, H), cc * 0.92, MAT_CLOTH)
            if prev_lo is not None:
                if side > 0:
                    mb.face(prev_lo, lo, hi, prev_hi)
                else:
                    mb.face(prev_lo, prev_hi, hi, lo)
            prev_lo, prev_hi = lo, hi
        del a, b, c, d
    # back wall, open front flap (dark opening)
    a = mb.vert((-L / 2, -W / 2, 0), cloth * 0.8, MAT_CLOTH)
    b = mb.vert((-L / 2, W / 2, 0), cloth * 0.8, MAT_CLOTH)
    c = mb.vert((-L / 2, 0, H), cloth * 0.8, MAT_CLOTH)
    mb.face(a, b, c)
    a = mb.vert((L / 2, -W / 2, 0), srgb("#2a1a12"), MAT_CLOTH)
    b = mb.vert((L / 2, W / 2, 0), srgb("#2a1a12"), MAT_CLOTH)
    c = mb.vert((L / 2 - 0.05, 0, H), srgb("#2a1a12"), MAT_CLOTH)
    mb.face(b, a, c)
    for x in (-L / 2 - 0.05, L / 2 + 0.05):
        box(mb, (x, 0, H / 2 + 0.1), (0.07, 0.07, H + 0.2), WOOD_DARK, MAT_WOOD)


def prayer_flags(mb, lod):
    colors = [srgb("#2a62c9"), srgb("#f2efe6"), srgb("#d1342b"), srgb("#2f9e44"), srgb("#f2c230")]
    A, B = Vector((-5, 0, 0)), Vector((5, 0, 0))
    for p in (A, B):
        tube(mb, [p, p + Vector((0, 0, 4.2))], [0.06, 0.04], 6, lambda q, n, t: WOOD_DARK, MAT_WOOD)
    n = 22
    prev = None
    for i in range(n + 1):
        t = i / n
        q = A.lerp(B, t) + Vector((0, 0, 4.0 - 1.2 * math.sin(math.pi * t)))
        if prev is not None:
            tube(mb, [prev, q], [0.008, 0.008], 3, lambda pp, nn, tt: srgb("#cbb89a"), MAT_ROUGH, cap=False)
        if 0 < i < n:
            c = colors[i % len(colors)]
            sw = math.sin(math.pi * t)
            ids = [mb.vert(q + Vector((-0.17, 0, 0)), c, MAT_CLOTH, 0.2 + 0.4 * sw),
                   mb.vert(q + Vector((0.17, 0, 0)), c, MAT_CLOTH, 0.2 + 0.4 * sw),
                   mb.vert(q + Vector((0.17, 0, -0.38)), c * 0.9, MAT_CLOTH, 0.6 + 0.4 * sw),
                   mb.vert(q + Vector((-0.17, 0, -0.38)), c * 0.9, MAT_CLOTH, 0.6 + 0.4 * sw)]
            mb.face(*ids)
            back = [mb.vert(mb.verts[i].copy(), mb.colors[i], MAT_CLOTH, mb.uvs[i][1]) for i in ids]
            mb.face(back[3], back[2], back[1], back[0])
        prev = q


def dock(mb, lod):
    # extends forward (+y) from the shore over the water; deck 0.5 m above the water
    for i in range(20):
        y = -1.0 + i * 0.42
        box(mb, (0, y, 0.5), (1.9, 0.38, 0.07), WOOD, MAT_WOOD,
            color_fn=lambda p, n, _i=i: wood_fn(WOOD * (0.85 + 0.15 * (_i % 3)))(p, n))
    for y in (-0.8, 2.5, 5.8, 7.4):
        for x in (-0.85, 0.85):
            box(mb, (x, y, -0.6), (0.16, 0.16, 2.4), WOOD_DARK, MAT_WOOD)
    for x in (-0.95, 0.95):
        plank(mb, (x, -1.0, 0.44), (x, 7.4, 0.44), 0.1, 0.12, WOOD_DARK)


def shrine(mb, lod):
    st = lambda p, n: rock_color(p, n) * 1.25  # noqa: E731
    box(mb, (0, 0, 0.2), (1.6, 1.6, 0.4), STONE, MAT_STONE, color_fn=st)
    box(mb, (0, 0, 0.9), (1.1, 1.1, 1.0), STONE, MAT_STONE, color_fn=st)
    # little shikhara
    tube(mb, [Vector((0, 0, 1.4)), Vector((0, 0, 2.2)), Vector((0, 0, 2.6))], [0.7, 0.42, 0.05], 8,
         lambda p, n, t: STONE * (1.15 - 0.2 * t), MAT_STONE, wobble=0.0)
    blob(mb, (0, 0, 2.62), (0.08, 0.08, 0.12), 1, lambda p, n: srgb("#d8a93a"), MAT_METAL)
    # niche with a lamp
    box(mb, (0, 0.53, 0.95), (0.5, 0.1, 0.6), srgb("#1e1610"), MAT_STONE)
    blob(mb, (0, 0.5, 0.8), (0.06, 0.06, 0.06), 1, lambda p, n: srgb("#ffb347"), MAT_GLOW)
    # marigold garland
    for i in range(14):
        t = i / 13
        x = -0.55 + 1.1 * t
        blob(mb, (x, 0.58, 1.3 - 0.25 * math.sin(math.pi * t)), (0.045, 0.045, 0.045), 0,
             lambda p, n, _i=i: srgb("#f08a12") if _i % 2 else srgb("#f5c518"), MAT_PETAL)


# ----------------------------------------------------------------------------------------
# monuments

def column(mb, base, height, radius, broken=0.0, flutes=12, seed=0):
    rng = random.Random(seed)
    b = Vector(base)
    st = lambda p, n: rock_color(p, n, seed) * 1.2  # noqa: E731
    box(mb, b + Vector((0, 0, 0.15)), (radius * 2.8, radius * 2.8, 0.3), STONE, MAT_STONE, color_fn=st)
    h = height * (1.0 - broken)
    rings = []
    segs = 6
    for s in range(segs + 1):
        z = b.z + 0.3 + h * s / segs
        ring = []
        for k in range(flutes * 2):
            ang = 2 * math.pi * k / (flutes * 2)
            r = radius * (1.0 - 0.06 * (k % 2)) * (1.0 - 0.12 * s / segs)
            if broken > 0 and s == segs:
                z_top = z - rng.uniform(0, 0.35)
            else:
                z_top = z
            p = Vector((b.x + math.cos(ang) * r, b.y + math.sin(ang) * r, z_top))
            ring.append(mb.vert(p, st(p, Vector((math.cos(ang), math.sin(ang), 0))), MAT_STONE))
        rings.append(ring)
    m = flutes * 2
    for s in range(segs):
        for k in range(m):
            mb.face(rings[s][k], rings[s][(k + 1) % m], rings[s + 1][(k + 1) % m], rings[s + 1][k])
    top_c = mb.vert(Vector((b.x, b.y, b.z + 0.3 + h - 0.1)), STONE, MAT_STONE)
    for k in range(m):
        mb.face(top_c, rings[-1][k], rings[-1][(k + 1) % m])
    if broken == 0.0:
        box(mb, b + Vector((0, 0, 0.3 + h + 0.15)), (radius * 2.6, radius * 2.6, 0.3), STONE, MAT_STONE, color_fn=st)


def ruin_pillar(mb, lod):
    column(mb, (0, 0, 0), 4.5, 0.38, broken=0.3, seed=3)
    for i in range(3):
        blob(mb, (0.9 + i * 0.3, -0.4 + i * 0.5, 0.15), (0.3, 0.25, 0.2), 1, lambda p, n: rock_color(p, n) * 1.2,
             MAT_STONE, displace=0.15, seed=i + 40)


def ruin_arch(mb, lod):
    for x in (-2.0, 2.0):
        column(mb, (x, 0, 0), 4.0, 0.42, seed=int(x + 7))
    # voussoirs
    n = 11
    for i in range(n):
        a0 = math.pi * i / n
        a1 = math.pi * (i + 1) / n
        am = (a0 + a1) / 2
        r = 2.0
        c = Vector((math.cos(am) * r, 0, 4.9 + math.sin(am) * r))
        tilt = Matrix.Rotation(-(am - math.pi / 2), 3, "Y")
        box(mb, c, (0.62, 0.9, 0.55), STONE, MAT_STONE, tilt=tilt, color_fn=lambda p, nn: rock_color(p, nn, i) * 1.2)
    box(mb, (0, 0, 7.4), (5.4, 1.0, 0.5), STONE, MAT_STONE, color_fn=lambda p, nn: rock_color(p, nn) * 1.15)


def temple(mb, lod):
    """A small Nagara-style temple: stepped plinth, pillared porch and a curved shikhara."""
    sand = srgb("#c9a27a")
    st = lambda p, n: sand * (0.82 + 0.2 * noise.noise(p * 1.8)) * mix(0.8, 1.0, smoothstep(0, 2, p.z))  # noqa: E731
    for i, (w, h) in enumerate([(13.0, 0.5), (12.0, 0.5), (11.0, 0.5)]):
        box(mb, (0, 0, h / 2 + i * 0.5), (w, w * 0.8, h), sand, MAT_STONE, color_fn=st)
    base_z = 1.5
    # sanctum
    box(mb, (0, -1.5, base_z + 1.8), (5.0, 5.0, 3.6), sand, MAT_STONE, color_fn=st)
    for z in (base_z + 0.3, base_z + 3.3):
        box(mb, (0, -1.5, z), (5.4, 5.4, 0.3), sand * 0.9, MAT_STONE, color_fn=st)
    # shikhara: stacked, inward-curving tiers with vertical ribs
    tiers = 12
    for i in range(tiers):
        t = i / tiers
        w = 5.0 * (1.0 - 0.75 * t ** 1.3)
        z = base_z + 3.6 + i * 0.55
        box(mb, (0, -1.5, z + 0.27), (w, w, 0.55), sand, MAT_STONE, color_fn=st)
        box(mb, (0, -1.5, z + 0.05), (w + 0.25, w + 0.25, 0.12), sand * 0.85, MAT_STONE, color_fn=st)
        for k in range(4):
            ang = k * math.pi / 2
            d = Vector((math.cos(ang), math.sin(ang), 0))
            box(mb, Vector((0, -1.5, z + 0.27)) + d * (w / 2 + 0.08), (0.3, 0.9, 0.55), sand * 1.05, MAT_STONE, rot=ang,
                color_fn=st)
    top_z = base_z + 3.6 + tiers * 0.55
    blob(mb, (0, -1.5, top_z + 0.3), (0.9, 0.9, 0.38), 2, lambda p, n: sand * (0.85 + 0.15 * n.z), MAT_STONE,
         displace=0.0)  # amalaka
    tube(mb, [Vector((0, -1.5, top_z + 0.6)), Vector((0, -1.5, top_z + 1.0)), Vector((0, -1.5, top_z + 1.5))],
         [0.18, 0.28, 0.02], 10, lambda p, n, t: srgb("#d8a93a"), MAT_METAL)  # kalash
    # porch with pillars
    box(mb, (0, 2.6, base_z + 3.1), (5.2, 3.4, 0.35), sand, MAT_STONE, color_fn=st)
    for x in (-2.2, -0.8, 0.8, 2.2):
        for y in (1.3, 3.9):
            column(mb, (x, y, base_z), 2.7, 0.2, seed=int(x * 3 + y), flutes=8)
    box(mb, (0, 0.95, base_z + 1.2), (1.4, 0.15, 2.4), srgb("#1a120c"), MAT_STONE)
    blob(mb, (0, 0.6, base_z + 0.6), (0.1, 0.1, 0.12), 1, lambda p, n: srgb("#ffb347"), MAT_GLOW)
    # steps up to the porch
    for i in range(3):
        box(mb, (0, 5.6 + 0.4 * (2 - i), 0.25 + i * 0.5), (2.4, 0.4, 0.5), sand, MAT_STONE, color_fn=st)
    # saffron flag on the spire
    tube(mb, [Vector((0, -1.5, top_z + 1.4)), Vector((0, -1.5, top_z + 3.2))], [0.03, 0.02], 4,
         lambda p, n, t: WOOD_DARK, MAT_WOOD)
    ids = [mb.vert((0, -1.5, top_z + 3.1), srgb("#ff8c1a"), MAT_CLOTH, 0.3),
           mb.vert((0.9, -1.5, top_z + 2.85), srgb("#ff8c1a"), MAT_CLOTH, 1.0),
           mb.vert((0, -1.5, top_z + 2.6), srgb("#ff8c1a"), MAT_CLOTH, 0.3)]
    mb.face(*ids)
    back = [mb.vert(mb.verts[i].copy(), mb.colors[i], MAT_CLOTH, mb.uvs[i][1]) for i in ids]
    mb.face(back[2], back[1], back[0])


def watchtower(mb, lod):
    H = 8.0
    for x in (-1.3, 1.3):
        for y in (-1.3, 1.3):
            plank(mb, (x * 1.25, y * 1.25, 0), (x, y, H), 0.22, 0.22, WOOD_DARK)
    for z in (2.0, 4.5, 6.8):
        for (a, b) in [((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))]:
            k = 1.3 * (1.0 + 0.25 * (1 - z / H))
            plank(mb, (a[0] * k, a[1] * k, z), (b[0] * k, b[1] * k, z), 0.12, 0.12, WOOD)
    box(mb, (0, 0, H), (3.4, 3.4, 0.2), WOOD, MAT_WOOD, color_fn=lambda p, n: wood_fn(WOOD)(p, n))
    for (a, b) in [((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))]:
        plank(mb, (a[0] * 1.6, a[1] * 1.6, H + 1.0), (b[0] * 1.6, b[1] * 1.6, H + 1.0), 0.1, 0.1, WOOD)
        plank(mb, (a[0] * 1.6, a[1] * 1.6, H + 0.1), (a[0] * 1.6, a[1] * 1.6, H + 2.2), 0.15, 0.15, WOOD_DARK)
    tube(mb, [Vector((0, 0, H + 2.2)), Vector((0, 0, H + 3.6))], [2.6, 0.05], 4, lambda p, n, t: THATCH * 0.9, MAT_ROUGH)
    # ladder
    for x in (-0.25, 0.25):
        plank(mb, (x, 2.2, 0), (x, 1.6, H), 0.07, 0.07, WOOD)
    for i in range(12):
        z = 0.6 + i * 0.62
        y = 2.2 - 0.6 * z / H
        plank(mb, (-0.25, y, z), (0.25, y, z), 0.05, 0.05, WOOD)


def windmill(mb_tower, lod, mb_sails):
    """Two parts: the tower and the sails (sails spin about the engine's forward axis)."""
    mb = mb_tower
    H = 9.0
    st = lambda p, n, t=0.0: PLASTER * (0.85 + 0.15 * noise.noise(p * 2.0)) * mix(0.75, 1.0, smoothstep(0, 1.5, p.z))  # noqa: E731
    tube(mb, [Vector((0, 0, 0)), Vector((0, 0, H))], [2.8, 2.0], 16, st, MAT_ROUGH, cap=False)
    tube(mb, [Vector((0, 0, H - 0.1)), Vector((0, 0, H + 1.6)), Vector((0, 0, H + 2.4))], [2.3, 1.4, 0.1], 16,
         lambda p, n, t: THATCH * 0.85 * (0.85 + 0.25 * noise.noise(p * 4.0)), MAT_ROUGH)
    box(mb, (0, 2.62, 1.0), (1.0, 0.25, 2.0), WOOD * 0.8, MAT_WOOD)
    for z, ang in ((3.6, 0.0), (6.0, 2.0), (6.0, -1.5)):
        d = Vector((math.sin(ang), math.cos(ang), 0))
        r = 2.8 - 0.8 * z / H
        window(mb, Vector((0, 0, z)) + d * r, d, w=0.5, h=0.7)
    # hub housing at the front
    hub = Vector((0, 2.25, H - 0.3))
    tube(mb, [hub - Vector((0, 0.6, 0)), hub], [0.35, 0.3], 10, lambda p, n, t: WOOD_DARK, MAT_WOOD)
    # sails: built around the hub, exported as a separate object with its origin at the hub
    sb = mb_sails
    for k in range(4):
        ang = k * math.pi / 2 + 0.3
        d = Vector((math.cos(ang), 0, math.sin(ang)))
        side = Vector((-d.z, 0, d.x))
        plank(sb, Vector((0, 0.12, 0)), d * 5.2 + Vector((0, 0.12, 0)), 0.12, 0.12, WOOD_DARK)
        # lattice and canvas
        for i in range(6):
            t = 0.25 + i * 0.13
            p = d * (5.2 * t) + Vector((0, 0.16, 0))
            plank(sb, p, p + side * 0.95, 0.05, 0.05, WOOD)
        a = d * 1.3 + Vector((0, 0.2, 0))
        b = d * 5.1 + Vector((0, 0.2, 0))
        ids = [sb.vert(a, srgb("#efe6d2"), MAT_CLOTH), sb.vert(b, srgb("#efe6d2"), MAT_CLOTH),
               sb.vert(b + side * 0.9, srgb("#e3d7bf"), MAT_CLOTH), sb.vert(a + side * 0.9, srgb("#e3d7bf"), MAT_CLOTH)]
        sb.face(*ids)
        back = [sb.vert(sb.verts[i].copy(), sb.colors[i], MAT_CLOTH) for i in ids]
        sb.face(back[3], back[2], back[1], back[0])
    blob(sb, (0, 0.2, 0), (0.3, 0.2, 0.3), 1, lambda p, n: WOOD_DARK, MAT_WOOD)
    return hub


def apple_fruit(mb, lod):
    blob(mb, (0, 0, 0), (0.06, 0.06, 0.055), 2, lambda p, n: mix(srgb("#b8241a"), srgb("#e0a53a"), max(0.0, n.z) * 0.4),
         MAT_SKIN)
    tube(mb, [Vector((0, 0, 0.05)), Vector((0.01, 0, 0.08))], [0.006, 0.004], 4, lambda p, n, t: WOOD_DARK, MAT_WOOD)


# ----------------------------------------------------------------------------------------

SIMPLE = {
    "bush": bush, "boulder": boulder, "rock": rock, "rock_flat": rock_flat, "standing_stone": standing_stone,
    "reeds": reeds, "lilypad": lilypad, "sunflower": sunflower, "log": log, "fence": fence, "cottage": cottage,
    "hut": hut, "well": well, "cart": cart, "haystack": haystack, "signpost": signpost, "campfire": campfire,
    "tent": tent, "prayer_flags": prayer_flags, "dock": dock, "shrine": shrine, "ruin_pillar": ruin_pillar,
    "ruin_arch": ruin_arch, "temple": temple, "watchtower": watchtower, "apple": apple_fruit,
}
TREES = {"tree_oak": oak, "tree_pine": pine, "tree_birch": birch, "tree_banyan": banyan, "tree_apple": apple}
LODDED = {"bush"}


def build_simple(name, fn, out_dir):
    lods = [0, 1] if name in LODDED else [0]
    for lod in lods:
        reset_scene()
        mb = MeshBuilder()
        fn(mb, lod)
        obj = mb.build(name)
        suffix = "" if lod == 0 else f"_lod{lod}"
        export_static([obj], os.path.join(out_dir, f"{name}{suffix}.glb"))


def build_windmill(out_dir):
    reset_scene()
    tower, sails = MeshBuilder(), MeshBuilder()
    hub = windmill(tower, 0, sails)
    t = tower.build("tower")
    s = sails.build("sails")
    s.location = (hub.x, -hub.y, hub.z)  # creature -> blender
    export_static([t, s], os.path.join(out_dir, "windmill.glb"))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = argv[0] if argv else os.path.join(os.path.dirname(__file__), "..", "models")
    names = argv[1:] or list(TREES) + list(SIMPLE) + ["windmill"]
    for name in names:
        if name in TREES:
            tree_lods(name, TREES[name], out_dir)
        elif name in SIMPLE:
            build_simple(name, SIMPLE[name], out_dir)
        elif name == "windmill":
            build_windmill(out_dir)
        else:
            print(f"unknown prop {name}")


if __name__ == "__main__":
    main()
