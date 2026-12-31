"""The manual's cover picture: glass with a glowing liquid on a dark bench, rendered with Blender's Cycles.
usage: python3.11 cover.py OUT.jpg [WIDTH] [SAMPLES]   (pip install bpy==4.5.18). The page is 148 x 210 mm; its name is set over the dark top."""
import math, random, sys
import bpy
out, W, SPP = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 1240, int(sys.argv[3]) if len(sys.argv) > 3 else 72
bpy.ops.wm.read_factory_settings(use_empty=True)
S = bpy.context.scene; random.seed(7)

def nodes(name):
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); o = t.nodes.new("ShaderNodeOutputMaterial"); return m, t, o
def glass(name, col, ior, rough=0.0):
    m, t, o = nodes(name); g = t.nodes.new("ShaderNodeBsdfGlass"); g.inputs["Color"].default_value = (*col, 1); g.inputs["IOR"].default_value = ior; g.inputs["Roughness"].default_value = rough
    t.links.new(g.outputs[0], o.inputs[0]); return m
def glow(name, col, k):
    m, t, o = nodes(name); e = t.nodes.new("ShaderNodeEmission"); e.inputs[0].default_value = (*col, 1); e.inputs[1].default_value = k; t.links.new(e.outputs[0], o.inputs[0]); return m
def liquid(name, col, lo, hi, z0, z1):       # green glass that gives light, more of it near the top
    m, t, o = nodes(name); N = t.nodes.new; L = t.links.new
    g = N("ShaderNodeBsdfGlass"); g.inputs["Color"].default_value = (*[c ** .8 for c in col], 1); g.inputs["IOR"].default_value = 1.33
    e = N("ShaderNodeEmission"); e.inputs[0].default_value = (*col, 1)
    p = N("ShaderNodeNewGeometry"); s = N("ShaderNodeSeparateXYZ"); r = N("ShaderNodeMapRange"); n = N("ShaderNodeTexNoise"); a = N("ShaderNodeMath"); a.operation = "MULTIPLY"
    n.inputs["Scale"].default_value = 2.2; n.inputs["Detail"].default_value = 3
    for i, v in ((1, z0), (2, z1), (3, lo * .5), (4, hi * .52)): r.inputs[i].default_value = v
    L(p.outputs["Position"], s.inputs[0]); L(s.outputs[2], r.inputs[0]); L(r.outputs[0], a.inputs[0]); L(n.outputs[0], a.inputs[1]); L(a.outputs[0], e.inputs[1])
    x = N("ShaderNodeAddShader"); L(g.outputs[0], x.inputs[0]); L(e.outputs[0], x.inputs[1]); L(x.outputs[0], o.inputs[0]); return m
def solid(name, col, rough, metal=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (*col, 1); b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal; return m
def mesh(name, v, f, mat, smooth=True, at=(0, 0, 0), sub=0):
    me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.update(); o = bpy.data.objects.new(name, me); o.location = at; S.collection.objects.link(o); me.materials.append(mat)
    for p in me.polygons: p.use_smooth = smooth
    if sub: k = o.modifiers.new("s", "SUBSURF"); k.levels = k.render_levels = sub
    return o
def round_(pts, r=.06, n=5):                 # a profile (radius, height) with its corners rounded
    o = [pts[0]]
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        u = [a[i] - b[i] for i in (0, 1)]; w = [c[i] - b[i] for i in (0, 1)]; lu, lw = math.hypot(*u), math.hypot(*w); q = min(r, lu * .45, lw * .45)
        p0 = [b[i] + u[i] / lu * q for i in (0, 1)]; p1 = [b[i] + w[i] / lw * q for i in (0, 1)]
        for k in range(n + 1): t = k / n; o.append(tuple((1 - t) ** 2 * p0[i] + 2 * t * (1 - t) * b[i] + t * t * p1[i] for i in (0, 1)))
    return o + [pts[-1]]
def lathe(name, prof, mat, at=(0, 0, 0), n=128):     # a closed profile turned round z; ends on the axis are closed by a point
    v, f, ring = [], [], []
    for r, z in prof:
        if r < 1e-5: ring.append([len(v)]); v.append((0, 0, z))
        else: ring.append(list(range(len(v), len(v) + n))); v += [(r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n), z) for k in range(n)]
    for a, b in zip(ring, ring[1:]):
        for k in range(n):
            j = (k + 1) % n
            if len(a) == 1 and len(b) == 1: continue
            f.append((a[0], b[j], b[k]) if len(a) == 1 else (a[k], a[j], b[0]) if len(b) == 1 else (a[k], a[j], b[j], b[k]))
    return mesh(name, v, f, mat, at=at)
