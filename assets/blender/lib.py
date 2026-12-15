"""Shared modelling toolkit for the Ashwa asset scripts.

Everything is built in "creature space": x = the creature's left, f = forward, z = up,
metres, ground at z = 0. `V()` maps that to Blender (forward = -Y), which the glTF
exporter turns into engine space (forward = +Z, up = +Y).

Pipeline for a creature:
  1. A `Rig` lists joints and bones (shared bone names let the engine reuse gaits).
  2. A `Blobs` implicit surface (Blender metaballs) sculpts the body from ellipsoids
     placed along those bones; it is converted, voxel-remeshed, smoothed and decimated.
  3. Extra meshes (hooves, eyes, ears, horns) and hair ribbons are added with bmesh.
  4. Per-vertex colour paints the coat; UV.x carries a material id, UV.y a strand
     parameter (0 at a hair root, 1 at its tip).
  5. Weights are computed from distances to bone segments, then everything is joined,
     parented to an armature and exported as a skinned .glb.
"""

import math
import os
import random

import bmesh
import bpy
from mathutils import Matrix, Quaternion, Vector, noise
from mathutils.bvhtree import BVHTree

# Material ids (UV.x) understood by the engine's character shader.
MAT_COAT, MAT_HAIR, MAT_HOOF, MAT_EYE, MAT_SKIN, MAT_HORN, MAT_CLOTH, MAT_WOOL = range(8)


def V(x, f, z):
    return Vector((x, -f, z))


def F(v):
    """Blender -> creature space."""
    return Vector((v.x, -v.y, v.z))


def srgb(hex_color):
    h = hex_color.lstrip("#")
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return Vector(tuple(lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)))


def mix(a, b, t):
    return a * (1.0 - t) + b * t


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def link(obj):
    bpy.context.scene.collection.objects.link(obj)
    return obj


# ----------------------------------------------------------------------------------------
# Rig
# ----------------------------------------------------------------------------------------
class Rig:
    def __init__(self):
        self.bones = {}  # name -> (head, tail, parent) in creature space
        self.order = []

    def bone(self, name, head, tail, parent=None):
        self.bones[name] = (Vector(head), Vector(tail), parent)
        self.order.append(name)

    def seg(self, name):
        h, t, _ = self.bones[name]
        return h, t

    def build(self, name="Armature"):
        arm = bpy.data.armatures.new(name)
        obj = link(bpy.data.objects.new(name, arm))
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode="EDIT")
        for bname in self.order:
            h, t, parent = self.bones[bname]
            eb = arm.edit_bones.new(bname)
            eb.head = V(*h)
            eb.tail = V(*t)
            if (eb.tail - eb.head).length < 1e-4:
                eb.tail = eb.head + Vector((0, 0, 0.05))
            if parent:
                eb.parent = arm.edit_bones[parent]
        bpy.ops.object.mode_set(mode="OBJECT")
        return obj


def seg_distance(p, a, b):
    ab = b - a
    t = max(0.0, min(1.0, (p - a).dot(ab) / max(ab.dot(ab), 1e-9)))
    return (p - (a + ab * t)).length, t


# ----------------------------------------------------------------------------------------
# Implicit body (metaballs)
# ----------------------------------------------------------------------------------------
_K = 0.574  # visible radius / element radius for an isolated element at stiffness 2


class Blobs:
    def __init__(self, name, resolution=0.012):
        self.mb = bpy.data.metaballs.new(name)
        self.mb.resolution = resolution
        self.mb.render_resolution = resolution
        self.mb.threshold = 0.6
        self.obj = link(bpy.data.objects.new(name, self.mb))

    def ellipsoid(self, center, radii, direction=None, negative=False, stiffness=2.0, roll=0.0):
        """`radii` = (along direction, lateral, up-ish) visible radii in metres.
        With no direction, radii are (x, f, z) in creature space."""
        rmax = max(radii)
        e = self.mb.elements.new()
        e.type = "ELLIPSOID"
        e.co = V(*center)
        e.radius = rmax / _K
        e.stiffness = stiffness
        e.use_negative = negative
        if direction is None:
            e.size_x, e.size_y, e.size_z = radii[0] / rmax, radii[1] / rmax, radii[2] / rmax
        else:
            d = V(*direction).normalized()
            q = Vector((1, 0, 0)).rotation_difference(d)
            if roll:
                q = Quaternion(d, roll) @ q
            e.rotation = q
            e.size_x, e.size_y, e.size_z = radii[0] / rmax, radii[1] / rmax, radii[2] / rmax
        return e

    def ball(self, center, r, negative=False, stiffness=2.0):
        return self.ellipsoid(center, (r, r, r), negative=negative, stiffness=stiffness)

    def limb(self, a, b, ra, rb, n=None, flat=1.0, stiffness=2.0, overlap=1.35):
        """Tapered tube from a to b made of elongated ellipsoids. `flat` scales the
        thickness in the up-ish axis (perpendicular to the limb in the x=const plane)."""
        a, b = Vector(a), Vector(b)
        length = (b - a).length
        if n is None:
            n = max(2, int(length / (min(ra, rb) * 1.4)) + 1)
        d = (b - a).normalized()
        for i in range(n):
            t = i / (n - 1)
            r = ra + (rb - ra) * t
            along = max(r, length / (n - 1) * 0.5 * overlap)
            self.ellipsoid(a + (b - a) * t, (along, r, r * flat), direction=d, stiffness=stiffness)

    def to_mesh(self, voxel=0.01, smooth_iters=6, target_faces=24000, name="body"):
        dg = bpy.context.evaluated_depsgraph_get()
        me = bpy.data.meshes.new_from_object(self.obj.evaluated_get(dg))
        obj = link(bpy.data.objects.new(name, me))
        bpy.data.objects.remove(self.obj)
        bpy.data.metaballs.remove(self.mb)
        select_only(obj)
        m = obj.modifiers.new("remesh", "REMESH")
        m.mode = "VOXEL"
        m.voxel_size = voxel
        m.use_smooth_shade = True
        bpy.ops.object.modifier_apply(modifier="remesh")
        if smooth_iters:
            m = obj.modifiers.new("smooth", "LAPLACIANSMOOTH")
            m.iterations = smooth_iters
            m.lambda_factor = 0.6
            m.use_volume_preserve = True
            bpy.ops.object.modifier_apply(modifier="smooth")
        faces = len(obj.data.polygons)
        if target_faces and faces > target_faces:
            m = obj.modifiers.new("dec", "DECIMATE")
            m.ratio = target_faces / faces
            bpy.ops.object.modifier_apply(modifier="dec")
        for p in obj.data.polygons:
            p.use_smooth = True
        return obj


