"""Convert the supplied preassembled Rocky statue to the embedded, five-limb mesh.

Run from this checkout using Blender 4.4 or later:
    blender --background --factory-startup --python esp32s3_holo/tools/export_rocky.py
Optional after --: --input path/to/statue_unsupported.stl --faces 2400 --output path
"""

import argparse
import math
from pathlib import Path
import sys

import bpy
import numpy as np


PROJECT = Path(__file__).resolve().parents[1]
SOURCE = PROJECT / "3d char/rocky-statue-figure-files/statue_unsupported/statue_unsupported.stl"
OUTPUT = PROJECT / "HoloAvatar/rocky_mesh.h"
# In the supplied sculpt's millimetre coordinates. Five disconnected limbs emerge
# outside this cylindrical section through the torso, even where they overlap in plan.
BODY_CENTER = np.array([-7., 8.])
SHOULDER_RADIUS = 23.5


def simplify(source, target):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.stl_import(filepath=str(source), forward_axis='Y', up_axis='Z')
    obj = bpy.context.selected_objects[0]
    original = len(obj.data.polygons)
    decimate = obj.modifiers.new(name="Silhouette", type='DECIMATE')
    decimate.ratio = min(1., target / original)
    decimate.use_collapse_triangulate = True
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=decimate.name)
    obj.data.calc_loop_triangles()
    points = np.array([obj.matrix_world @ v.co for v in obj.data.vertices])
    triangles = np.array([tuple(t.vertices) for t in obj.data.loop_triangles])
    print(f"{source.name}: {original} source triangles -> {len(triangles)}", flush=True)
    return points, triangles


def rig(points, faces):
    radius = np.linalg.norm(points[:, :2] - BODY_CENTER, axis=1)
    edges = [set() for _ in points]
    for a, b, c in faces:
        edges[a].update((b, c))
        edges[b].update((c, a))
        edges[c].update((a, b))
    unseen = set(np.flatnonzero(radius >= SHOULDER_RADIUS))
    limbs = []
    while unseen:
        todo = [unseen.pop()]
        component = todo.copy()
        while todo:
            neighbours = edges[todo.pop()] & unseen
            component.extend(neighbours)
            todo.extend(neighbours)
            unseen.difference_update(neighbours)
        if len(component) > 15 and np.max(radius[component]) > 32:
            limbs.append(component)
    if len(limbs) != 5:
        raise ValueError(f"Expected five limb components, found {len(limbs)}: "
                         f"{[len(c) for c in limbs]}")

    def insertion(component):
        rim = [i for i in component if any(radius[j] < SHOULDER_RADIUS for j in edges[i])]
        return np.median(points[rim], axis=0)

    def angle(component):
        x, y = insertion(component)[:2] - BODY_CENTER
        return math.atan2(y, x) % (2 * math.pi)

    groups = np.zeros(len(points), dtype=int)
    joints = [[*BODY_CENTER, 50.]]
    for group, component in enumerate(sorted(limbs, key=angle), 1):
        groups[component] = group
        joints.append(insertion(component))
    return groups, np.array(joints)


def write_header(path, points, faces, groups, joints):
    # Preserve outward winding. Model X=source X, model Y=source Z, model Z=-source Y.
    scale = 1000 / np.linalg.norm(points[:, :2] - BODY_CENTER, axis=1).max()
    origin = np.array([*BODY_CENTER, points[:, 2].min()])

    def quantize(values):
        u = (values - origin) * scale
        return np.rint(np.column_stack((u[:, 0], u[:, 2], -u[:, 1]))).astype(int)

    coords = quantize(points)
    pivots = quantize(joints)
    centers = points[faces].mean(axis=1)
    norms = np.cross(points[faces[:, 1]] - points[faces[:, 0]],
                     points[faces[:, 2]] - points[faces[:, 0]])
    norms /= np.maximum(np.linalg.norm(norms, axis=1, keepdims=True), 1.e-12)
    # STL has no texture. Colour contiguous dorsal ridges, undersides and lower
    # extremities differently so the printed surface still reads at LCD resolution.
    materials = np.ones(len(faces), dtype=int)
    torso = np.count_nonzero(groups[faces], axis=1) < 2
    materials[torso] = 0
    materials[(centers[:, 2] > 49) & (norms[:, 2] > .52)] = 2
    materials[(centers[:, 2] < 17) | ((norms[:, 2] < -.7) & torso)] = 3
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w', encoding='utf-8', newline='\n') as h:
        h.write("// Generated from the supplied Rocky statue by tools/export_rocky.py.\n")
        h.write("#pragma once\n#include <stdint.h>\n\nnamespace rocky {\n")
        h.write("struct Vertex { int16_t x, y, z; uint8_t group; };\n")
        h.write("struct Face { uint16_t a, b, c; uint8_t material; };\n")
        h.write("struct Joint { int16_t x, y, z; };\n")
        h.write("static const Vertex vertices[] = {\n")
        for (x, y, z), group in zip(coords, groups):
            h.write(f"    {{{x}, {y}, {z}, {group}}},\n")
        h.write("};\nstatic const Face faces[] = {\n")
        for (a, b, c), material in zip(faces, materials):
            h.write(f"    {{{a}, {b}, {c}, {material}}},\n")
        h.write("};\nstatic const Joint joints[6] = {\n")
        for x, y, z in pivots:
            h.write(f"    {{{x}, {y}, {z}}},\n")
        h.write("};\nstatic const uint16_t vertexCount = sizeof(vertices) / sizeof(vertices[0]);\n")
        h.write("static const uint16_t faceCount = sizeof(faces) / sizeof(faces[0]);\n")
        h.write("} // namespace rocky\n")
    print(f"{path}: bounds {coords.min(0)}..{coords.max(0)}, joints {pivots.tolist()}")
    print(f"Vertices by group: {np.bincount(groups).tolist()}")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', type=Path, default=SOURCE)
    parser.add_argument('--output', type=Path, default=OUTPUT)
    parser.add_argument('--faces', type=int, default=2400)
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    if not 300 <= args.faces <= 32000:
        parser.error('Choose a triangle budget between 300 and 32000.')
    points, triangles = simplify(args.input, args.faces)
    groups, joints = rig(points, triangles)
    write_header(args.output, points, triangles, groups, joints)
