"""Renders .glb models with Cycles for visual checks.

    blender -b --python assets/blender/render_preview.py -- out.png model.glb [model2.glb ...]
        [--view side|front|three_quarter|back|top] [--size 1200x800] [--spacing 2.6]

Several models are laid out in a row. Vertex colours drive the base colour; UV.x is the
engine's material id, used here to make hair glossier and eyes wet.
"""

import math
import os
import sys

import bpy
from mathutils import Vector


def args():
    argv = sys.argv[sys.argv.index("--") + 1:]
    out = argv[0]
    models, view, size, spacing, cols = [], "three_quarter", (1200, 800), None, 0
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--view":
            view = argv[i + 1]; i += 2
        elif a == "--size":
            w, h = argv[i + 1].split("x"); size = (int(w), int(h)); i += 2
        elif a == "--spacing":
            spacing = float(argv[i + 1]); i += 2
        elif a == "--cols":
            cols = int(argv[i + 1]); i += 2
        else:
            models.append(a); i += 1
    return out, models, view, size, spacing, cols


def make_material():
    mat = bpy.data.materials.new("preview")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    attr = nt.nodes.new("ShaderNodeVertexColor")
    attr.layer_name = "Color"
    nt.links.new(attr.outputs["Color"], bsdf.inputs["Base Color"])
    uv = nt.nodes.new("ShaderNodeUVMap")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(uv.outputs["UV"], sep.inputs["Vector"])
    # roughness: coat 0.55, hair 0.35, eyes 0.05
    ramp = nt.nodes.new("ShaderNodeMapRange")
    ramp.interpolation_type = "STEPPED" if hasattr(ramp, "interpolation_type") else ramp.interpolation_type
    lt_eye = nt.nodes.new("ShaderNodeMath"); lt_eye.operation = "COMPARE"
    lt_eye.inputs[1].default_value = 3.0; lt_eye.inputs[2].default_value = 0.5
    nt.links.new(sep.outputs["X"], lt_eye.inputs[0])
    rough = nt.nodes.new("ShaderNodeMix"); rough.data_type = "FLOAT"
    rough.inputs["A"].default_value = 0.55; rough.inputs["B"].default_value = 0.06
    nt.links.new(lt_eye.outputs[0], rough.inputs["Factor"])
    nt.links.new(rough.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Sheen Weight"].default_value = 0.4
    return mat


def main():
    out, models, view, size, spacing, cols = args()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    mat = make_material()
    roots = []
    for path in models:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=path)
        new = [o for o in bpy.data.objects if o not in before]
        for o in new:
            if o.type == "MESH":
                o.data.materials.clear()
                o.data.materials.append(mat)
        roots.append(new)
    # bounds per model
    def bounds(objs):
        lo = Vector((1e9, 1e9, 1e9)); hi = -lo
        dg = bpy.context.evaluated_depsgraph_get()
        for o in objs:
            if o.type != "MESH":
                continue
            ev = o.evaluated_get(dg)
            for c in ev.bound_box:
                w = ev.matrix_world @ Vector(c)
                lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
        return lo, hi
    bbs = [bounds(r) for r in roots]
    width = max(hi.x - lo.x for lo, hi in bbs) if bbs else 1
    depth = max(hi.y - lo.y for lo, hi in bbs) if bbs else 1
    step = spacing or (max(width, depth) * 1.15)
    n = len(roots)
    cols = cols or n
    rows = (n + cols - 1) // cols
    for idx, (objs, (lo, hi)) in enumerate(zip(roots, bbs)):
        c, r = idx % cols, idx // cols
        offset = Vector(((c - (cols - 1) / 2) * step, (r - (rows - 1) / 2) * step * 1.3, 0)) - \
            Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, 0))
        for o in objs:
            if o.parent is None:
                o.location += offset
    lo = Vector((1e9, 1e9, 1e9)); hi = -lo
    for objs in roots:
        a, b = bounds(objs)
        lo = Vector(map(min, lo, a)); hi = Vector(map(max, hi, b))
    center = (lo + hi) / 2
    radius = (hi - lo).length / 2

    # ground, lights, world
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, 0))
    ground = bpy.context.active_object
    gm = bpy.data.materials.new("ground"); gm.use_nodes = True
    gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.32, 0.36, 0.26, 1)
    gm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.9
    ground.data.materials.append(gm)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4.0
    sun.data.angle = math.radians(4)
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    scene.collection.objects.link(sun)
    world = bpy.data.worlds.new("w"); scene.world = world; world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.65, 0.8, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.9

    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.lens = 50
    dirs = {"side": Vector((1, 0, 0.12)), "side_r": Vector((-1, 0, 0.12)), "front": Vector((0, -1, 0.15)), "back": Vector((0, 1, 0.2)),
            "three_quarter": Vector((0.9, -0.85, 0.3)), "top": Vector((0.01, 0.0, 1)),
            "low": Vector((0.8, -0.6, 0.05)), "head": Vector((0.6, -1.0, 0.1))}
    d = dirs[view].normalized()
    aspect = size[0] / size[1]
    fov = 2 * math.atan(36 / 2 / cam.data.lens)  # horizontal sensor 36mm
    fit = radius / math.tan(fov / 2) * (1.0 if aspect >= 1 else 1 / aspect) * 1.05
    cam.location = center + d * fit
    look = (center - cam.location).normalized()
    cam.rotation_euler = look.to_track_quat("-Z", "Y").to_euler()

    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for dev in prefs.devices:
            dev.use = True
        scene.cycles.device = "GPU"
    except Exception:
        pass
    scene.render.resolution_x, scene.render.resolution_y = size
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "AgX"
    scene.render.filepath = os.path.abspath(out)
    bpy.ops.render.render(write_still=True)
    print("rendered", out)


main()