def vessel(name, outer, wall, floor, level, mat, liq, at, inner=None):        # outer: from the axis at the foot up to the lip, not rounded yet
    o = round_(outer, .09); lip = outer[-1]
    inner = inner or [(max(r - wall, 0), max(z, floor)) for r, z in outer]
    i = round_(inner, .07)
    lathe(name, o + [(lip[0] + .035, lip[1] + .02), (lip[0] + .035, lip[1] + .07), (lip[0] - .01, lip[1] + .09), (lip[0] - wall, lip[1] + .06)] + i[::-1], mat, at)
    if not liq: return
    p = []; g = .004                         # the liquid: a hair inside the wall, up to its level, which climbs a little at the edge
    for a, b in zip(i, i[1:]):
        p.append(a)
        if b[1] >= level: k = (level - a[1]) / (b[1] - a[1]); p.append((a[0] + (b[0] - a[0]) * k, level)); break
    e = p[-1][0]; p = [(max(r - g, 0), z + (g if r < 1e-5 or z <= floor + 1e-4 else 0)) for r, z in p]
    p = p[:-1] + [(e - g, level + .035), (e - .03, level + .012), (e - .09, level), (0, level)]
    lathe(name + "-liquid", p, liq, at)
    return p
def bubbles(at, rad, z0, z1, n, size, mat):
    for k in range(n):
        z = z0 + (z1 - z0) * random.random() ** .8; R = rad(z) * .8; a = random.random() * 6.283; q = R * random.random() ** .5; s = size * (.35 + random.random())
        bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=12, radius=s, location=(at[0] + q * math.cos(a), at[1] + q * math.sin(a), at[2] + z)); o = bpy.context.object; o.data.materials.append(mat); bpy.ops.object.shade_smooth()

CLEAR = glass("clear", (.93, 1, .95), 1.47); AIR = glass("air", (1, 1, 1), .78)
TOX, LIME, DEEP = (.07, 1, .02), (.32, 1, .03), (.01, .55, .05)
# the flask
FL = (0, 0, 0)
flask = [(0, 0), (1.32, 0), (1.30, .16), (.36, 2.25), (.36, 3.02)]
vessel("flask", flask, .05, .06, 1.16, CLEAR, liquid("lf", TOX, .10, 1.5, 0, 1.2), FL)
cone = lambda z: 1.30 - (z - .16) * .94 / 2.09
bubbles(FL, lambda z: cone(z) - .1, .15, 1.1, 46, .032, AIR)
bubbles(FL, lambda z: cone(z) - .12, 1.12, 1.2, 26, .05, AIR)
# its sign, printed on the glass, and its marks
def on_cone(a, z, h=.006): r = cone(z) + h; return (r * math.sin(a), -r * math.cos(a), z)
INK, WHITE = solid("ink", (.003, .006, .003), .5), glow("white", (.75, 1, .7), .55)
def patch(name, poly, mat, h):               # a flat shape (x, y round the sign's middle) laid on the cone, in small strips
    zc, k = .74, cone(.74); v = [on_cone(x / k, zc + y * .912, h) for x, y in poly]; n = len(poly) // 2
    mesh(name, v, [(i, i + 1, n + i + 1, n + i) for i in range(n - 1)], mat)
