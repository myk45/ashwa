"""The valley's people: a Rajasthani farmer, a woman in a saree, a child and a hiker.

    blender -b --python assets/blender/people.py -- <out_dir> [farmer woman child hiker]

Each is sculpted as one implicit surface (body plus clothing volumes), painted per
vertex by region and skinned to a 15-bone biped rig (hips, spine, chest, neck, head,
upper arm / forearm, thigh / shin / foot per side) that BipedAnimator drives.
"""

import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import (MAT_CLOTH, MAT_HAIR, MAT_SKIN, Blobs, MeshBuilder, Rig, Vector, apply_weights,  # noqa: E402
                 bind_and_export, compute_weights, join, mesh_normals, mesh_positions, mix, noise, reset_scene,
                 set_vertex_data, smoothstep, srgb)
from horse import eye  # noqa: E402

PEOPLE = {
    "farmer": dict(height=1.70, build=1.0, skin="#8a5a3c", top="#f1ede2", bottom="#f4f1ea", accent="#d1342b",
                   accent2="#f2a516", hair="#1a1410", dress="kurta", headwear="turban", moustache=True),
    "woman": dict(height=1.60, build=0.92, skin="#9a6747", top="#b3203a", bottom="#e0702a", accent="#f2c230",
                  accent2="#2a62c9", hair="#120d0a", dress="saree", headwear="bun", moustache=False),
    "child": dict(height=1.18, build=0.85, skin="#93603f", top="#2f9e9a", bottom="#3a4a7a", accent="#f2c230",
                  accent2="#e34b2f", hair="#140f0b", dress="shirt", headwear="none", moustache=False),
    "hiker": dict(height=1.76, build=1.05, skin="#d9a982", top="#3a7d44", bottom="#4b4f58", accent="#d8572a",
                  accent2="#2b2b2b", hair="#5a3a22", dress="hiker", headwear="cap", moustache=False),
}


def joints(p):
    h = p["height"] / 1.70
    w = p["build"]
    j = {
        "hips": Vector((0, 0, 0.98 * h)),
        "spine": Vector((0, 0.0, 1.12 * h)),
        "chest": Vector((0, 0.01, 1.30 * h)),
        "neck": Vector((0, 0.02, 1.48 * h)),
        "head": Vector((0, 0.03, 1.58 * h)),
        "head_top": Vector((0, 0.03, 1.74 * h)),
    }
    for side, sx in (("L", 1), ("R", -1)):
        j[f"shoulder_{side}"] = Vector((0.19 * sx * w * h, 0.0, 1.43 * h))
        j[f"elbow_{side}"] = Vector((0.22 * sx * w * h, -0.02, 1.16 * h))
        j[f"wrist_{side}"] = Vector((0.23 * sx * w * h, 0.04, 0.92 * h))
        j[f"hand_{side}"] = Vector((0.23 * sx * w * h, 0.05, 0.84 * h))
        j[f"hip_{side}"] = Vector((0.095 * sx * w * h, 0.0, 0.94 * h))
        j[f"knee_{side}"] = Vector((0.1 * sx * w * h, 0.02, 0.51 * h))
        j[f"ankle_{side}"] = Vector((0.1 * sx * w * h, -0.01, 0.08 * h))
        j[f"toe_{side}"] = Vector((0.1 * sx * w * h, 0.15 * h, 0.02))
    return j


def make_rig(j):
    r = Rig()
    r.bone("hips", j["hips"], j["spine"])
    r.bone("spine", j["spine"], j["chest"], "hips")
    r.bone("chest", j["chest"], j["neck"], "spine")
    r.bone("neck", j["neck"], j["head"], "chest")
    r.bone("head", j["head"], j["head_top"], "neck")
    for s in ("L", "R"):
        r.bone(f"upperarm_{s}", j[f"shoulder_{s}"], j[f"elbow_{s}"], "chest")
        r.bone(f"forearm_{s}", j[f"elbow_{s}"], j[f"hand_{s}"], f"upperarm_{s}")
        r.bone(f"thigh_{s}", j[f"hip_{s}"], j[f"knee_{s}"], "hips")
        r.bone(f"shin_{s}", j[f"knee_{s}"], j[f"ankle_{s}"], f"thigh_{s}")
        r.bone(f"foot_{s}", j[f"ankle_{s}"], j[f"toe_{s}"], f"shin_{s}")
    return r


