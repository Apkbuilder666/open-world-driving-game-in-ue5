#!/usr/bin/env python3
"""Buildings, street furniture, vegetation and pedestrians. Local axes: +X is the front, Z up, metres."""
import pathlib, sys, numpy as np
R_ = pathlib.Path(__file__).resolve().parents[2]; sys.path[:0] = [str(R_ / "Tools/carbuilder"), str(R_ / "Tools/worldgen")]
from meshkit import *; from glb import write_glb; from place import BUILDINGS
OUT = R_ / "SourceArt/Props"

class Q:
    """Flat-shaded quad soup, for architecture."""
    def __init__(s): s.d = {}
    def quad(s, mat, a, b, c, d, uv=None):
        V, F, U = s.d.setdefault(mat, ([], [], [])); n = len(V); p = [np.asarray(x, float) for x in (a, b, c, d)]; V += p; F += [[n, n + 1, n + 2], [n, n + 2, n + 3]]
        if uv is None: w, h = np.linalg.norm(p[1] - p[0]), np.linalg.norm(p[3] - p[0]); uv = [(p[0][2] * 0 + 0, p[0][2]), (w, p[0][2]), (w, p[0][2] + h), (0, p[0][2] + h)] if abs(p[3][2] - p[0][2]) > 1e-6 else [(q[0], q[1]) for q in p]
        U += [(u, -v) for u, v in uv]
    def box(s, mat, c, e):
        c, h = np.array(c, float), np.array(e, float) / 2; k = lambda x, y, z: c + h * [x, y, z]
        for a in ((k(1, -1, -1), k(1, 1, -1), k(1, 1, 1), k(1, -1, 1)), (k(-1, 1, -1), k(-1, -1, -1), k(-1, -1, 1), k(-1, 1, 1)), (k(1, 1, -1), k(-1, 1, -1), k(-1, 1, 1), k(1, 1, 1)), (k(-1, -1, -1), k(1, -1, -1), k(1, -1, 1), k(-1, -1, 1)), (k(-1, -1, 1), k(1, -1, 1), k(1, 1, 1), k(-1, 1, 1)), (k(-1, 1, -1), k(1, 1, -1), k(1, -1, -1), k(-1, -1, -1))): s.quad(mat, *a)
    def prims(s):
        out = []
        for m, (V, F, U) in s.d.items(): v, f = np.array(V), np.array(F); n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]; N = np.zeros_like(v); N[f.ravel()] = np.repeat(n, 3, 0); out.append(dict(mat=m, v=v, f=f, uv=np.array(U), n=N))
        return out