arc = lambda r, a, b, n=40: [(r * math.cos(a + (b - a) * i / (n - 1)), r * math.sin(a + (b - a) * i / (n - 1))) for i in range(n)]
patch("disc", arc(.001, 0, 6.2832) + arc(.40, 0, 6.2832), INK, .004); patch("rim", arc(.40, 0, 6.2832) + arc(.425, 0, 6.2832), WHITE, .005); patch("dot", arc(.001, 0, 6.2832) + arc(.062, 0, 6.2832), WHITE, .008)
for d in (90, 210, 330): patch("blade", arc(.098, math.radians(d - 30 + 180), math.radians(d + 30 + 180)) + arc(.33, math.radians(d - 30 + 180), math.radians(d + 30 + 180)), WHITE, .008)
for i in range(7):
    z = .95 + i * .16; w = .20 if i % 2 == 0 else .11; a = .62; k = cone(z); e = a + w / k; n = 8
    v = [on_cone(a + (e - a) * j / n, z + d) for d in (-.007, .007) for j in range(n + 1)]; mesh("mark", v, [(j, j + 1, n + j + 2, n + j + 1) for j in range(n)], WHITE)
# the test tubes in their rack, behind
def tube(x, y, level, col, k, z=.34):
    r = .24; prof = [(r * math.sin(a), r - r * math.cos(a)) for a in [math.pi / 2 * i / 14 for i in range(15)]] + [(r, 2.9)]
    o = prof; i = [(p[0] * (r - .03) / r, .03 + p[1] * (r - .03) / r) for p in prof[:-1]] + [(r - .03, 2.9)]
    lathe("tube", o + [(r + .035, 2.91), (r + .04, 2.95), (r, 2.98), (r - .03, 2.95)] + i[::-1], CLEAR, (x, y, z), 72)
    q = [(max(p[0] - .003, 0), p[1] + .003) for p in i[:-1]] + [(r - .033, level + .03), (r - .06, level + .006), (r - .1, level), (0, level)]
    lathe("tl", q, liquid("lt%.1f" % x, col, .12 * k, 1.5 * k, z, z + level), (x, y, z), 72)
    bubbles((x, y, z), lambda q: r - .05, .15, level - .05, 9, .026, AIR)
TY = 1.75
for x, l, c, k in ((-1.95, 1.7, TOX, 1.0), (-1.17, 2.15, LIME, .8), (-.39, 1.25, DEEP, 1.2), (.39, 1.95, TOX, .9), (1.17, 1.45, LIME, .8), (1.95, 2.3, TOX, 1.0)): tube(x, TY, l, c, k)
STEEL = solid("steel", (.10, .13, .11), .28, 1.0)
def slab(z, h, holes):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, TY, z)); o = bpy.context.object; o.scale = (5.0, .86, h); bpy.ops.object.transform_apply(scale=True); o.data.materials.append(STEEL)
    if holes:
        for x in (-1.95, -1.17, -.39, .39, 1.17, 1.95):
            bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=.27, depth=1, location=(x, TY, z)); c = bpy.context.object; m = o.modifiers.new("b", "BOOLEAN"); m.object = c; m.operation = "DIFFERENCE"; m.solver = "EXACT"; c.hide_render = True
    b = o.modifiers.new("e", "BEVEL"); b.width = .015; b.segments = 3; b.limit_method = "ANGLE"
slab(.27, .10, False); slab(2.35, .08, True); slab(1.05, .06, True)
for x in (-2.42, 2.42): bpy.ops.mesh.primitive_cylinder_add(vertices=48, radius=.05, depth=2.2, location=(x, TY, 1.25)); bpy.context.object.data.materials.append(STEEL); bpy.ops.object.shade_smooth()
# a beaker and a tall cylinder in front of them, and a tube lying on the bench
vessel("beaker", [(0, 0), (.50, 0), (.50, 1.15)], .035, .05, .62, CLEAR, liquid("lb", LIME, .10, .9, 0, .65), (-1.55, .25, 0)); bubbles((-1.55, .25, 0), lambda z: .42, .1, .58, 14, .025, AIR)
vessel("cylinder", [(0, 0), (.44, 0), (.44, .07), (.235, .13), (.235, 2.45)], .03, .17, 1.55, CLEAR, liquid("lc", TOX, .10, 1.1, 0, 1.6), (1.62, .35, 0), [(0, .17), (.205, .17), (.205, 2.45)]); bubbles((1.62, .35, 0), lambda z: .18, .25, 1.5, 16, .022, AIR)
for i in range(11):
    z = .45 + i * .16; e = .75 if i % 5 == 0 else .4; n = 8; v = [(1.62 + .238 * math.sin(a), .35 - .238 * math.cos(a), z + d) for d in (-.005, .005) for a in [-.1 + e * j / n for j in range(n + 1)]]; mesh("m", v, [(j, j + 1, n + j + 2, n + j + 1) for j in range(n)], WHITE)