def sculpt(name, p, j):
    h = p["height"] / 1.70
    w = p["build"]
    b = Blobs(f"{name}_body", resolution=0.006)
    # torso
    b.ellipsoid(j["chest"] + Vector((0, 0.0, 0.03 * h)), (0.17 * w * h, 0.11 * h, 0.17 * h))
    b.ellipsoid(j["spine"], (0.15 * w * h, 0.1 * h, 0.14 * h))
    b.ellipsoid(j["hips"], (0.16 * w * h, 0.11 * h, 0.12 * h))
    if name == "woman":
        for sx in (1, -1):
            b.ball(j["chest"] + Vector((0.06 * sx, 0.07, 0.02)), 0.06)
    # neck and head
    b.limb(j["neck"] - Vector((0, 0, 0.04)), j["head"] + Vector((0, 0, 0.02)), 0.055 * h, 0.05 * h, n=3)
    hc = j["head"] + Vector((0, 0.01, 0.08 * h))
    b.ellipsoid(hc, (0.085 * h, 0.1 * h, 0.115 * h))
    b.ellipsoid(hc + Vector((0, 0.04 * h, -0.06 * h)), (0.065 * h, 0.07 * h, 0.06 * h))  # jaw
    b.ball(hc + Vector((0, 0.1 * h, -0.01 * h)), 0.022 * h)                               # nose
    for sx in (1, -1):
        b.ball(hc + Vector((0.035 * sx * h, 0.085 * h, 0.02 * h)), 0.018 * h, negative=True)  # eye sockets
        b.ball(hc + Vector((0.088 * sx * h, 0.0, 0.0)), 0.025 * h)                            # ears
    # arms and hands
    for s in ("L", "R"):
        b.limb(j[f"shoulder_{s}"], j[f"elbow_{s}"], 0.05 * w * h, 0.04 * h, n=4)
        b.limb(j[f"elbow_{s}"], j[f"wrist_{s}"], 0.04 * h, 0.032 * h, n=4)
        b.ellipsoid((j[f"wrist_{s}"] + j[f"hand_{s}"]) / 2, (0.025 * h, 0.04 * h, 0.06 * h))
        # legs and feet
        b.limb(j[f"hip_{s}"], j[f"knee_{s}"], 0.075 * w * h, 0.05 * h, n=5)
        b.limb(j[f"knee_{s}"], j[f"ankle_{s}"], 0.05 * h, 0.035 * h, n=5)
        b.ellipsoid((j[f"ankle_{s}"] + j[f"toe_{s}"]) / 2 + Vector((0, 0, 0.01)), (0.045 * h, 0.12 * h, 0.035 * h))
    # clothing volumes
    dress = p["dress"]
    if dress == "kurta":  # long shirt to the knees, loose dhoti
        b.ellipsoid(j["hips"] + Vector((0, 0, -0.12 * h)), (0.2 * w * h, 0.15 * h, 0.22 * h))
        for s in ("L", "R"):
            b.limb(j[f"hip_{s}"], j[f"ankle_{s}"] + Vector((0, 0, 0.12)), 0.1 * h, 0.075 * h, n=6)
    elif dress == "saree":  # a full skirt to the ankles plus the pallu over the shoulder
        for i in range(8):
            t = i / 7
            z = j["hips"].z - t * (j["hips"].z - 0.1 * h)
            r = (0.17 + 0.1 * t) * h
            b.ellipsoid((0, 0.0, z), (r, r * 0.85, 0.12 * h))
        b.limb(j["shoulder_L"] + Vector((0, -0.03, 0.03)), j["hips"] + Vector((-0.12 * h, -0.06, -0.15 * h)), 0.07, 0.09,
               n=6, flat=0.4)
    elif dress == "shirt":
        for s in ("L", "R"):
            b.limb(j[f"hip_{s}"], (j[f"hip_{s}"] + j[f"knee_{s}"]) / 2, 0.085 * h, 0.07 * h, n=3)
    elif dress == "hiker":
        b.ellipsoid(j["chest"] + Vector((0, -0.17 * h, 0.0)), (0.15 * h, 0.09 * h, 0.22 * h))     # backpack
        b.ellipsoid(j["chest"] + Vector((0, -0.21 * h, 0.17 * h)), (0.13 * h, 0.06 * h, 0.05 * h))  # bedroll
        for s in ("L", "R"):
            b.limb(j[f"hip_{s}"], j[f"knee_{s}"], 0.085 * h, 0.06 * h, n=4)
    # headwear and hair
    hw = p["headwear"]
    if hw == "turban":
        for i in range(4):
            b.ellipsoid(hc + Vector((0, -0.005, 0.05 * h + i * 0.025 * h)), ((0.11 - 0.012 * i) * h, (0.12 - 0.012 * i) * h,
                                                                             0.04 * h))
    elif hw == "bun":
        b.ellipsoid(hc + Vector((0, -0.01, 0.025 * h)), (0.092 * h, 0.105 * h, 0.105 * h))
        b.ball(hc + Vector((0, -0.1 * h, -0.02 * h)), 0.05 * h)
    elif hw == "cap":
        b.ellipsoid(hc + Vector((0, 0, 0.05 * h)), (0.094 * h, 0.105 * h, 0.08 * h))
        b.ellipsoid(hc + Vector((0, 0.1 * h, 0.04 * h)), (0.07 * h, 0.07 * h, 0.012 * h))
    else:
        b.ellipsoid(hc + Vector((0, -0.01, 0.03 * h)), (0.09 * h, 0.103 * h, 0.1 * h))
    if p["moustache"]:
        b.ellipsoid(hc + Vector((0, 0.095 * h, -0.04 * h)), (0.045 * h, 0.012 * h, 0.01 * h))
    return b.to_mesh(voxel=0.006, smooth_iters=3, target_faces=11000), hc