def building(name, seed):
    w, d, h, kind = BUILDINGS[name]; rng = np.random.default_rng(seed); q = Q(); floors = int(round(h / 3.5)); wall = dict(core=["M_WallPanel", "M_WallConcrete"], mid=["M_WallBrick", "M_WallPlaster", "M_WallConcrete"], low=["M_WallPlaster", "M_WallBrick"])[kind]; wall = wall[seed % len(wall)]
    ww, wh, sill = (.86, .80, .10) if kind == "core" else ((.52, .56, .26) if seed % 2 else (.40, .62, .22)); rec = .10 if kind == "core" else .22; win = [0]
    sides = [(np.array([d / 2, -w / 2]), np.array([0, 1.]), w), (np.array([d / 2, w / 2]), np.array([-1., 0]), d), (np.array([-d / 2, w / 2]), np.array([0, -1.]), w), (np.array([-d / 2, -w / 2]), np.array([1., 0]), d)]
    inset = lambda fl: 0 if kind != "core" or fl < floors * .62 else 2.0 if fl < floors * .86 else 4.0
    for si, (o0, t, L0) in enumerate(sides):
        nrm = np.array([t[1], -t[0]]); P = lambda o, u, z, dp=0: np.r_[o + t * u - nrm * dp, z]
        q.quad(wall, P(o0, 0, -3), P(o0, L0, -3), P(o0, L0, 0), P(o0, 0, 0))
        for fl in range(floors):
            i = inset(fl); o = o0 - nrm * i + t * i; L = L0 - 2 * i; n = max(2, int(round(L / 3.5))); bw = L / n; z = fl * 3.5
            if fl and inset(fl) != inset(fl - 1): i0 = inset(fl - 1); a = o0 - nrm * i0 + t * i0; q.quad("M_RoofGravel", P(a, 0, z), P(a, L0 - 2 * i0, z), P(o, L, z), P(o, 0, z))
            for b in range(n):
                u0 = b * bw; shop = fl == 0 and si in (0, 2) ; x0, x1 = (u0 + bw * .07, u0 + bw * .93) if shop else (u0 + bw * (1 - ww) / 2, u0 + bw * (1 + ww) / 2); z0, z1 = (z + .35, z + 2.95) if shop else (z + 3.5 * sill, z + 3.5 * (sill + wh)); m = "M_Shopfront" if shop else "M_WindowGlass"; wm = "M_WallConcrete" if fl == 0 else wall; u1 = u0 + bw; zt = z + 3.5; r = .30 if shop else rec
                q.quad(wm, P(o, u0, z), P(o, u1, z), P(o, u1, z0), P(o, u0, z0)); q.quad(wm, P(o, u0, z1), P(o, u1, z1), P(o, u1, zt), P(o, u0, zt)); q.quad(wm, P(o, u0, z0), P(o, x0, z0), P(o, x0, z1), P(o, u0, z1)); q.quad(wm, P(o, x1, z0), P(o, u1, z0), P(o, u1, z1), P(o, x1, z1))
                q.quad("M_Trim", P(o, x0, z0), P(o, x1, z0), P(o, x1, z0, r), P(o, x0, z0, r)); q.quad("M_Trim", P(o, x0, z1, r), P(o, x1, z1, r), P(o, x1, z1), P(o, x0, z1)); q.quad("M_Trim", P(o, x0, z0), P(o, x0, z0, r), P(o, x0, z1, r), P(o, x0, z1)); q.quad("M_Trim", P(o, x1, z0, r), P(o, x1, z0), P(o, x1, z1), P(o, x1, z1, r))
                win[0] += 1; k = win[0]; q.quad(m, P(o, x0, z0, r), P(o, x1, z0, r), P(o, x1, z1, r), P(o, x0, z1, r), [(k, 0), (k + .999, 0), (k + .999, 1), (k, 1)])
                xm = (x0 + x1) / 2; c = P(o, xm, (z0 + z1) / 2, r - .03); ex = np.abs(t) * .05 + np.abs(nrm) * .06; q.box("M_Trim", c, [ex[0], ex[1], z1 - z0])
                if kind == "mid" and seed % 3 == 0 and si == 0 and fl > 0 and b % 2 == 0:
                    c = P(o, xm, z0 - .10, -.55); e = np.abs(t) * (bw * .9) + np.abs(nrm) * 1.1; q.box("M_WallConcrete", c, [e[0], e[1], .16]); c = P(o, xm, z0 + .45, -1.06); e = np.abs(t) * (bw * .9) + np.abs(nrm) * .04; q.box("M_Metal", c, [e[0], e[1], .92])
                if shop and kind != "core" and b % 2 == seed % 2: v = [P(o, x0 - .1, 3.15), P(o, x1 + .1, 3.15), P(o, x1 + .1, 2.65, -1.3), P(o, x0 - .1, 2.65, -1.3)]; q.quad("M_Awning", v[3], v[2], v[1], v[0]); q.quad("M_Awning", v[0], v[1], v[2], v[3])
            if kind != "core" and fl in (1, floors - 1): c = P(o, L / 2, z, -.09); e = np.abs(t) * (L + .36) + np.abs(nrm) * .18; q.box("M_Trim", c, [e[0], e[1], .22])
    i = inset(floors - 1); W, D, H = w - 2 * i, d - 2 * i, floors * 3.5; q.quad("M_RoofGravel", (-D / 2, -W / 2, H), (D / 2, -W / 2, H), (D / 2, W / 2, H), (-D / 2, W / 2, H)); par = .9
    for c, e in (((D / 2 - .14, 0, H + par / 2), (.28, W, par)), ((-D / 2 + .14, 0, H + par / 2), (.28, W, par)), ((0, W / 2 - .14, H + par / 2), (D - .56, .28, par)), ((0, -W / 2 + .14, H + par / 2), (D - .56, .28, par))): q.box(wall, c, e); q.box("M_Trim", (c[0], c[1], H + par + .04), (e[0] + .1, e[1] + .1, .08))
    for _ in range(3 + int(W * D / 90)): x, y = rng.uniform(-D / 2 + 2, D / 2 - 2), rng.uniform(-W / 2 + 2, W / 2 - 2); s = rng.uniform(.9, 2.0, 2); q.box("M_Metal", (x, y, H + .55), (s[0], s[1], 1.1))
    if kind == "core": q.box("M_WallPanel", (0, 0, H + 1.8), (D * .4, W * .4, 3.6)); q.box("M_Metal", (0, 0, H + 8), (.18, .18, 9)); q.box("M_Beacon", (0, 0, H + 12.6), (.3, .3, .3))
    return q.prims()