def select_only(obj):
    for o in list(bpy.context.view_layer.objects):
        if o is not None:
            o.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


# ----------------------------------------------------------------------------------------
# Mesh building with per-vertex attributes (bmesh)
# ----------------------------------------------------------------------------------------
class MeshBuilder:
    """Collects vertices/faces in creature space with colour, material id and strand
    parameter per vertex, plus an optional custom normal (used for hair tangents)."""

    def __init__(self):
        self.verts = []
        self.colors = []
        self.uvs = []
        self.normals = []
        self.faces = []
        self.weights_hint = []  # optional fixed bone weights per vertex: dict or None

    def vert(self, p, color, mat, v=0.0, normal=None, weights=None):
        self.verts.append(Vector(p))
        self.colors.append(Vector(color))
        self.uvs.append((float(mat), float(v)))
        self.normals.append(normal)
        self.weights_hint.append(weights)
        return len(self.verts) - 1

    def face(self, *idx):
        self.faces.append(tuple(idx))

    def build(self, name, recalc_normals=False):
        me = bpy.data.meshes.new(name)
        # V() mirrors an axis: reverse faces so creature-space winding stays outward.
        me.from_pydata([V(*p) for p in self.verts], [], [tuple(reversed(f)) for f in self.faces])
        me.update()
        if recalc_normals:
            bm = bmesh.new()
            bm.from_mesh(me)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            bm.to_mesh(me)
            bm.free()
            me.update()
        obj = link(bpy.data.objects.new(name, me))
        set_vertex_data(obj, self.colors, self.uvs)
        if any(n is not None for n in self.normals):
            loop_normals = []
            for loop in me.loops:
                n = self.normals[loop.vertex_index]
                loop_normals.append(V(*n).normalized() if n is not None else me.vertices[loop.vertex_index].normal)
            for p in me.polygons:
                p.use_smooth = True
            me.normals_split_custom_set(loop_normals)
        else:
            for p in me.polygons:
                p.use_smooth = True
        return obj


def set_vertex_data(obj, colors, uvs):
    me = obj.data
    if "Color" in me.color_attributes:
        me.color_attributes.remove(me.color_attributes["Color"])
    col = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    for i, c in enumerate(colors):
        col.data[i].color = (c[0], c[1], c[2], 1.0)
    me.color_attributes.active_color = col
    uv = me.uv_layers.new(name="UVMap") if not me.uv_layers else me.uv_layers[0]
    for loop in me.loops:
        uv.data[loop.index].uv = uvs[loop.vertex_index]


def mesh_positions(obj):
    return [F(v.co) for v in obj.data.vertices]


def mesh_normals(obj):
    return [F(v.normal) for v in obj.data.vertices]


def bvh_of(obj):
    me = obj.data
    # F() mirrors an axis, which flips winding: reverse faces so BVH normals point outward.
    return BVHTree.FromPolygons([F(v.co) for v in me.vertices], [tuple(reversed(p.vertices)) for p in me.polygons])


def surface_point(bvh, origin, direction, default=None):
    """First hit from origin along direction (creature space)."""
    loc, normal, _, _ = bvh.ray_cast(Vector(origin), Vector(direction).normalized())
    if loc is None:
        return default, None
    return loc, normal