def paint_person(name, p, j, hc, pos, nrm, wts):
    h = p["height"] / 1.70
    skin = srgb(p["skin"])
    top, bottom = srgb(p["top"]), srgb(p["bottom"])
    accent, accent2, hair = srgb(p["accent"]), srgb(p["accent2"]), srgb(p["hair"])
    out = []
    for q, n, wd in zip(pos, nrm, wts):
        dom = max(wd.items(), key=lambda kv: kv[1])[0] if wd else "hips"
        z = q.z
        d_head = (q - hc).length
        mat = MAT_CLOTH
        fold = 0.9 + 0.12 * noise.noise(q * 14.0)
        if dom in ("head", "neck"):
            c, mat = skin, MAT_SKIN
            # hair / headwear on the top and back of the head
            top_of_head = (q - hc).normalized()
            if p["headwear"] == "turban" and z > hc.z + 0.03 * h:
                k = math.sin((z - hc.z) * 140.0 + math.atan2(q.x, q.y) * 2.0)
                c, mat = (accent if k > 0 else accent2) * fold, MAT_CLOTH
            elif p["headwear"] == "cap" and z > hc.z + 0.04 * h:
                c, mat = accent * fold, MAT_CLOTH
            elif (top_of_head.z > 0.25 or (top_of_head.y < -0.2 and z > hc.z - 0.07 * h)) and p["headwear"] != "turban":
                c, mat = hair, MAT_HAIR
            if p["moustache"] and abs(q.x) < 0.045 and q.y > hc.y + 0.08 * h and abs(z - (hc.z - 0.04 * h)) < 0.014:
                c, mat = hair, MAT_HAIR
            if p["headwear"] == "turban" and z < hc.z + 0.03 * h and top_of_head.y < -0.3:
                c, mat = hair, MAT_HAIR
        elif dom.startswith("forearm") and z < j["wrist_L"].z + 0.05:
            c, mat = skin, MAT_SKIN
            if name == "woman" and abs(z - j["wrist_L"].z) < 0.03:
                c, mat = accent, MAT_CLOTH  # bangles
        elif dom.startswith("foot") or (dom.startswith("shin") and z < 0.12 * h):
            c, mat = (srgb("#5a3a22") if name != "hiker" else srgb("#3a2a1e")) * fold, MAT_CLOTH
            if name in ("farmer", "woman") and z > 0.03:
                c, mat = skin, MAT_SKIN  # sandals: bare feet above the sole
        else:
            upper = z > j["hips"].z - 0.02
            if p["dress"] == "kurta":
                c = top if z > j["knee_L"].z + 0.05 else bottom
                if upper and abs(q.x) < 0.02 and q.y > 0 and z > j["chest"].z:
                    c = accent2  # placket
            elif p["dress"] == "saree":
                c = top if z > j["spine"].z + 0.02 else bottom
                # gold border at the hem and along the pallu
                if z < 0.16 * h or (dom in ("chest", "upperarm_L") and q.y < -0.02 and q.x > 0.05):
                    c = accent
                if dom == "spine" and z < j["spine"].z + 0.03:
                    c, mat = skin, MAT_SKIN  # bare midriff
            elif p["dress"] == "shirt":
                c = top if upper else bottom
                if upper and int((z * 30.0)) % 2 == 0 and z > j["spine"].z:
                    c = top * 0.8  # stripes
                if dom.startswith("shin") or (dom.startswith("upperarm") and z < j["elbow_L"].z + 0.06):
                    c, mat = skin, MAT_SKIN
            else:  # hiker
                c = top if upper else bottom
                if q.y < -0.12 * h and z > j["spine"].z - 0.05:
                    c = accent if z < j["chest"].z + 0.2 * h else srgb("#c9b98f")
            c = c * fold
        out.append((c, mat))
    return out