def leaves(centres, radii, n, size, rng, flat=.8, droop=0.):
    V, F, C = [], [], []; vol = radii ** 2; pick = rng.choice(len(centres), n, p=vol / vol.sum())
    for i in pick:
        d = rng.normal(size=3); d /= np.linalg.norm(d); p = centres[i] + d * radii[i] * rng.uniform(.62, 1.03) * [1, 1, flat]; nn = d * .7 + rng.normal(size=3) * .5 + [0, 0, .35]; nn /= np.linalg.norm(nn); a = np.cross(nn, rng.normal(size=3)); a /= np.linalg.norm(a); b = np.cross(nn, a); s = size * rng.uniform(.7, 1.3); k = len(V)
        V += [p - a * s, p + b * s * .55, p + a * s - [0, 0, droop * s], p - b * s * .55]; F += [[k, k + 1, k + 2], [k, k + 2, k + 3], [k + 2, k + 1, k], [k + 3, k + 2, k]]; C += [[200, int(rng.uniform(0, 255)), 0, 255]] * 4
    return np.array(V), np.array(F), np.array(C, np.uint8), pick

def leaf_prim(V, F, C, centre, mat):
    v = np.vstack([V, V]); n0 = V - centre; n0 /= np.maximum(np.linalg.norm(n0, axis=1), 1e-6)[:, None]; n = np.vstack([n0, n0]); f = np.vstack([F[0::4], F[1::4]]); fb = np.vstack([F[2::4], F[3::4]]) + len(V)   # both faces share the soft canopy normal
    return dict(mat=mat, v=v, f=np.vstack([f, fb]), uv=np.tile([[0, 0], [1, 0], [1, 1], [0, 1.]], (len(v) // 4, 1)), n=n, c=np.vstack([C, C]), keep=True)

def tree(kind, seed):
    rng = np.random.default_rng(seed); P = Parts(); col = None
    if kind in ("oak", "street"):
        h = 9.5 if kind == "oak" else 6.8; th = h * (.30 if kind == "oak" else .38); r = .30 if kind == "oak" else .13; z = np.linspace(0, h * .62, 8); lean = np.cumsum(rng.normal(0, .07, (8, 2)), 0); lean -= lean[0]; P.add("M_Bark", *tube(np.c_[lean, z], np.linspace(r, r * .35, 8), 9), 70); P.add("M_Bark", *tube([(0, 0, -.6), (0, 0, .25)], [r * 1.6, r], 9), 70); cs, rs = [], []
        for i in range(11 if kind == "oak" else 7):
            a = i * 2.4 + rng.uniform(-.3, .3); z0 = th + (h * .6 - th) * i / 11; b = np.array([*(lean[min(7, int(z0 / (h * .62) * 7))]), z0]); L = (h * .33 if kind == "oak" else h * .21) * rng.uniform(.8, 1.15); e = b + [np.cos(a) * L, np.sin(a) * L, L * rng.uniform(.35, .75)]; P.add("M_Bark", *tube([b, (b + e) / 2 + [0, 0, .2], e], [r * .38, r * .25, r * .1], 6), 70); cs.append(e); rs.append(h * rng.uniform(.13, .185))
        cs.append(np.array([0, 0, h * .80])); rs.append(h * .20); cs.append(np.array([0, 0, h * .66])); rs.append(h * .20); V, F, C, _ = leaves(np.array(cs), np.array(rs), 2600 if kind == "oak" else 1700, .20 if kind == "oak" else .155, rng); return P.prims() + [leaf_prim(V, F, C, np.array([0, 0, h * .55]), "M_Leaf")]
    if kind == "pine":
        h = 12.5; P.add("M_Bark", *tube([(0, 0, -.6), (0, 0, h * .5), (0, 0, h * .97)], [.24, .14, .03], 8), 70); V, F, C = [], [], []
        for z in np.linspace(h * .16, h * .97, 24):
            R = (h - z) * .27 + .15; m = max(5, int(12 * R / 2.6) + 4)
            for i in range(m):
                a = 2 * np.pi * (i + rng.random()) / m; d = np.array([np.cos(a), np.sin(a), 0]); s = np.array([-d[1], d[0], 0]); L = R * rng.uniform(.8, 1.1)
                for u0, u1, wd in ((.05, .55, .30), (.4, 1.0, .20)):
                    for sg in (-1, 1): k = len(V); a0 = np.array([0, 0, z]) + d * L * u0 - [0, 0, L * u0 * .30]; a1 = np.array([0, 0, z]) + d * L * u1 - [0, 0, L * u1 * .34]; V += [a0, a0 * .5 + a1 * .5 + s * sg * wd * L * .5 - [0, 0, .06 * L], a1, a0 * .5 + a1 * .5 + [0, 0, .05]]; F += [[k, k + 1, k + 2], [k, k + 2, k + 3], [k + 2, k + 1, k], [k + 3, k + 2, k]]; C += [[int(90 * u1), int(rng.uniform(0, 160)), 0, 255]] * 4
        return P.prims() + [leaf_prim(np.array(V), np.array(F), np.array(C, np.uint8), np.array([0, 0, h * .3]), "M_Needle")]
    if kind == "palm":
        h = 8.0; z = np.linspace(-.5, h, 12); x = .9 * (np.clip(z, 0, h) / h) ** 2; P.add("M_Bark", *tube(np.c_[x, 0 * z, z], np.linspace(.23, .13, 12) * (1 + .08 * (np.arange(12) % 2)), 10), 40); V, F, C = [], [], []; top = np.array([.9, 0, h])
        for i in range(17):
            a = 2 * np.pi * i / 17 + rng.uniform(-.1, .1); el = rng.uniform(-.1, .75); L = rng.uniform(2.6, 3.3); d = np.array([np.cos(a), np.sin(a), 0]); s = np.array([-d[1], d[0], 0]); q = np.linspace(0, 1, 13); spine = [top + d * L * u * np.cos(el * (1 - u)) + np.array([0, 0, L * (np.sin(el) * u - .75 * u * u)]) for u in q]
            for j in range(12):
                for sg in (-1, 1): w = .62 * np.sin(np.pi * (q[j] * .85 + .12)); k = len(V); V += [spine[j], spine[j] + s * sg * w * .5 + (spine[j + 1] - spine[j]) * .4 - [0, 0, .06], spine[j] + s * sg * w + (spine[j + 1] - spine[j]) * 1.3 - [0, 0, w * .45], spine[j] + (spine[j + 1] - spine[j]) * .75]; F += [[k, k + 1, k + 2], [k, k + 2, k + 3], [k + 2, k + 1, k], [k + 3, k + 2, k]]; C += [[int(230 * q[j]), int(rng.uniform(30, 200)), 0, 255]] * 4
        return P.prims() + [leaf_prim(np.array(V), np.array(F), np.array(C, np.uint8), np.array([.9, 0, h - 2.5]), "M_Leaf")]
    c = np.array([(0, 0, .45), (.45, .1, .38), (-.3, .4, .40), (-.1, -.45, .36)]); V, F, C, _ = leaves(c, np.array([.55, .45, .45, .42]), 520, .11, rng); return [leaf_prim(V, F, C, np.array([0, 0, 0]), "M_Leaf")]

def tuft(seed, flower=False):
    """Clump of grass blades for the PCG verges; one material, no masks."""
    rng = np.random.default_rng(seed); V, F, C = [], [], []
    for _ in range(26 if not flower else 14):
        a, r = rng.uniform(0, 6.28), rng.uniform(0, .20); b = np.array([np.cos(a) * r, np.sin(a) * r, -.03]); h = rng.uniform(.22, .48); ln = rng.uniform(.05, .22); d = np.array([np.cos(a), np.sin(a), 0]); s = np.array([-d[1], d[0], 0]) * rng.uniform(.008, .014); k = len(V)
        V += [b - s, b + s, b + d * ln * .35 + s * .8 + [0, 0, h * .6], b + d * ln + [0, 0, h]]; F += [[k, k + 1, k + 2], [k, k + 2, k + 3], [k + 2, k + 1, k], [k + 3, k + 2, k]]; g = int(rng.uniform(30, 220)); C += [[0, g, 0, 255], [0, g, 0, 255], [120, g, 0, 255], [255, g, 0, 255]]
    out = [leaf_prim(np.array(V), np.array(F), np.array(C, np.uint8), np.array([0, 0, -.6]), "M_Leaf")]
    if flower:
        P = Parts(); m = trimesh.creation.icosphere(1)
        for _ in range(6): P.add("M_Flower", m.vertices * [.028, .028, .016] + [rng.uniform(-.2, .2), rng.uniform(-.2, .2), rng.uniform(.3, .5)], m.faces, 60)
        out += P.prims()
    return out

def rock(seed):
    rng = np.random.default_rng(seed); m = trimesh.creation.icosphere(4); v = m.vertices.copy(); d = np.zeros(len(v))
    for k in range(9): a = rng.normal(size=3); a /= np.linalg.norm(a); d = np.minimum(d, 0) if False else d; s = v @ a; lim = rng.uniform(.55, .85); v = v - np.outer(np.maximum(v @ a - lim, 0) * .92, a)
    for f, amp in ((3, .05), (7, .025), (15, .012)): ph = rng.uniform(0, 6, 3); v = v * (1 + amp * np.sin(v @ rng.normal(size=3) * f + ph[0]) * np.sin(v @ rng.normal(size=3) * f + ph[1]))[:, None]
    P = Parts(); P.add("M_Rock", v * [1.05, .85, .62] + [0, 0, .22], m.faces, 50); return P.prims()

def furniture(n):
    P = Parts(); a = P.add
    if n == "lamp_city": a("M_MetalDark", *tube([(0, 0, -.3), (0, 0, .7)], [.09, .075], 12)); a("M_MetalDark", *tube([(0, 0, .7), (0, 0, 6.6)], [.055, .045], 12), 60); a("M_MetalDark", *tube([(0, 0, 6.5), (.25, 0, 6.95), (1.5, 0, 7.05)], .035, 8), 60); a("M_MetalDark", *box((1.55, 0, 7.04), (.75, .26, .10), .03)); a("M_LampLens", *box((1.6, 0, 6.985), (.55, .19, .02), .004))
    if n == "lamp_road": a("M_Metal", *tube([(0, 0, -.3), (0, 0, 8.2), (.4, 0, 8.9), (2.2, 0, 9.2)], [.09, .065, .05, .04], 10), 60); a("M_Metal", *box((2.4, 0, 9.18), (.85, .28, .10), .03)); a("M_LampLens", *box((2.45, 0, 9.12), (.6, .2, .02), .004))
    if n == "signal":                                    # +X faces oncoming drivers; +Y is their left, over the road
        a("M_MetalDark", *tube([(0, 0, -.3), (0, 0, 5.6)], [.09, .07], 12), 60); a("M_MetalDark", *tube([(0, 0, 5.4), (0, 1.6, 5.75), (0, 3.4, 5.8)], [.06, .05, .045], 10), 60)
        for y, z in ((0, 2.95), (3.4, 5.55)):
            a("M_MetalDark", *box((.16, y, z), (.20, .36, 1.05), .03))
            for k, m in enumerate(("M_SignalRed", "M_SignalAmber", "M_SignalGreen")): v, f = solid_lathe([(0, .012), (.10, .004), (.105, -.01), (0, -.01)], 24, 0, (.268, y, z + .32 - k * .32)); a(m, v, f); v, f = tube([(.26, y, z + .325 - k * .32), (.40, y, z + .325 - k * .32)], .122, 20, False); keep = v[f].mean(1)[:, 2] > z + .29 - k * .32; a("M_MetalDark", v, np.vstack([f[keep], f[keep][:, ::-1]]), 60)
    if n == "guardrail": a("M_Metal", *box((0, 0, .30), (.08, .12, 1.15), .01)); y = np.linspace(-2.02, 2.02, 2); pr = np.array([(.06, .46), (.10, .50), (.10, .56), (.055, .60), (.055, .63), (.10, .67), (.10, .73), (.06, .77), (.05, .77), (.045, .62), (.05, .46)]); v = np.vstack([np.c_[pr[:, 0], np.full(len(pr), t), pr[:, 1]] for t in y]); a("M_Metal", v, outward(v, grid_faces(2, len(pr), True)), 25)
    if n == "marker_post": a("M_PlasticWhite", *box((0, 0, .42), (.05, .10, 1.05), .012)); a("M_Reflector", *box((.028, 0, .80), (.006, .07, .14), .002))
    if n == "chevron": a("M_Metal", *tube([(0, 0, -.3), (0, 0, 1.7)], .035, 8)); a("M_SignBack", *box((0, 0, 1.45), (.03, .85, .62), .01)); [a("M_SignRed", np.array([(.018, y, 1.18), (.018, y + .16, 1.18), (.018, y + .30, 1.45), (.018, y + .16, 1.72), (.018, y, 1.72), (.018, y + .14, 1.45)]), np.array([(0, 1, 5), (1, 2, 5), (5, 2, 3), (5, 3, 4)])) for y in (-.40, -.12, .16)]
    if n == "bench": [a("M_WoodPlank", *box((x, 0, .46), (.10, 1.7, .04), .01)) for x in (-.18, -.06, .06, .18)]; [a("M_WoodPlank", *box((-.27 - k * .03, 0, .62 + k * .13), (.035, 1.7, .10), .01)) for k in range(3)]; [a("M_MetalDark", *box((-.03, y, .20), (.46, .05, .46), .01)) for y in (-.7, .7)]
    if n == "bin": v, f = solid_lathe([(0, 0), (.22, 0), (.25, .80), (.27, .82), (.24, .90), (0, .96)], 24, 2); a("M_MetalDark", v, f)
    if n == "hydrant": v, f = solid_lathe([(0, 0), (.15, 0), (.15, .05), (.10, .07), (.10, .52), (.13, .54), (.13, .58), (.09, .68), (.03, .74), (0, .75)], 24, 2); a("M_Hydrant", v, f); a("M_Hydrant", *tube([(0, -.19, .42), (0, .19, .42)], .055, 12)); a("M_Hydrant", *tube([(0, 0, .42), (.17, 0, .42)], .07, 12))
    if n == "planter": a("M_WallConcrete", *box((0, 0, .27), (.75, 1.5, .56), .03)); rng = np.random.default_rng(3); V, F, C, _ = leaves(np.array([(0, -.45, .62), (0, 0, .68), (0, .45, .62)]), np.array([.32, .36, .32]), 260, .09, rng); return P.prims() + [leaf_prim(V, F, C, np.zeros(3), "M_Leaf")]
    if n == "lighthouse":
        prof = [(0, -3), (4.6, -3), (4.6, 0), (4.0, .2), (2.5, 21.5), (3.3, 22.0), (3.3, 22.4), (1.9, 22.4), (1.9, 25.6), (2.3, 25.7), (0, 27.6)]; v, f = solid_lathe(prof, 48, 2); z = v[f].mean(1)[:, 2]; r = np.hypot(*v[f].mean(1)[:, :2].T); red = ((z > 6) & (z < 12)) | (z > 25.6); lan = (z > 22.5) & (z < 25.6); a("M_PlasticWhite", v, f[~red & ~lan], 40); a("M_SignRed", v, f[red], 40); a("M_LampLens", v, f[lan], 40)
    if n == "gate": [a("M_GateGlow", *box((0, y, 2.6), (.35, .35, 5.6), .08)) for y in (-5.2, 5.2)]; a("M_MetalDark", *box((0, 0, 5.5), (.40, 10.8, .95), .10)); a("M_GateGlow", *box((.02, 0, 5.5), (.42, 9.4, .16), .02))
    if n == "arrow": v = np.array([(1.2, 0, 0), (-.8, -.8, 0), (-.35, 0, 0), (-.8, .8, 0), (0, 0, .35)]); a("M_GateGlow", v, outward(v, np.array([(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 2, 1), (0, 3, 2)])))
    return P.prims()

def pedestrian(seed):
    """Walk cycle lives in the material: vertex colour R is the swing direction, B marks limbs, G is the lever arm below the joint."""
    rng = np.random.default_rng(seed); P = {}; hgt = [1.0, .95, 1.04, .98][seed % 4]
    def add(mat, v, f, swing, joint):
        pr = shade(np.asarray(v, float) * hgt, np.asarray(f), 60); c = np.zeros((len(pr[0]), 4), np.uint8); c[:, 0] = 255 if swing > 0 else 0; c[:, 2] = 255 if swing else 0; c[:, 1] = np.clip((joint * hgt - pr[0][:, 2]) * 220, 0, 255) if swing else 0; c[:, 3] = 255; P.setdefault(mat, []).append((*pr, c))
    fem = seed % 2; top = "M_PedTop"; leg = "M_PedLegs"
    v, f = tube([(0, 0, .86), (0, 0, 1.05), (.01, 0, 1.28), (.0, 0, 1.42), (0, 0, 1.47)], [.145, .135 - .015 * fem, .175 - .02 * fem, .14, .06], 14); v = v * [.68, 1.12, 1]; add(top, v, f, 0, 0); v, f = tube([(0, 0, 1.44), (0, 0, 1.54)], .05, 10); add("M_PedSkin", v, f, 0, 0); m = trimesh.creation.icosphere(3); add("M_PedSkin", m.vertices * [.098, .082, .122] + [.012, 0, 1.63], m.faces, 0, 0); hv = m.vertices * [.112, .096, .115] + [-.012, 0, 1.665]; keep = (m.vertices[m.faces].mean(1) @ np.array([.75, 0, -1.0])) < .32; add("M_PedHair", hv, m.faces[keep], 0, 0)
    for s in (1, -1): v, f = tube([(0, s * .085, .90), (.01, s * .085, .50), (0, s * .085, .09)], [.085, .060, .045], 10); add(leg, v, f, s, .90); v, f = box((.05, s * .085, .045), (.27, .095, .09), .03); add("M_PedShoes", v, f, s, .90); v, f = tube([(0, s * .205, 1.40), (-.01, s * .235, 1.14), (.03, s * .235, .90)], [.052, .042, .034], 8); add(top, v, f, -s, 1.40); add("M_PedSkin", m.vertices * [.040, .028, .055] + [.035, s * .235, .85], m.faces, -s, 1.40)
    out = []
    for mat, L in P.items(): o = np.cumsum([0] + [len(x[0]) for x in L]); out.append(dict(mat=mat, v=np.vstack([x[0] for x in L]), n=np.vstack([x[1] for x in L]), f=np.vstack([x[2] + o[i] for i, x in enumerate(L)]), c=np.vstack([x[3] for x in L]), uv=np.vstack([x[0] for x in L])[:, [1, 2]]))
    return out

if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True); tot = {}
    J = {f"{n}": (lambda n=n, i=i: building(n, i)) for i, n in enumerate(BUILDINGS)}; J.update({n: (lambda n=n: furniture(n)) for n in "lamp_city lamp_road signal guardrail marker_post chevron bench bin hydrant planter lighthouse gate arrow".split()})
    J.update(tree_oak=lambda: tree("oak", 1), tree_street=lambda: tree("street", 2), tree_pine=lambda: tree("pine", 3), tree_palm=lambda: tree("palm", 4), bush=lambda: tree("bush", 5), rock=lambda: rock(6), tuft_a=lambda: tuft(7), tuft_b=lambda: tuft(8), tuft_c=lambda: tuft(9, True)); J.update({f"ped_{i}": (lambda i=i: pedestrian(i)) for i in range(4)})
    for n, fn in J.items(): p = fn(); write_glb(OUT / f"SM_{n}.glb", p, f"SM_{n}"); tot[n] = sum(len(x["f"]) for x in p)
    print(len(tot), "props;", " ".join(f"{k}:{v}" for k, v in tot.items()))