# ----------------------------------------------------------------------------------------
# Hair ribbons
# ----------------------------------------------------------------------------------------
def grow_strand(bvh, root, direction, length, segments, gravity, rng, stiffness=0.6, clearance=0.012,
                wave=0.0, sideways=None):
    """Grows a polyline from `root` that bends under gravity and stays outside the body."""
    pts = [Vector(root)]
    d = Vector(direction).normalized()
    step = length / segments
    p = Vector(root)
    for i in range(segments):
        t = (i + 1) / segments
        d = (d * stiffness + Vector((0, 0, -gravity)) * (1.0 - stiffness)).normalized()
        if sideways is not None:
            d = (d + sideways * 0.15).normalized()
        if wave:
            d = (d + Vector((noise.noise(p * 9.0 + Vector((3, 1, 7))),
                             noise.noise(p * 9.0 + Vector((5, 2, 1))),
                             noise.noise(p * 9.0)) ) * wave).normalized()
        p = p + d * step
        loc, nrm, _, dist = bvh.find_nearest(p)
        if loc is not None:
            outward = (p - loc)
            inside = outward.dot(nrm) < 0.0
            want = clearance * (1.0 + 0.6 * t)
            if inside or dist < want:
                p = loc + nrm * want
        pts.append(p.copy())
    return pts


def add_ribbon(mb, pts, width_root, width_tip, color_root, color_tip, side_hint, weights=None, mat=MAT_HAIR):
    """Adds a quad strip along `pts`. The ribbon lies across `side_hint` x tangent.
    Normals hold the strand tangent (the engine shades hair with Kajiya-Kay)."""
    n = len(pts)
    idx = []
    for i, p in enumerate(pts):
        t = i / (n - 1)
        tangent = (pts[min(i + 1, n - 1)] - pts[max(i - 1, 0)]).normalized()
        across = tangent.cross(side_hint)
        if across.length < 1e-4:
            across = tangent.cross(Vector((0, 1, 0)))
        across.normalize()
        w = (width_root + (width_tip - width_root) * t) * 0.5
        c = mix(color_root, color_tip, t)
        a = mb.vert(p - across * w, c, mat, t, normal=tangent, weights=weights)
        b = mb.vert(p + across * w, c, mat, t, normal=tangent, weights=weights)
        idx.append((a, b))
    for i in range(n - 1):
        a0, b0 = idx[i]
        a1, b1 = idx[i + 1]
        mb.face(a0, b0, b1, a1)


# ----------------------------------------------------------------------------------------
# Skinning
# ----------------------------------------------------------------------------------------
def compute_weights(positions, rig, candidates_fn, power=5.0, max_influences=4, radius_scale=None):
    """Inverse-distance weights to bone segments. `candidates_fn(p)` returns the bone
    names a vertex may be bound to (keeps left legs off right legs, and so on)."""
    segs = {name: rig.seg(name) for name in rig.order}
    out = []
    for p in positions:
        names = candidates_fn(p)
        ws = []
        for name in names:
            a, b = segs[name]
            d, _ = seg_distance(p, a, b)
            if radius_scale:
                d /= radius_scale.get(name, 1.0)
            ws.append((1.0 / (max(d, 0.004) ** power), name))
        ws.sort(reverse=True)
        ws = ws[:max_influences]
        total = sum(w for w, _ in ws)
        out.append({name: w / total for w, name in ws if w / total > 0.01})
    return out


def apply_weights(obj, weights):
    for i, wd in enumerate(weights):
        for name, w in wd.items():
            vg = obj.vertex_groups.get(name) or obj.vertex_groups.new(name=name)
            vg.add([i], w, "REPLACE")


def join(objs, name):
    select_only(objs[0])
    for o in objs[1:]:
        o.select_set(True)
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    return obj


def bind_and_export(mesh_obj, arm_obj, path):
    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    mesh_obj.select_set(True)
    arm_obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False,
                              export_animations=False, export_skins=True, export_materials="NONE",
                              export_normals=True, export_texcoords=True, export_apply=False)
    print(f"exported {path}: {len(mesh_obj.data.vertices)} verts, {len(mesh_obj.data.polygons)} faces")


def export_static(objs, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, use_selection=True,
                              export_vertex_color="ACTIVE", export_all_vertex_colors=False,
                              export_animations=False, export_skins=False, export_materials="NONE",
                              export_normals=True, export_texcoords=True, export_apply=True)
    faces = sum(len(o.data.polygons) for o in objs)
    print(f"exported {path}: {faces} faces")


def paint(obj, color_fn, mat_fn=None):
    """Sets per-vertex colour (and material id / strand param) from functions of the
    vertex position and normal in creature space."""
    pos = mesh_positions(obj)
    nrm = mesh_normals(obj)
    colors, uvs = [], []
    for i, (p, n) in enumerate(zip(pos, nrm)):
        colors.append(color_fn(i, p, n))
        uvs.append((mat_fn(i, p, n) if mat_fn else MAT_COAT, 0.0))
    set_vertex_data(obj, colors, uvs)


def fbm(p, octaves=4):
    v, a, s = 0.0, 0.5, 1.0
    for _ in range(octaves):
        v += a * noise.noise(p * s)
        s *= 2.03
        a *= 0.5
    return v