def build_person(name, out_dir):
    reset_scene()
    p = PEOPLE[name]
    j = joints(p)
    rig = make_rig(j)
    body, hc = sculpt(name, p, j)
    h = p["height"] / 1.70

    def cand(q):
        sd = "L" if q.x >= 0 else "R"
        names = ["hips", "spine", "chest", "neck", "head"]
        arm_zone = abs(q.x) > 0.13 * p["build"] * h and q.z > j["hips"].z - 0.15
        if arm_zone:
            names += [f"upperarm_{sd}", f"forearm_{sd}"]
        if q.z < j["hips"].z + 0.02 and not arm_zone:
            names += [f"thigh_{sd}", f"shin_{sd}", f"foot_{sd}"]
            if q.z < j["hips"].z - 0.15:
                names = [n for n in names if n not in ("spine", "chest", "neck", "head")]
        if q.z > j["neck"].z - 0.03:
            names = ["chest", "neck", "head"]
        return names

    pos = mesh_positions(body)
    nrm = mesh_normals(body)
    wts = compute_weights(pos, rig, cand, power=5.0)
    # the saree skirt mostly follows the hips so it doesn't tear between the legs
    if p["dress"] == "saree":
        for i, q in enumerate(pos):
            if q.z < j["hips"].z - 0.05 and abs(q.x) < 0.32 * h:
                wd = wts[i]
                legs = sum(v for k, v in wd.items() if k.startswith(("thigh", "shin", "foot")))
                keep = 0.35
                new = {k: (v * keep if k.startswith(("thigh", "shin", "foot")) else v) for k, v in wd.items()}
                new["hips"] = new.get("hips", 0.0) + legs * (1 - keep)
                total = sum(new.values())
                wts[i] = {k: v / total for k, v in new.items()}
    painted = paint_person(name, p, j, hc, pos, nrm, wts)
    set_vertex_data(body, [c for c, _ in painted], [(m, 0.0) for _, m in painted])
    apply_weights(body, wts)

    xb = MeshBuilder()
    for sx in (1, -1):
        eye(xb, hc + Vector((0.035 * sx * h, 0.088 * h, 0.02 * h)), 0.012 * h, Vector((0.25 * sx, 1, 0)), {"head": 1.0})
    if name == "farmer":  # a shepherd's staff would clash with the hands; a shawl tassel instead
        pass
    extra = xb.build("extras", recalc_normals=True)
    apply_weights(extra, xb.weights_hint)
    obj = join([body, extra], f"person_{name}")
    arm = rig.build("rig")
    bind_and_export(obj, arm, os.path.join(out_dir, f"person_{name}.glb"))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out_dir = argv[0] if argv else "assets/models"
    for n in argv[1:] or list(PEOPLE):
        build_person(n, out_dir)


if __name__ == "__main__":
    main()
