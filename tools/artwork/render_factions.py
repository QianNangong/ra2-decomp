# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the three-faction icon with Blender 5.2 in background mode.

blender --background --factory-startup --python-exit-code 1 --python tools/artwork/render_factions.py

The default output directory is build/modern/emblem. This is an optional
authoring tool. A normal build consumes the checked-in ICO directly.
The meshes and material nodes use no files from either installed game.

Drawing coordinates run right and down. One unit is 0.01 metres in the
scene. Positive Z points towards the orthographic camera.
"""

import argparse
import math
from pathlib import Path
import struct
import sys
import zlib

import bpy
from mathutils import Matrix, Vector, Euler

sin, cos, rad, pi = math.sin, math.cos, math.radians, math.pi
S = 0.01
OUTPUT = Path(__file__).resolve().parents[2] / 'build' / 'modern' / 'emblem'
# Render each pixel size from geometry. Keep the finest grooves and filings
# for large icons. Below 40px, broader feathers and edge lights read better.
TIERS = ((16, 20, 24, 32), (40, 48, 64, 96), (128, 192, 256))
# Centre X and Y, depth, drawing scale, X tilt, Y tilt, clockwise roll.
PLACEMENT = {
    'A': (512, 348, -168, 1.54, -9, 10, 0.3),
    'Y': (268, 662, 124, 1.137, -9, -19, 4.25),
    'S': (695, 679, 392, 1.249, -8, 18, 6),
}


def build_scene(detail, args):
    """Assemble the camera, lighting, materials and the three emblem groups."""
    tiny = detail == 0
    small = detail < 2
    active = center = col = None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.name = 'Red Alert 2 & Yuri’s Revenge'
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = args.samples
    scene.cycles.use_denoising = True
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 2
    scene.cycles.glossy_bounces = 4
    scene.cycles.sample_clamp_indirect = 5
    scene.cycles.seed = 42
    scene.render.resolution_x = scene.render.resolution_y = args.size
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.image_settings.color_depth = '8'
    scene.render.image_settings.compression = 60
    scene.render.image_settings.color_management = 'FOLLOW_SCENE'
    scene.render.use_stamp_filename = False
    scene.render.use_file_extension = True
    scene.view_settings.view_transform = 'Khronos PBR Neutral'
    scene.view_settings.look = 'None'
    scene.view_settings.exposure = -0.52
    scene.render.dither_intensity = 0.4
    scene.world = bpy.data.worlds.new('Studio / dark blue-grey bounce')
    world = scene.world.node_tree.nodes.get('Background')
    world.inputs[0].default_value = (0.22, 0.26, 0.35, 1)
    world.inputs[1].default_value = 0.37

    def optical_glow():
        """A small halation from the inlaid glass only, not from white metal."""
        scene.view_layers[0].use_pass_emit = True
        tree = bpy.data.node_groups.new('Accent lighting / masked bloom', 'CompositorNodeTree')
        scene.compositing_node_group = tree
        tree.interface.new_socket(name='Image', in_out='OUTPUT', socket_type='NodeSocketColor')

        def node(kind, title, x, y):
            n = tree.nodes.new(kind)
            n.label = title
            n.location = (x, y)
            return n

        source = node('CompositorNodeRLayers', 'Cycles', -580, 0)
        finish = node('NodeGroupOutput', 'Premultiplied icon', 755, 0)
        composite = source.outputs['Image']
        for i, (blur_width, opacity) in enumerate(((11, 0.30), (41, 0.17))):
            halo = node('CompositorNodeBlur', 'Glass halo', -360 + i * 200, -270 - i * 260)
            radius = blur_width * args.size / 1024
            halo.inputs['Size'].default_value = (radius, radius)
            tree.links.new(source.outputs['Emission'], halo.inputs['Image'])
            mask = node('CompositorNodeSetAlpha', 'Clip to metal', -130 + i * 200, -280 - i * 260)
            tree.links.new(source.outputs['Alpha'], mask.inputs['Alpha'])
            tree.links.new(halo.outputs[0], mask.inputs['Image'])
            blend = node('ShaderNodeMix', 'Optical spill', 100 + i * 230, 55)
            blend.data_type = 'RGBA'
            blend.blend_type = 'ADD'
            blend.clamp_result = False
            blend.inputs[0].default_value = opacity
            tree.links.new(composite, blend.inputs[6])
            tree.links.new(mask.outputs[0], blend.inputs[7])
            composite = blend.outputs[2]
        tree.links.new(composite, finish.inputs[0])

    optical_glow()

    def rgb(color):
        def lin(c):
            return ((c / 255 + 0.055) / 1.055) ** 2.4 if c > 10 else c / 3294.6

        return tuple(lin(int(color[i : i + 2], 16)) for i in (0, 2, 4)) + (1,)

    def collection(name):
        col = bpy.data.collections.new(name)
        scene.collection.children.link(col)
        return col

    studio = collection('00   |   Orthographic camera and studio')

    def add(name, data, col=studio):
        obj = bpy.data.objects.new(name, data)
        col.objects.link(obj)
        return obj

    cam = add('Icon · 1:1', bpy.data.cameras.new('Orthographic lens'))
    scene.camera = cam
    cam.location = (0, 0, 26)
    cam.data.type = 'ORTHO'
    cam.data.ortho_scale = 10.24
    cam.data.clip_end = 150
    cam.data.passepartout_alpha = 0.92

    def softbox(name, pos, power, width, height, color, aim=(0, 0, 0.6), roll=0):
        data = bpy.data.lights.new(name, 'AREA')
        data.energy = power
        data.shape = 'RECTANGLE'
        data.size = width
        data.size_y = height
        data.color = rgb(color)[:3]
        obj = add(name, data)
        obj.location = pos
        obj.rotation_euler = (
            (Vector(aim) - Vector(pos)).to_track_quat('-Z', 'Y').to_matrix()
            @ Matrix.Rotation(rad(roll), 3, 'Z')
        ).to_euler()
        return obj

    def lighting():
        softbox('01   Left · porcelain', (-6.0, 7.5, 11.0), 1120, 7, 5, 'e6efff', roll=-15)
        softbox('02   Right · tungsten', (8.0, 1.8, 6.2), 740, 3.2, 8, 'ffddaf', roll=-20)
        softbox('03   High silver strip', (0.4, 10, 4.4), 790, 13, 1.4, 'd7e9ff')
        softbox('04   Blue kicker', (-9, -0.5, 3.0), 820, 2, 8, '739aff', roll=20)
        softbox('05   Low fill', (1, -8.5, 6.0), 610, 8, 2, 'adb7ff', roll=-15)
        softbox('06   Specular softbox', (-2, 1, 15), 480, 7, 2.4, 'ffffff', roll=-30)
        softbox('07   Back edge', (6, 8, -1.5), 840, 8, 2, '9ccdff')
        softbox(
            '08   Silver highlight',
            (-3.7, 3.0, 5.9),
            143,
            2.4,
            4.9,
            'feffff',
            aim=(-2.6, 1.5, 0.55),
            roll=-35,
        )
        softbox('09   Warm strip', (4.7, -3.7, 9.4), 126, 4.8, 1.2, 'ffd496', aim=(2, -3, 1), roll=28)
        softbox('10   Top bounce', (-0.45, 5.3, 7.7), 142, 2.2, 3.0, 'dbe9ff', aim=(-0.45, 4.2, 0.6))
        softbox('11   Lilac rear edge', (-7.4, 1.7, 2.8), 100, 2.8, 1.6, 'cd8fff', aim=(-3, -1, 1.5), roll=20)
        softbox('12   Rim · right', (8.7, -5.3, 2.5), 255, 5, 2.2, 'ffb764', aim=(2, -2, 3.5), roll=60)

    lighting()

    def mat(name, color, metal=0.8, rough=0.28, coat=0.18, grain=0, patina=0, glow=None):
        m = bpy.data.materials.new(name)
        m.diffuse_color = rgb(color)
        m.roughness = rough
        m.metallic = metal
        nt = m.node_tree
        nd = nt.nodes
        p = nd.get('Principled BSDF')
        p.location = (270, 0)
        nd.get('Material Output').location = (600, 0)
        p.inputs['Base Color'].default_value = rgb(color)
        p.inputs['Metallic'].default_value = metal
        p.inputs['Roughness'].default_value = rough
        p.inputs['Coat Weight'].default_value = coat
        p.inputs['Coat Roughness'].default_value = 0.22
        if glow:
            p.inputs['Emission Color'].default_value = rgb(glow[0])
            p.inputs['Emission Strength'].default_value = glow[1]

        def node(kind, x, y):
            n = nd.new('ShaderNode' + kind)
            n.location = (x, y)
            return n

        def link(n, s, node, d):
            nt.links.new(n.outputs[s], node.inputs[d])

        if detail > 0 and (grain or patina):
            space = node('TexCoord', -1050, 10)

            def noise(y, scale, d=2.0):
                n = node('TexNoise', -800, y)
                n.inputs['Scale'].default_value = scale
                n.inputs['Detail'].default_value = d
                n.inputs['Roughness'].default_value = 0.68
                link(space, 'Object', n, 'Vector')
                return n

            if patina:
                oxide = noise(370, 3.6, 5)
                ramp = node('ValToRGB', -420, 360)
                r = ramp.color_ramp
                r.elements[0].position = 0.28
                r.elements[0].color = tuple(c * (1 - patina) for c in rgb(color)[:3]) + (1,)
                r.elements[1].position = 0.68
                r.elements[1].color = rgb(color)
                link(oxide, 'Fac', ramp, 'Fac')
                link(ramp, 'Color', p, 'Base Color')
            if grain:
                grit = noise(-30, 38, 3)
                rn = node('MapRange', -410, 15)
                rn.inputs['From Min'].default_value = 0.16
                rn.inputs['From Max'].default_value = 0.82
                rn.inputs['To Min'].default_value = max(0.06, rough - grain * 0.23)
                rn.inputs['To Max'].default_value = min(0.85, rough + grain * 0.36)
                link(grit, 'Fac', rn, 'Value')
                link(rn, 0, p, 'Roughness')
                bump = node('Bump', -120, -200)
                bump.inputs['Strength'].default_value = grain
                bump.inputs['Distance'].default_value = 0.026
                link(grit, 'Fac', bump, 'Height')
                link(bump, 0, p, 'Normal')
            if detail == 2 and grain > 0.04:
                # Brushed metal. A sparse second frequency gives a few long,
                # bright scratches without raster textures or external files.
                axes = node('Mapping', -1080, -400)
                axes.inputs['Scale'].default_value = (2.9, 95, 6.6)
                axes.inputs['Rotation'].default_value[2] = 0.267
                link(space, 'Object', axes, 'Vector')
                lines = node('TexNoise', -813, -483)
                lines.inputs['Scale'].default_value = 2.3
                lines.inputs['Detail'].default_value = 2.0
                link(axes, 0, lines, 'Vector')
                edge_map = node('ValToRGB', -543, -465)
                edge_map.color_ramp.elements[0].position = 0.625
                edge_map.color_ramp.elements[1].position = 0.727
                link(lines, 'Fac', edge_map, 0)
                fine = node('Bump', 30, -570)
                fine.inputs['Strength'].default_value = 0.165 if patina > 0.4 else 0.057
                fine.inputs['Distance'].default_value = 0.0018
                fine.invert = True
                link(edge_map, 0, fine, 'Height')
                link(bump, 0, fine, 'Normal')
                link(fine, 0, p, 'Normal')
        return m

    black = mat('Blackened steel', '111523', 0.80, 0.32, 0.08, 0.08)
    edge = mat('Cold rolled edge', '52617c', 0.88, 0.23, 0.16, 0.06, 0.25)
    silver = mat('White nickel', 'cbdaf3', 0.79, 0.234, 0.26, 0.086, 0.22)
    bright = mat('Rhodium · polish', 'fafdff', 0.78, 0.20, 0.25, 0.062, 0.12)
    chrome = mat('Polished blue steel', '788caa', 0.92, 0.21, 0.2, 0.055, 0.18)
    gun = mat('Gunmetal', '35425c', 0.84, 0.32, 0.2, 0.22, 0.52)
    cyan = mat('Arc blue', '00a7ef', 0.45, 0.25, 0.14, glow=('00bdff', 2.31))
    ice = mat('Ice edge', '73dbff', 0.42, 0.27, 0.16, glow=('65d5ff', 2.32))
    indigo = mat(
        'Cobalt underlay', '0265be', 0.54, 0.27, 0.22, 0.095, glow=('0086f9', 1.23 if tiny else 0.68)
    )
    blue = mat('Petrol steel', '255779', 0.82, 0.31, 0.18, 0.41, 0.78)
    redblack = mat('Blackened iron', '390e0b', 0.78, 0.33, 0.15, 0.35, 0.75)
    gold = mat('Rich brass', 'ffbf00', 0.60, 0.26, 0.30, 0.075, 0.11, glow=('ffab00', 0.34))
    lemon = mat('Bright brass', 'ffec2d', 0.54, 0.25, 0.23, 0.08, 0.11, glow=('ffe211', 0.53))
    bronze = mat('Bronze edge', 'a2470e', 0.81, 0.29, 0.22, 0.13, 0.28)
    copper = mat('Hammered gold', 'ffb956', 0.69, 0.29, 0.18, 0.16, 0.40)
    amber = mat('Molten glass', 'ff6401', 0.59, 0.25, 0.1, glow=('ff2c00', 0.22 if tiny else 1.25))
    yellow = mat('Hot gold edge', 'ffd304', 0.58, 0.26, 0.08, glow=('ffcc00', 0.36 if tiny else 1.37))
    smoke = mat('Titanium · smoked', '393450', 0.78, 0.28, 0.18, 0.21, 0.55)

    alloy = mat('Duralumin', 'aebed8', 0.84, 0.25, 0.25, 0.10, 0.31)
    sickle = mat(
        'Scythe · bronze band',
        'c66e28',
        0.78,
        0.26,
        0.18,
        0.13,
        0.28,
        glow=('ffd212', 0.61) if tiny else (('ffc015', 0.125) if small else None),
    )
    goldface = mat(
        'Honey gold',
        'd27f3f',
        0.66,
        0.34,
        0.12,
        0.19,
        0.40,
        glow=('ffda15', 0.76) if tiny else (('ffcc33', 0.175) if small else None),
    )
    # Each group is an independent assembly with a single transform. No textures
    # or geometry are read from the original games.
    groups = {}

    def assembly(key, title, origin):
        nonlocal active, center, col
        col = collection(title)
        active = add(title, None, col)
        active.empty_display_type = 'PLAIN_AXES'
        active.empty_display_size = 0.32
        groups[key] = active
        center = origin

    def loc(p):
        return ((p[0] - center[0]) * S, (center[1] - p[1]) * S, p[2] * S)

    def geo(name, points, faces, materials, indices=None, bevel=0, segments=3, smooth=()):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata([loc(p) for p in points], [], faces)
        for m in materials:
            mesh.materials.append(m)
        mesh.update()
        if indices:
            for f, v in zip(mesh.polygons, indices):
                f.material_index = v
        for i in smooth:
            mesh.polygons[i].use_smooth = True
        obj = add(name, mesh, col)
        obj.parent = active
        if bevel > 0.001:
            b = obj.modifiers.new('Machined edge', 'BEVEL')
            b.width = bevel * S
            b.segments = segments
            b.limit_method = 'ANGLE'
            b.angle_limit = rad(22)
            b.use_clamp_overlap = True
            b.harden_normals = True
            b.loop_slide = True
            w = obj.modifiers.new('Weighted face normals', 'WEIGHTED_NORMAL')
            w.keep_sharp = True
            w.weight = 50
        return obj

    def area(poly):
        return sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(poly, poly[1:] + poly[:1])) * 0.5

    def mix(a, b, t):
        return tuple(x + (y - x) * t for x, y in zip(a, b))

    def offset(p, dx=0, dy=0):
        return [(x + dx, y + dy) for x, y in p]

    def scaled(p, c, k, l=None):
        if l is None:
            l = k
        return [(c[0] + (x - c[0]) * k, c[1] + (y - c[1]) * l) for x, y in p]

    def polar(c, r, angle):
        a = rad(angle)
        return (c[0] + cos(a) * r, c[1] + sin(a) * r)

    def ring(c, r, n=48, a=0):
        return [polar(c, r, a + 360 * i / n) for i in range(n)]

    def curve(a, b, c, d, steps=12):
        return [
            mix(mix(mix(a, b, t), mix(b, c, t), t), mix(mix(b, c, t), mix(c, d, t), t), t)
            for t in (i / steps for i in range(1, steps + 1))
        ]

    def path(start, *nodes):
        arr = [start]
        for node in nodes:
            if isinstance(node[0], tuple):
                arr.extend(curve(arr[-1], *node))
            else:
                arr.append(node)
        return arr

    def inset(poly, dist):
        # Offset edges until they meet at a mitre. Local clockwise normal.
        if abs(dist) < 1e-6:
            return list(poly)
        sign = 1 if area(poly) > 0 else -1
        ans = []
        for a, b, c in zip(poly[-1:] + poly[:-1], poly, poly[1:] + poly[:1]):

            def N(p, q):
                dx, dy = q[0] - p[0], q[1] - p[1]
                r = math.hypot(dx, dy)
                return -dy / r, dx / r

            u, v = N(a, b), N(b, c)
            inv = sign * dist / max(0.045, 1 + u[0] * v[0] + u[1] * v[1])
            ans.append((b[0] + (u[0] + v[0]) * inv, b[1] + (u[1] + v[1]) * inv))
        return ans

    def loft(name, loops, materials, bevel=0, segments=3, close=True):
        # Each loop is (contour, z), from the back to the polished face.
        n = len(loops[0][0])
        pts = []
        fs = []
        idx = []
        ccw = area(loops[0][0]) < 0
        for i, (contour, z) in enumerate(loops):
            assert len(contour) == n, (name, len(contour), n)
            for p in contour if ccw else reversed(contour):
                pts.append((p[0], p[1], z if len(p) < 3 else p[2]))
            if i == 0 and close:
                fs.append(tuple(reversed(range(n))))
                idx.append(0)
            if i:
                for j in range(n):
                    a = (i - 1) * n + j
                    b = (i - 1) * n + (j + 1) % n
                    fs.append((a, b, b + n, a + n))
                    idx.append(min(i - 1, len(materials) - 1))
        if close:
            fs.append(tuple(range(len(pts) - n, len(pts))))
            idx.append(len(materials) - 1)
        return geo(name, pts, fs, materials, idx, bevel, segments)

    def plate(name, p, z0, z1, m, b=0, side=None):
        return loft(name, [(p, z0), (p, z1)], [side or m, m], b)

    def cut(name, p, steps, cap, bevel=0):
        return loft(
            name, [(inset(p, d), z) for d, z, m in steps], [m for _, _, m in steps[1:]] + [cap], bevel
        )

    def facet(name, p, material):
        pts = list(p)
        if area(pts) > 0:
            pts.reverse()
        return geo(name, pts, [tuple(range(len(pts)))], [material])

    def rod(name, start, end, r, m, ends=None, facets=32):
        axis = Vector(loc(end)) - Vector(loc(start))
        T = axis.normalized()
        U = T.cross(Vector((0, 0, 1))).normalized()
        V = T.cross(U).normalized()
        point = Vector(loc(start))
        if ends is None:
            l = axis.length
            ends = [(0, 0.84), (0.23 * r * S / l, 1), (1 - 0.23 * r * S / l, 1), (1, 0.84)]
        points = []
        fs = []
        smooth = []
        for i, (t, sz) in enumerate(ends):
            for j in range(facets):
                a = 2 * pi * j / facets
                x, y, z = point + axis * t + (U * cos(a) + V * sin(a)) * sz * r * S
                points.append((x / S + center[0], center[1] - y / S, z / S))
            if i > 0:
                for j in range(facets):
                    a = (i - 1) * facets + j
                    b = (i - 1) * facets + (j + 1) % facets
                    smooth.append(len(fs))
                    fs.append((a, b, b + facets, a + facets))
        fs.append(list(reversed(range(facets))))
        fs.append(list(range(len(points) - facets, len(points))))
        return geo(name, points, fs, [m], smooth=smooth)

    def ridge(name, rows, materials, bevel=0):
        # Rails from left to right, forming a folded sheet. Orient the normals.
        n = len(rows[0])
        v = list(p for r in rows for p in r)
        faces = []
        idx = []
        for i in range(len(rows) - 1):
            for j in range(n - 1):
                a = i * n + j
                ids = [a, a + 1, a + 1 + n, a + n]
                if area([v[k] for k in ids]) > 0:
                    ids.reverse()
                faces.append(ids)
                idx.append(min(i, len(materials) - 1))
        return geo(name, v, faces, materials, idx, bevel)

    def eagle():
        assembly('A', '01   |   Allies   ·   nickel and blue enamel', (0, 200))
        platinum = mat('Platinum / wings', 'edf5ff', 0.73, 0.218, 0.17, 0.068, 0.14, glow=('c6e6ff', 0.065))
        snow = mat('Platinum / crest', 'edf6ff', 0.73, 0.234, 0.14, 0.04, 0.09, glow=('e1eeff', 0.090))
        # A tall inverted triangle encloses the seven small tail feathers.
        tri = [(-178, 10), (178, 10), (0, 401)]
        sides = mat('Shield / coarsely milled sides', '425570', 0.87, 0.31, 0.12, 0.25, 0.49)
        frame = mat('Shield / raised collar', 'a9c2dd', 0.89, 0.23, 0.19, 0.12, 0.30)
        lip = mat('Shield / interior reveal', '183855', 0.90, 0.26, 0.14, 0.20, 0.61)
        cut(
            'Shield / nickel bezel',
            tri,
            [
                (8, -56, black),
                (1.5, -51, sides),
                (0, -48, gun),
                (0, -2, sides),
                (1, 2, chrome),
                (4.5, 9, alloy),
                (6.5, 10.2, silver),
                (11, 10.2, frame),
                (13, 9, chrome),
                (15, 6, sides),
                (17, -7, lip),
                (18, -10, gun),
            ],
            black,
            0.58,
        )
        plate('Shield / inset blue steel', inset(tri, 19.2), -17, -8.6, blue, 0.7)
        cut(
            'Shield / fine inner moulding',
            inset(tri, 21),
            [(0, -9, gun), (0, -7.2, lip), (1, -6.1, edge), (2.5, -6.2, gun), (4, -9.0, lip)],
            blue,
            0.33,
        )
        tail = [(-58, 206), (-23, 173), (0, 180), (23, 173), (58, 206), (0, 336)]
        plate('Tail / blue recess', inset(tail, -4), -11, 6, indigo, 1.4)
        plate('Tail / arc light', tail, 5, 9, cyan, 1.5)
        plate('Tail / sky line', inset(tail, 2.2), 8, 10, ice, 0.67)
        plate('Tail / socket', inset(tail, 4), 8, 12, gun, 1)
        tips = [(-52, 207), (-36, 248), (-17, 285), (0, 324), (17, 285), (36, 248), (52, 207)]
        fingers = [(-17, 178), (-12, 182), (-6, 185), (0, 189), (6, 185), (12, 182), (17, 178)]
        for i, (end, start) in enumerate(zip(tips, fingers)):
            left = mix(tips[i - 1], end, 0.51) if i else (-48, 202)
            right = mix(end, tips[i + 1], 0.49) if i < 6 else (48, 202)
            u, v, f = (*left, 15), (*right, 15), (*end, 18)
            s = (*start, 32)
            facet('Tail / quill %02d A' % i, [u, s, f], platinum)
            facet('Tail / quill %02d B' % i, [s, v, f], alloy if i != 3 else bright)
        # The tips lie on a cut, segmented outline. Their roots form the
        # characteristic diagonal notch on both sides of the breastplate.
        rim = [
            (312, 0),
            (309, 25),
            (299, 51),
            (280, 76),
            (255, 98),
            (225, 118),
            (192, 135),
            (155, 151),
            (117, 164),
        ]
        if detail == 0:
            rim = rim[::2]
        for sign, prefix in ((1, 'Right'), (-1, 'Left')):

            def sym(p):
                return [(sign * pt[0], *pt[1:]) for pt in p]

            profile = [(36, 98), (54, 56)] + rim + [(50, 118)]
            wing = sym(profile)
            plate(prefix + ' / wing housing', wing, -11, 15, edge, 2.25, gun)
            if small:
                plate(prefix + ' / oxidized outline', inset(wing, -7.0 if tiny else -3.6), 1, 19, black, 0.85)
            lightpath = [(42, 102), (118, 158), (225, 117), (193, 139), (117, 170), (40, 119)]
            plate(prefix + ' / wing illumination', sym(lightpath), 1, 14, indigo, 1.5)
            plate(
                prefix + ' / blue leading line',
                sym([(40, 107), (118, 157), (199, 133), (117, 166), (40, 115)]),
                13,
                17,
                cyan,
                0.72,
            )
            plate(
                prefix + ' / wing filament',
                sym([(44, 112), (118, 161), (172, 143), (117, 164), (44, 115)]),
                16,
                17.7,
                ice,
                0.35,
            )
            plate(prefix + ' / feather lining', inset(wing, 2), 14, 18, black if tiny else chrome, 1.2)
            ns = len(rim) - 1
            # Each feather has a folded top plane and side return.
            rails = []
            for i, (u, v) in enumerate(rim):
                t = i / ns
                rails.append(
                    [
                        (54 - 14 * t, 57 + 54 * t, 39 + 1.6 * t),
                        (78 + 19 * t, 50.5 + 82 * t, 42 - 10 * t),
                        (u - 2.3, v + 1.0, 33 - 5 * t),
                    ]
                )
            for i in range(ns):
                lo, hi = rails[i], rails[i + 1]
                gap = 0.035 if detail > 0 else 0.079

                def rail_at(t, dh):
                    return sym([(x, y, z + dh) for x, y, z in [mix(p, q, t) for p, q in zip(lo, hi)]])

                ridge(
                    prefix + ' / flight feather %02d' % (i + 1),
                    [
                        rail_at(0, -12.0),
                        rail_at(gap + 0.03, -2.6),
                        rail_at(0.29, 2.65),
                        rail_at(0.78, 0.8),
                        rail_at(1 - gap, -2.4),
                        rail_at(1, -12),
                    ],
                    [gun if tiny else chrome, bright, platinum, silver, black if tiny else edge],
                )
            # Inside return: a single folded edge follows the wing profile.
            # The tips of the feathers join the body with no added shoulder cap.
            line = [row[0] for row in rails]
            ridge(prefix + ' / inner return', [sym([(x, y, 14) for x, y, z in line]), sym(line)], [chrome])
            # End walls join the stepped surface to the underlying wing.
            for j in (0, -1):
                rail = rails[j]
                ridge(
                    prefix + ' / spar',
                    [sym([(x, y, 14) for x, y, z in rail]), sym(rail)],
                    [silver if j == 0 else edge],
                )
            edge_points = [line[-1] for line in rails]
            ridge(
                prefix + ' / wingtip',
                [sym([(x, y, 14) for x, y, z in edge_points]), sym(edge_points)],
                [chrome],
            )
        # V-shaped chest and a separate, hooked head. No circular wing lobes.
        body = [(-61, 97), (-26, 75), (1, 106), (32, 78), (60, 95), (0, 228)]
        plate('Breast / deep blue socket', inset(body, -9 if tiny else -6), 8, 25, indigo, 2.2)
        plate('Breast / line light', inset(body, -4.7), 22, 32.5, cyan, 1.7)
        plate('Breast / blue reveal', inset(body, -2.35), 30, 34, ice, 0.8)
        plate('Breast / bevel', body, 28, 48, alloy, 3)
        breast = inset(body, 4.2)
        plate('Breast / face', breast, 45, 51, silver, 0.85)
        a, b, c, d, e, f = [(*p, 51.1) for p in breast]
        mid = (1, 135, 57)
        for group, pts, m in [
            ('left', [a, b, c, mid], silver),
            ('right', [c, d, e, mid], bright),
            ('fold L', [a, mid, f], platinum),
            ('fold R', [mid, e, f], silver),
        ]:
            facet('Breast / ' + group, pts, m)
        # Raised head. A separate lower mandible leaves the silhouette open.
        head = [
            (21, 1),
            (6, 24),
            (35, 79),
            (2, 118),
            (-32, 85),
            (-32, 74),
            (-20, 61),
            (-15, 44),
            (-34, 37),
            (-38, 30),
            (-33, 17),
        ]
        plate('Head / backing', inset(head, -2.3), 19, 44, edge, 1.8)
        plate('Head / blue line', inset(head, -1.8), 42, 51, cyan, 1.1)
        cut(
            'Head / cast nickel',
            head,
            [(0, 50, chrome), (0, 62, alloy), (2.3, 68, silver), (4, 69, bright)],
            snow,
            0.83,
        )
        # Light rolls from the brow into the neck; keep the central plane broad.
        cheek = [(-31, 20), (15, 6), (1, 23), (29, 78), (2, 108), (-26, 82), (-23, 69), (-14, 57), (-11, 37)]
        plate('Head / polished plane', cheek, 67.9, 69.8, snow, 1.12)
        facet('Head / back of neck', [(1, 23, 69.9), (29, 78, 70.1), (2, 108, 69.9), (16, 78, 72.3)], silver)
        facet('Head / neck', [(-26, 82, 70.1), (-14, 57, 70.1), (16, 78, 72.3), (2, 108, 69.9)], platinum)
        # Dark cavity behind the two beak profiles. The notch opens to the left,
        # not towards the wing. No blue backing spans the mouth.
        inner = [(-41, 50), (-12, 37), (-13, 58), (-30, 75), (-39, 77), (-36, 63)]
        plate('Beak / open throat', inner, 46, 56, black, 1.35)
        plate('Beak / inner shadow', [(-32, 48), (-14, 40), (-16, 53), (-26, 58)], 55, 59, redblack, 0.9)
        lower = [(-43, 78), (-31, 67), (-19, 58), (-15, 48), (-10, 55), (-21, 74), (-32, 85)]
        plate('Beak / mandible', lower, 51, 65, alloy, 1.3, edge)
        facet(
            'Beak / polished jaw',
            [(-43, 78, 65.3), (-32, 68, 65.3), (-19, 58, 65.3), (-25, 70, 68), (-36, 79, 66.5)],
            snow,
        )
        upper = path(
            (-17, 38),
            (-36, 29),
            (-43, 34),
            ((-50, 40), (-52, 50), (-49, 63), 7),
            (-43, 53),
            (-31, 46),
            (-19, 50),
        )
        plate('Beak / hook', upper, 52, 70.6, alloy, 1.06, edge)
        facet(
            'Beak / hook ridge',
            [(-48, 43, 71), (-41, 34, 71), (-35, 32, 71), (-19, 39, 71), (-31, 43, 74), (-43, 49, 73)],
            bright,
        )
        facet('Beak / hook return', [(-48, 43, 71), (-43, 49, 73), (-49, 62, 71)], silver)
        facet(
            'Beak / cutting edge',
            [
                (-49, 62, 71),
                (-43, 49, 73),
                (-31, 43, 74),
                (-19, 39, 71),
                (-20, 48, 71),
                (-31, 46, 71),
                (-43, 53, 71),
            ],
            chrome,
        )
        eye = [(-37, 31), (-20, 18), (-24, 36), (-31, 40)]
        if detail < 2:
            eye = scaled(eye, (-27, 29), 1.25 if detail else 1.52)
        plate('Eye / chamfer', inset(eye, -1.3), 69, 72, chrome, 0.94)
        plate('Eye / recess', eye, 71, 72.8, black, 0.64)
        plate('Eye / reflection', [(-31, 29), (-24, 23), (-26, 27)], 72.8, 73.25, edge)

    def casting_material():
        """Oxide scale and local incandescence in the stamped iron."""
        m = bpy.data.materials.new('Black iron / recalescence')
        m.diffuse_color = rgb('8e1c13')
        tree = m.node_tree
        shader = tree.nodes.get('Principled BSDF')
        shader.location = (390, 90)
        tree.nodes.get('Material Output').location = (715, 90)

        def node(kind, x, y, label):
            n = tree.nodes.new('ShaderNode' + kind)
            n.location = (x, y)
            n.label = label
            return n

        def wire(o, d, j=0):
            tree.links.new(o, d.inputs[j])

        def ramp(n, title, colors, x, y):
            r = node('ValToRGB', x, y, title)
            cr = r.color_ramp
            cr.interpolation = 'EASE'
            cr.elements.remove(cr.elements[1])
            for i, (k, c) in enumerate(colors):
                e = cr.elements.new(k) if i else cr.elements[0]
                e.position = k
                e.color = rgb(c)
            wire(n, r)
            return r.outputs[0]

        def op(o, p, cmd, x, y):
            n = node('Math', x, y, cmd)
            n.operation = cmd
            wire(o, n)
            if isinstance(p, (int, float)):
                n.inputs[1].default_value = p
            else:
                wire(p, n, 1)
            return n.outputs[0]

        def grit(f, p, scale, x, y):
            n = node('TexNoise', x, y, 'Forging grain')
            n.inputs['Scale'].default_value = scale
            n.inputs['Detail'].default_value = f
            n.inputs['Roughness'].default_value = p
            wire(coord, n, 'Vector')
            return n.outputs[0]

        coord = node('TexCoord', -1520, -440, 'Local frame').outputs['Object']
        temp = node('Attribute', -1410, 390, 'Residual heat')
        temp.attribute_name = 'Heat'
        slag = grit(3, 0.7, 15.6, -1280, 90)
        rough = grit(3.5, 0.72, 48, -1270, -260)
        pits = grit(3, 0.70, 7.2, -1270, -600)
        t = op(
            temp.outputs['Fac'],
            op(op(slag, 0.5, 'SUBTRACT', -1030, 185), 0.39, 'MULTIPLY', -840, 185),
            'ADD',
            -660,
            335,
        )
        colors = [
            (0.02, '292a31'),
            (0.17, '332e35'),
            (0.28, '492528'),
            (0.39, '6b1d18'),
            (0.51, '9b160d'),
            (0.67, 'b91608'),
            (0.86, 'd52107'),
            (1.0, 'fd4708'),
        ]
        base = ramp(t, 'Scale to glowing iron', colors, -415, 445)
        hot = ramp(
            t,
            'Incandescence',
            [
                (0.15, '000000'),
                (0.37, '0b0000'),
                (0.60, '530100'),
                (0.78, 'a90400'),
                (0.955, 'e31301'),
                (1.0, 'ff4400'),
            ],
            -435,
            114,
        )
        # Less scale survives along the curved shoulders. Let the softbox catch
        # the iron on the bevel but keep the mottled oxide over the inner field.
        edge = node('Attribute', -1390, -926, 'Worn bevel')
        edge.attribute_name = 'Polish'
        polish = edge.outputs['Fac']
        exposed = node('MixRGB', -70, 590, 'Brushed edge')
        wire(polish, exposed, 0)
        wire(base, exposed, 1)
        exposed.inputs[2].default_value = rgb('9f3d2a')
        wire(exposed.outputs[0], shader, 'Base Color')
        wire(hot, shader, 'Emission Color')
        shader.inputs['Emission Strength'].default_value = 0.42
        shader.inputs['Coat Weight'].default_value = 0.105
        wire(op(op(t, -0.23, 'MULTIPLY', -80, 380), 0.75, 'ADD', 120, 380), shader, 'Metallic')
        wire(op(op(rough, 0.33, 'MULTIPLY', -50, 75), 0.105, 'ADD', 162, 55), shader, 'Roughness')

        def bump(n, base, d, s, x, y, title):
            b = node('Bump', x, y, title)
            wire(op(op(polish, -1.12, 'MULTIPLY', x, -990), 1.0, 'ADD', x, -1160), b, 'Strength')
            b.inputs['Distance'].default_value = s * d
            wire(n, b, 'Height')
            if base:
                wire(base, b, 'Normal')
            return b.outputs[0]

        n1 = bump(pits, None, 0.069, 0.59, -735, -420, 'Forging marks')
        chips = ramp(
            slag,
            'Spalling',
            [(0.33, '181818'), (0.46, '505050'), (0.54, '737373'), (0.66, 'ededed')],
            -723,
            -55,
        )
        n2 = bump(chips, n1, 0.044, 0.72, -394, -320, 'Oxide relief')
        n3 = bump(rough, n2, 0.014, 0.42, -66, -300, 'Pitting')
        wire(n3, shader, 'Normal')
        return m

    def forge(footprint, tool_edges, handles):
        """Tessellate five regular sectors and stamp in the distance to each tool.
        A coarse displacement is actual geometry. The metallic scale sits above it.
        """
        import numpy as np
        import random

        rng = np.random.default_rng(1006)
        rand = random.Random(1001)

        def turbulence(x, y, s):
            grid = rng.uniform(-1, 1, (131, 131))
            a = np.array(x, dtype=np.float64) / s + 57.7
            b = np.array(y, dtype=np.float64) / s + 58.9
            i, j = np.floor(a).astype(int), np.floor(b).astype(int)
            u, v = a - i, b - j
            u = u * u * (3 - 2 * u)
            v = v * v * (3 - 2 * v)
            return (1 - v) * ((1 - u) * grid[j, i] + u * grid[j, i + 1]) + v * (
                (1 - u) * grid[j + 1, i] + u * grid[j + 1, i + 1]
            )

        pentagon = inset(footprint, 21)
        boundary = []
        coords = []
        lookup = {}
        faces = []
        div = 82 if detail == 2 else 46
        for A, B in zip(pentagon, pentagon[1:] + pentagon[:1]):
            local = {}
            for i in range(div + 1):
                for j in range(div + 1 - i):
                    a, b = (A[0] * i + B[0] * j) / div, (A[1] * i + B[1] * j) / div
                    xy = round(a, 5), round(b, 5)
                    if xy not in lookup:
                        lookup[xy] = len(coords)
                        coords.append(xy)
                    local[i, j] = lookup[xy]
            for i in range(div):
                for j in range(div - i):
                    faces.append((local[i, j], local[i, j + 1], local[i + 1, j]))
                    if i + j + 2 <= div:
                        faces.append((local[i, j + 1], local[i + 1, j + 1], local[i + 1, j]))
            boundary.extend(local[div - j, j] for j in range(div))
        # The face and the radiused bevel share vertices and the same oxide field.
        # Shoulders are rounded along the section, and a second small radius
        # breaks each of the five knife corners in plan. All straight sides remain.
        face_vertices = len(coords)
        levels = [13.40] * face_vertices
        fade = [0.0] * face_vertices
        count = len(boundary)
        for inset_width, z, roll in [
            (19.8, 13.39, 0.10),
            (18.0, 13.2, 0.28),
            (16.2, 12.68, 0.45),
            (14.6, 11.96, 0.64),
            (13.4, 11.1, 0.75),
            (4.1, 2.5, 0.95),
            (2.76, 0.89, 0.96),
            (1.38, -1.25, 0.98),
            (0.47, -3.51, 1.0),
            (0, -6.45, 1.0),
            (0, -38, 1.0),
            (1.0, -42, 1.0),
            (4.0, -46, 1.0),
            (8.3, -48, 1.0),
        ]:
            ring_coords = inset(footprint, inset_width)
            new = []
            for i, a in enumerate(ring_coords):
                b = ring_coords[(i + 1) % 5]
                for j in range(div):
                    p = mix(a, b, j / div)
                    edge_dist = min(j, div - j) / div
                    cut = 0.039 * min(1.0, (21 - inset_width) / 5.0)
                    if edge_dist < cut:
                        c = i if j < div * 0.5 else (i + 1) % 5
                        q = ring_coords[c]
                        left = mix(q, ring_coords[c - 1], cut)
                        right = mix(q, ring_coords[(c + 1) % 5], cut)
                        t = 0.5 + (0.5 if j < div * 0.5 else -0.5) * edge_dist / cut
                        p = mix(mix(left, q, t), mix(q, right, t), t)
                    new.append(len(coords))
                    coords.append(p)
                    levels.append(z)
                    fade.append(roll)
            for j in range(count):
                n = (j + 1) % count
                faces.append((boundary[j], boundary[n], new[n], new[j]))
            boundary = new
        faces.append(tuple(boundary))
        x, y = np.array(coords).T
        roll = np.array(fade)
        level = np.array(levels)
        d = np.full(x.shape, 999.0)

        def channel(P, Q, r):
            dx, dy = Q[0] - P[0], Q[1] - P[1]
            f = np.clip(((x - P[0]) * dx + (y - P[1]) * dy) / max(0.0001, dx * dx + dy * dy), 0.0, 1.0)
            np.minimum(d, np.hypot(x - (P[0] + f * dx), y - (P[1] + f * dy)) - r, out=d)

        for poly in tool_edges:
            for a, b in zip(poly, poly[1:] + [poly[0]]):
                channel(a, b, 0)
        for a, b, w in handles:
            channel(a, b, w)
        cool = turbulence(x, y, 69)
        var = turbulence(x, y, 21)
        flint = turbulence(x, y, 7.0)
        pit = turbulence(x, y, 4.9)
        temperature = (
            0.86
            - 0.715 * (1 - np.exp(-np.maximum(d, 0) / 38))
            - 0.16 * (np.hypot(x, y) / 188) ** 3
            + 0.135 * x / 183
            + 0.05 * cool
            + 0.035 * var
            + 0.028 * flint
        )
        rim_heat = 0.32 + 0.055 * cool + 0.12 * flint - 0.13 * np.clip(-level / 38, 0, 1)
        temperature = temperature * (1 - 0.70 * roll) + rim_heat * (0.70 * roll)
        if tiny:
            temperature = 0.46 + 0.10 * cool + 0.08 * var + 0.04 * flint - 0.18 * roll
        heat = np.clip(temperature, 0.008, 1)
        lumps = flint * 1.14 + pit * 1.03 + var * 0.39
        strength = 1.21 - heat
        altitude = level + (1 - 0.90 * roll) * np.clip(strength * lumps, -1.40, 1.86)
        obj = geo(
            'Pentagon / heat-treated iron',
            list(zip(x, y, altitude)),
            faces,
            [casting_material()],
            smooth=range(len(faces) - 1),
        )
        attr = obj.data.attributes.new('Heat', 'FLOAT', 'POINT')
        attr.data.foreach_set('value', heat.astype(np.float32))
        polish = roll * np.clip((level + 35) / 30, 0.0, 1.0) * (0.60 + 0.092 * var + 0.034 * pit)
        attr = obj.data.attributes.new('Polish', 'FLOAT', 'POINT')
        attr.data.foreach_set('value', polish.astype(np.float32))
        if detail < 2:
            return
        # Exfoliated scale and iron filings. Low, hard-edged flakes have a raised
        # end, with clusters concentrated on the cool side of the casting.
        flake_materials = [
            mat('Scale / steel', '8f969c', 0.84, 0.22, 0.033, 0.21, 0.52),
            mat('Scale / old rust', '592219', 0.82, 0.40, 0.015, 0.49, 0.73),
            mat('Scale / cooled slag', '241a1e', 0.81, 0.45, 0.015, 0.58, 0.81),
            mat('Burr / polished edge', 'd2e4ff', 0.80, 0.22, 0.026, 0.17, 0.32),
        ]
        verts = []
        ff = []
        indices = []
        for i, (a, b, h) in enumerate(zip(x, y, altitude)):
            if i >= face_vertices:
                break
            if d[i] < 8 or heat[i] > 0.61 or a * a + b * b > 204**2:
                continue
            p = (0.24 + 0.56 * max(0, var[i] + 0.38)) * (1 - heat[i] * 1.51) ** 2
            if rand.random() > p:
                continue
            size = rand.uniform(0.61, 1.66)
            if rand.random() < 0.09:
                size *= 1.9
            # Coarse oxide berries have irregular, elongated tetrahedral facets.
            theta = rand.random() * pi
            l = size * rand.uniform(1.8, 3.5)
            w = size * rand.uniform(0.49, 1.3)
            z = size * rand.uniform(0.44, 1.35)
            points = [
                (-l * 0.56, -w * 0.37, -0.26),
                (l * 0.38, -w * 0.53, -0.11),
                (l * 0.52, w * 0.27, 0.22 * z),
                (-l * 0.3, w * 0.58, -0.28),
                (-l * 0.18, w * 0.03, z),
            ]
            for u, v, r in points:
                verts.append(
                    (a + u * cos(theta) - v * sin(theta), b + v * cos(theta) + u * sin(theta), h + r)
                )
            k = len(verts) - 5
            m = rand.choice((0, 0, 0, 1, 1, 2, 2, 2))
            for n in range(4):
                ff.append((k + (n + 1) % 4, k + n, k + 4))
                indices.append(3 if n == 1 and rand.random() < 0.39 else m)
        print('Cold scale:', len(ff) // 4, 'particles')
        if verts:
            geo('Pentagon / iron flakes', verts, ff, flake_materials, indices)

    def molten_legs():
        """Each lower point flows out of the recess below the actual handle.

        The center section crosses the wide chamfer at its top. There is no
        seam or intervening steel rim across the path to the outside point.
        """
        light = mat(
            'Melt / white hot meniscus', 'ffed28', 0.47, 0.17, 0.13, 0.026, 0.08, glow=('ffde04', 1.30)
        )
        medium = mat('Melt / polished gold', 'ffbd00', 0.56, 0.18, 0.24, 0.038, 0.07, glow=('ffbc00', 1.06))
        edge_hot = mat('Melt / hot edge', 'ff8100', 0.52, 0.25, 0.18, 0.069, 0.12, glow=('ff5700', 0.95))
        wall = mat('Melt / outer wall', 'ef7005', 0.64, 0.24, 0.15, 0.1, 0.11, glow=('eb4c01', 0.40))

        def joint(side, name, initial):
            theta = rad(54 if side > 0 else 126)
            dx, dy = cos(theta), sin(theta)
            # distance from centre, lateral offset, half width, edge elevation,
            # height of the liquid ridge, underside. Distances are in the plane
            # of the casting, never screen coordinates.
            flared = [
                (151, 0, 22.4, 17.9, 4, 11),
                (157, 0, 24.6, 18.5, 4.25, 10),
                (160, 0, 28.3, 18.3, 4.55, 8),
                (161, 0, 48.2, 17.6, 5.7, 5),
                (163, 0, 51.8, 16.2, 7.3, -4),
                (166, 0, 52.3, 15.5, 8.9, -13),
                (179.5, 0, 45.6, 12.8, 11.3, -33),
                (190, 0, 40.3, 12, 11.2, -36),
                (215, 0, 27.7, 10.5, 9, -32),
                (253, 0, 8.3, 8.4, 2.45, -26),
                (265, 0, 2.2, 7.4, 1.4, -23),
                (267, 0, 0.93, 6.3, 0.53, -20),
            ]
            rows = initial + flared
            samples = [-1, -0.94, -0.825, -0.68, -0.56, -0.33, -0.13, 0, 0.16, 0.39, 0.64, 0.81, 0.94, 1]
            heights = [0, 0.26, 0.45, 0.52, 0.59, 0.75, 0.93, 1, 0.93, 0.69, 0.49, 0.38, 0.24, 0]
            cols = [2, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2]
            if side < 0:
                cols = list(reversed(cols))
            verts = []
            faces = []
            indices = []
            smooth = []
            n = len(samples)
            for i, (d, c, w, h, cap, back) in enumerate(rows):
                for u, k in zip(samples, heights):
                    b = c + u * w
                    verts.append((dx * d - dy * b, dy * d + dx * b, h + k * cap))
                for b in [c + w, c - w]:
                    verts.append((dx * d - dy * b, dy * d + dx * b, back))
            for i in range(len(rows) - 1):
                for j in range(n + 2):
                    a = i * (n + 2) + j
                    b = i * (n + 2) + (j + 1) % (n + 2)
                    faces.append((a, b, b + n + 2, a + n + 2))
                    if j < n - 1:
                        if j not in (0, n - 2):
                            smooth.append(len(faces) - 1)
                        indices.append(cols[j])
                    else:
                        indices.append(3 if j != n else 4)
            faces.append(tuple(reversed(range(n + 2))))
            faces.append(tuple(range(len(verts) - n - 2, len(verts))))
            indices.extend((2, 2))
            geo(name, verts, faces, [light, medium, edge_hot, wall, bronze], indices, smooth=smooth)

        joint(
            -1,
            'Star / sickle tang to lower left',
            [
                (75, -14, 4, 16, 1, 11),
                (78, -14, 12, 17, 2, 11),
                (85, -13, 19, 18, 3.5, 11),
                (95, -12, 22, 18, 4, 11),
                (116, -8, 22, 18, 4, 11),
                (142, -2, 22, 17.9, 4, 11),
            ],
        )
        joint(
            1,
            'Star / hammer tang to lower right',
            [
                (-46, -5, 16, 17, 2.6, 11),
                (-36, -5, 19, 18, 4, 11),
                (40, -5, 19, 17.8, 4.0, 11),
                (107, -5, 19.5, 17.4, 4.4, 11),
                (135, -3, 20, 17.5, 4.5, 11),
            ],
        )

    def soviet():
        assembly('S', '02   |   Soviets   ·   red cast iron and brass', (0, 0))
        # Both polygons are regular. The under-star and the red casting have
        # independent radii. Neither outline is the result of a nonuniform scale.
        for i in (0, 1, 4):
            a = -90 + 72 * i

            def p(x, y):
                return (
                    x * cos(rad(a + 90)) - y * sin(rad(a + 90)),
                    x * sin(rad(a + 90)) + y * cos(rad(a + 90)),
                )

            tip = 268
            root = 110
            w = 80
            corners = [p(-w, -root), p(-2, -tip), p(2, -tip), p(w, -root)]
            plate('Star %d / drop forged base' % (i + 1), corners, -54, -22, gold, 2.1, bronze)
            ridge(
                'Star %d / gold ridges' % (i + 1),
                [
                    [(*p(-w, -root), -22), (*p(-2, -tip), -22)],
                    [(*p(-w + 6, -root), -9), (*p(-1, -tip + 5), -12)],
                    [(*p(0, -root), 11), (*p(0, -tip + 7), -10)],
                    [(*p(w - 6, -root), -9), (*p(1, -tip + 5), -12)],
                    [(*p(w, -root), -22), (*p(2, -tip), -22)],
                ],
                [lemon, lemon, gold, bronze],
            )
        shield = ring((0, 0), 222, 5, -126)
        castedge = mat('Pentagon / blackened rim', '472829', 0.78, 0.32, 0.12, 0.56, 0.72)
        bolthead = mat('Studs / blued iron', '73453a', 0.77, 0.32, 0.11, 0.45, 0.54)
        if detail:
            for i in range(5):
                a = -126 + 72 * i
                c = polar((0, 0), 179.0, a)
                r = 12.5
                plate('Stud %d / socket' % (i + 1), ring(c, r + 2.8, 6, a - 4), 12, 14, redblack, 1.0)
                cut(
                    'Stud %d / hex head' % (i + 1),
                    ring(c, r, 6, a - 4),
                    [(0, 13, black), (0, 23, castedge), (2.8, 26.5, bolthead)],
                    bolthead,
                    0.82,
                )
        # Sickle blade: tapered curved cutting edge against a broad heel.
        outer = path(
            (-125, -90),
            ((-64, -180), (82, -170), (132, -73), 23),
            ((189, 39), (96, 167), (-23, 139), 29),
            ((-43, 135), (-61, 128), (-78, 116), 9),
        )
        inner = path(
            (-50, 73),
            ((-32, 84), (-20, 88), (-7, 89), 9),
            ((72, 98), (137, 15), (108, -65), 29),
            ((78, -146), (-42, -161), (-125, -90), 23),
        )
        if tiny:
            inner = [mix(p, (0, 0), 0.07 * min(1, (len(inner) - 1 - i) / 10)) for i, p in enumerate(inner)]
        blade = outer + inner[:-1]
        plate('Sickle / hot channel', scaled(blade, (0, 0), 1.057), 13.5, 18, amber, 0.72)
        outerlit = path(
            (-132, -83),
            ((-69, -189), (87, -184), (141, -77), 23),
            ((198, 48), (97, 176), (-25, 148), 29),
            ((-50, 143), (-68, 134), (-85, 119), 9),
        )
        innerlit = path(
            (-51, 62),
            ((-27, 71), (-18, 78), (-4, 79), 9),
            ((68, 83), (123, 12), (98, -61), 29),
            ((73, -137), (-48, -147), (-132, -83), 23),
        )
        plate('Sickle / gold inlay', outerlit + innerlit[:-1], 13, 19.3, bronze if tiny else yellow, 0.58)
        plate('Sickle / bronze blade', blade, 18, 33, bronze, 1.25)

        def blade_rail(t, h):
            return [(*mix(u, v, t), h) for u, v in zip(outer, reversed(inner))]

        ridge(
            'Sickle / cutting edge',
            [
                blade_rail(0, 33),
                blade_rail(0.16, 41),
                blade_rail(0.28, 42),
                blade_rail(0.84, 38),
                blade_rail(1, 33),
            ],
            [gold, goldface, sickle, goldface],
        )
        gripA = (-47, 87, 38)
        gripB = (-122, 157, 38)
        molten_legs()
        rod(
            'Sickle / bronze grip',
            gripA,
            gripB,
            14.8,
            goldface,
            [(0, 0.68), (0.023, 0.9), (0.061, 0.96), (0.80, 0.98), (0.94, 1.04), (0.977, 1.0), (0.999, 0.83)],
        )
        rod('Sickle / ferrule', mix(gripA, gripB, 0.055), mix(gripA, gripB, 0.151), 14.5, gold)
        # Hammer head in its own local axes with the original clipped poll.
        a = rad(-37)

        def hammer_pt(u, v):
            return (-36 + u * cos(a) - v * sin(a), -53 + u * sin(a) + v * cos(a))

        head = [hammer_pt(x, y) for x, y in [(-71, -32), (35, -32), (71, -12), (71, 27), (-71, 27)]]
        shaftA = (*hammer_pt(-4, 13), 56)
        shaftB = (*hammer_pt(-4, 281), 56)
        rod(
            'Hammer / bronze shaft',
            shaftA,
            shaftB,
            18.2 if tiny else 14.2,
            sickle,
            [(0, 0.8), (0.04, 1.06), (0.43, 1.00), (0.92, 1.12), (0.978, 1.13), (0.995, 1.03), (1, 0.82)],
        )
        if detail:
            rod('Hammer / neck collar', mix(shaftA, shaftB, 0.048), mix(shaftA, shaftB, 0.091), 14.2, gold)
            rod(
                'Hammer / butt',
                mix(shaftA, shaftB, 0.957),
                shaftB,
                15.5,
                copper,
                [(0, 0.94), (0.16, 1), (0.69, 1), (0.98, 0.86)],
            )
        plate('Hammer / red heat', offset(inset(head, -10), 6, -2), 13, 18, amber, 2.8)
        plate(
            'Hammer / yellow heat', offset(inset(head, -6.5), 6, -2), 18, 22, bronze if tiny else yellow, 2.7
        )
        cut(
            'Hammer / drop forged head',
            head,
            [(3, 24, redblack), (0, 31, bronze), (0, 68, bronze), (2.2, 74, copper), (6, 77, goldface)],
            goldface,
            1.65,
        )
        forge(shield, [head, blade], [(shaftA, shaftB, 19), (gripA, gripB, 20)])

    def blade_finish(name, bottom, peak, rough, brushed):
        """Cold steel fading into a shadow at the point of each blade."""
        m = mat(name, peak, 0.89, rough, 0.085, brushed, 0.58)
        tree = m.node_tree

        def node(k, x, y):
            n = tree.nodes.new('ShaderNode' + k)
            n.location = (x, y)
            return n

        coord = node('TexCoord', -1130, 845)
        split = node('SeparateXYZ', -889, 843)
        ramp = node('ValToRGB', -417, 878)
        tree.links.new(coord.outputs['Object'], split.inputs[0])
        extent = node('MapRange', -669, 833)
        extent.inputs['From Min'].default_value = -1.8
        extent.inputs['From Max'].default_value = 1.95
        tree.links.new(split.outputs['Y'], extent.inputs[0])
        tree.links.new(extent.outputs[0], ramp.inputs[0])
        band = ramp.color_ramp
        band.elements[0].color = rgb(bottom)
        band.elements[1].color = rgb(peak)
        band.elements.new(0.37).color = rgb('222235')
        band.elements.new(0.70).color = rgb('51506a')
        band.elements.new(0.91).color = rgb('8e889f')
        shader = tree.nodes.get('Principled BSDF')
        # Existing grain modulates the reflected gradient.
        if not shader.inputs['Base Color'].is_linked:
            tree.links.new(ramp.outputs[0], shader.inputs['Base Color'])
            return m
        old = shader.inputs['Base Color'].links[0].from_socket.node
        old.color_ramp.elements[0].color = (0.27, 0.27, 0.32, 1)
        old.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1)
        merge = node('MixRGB', -66, 769)
        merge.blend_type = 'MULTIPLY'
        merge.inputs[0].default_value = 1
        tree.links.new(ramp.outputs[0], merge.inputs[1])
        tree.links.new(old.outputs[0], merge.inputs[2])
        tree.links.new(merge.outputs[0], shader.inputs['Base Color'])
        return m

    def yuri():
        assembly('Y', '03   |   Yuri   ·   black titanium and violet glass', (252, 254))
        yfacet = blade_finish('Yuri / graphite nickel', '131223', 'b1b9c2', 0.24, 0.25)
        dark = mat('Case / black titanium', '404152', 0.84, 0.36, 0.095, 0.26, 0.68)
        yedge = mat('Case / bevelled edge', '718098', 0.89, 0.28, 0.14, 0.24, 0.58)
        groovepurple = mat('Case / inset', '1e0c34', 0.88, 0.32, 0.10, 0.26, 0.6, glow=('5b00b2', 0.15))
        v = mat(
            'Case / narrow violet trace',
            '38109e',
            0.66,
            0.28,
            0.08,
            glow=('8300ff' if tiny else '6500fa', 2.04 if tiny else 1.18),
        )
        thin = mat(
            'Case / brightest line',
            '9330cb',
            0.58,
            0.30,
            0.08,
            glow=('b14eff', 3.95 if tiny else 2.55 if small else 2.1),
        )
        # The left shoulder is straight. The right hand stroke folds back into
        # a hook. Those two silhouettes are intentionally asymmetric.
        case = path(
            (16, 138),
            (41, 107),
            (405, 1),
            ((463, -4), (493, 56), (478, 125), 21),
            ((465, 181), (401, 228), (310, 282), 20),
            (256, 499),
            (174, 505),
            (129, 317),
            (123, 300),
        )
        case = scaled(case, (232, 252), 1.035, 1.043)
        cut(
            'Case / perimeter',
            case,
            [
                (11, -61, black),
                (5, -58, yedge),
                (1, -53, gun),
                (0, -49, edge),
                (0, -17, dark),
                (1, -13, gun),
                (3, -10, chrome),
                (12, -1, yedge),
                (15, 1, chrome),
                (18, 2, edge),
                (20, 2, dark),
            ],
            dark,
            0.82,
        )
        shell = path(
            (37, 139),
            (52, 120),
            (400, 19),
            ((449, 16), (477, 64), (461, 122), 21),
            ((447, 173), (386, 221), (291, 269), 20),
            (241, 477),
            (190, 481),
            (143, 298),
        )
        plate('Case / violet glaze', shell, 0, 8, groovepurple, 1.2)
        plate('Case / neon welt', inset(shell, 6), 6, 10, v, 0.8)
        plate('Case / fine line', inset(shell, 8), 9, 12, thin, 0.46)
        inside = inset(shell, 17 if tiny else 13.3 if small else 10.8)
        cut(
            'Case / inner casting',
            inside,
            [(0, 11, v), (0, 13, v), (0, 22, dark), (5, 32, yedge), (11, 34, dark)],
            dark,
            0.85,
        )
        riser = path(
            (58, 140),
            (384, 45),
            ((435, 44), (448, 91), (423, 133), 16),
            ((404, 169), (353, 204), (276, 247), 20),
            (229, 454),
            (201, 457),
            (158, 278),
        )
        plate('Case / smoked recess', riser, 31, 34.2, yedge, 1)
        plate('Case / dark lining', inset(riser, 4), 33, 34.6, smoke, 1)
        # Three castings with level lands and shallow milled centres.
        left = [(60, 130), (142, 106), (170, 251)]
        mid = [(158, 100), (276, 65), (211, 417)]
        # The hook's rails taper together at the bottom. A uniform offset would
        # fold back across this point and make the metal self-intersect.
        outer = path(
            (303, 60),
            (381, 38),
            ((439, 25), (455, 91), (417, 146), 18),
            ((389, 186), (324, 227), (254, 251), 18),
        )
        inner = path(
            (288, 107),
            (331, 96),
            ((391, 94), (377, 139), (352, 160), 18),
            ((334, 187), (287, 224), (254, 251), 18),
        )
        outer.pop()
        inner.pop()
        outer.extend([(254, 251)])
        inner.extend([(253.5, 249)])
        hook = outer + list(reversed(inner))
        outline = path(
            (298, 55),
            (380, 31),
            ((447, 19), (465, 95), (425, 152), 18),
            ((392, 197), (325, 235), (247, 262), 18),
            (249, 249),
            ((301, 202), (335, 168), (343, 143), 15),
            ((358, 95), (314, 109), (279, 121), 13),
        )
        plate('Hook / violet glass', outline, 34, 38, groovepurple, 1)

        def channel(distance):
            # Intersect the two offset curves where the recess runs out of
            # metal. The outside keeps its point, only the well gets shorter.
            if distance == 0:
                return hook
            h = inset(hook, distance)
            n = len(outer)
            A, B = h[:n], list(reversed(h[n:]))

            def cross(a, b):
                return a[0] * b[1] - a[1] * b[0]

            def vec(a, b):
                return (a[0] - b[0], a[1] - b[1])

            def trim(pts, t):
                out = pts[:20]
                for q in range(20, n):
                    u = 19 + (q - 19) * (t - 19) / (n - 20)
                    k = int(u)
                    out.append(mix(pts[k], pts[k + 1], u - k))
                return out

            # Keep a small bridge at the tip so no faces have zero area.
            for i in range(19, n - 1):
                for j in range(19, n - 1):
                    u, v, w = vec(A[i + 1], A[i]), vec(B[j + 1], B[j]), vec(B[j], A[i])
                    denom = cross(u, v)
                    if abs(denom) < 1e-8:
                        continue
                    p, q = cross(w, v) / denom, cross(w, u) / denom
                    if 0 <= p <= 1 and 0 <= q <= 1:
                        return trim(A, i + p - 0.12) + list(reversed(trim(B, j + q - 0.15)))
            return h

        rim = blade_finish('Yuri / cold steel rim', '292a41', 'd9deed', 0.24, 0.11)
        inside_metal = blade_finish('Yuri / recessed brushed steel', '111221', '99a3ba', 0.325, 0.465)

        def hollow(name, contour, start, height, width):
            # The crown is flat between the two cuts. The second chamfer
            # faces inward, ending a little below the level of the outer lip.
            rings = [
                (0, start, v),
                (0, 43, v),
                (0, height - 2.4, dark),
                (0.17, height - 0.28, yedge),
                (0.22, height, alloy),
                (0.59, height, rim),
                (0.63, height - 0.18, chrome),
                (0.94, height - 3.75, yfacet),
                (1, height - 4.0, smoke),
            ]
            if tiny:
                width *= 0.57
            steps = [(contour(d * width), z) for d, z, m in rings]
            loft(name, steps, [m for d, z, m in rings[1:]] + [inside_metal], 0.26)

        hollow('Hook / recessed crook', channel, 38, 67, 10.0)
        plate('Vane / purple edge', [(57, 128), (145, 103), (178, 264), (172, 269)], 34, 38, groovepurple, 1)
        hollow('Vane / recessed triangle', lambda d: inset(left, d), 36, 67, 9.3)
        plate(
            'Wedge / violet glass', [(155, 99), (280, 64), (216, 425), (205, 426)], 34, 38, groovepurple, 1.5
        )
        plate('Wedge / flash', [(158, 101), (279, 65), (215, 422), (209, 422)], 36, 42, v, 0.68)
        hollow('Wedge / recessed centre', lambda d: inset(mid, d), 40, 69, 11.1)

    def place(key, data):
        x, y, z, scale, rx, ry, roll = data
        obj = groups[key]
        obj.rotation_euler = Euler((rad(rx), rad(ry), rad(-roll)), 'XYZ')
        obj.scale = (scale, scale, scale)
        obj.location = ((x - 512) * S, (512 - y) * S, z * S)

    for key, create in [('A', eagle), ('Y', yuri), ('S', soviet)]:
        if args.only and key not in args.only:
            continue
        create()
        params = PLACEMENT[key]
        if args.only:
            params = (512, 512, 0, {'A': 1.5, 'Y': 1.8, 'S': 1.78}[key], -3, 5, 0)
        place(key, params)
    bpy.context.view_layer.update()
    for key, obj in groups.items():
        pts = [o.matrix_world @ v.co for o in obj.children if o.type == 'MESH' for v in o.data.vertices]
        print(
            key,
            'projected bounds',
            [(round(min(p[i] for p in pts) / S, 1), round(max(p[i] for p in pts) / S, 1)) for i in range(3)],
        )
    print('Mesh objects:', len(bpy.data.meshes))
    return scene


def save_model(scene, path):
    """Open on the orthographic camera with a material-coloured workbench."""
    bpy.context.preferences.filepaths.save_version = 0
    bpy.context.preferences.filepaths.file_preview_type = 'NONE'
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == 'VIEW_3D':
                view = area.spaces.active
                view.overlay.show_overlays = False
                view.shading.type = 'SOLID'
                view.shading.light = 'STUDIO'
                view.shading.color_type = 'MATERIAL'
                view.shading.show_cavity = True
                view.region_3d.view_perspective = 'CAMERA'
                view.region_3d.view_camera_zoom = 7
    scene.render.filepath = '//' + path.stem + '.png'
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True, relative_remap=False)


def render_sizes(scene, sizes, args):
    old_size = args.size
    for size in sizes:
        scene.render.resolution_x = scene.render.resolution_y = size
        scene.cycles.use_adaptive_sampling = size >= 80
        scene.cycles.use_denoising = size >= 100
        scene.cycles.samples = max(args.samples, 384 if size <= 32 else 168 if size < 79 else 96)
        scene.cycles.filter_width = 0.93 if size <= 40 else 1.29 if size <= 96 else 1.44
        for node in scene.compositing_node_group.nodes:
            if node.bl_idname == 'CompositorNodeBlur':
                n = node.inputs['Size']
                n.default_value = tuple(v * size / old_size for v in n.default_value)
        scene.render.filepath = str(args.output / f'factions-{size}.png')
        bpy.ops.render.render(write_still=True)
        old_size = size


def icon_frame(path, size):
    """Keep the RGBA stream and colour profile, omitting paths and render times."""
    data = path.read_bytes()
    if data[:8] != b'\x89PNG\r\n\x1a\n' or struct.unpack_from('>IIBB', data, 16) != (size, size, 8, 6):
        raise ValueError(f'Expected a {size}px RGBA PNG')
    frame = bytearray(data[:8])
    offset = 8
    while offset + 12 <= len(data):
        length, kind = struct.unpack_from('>I4s', data, offset)
        end = offset + length + 12
        checksum = zlib.crc32(data[offset + 4 : end - 4])
        if end > len(data) or checksum != struct.unpack_from('>I', data, end - 4)[0]:
            raise ValueError(f'Invalid PNG chunk in {path.name}')
        if kind in (b'IHDR', b'sRGB', b'gAMA', b'cHRM', b'IDAT', b'IEND'):
            frame.extend(data[offset:end])
        if kind == b'IEND':
            return frame
        offset = end
    raise ValueError(f'Incomplete PNG in {path.name}')


def pack_icon(outdir):
    """Store the original transparent Cycles renders, with no resampling."""
    sizes = [n for tier in TIERS for n in tier]
    header = bytearray(struct.pack('<HHH', 0, 1, len(sizes)))
    payload = bytearray()
    start = 6 + 16 * len(sizes)
    for n in sizes:
        image = icon_frame(outdir / f'factions-{n}.png', n)
        header.extend(
            struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(image), start + len(payload))
        )
        payload.extend(image)
    (outdir / 'factions.ico').write_bytes(header + payload)


def main(argv):
    if not bpy.app.background:
        raise RuntimeError('Run with --background in a separate Blender process')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=OUTPUT)
    parser.add_argument('--size', type=int, default=1024, help='preview and editable scene resolution')
    parser.add_argument('--samples', type=int, default=128)
    parser.add_argument('--only', choices=('A', 'S', 'Y'), help='render a single emblem for inspection')
    parser.add_argument('--preview-only', action='store_true', help='skip the icon size variants')
    args = parser.parse_args(argv)
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    name = 'factions' if not args.only else 'detail-' + args.only
    scene = build_scene(2, args)
    save_model(scene, args.output / (name + '.blend'))
    scene.render.filepath = str(args.output / (name + '.png'))
    bpy.ops.render.render(write_still=True)
    if args.only or args.preview_only:
        return
    render_sizes(scene, TIERS[2], args)
    for detail in (1, 0):
        render_sizes(build_scene(detail, args), TIERS[detail], args)
    pack_icon(args.output)


if __name__ == '__main__':
    main(sys.argv[sys.argv.index('--') + 1 :] if '--' in sys.argv else [])