for x, y, s in ((-.75, -1.55, .10), (-.52, -1.72, .06), (.95, -1.60, .12), (1.2, -1.78, .05), (.72, -1.80, .04)):      # drops on the bench
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=s, location=(x, y, s * .22)); o = bpy.context.object; o.scale = (1.15, 1, .42); o.data.materials.append(liquid("d%.2f" % x, TOX, .5, .9, 0, .1)); bpy.ops.object.shade_smooth()
# the bench, the room, the lights
bench = solid("bench", (.006, .010, .007), .16); N = bench.node_tree.nodes; n = N.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 5; n.inputs["Detail"].default_value = 8; r = N.new("ShaderNodeMapRange"); r.inputs[3].default_value = .08; r.inputs[4].default_value = .34
bench.node_tree.links.new(n.outputs[0], r.inputs[0]); bench.node_tree.links.new(r.outputs[0], N["Principled BSDF"].inputs["Roughness"])
mesh("bench", [(-30, -12, 0), (30, -12, 0), (30, 9, 0), (-30, 9, 0)], [(0, 1, 2, 3)], bench, False)
mesh("wall", [(-30, 7, -1), (30, 7, -1), (30, 7, 30), (-30, 7, 30)], [(0, 1, 2, 3)], solid("wall", (.010, .022, .012), .8), False)
def area(at, to, size, power, col, sy=None):
    d = bpy.data.lights.new("a", "AREA"); d.size = size; d.energy = power; d.color = col
    if sy: d.shape = "RECTANGLE"; d.size_y = sy
    o = bpy.data.objects.new("a", d); o.location = at; S.collection.objects.link(o); from mathutils import Vector; o.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
area((-4.6, -2.0, 4.2), (0, 0, 1.4), .7, 150, (.86, 1, .88), 4.5); area((4.8, .5, 3.6), (0, .5, 1.4), .5, 120, (.70, 1, .72), 4.5); area((0, 6.2, 2.2), (0, 7, 2.0), 3.0, 130, (.10, 1, .12)); area((0, 1.0, 7.5), (0, 1, 0), 2.5, 70, (.8, 1, .85))
w = bpy.data.worlds.new("w"); S.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.002, .006, .003, 1)
c = bpy.data.cameras.new("c"); cam = bpy.data.objects.new("c", c); S.collection.objects.link(cam); S.camera = cam
from mathutils import Vector
cam.location = (0, -11.5, 2.75); cam.rotation_euler = (Vector((0, 0, 2.02)) - cam.location).to_track_quat("-Z", "Y").to_euler(); c.sensor_fit = "VERTICAL"; c.lens = 57; c.sensor_height = 36 * 210 / 148 * .72; c.dof.use_dof = True; c.dof.focus_distance = 10.3; c.dof.aperture_fstop = 1.6
R = S.render; R.engine = "CYCLES"; R.resolution_x = W; R.resolution_y = round(W * 210 / 148); R.image_settings.file_format = "JPEG"; R.image_settings.quality = 90; R.filepath = out
Y = S.cycles; Y.device = "CPU"; Y.samples = SPP; Y.use_denoising = True; Y.denoiser = "OPENIMAGEDENOISE"; Y.max_bounces = 22; Y.transmission_bounces = 20; Y.transparent_max_bounces = 16; Y.caustics_refractive = True; Y.blur_glossy = .5; Y.sample_clamp_indirect = 6
S.view_settings.view_transform = "AgX"; S.view_settings.look = "AgX - Medium High Contrast"; S.view_settings.exposure = .3
bpy.ops.render.render(write_still=True)
