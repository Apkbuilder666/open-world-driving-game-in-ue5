#!/usr/bin/env python3
"""Builds the island: SourceArt/World/*.glb, Content/Data/world.json, instances.json and the minimap."""
import json, pathlib, sys, time, numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).parent))
from layout import *; from surface import *; from place import place, gameplay, BUILDINGS; from glb import write_glb
from PIL import Image, ImageDraw
ROOT = pathlib.Path(__file__).resolve().parents[2]; ART = ROOT / "SourceArt/World"; DATA = ROOT / "Content/Data"
TILES = 8; TS = 2 * HALF / TILES
MAT = dict(road="M_Asphalt", gravel_road="M_Gravel", kerb="M_Kerb", sidewalk="M_Pavement", pad="M_Pavement", park="M_Grass", verge="M_Gravel", bank="M_Grass")

def main():
    t0 = time.time(); ART.mkdir(parents=True, exist_ok=True); [f.unlink() for f in ART.glob("*.glb")]
    net = build(); sf = build_surface(net); H = height_sampler(sf); X, Y = net["X"], net["Y"]
    g = np.stack([X.ravel(), Y.ravel()], 1); hz, reg = H(g); pad = np.where((reg == 4) | (reg == 5), hz, np.nan).reshape(X.shape); T = terrain(net, sf["field"], pad)
    print(f"surface and terrain {time.time() - t0:.1f}s")
    tid = lambda c: np.clip(((c + HALF) / TS).astype(int), 0, TILES - 1) @ np.array([TILES, 1])
    # Roads, per tile. Vertex colour: R wheel-track wear, G gutter/edge (puddles gather there), B distance from junction.
    P, F, lab, Z = sf["P"], sf["F"], sf["lab"], sf["Z"]; hw_ = sf["field"].W[sf["j"]]; lat = sf["lat"]
    lw = np.array([TYPES[e["type"]]["lw"] for e in net["edges"]])[sf["field"].e[sf["j"]]]; q = np.abs(lat) % lw / lw
    wear = np.exp(-((q - .27) / .1) ** 2) + np.exp(-((q - .73) / .1) ** 2); edge = np.clip((np.abs(lat) / hw_ - .72) / .28, 0, 1)
    col = np.c_[np.clip(wear, 0, 1) * 255, edge * 255, np.zeros(len(P)), np.full(len(P), 255)].astype(np.uint8)
    faces_t = tid(P[F].mean(1)); W = sf["walls"]; wall_t = tid(P[W[:, :2]].mean(1)) if len(W) else np.zeros(0)
    mv, mf = markings(net, sf); mark_t = tid(mv[mf][:, :, :2].mean(1)); rv, rf, rc = rumble(net, sf); rum_t = tid(rv[rf][:, :, :2].mean(1)) if len(rf) else np.zeros(0)
    def sub(v, f, c=None):
        u, inv = np.unique(f, return_inverse=True); return v[u], inv.reshape(-1, 3), (None if c is None else c[u])
    def ccw(v, f):                                       # counter-clockwise from above in right-handed XYZ
        a, b = v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]; bad = a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0] < 0; f = f.copy(); f[bad] = f[bad][:, ::-1]; return f
    def smooth_up(v, f):
        n = np.zeros_like(v); fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]); [np.add.at(n, f[:, k], fn) for k in range(3)]; return n
    count = 0
    for t in range(TILES * TILES):
        prims = {}
        def push(mat, v, f, uv, n, c=None): prims.setdefault(mat, []).append((v, f, uv, n, np.tile(np.array([[0, 0, 0, 255]], np.uint8), (len(v), 1)) if c is None else c))
        for r, name in enumerate(REGIONS):
            f = F[(faces_t == t) & (lab == r)]
            if not len(f): continue
            allv = np.c_[P, Z[r]]; v, f, c = sub(allv, f, col); f = ccw(v, f); push(MAT[name], v, f, v[:, :2] / 4, smooth_up(v, f), c)
        w = W[wall_t == t]
        if len(w):
            A, B, la, lb = w.T; za, zb, zc, zd = Z[la, A], Z[la, B], Z[lb, A], Z[lb, B]; v = np.stack([np.c_[P[A], za], np.c_[P[B], zb], np.c_[P[A], zc], np.c_[P[B], zd]], 1).reshape(-1, 3)
            i = np.arange(len(w))[:, None] * 4; f = np.concatenate([i + [0, 1, 2], i + [2, 1, 3]], 1).reshape(-1, 3); L = np.linalg.norm(P[A] - P[B], axis=1); uv = np.stack([np.c_[0 * L, za], np.c_[L, zb], np.c_[0 * L, zc], np.c_[L, zd]], 1).reshape(-1, 2) / 4
            # A wall faces whichever side is lower.
            ca = np.array([P[A], P[B]]).mean(0); d = P[B] - P[A]; nn = np.c_[-d[:, 1], d[:, 0], np.zeros(len(d))]; _, _, over, _ = sf["field"].query(ca + nn[:, :2] / np.maximum(L, 1e-6)[:, None] * .2); _, _, o0, _ = sf["field"].query(ca - nn[:, :2] / np.maximum(L, 1e-6)[:, None] * .2)
            high_out = np.where((lb == 0) | (lb == 1) | (la == 0) | (la == 1), -1, 1); flip = np.where((over > o0), 1, -1) * high_out; push("M_Kerb", v, f, uv, np.repeat(nn * flip[:, None], 4, 0)); push("M_Kerb", v, f, uv, np.repeat(-nn * flip[:, None], 4, 0))
        f = mf[mark_t == t]
        if len(f): v, f, _ = sub(mv, f); f = ccw(v, f); push("M_RoadPaint", v, f, v[:, :2] / 2, smooth_up(v, f))
        f = rf[rum_t == t] if len(rf) else rf
        if len(f): v, f, c = sub(rv, f, rc); fn = smooth_up(v, ccw(v, f)); push("M_Rumble", v, ccw(v, f), v[:, :2], fn, c)
        out = []
        for mat, L in prims.items():
            o = 0; vs, fs, us, ns, cs = [], [], [], [], []
            for v, f, uv, n, c in L: vs.append(v); fs.append(f + o); us.append(uv); ns.append(n); cs.append(c); o += len(v)
            out.append(dict(mat=mat, v=np.vstack(vs), f=np.vstack(fs), uv=np.vstack(us), n=np.vstack(ns), c=np.vstack(cs)))
        if out: write_glb(ART / f"SM_Road_{t // TILES}_{t % TILES}.glb", out, f"SM_Road_{t // TILES}_{t % TILES}"); count += 1
    # Terrain tiles plus a coarse ring to the horizon. Vertex colour: R slope, G height, B beach.
    gx, gy = np.gradient(T, STEP); Nn = np.stack([-gx, -gy, np.ones_like(gx)], -1); c = N // TILES
    for a in range(TILES):
        for b in range(TILES):
            s = np.s_[a * c:(a + 1) * c + 1, b * c:(b + 1) * c + 1]; v = np.stack([X[s], Y[s], T[s]], -1).reshape(-1, 3); m = c + 1; i = (np.arange(c)[:, None] * m + np.arange(c)).ravel()
            f = np.vstack([np.c_[i, i + m, i + 1], np.c_[i + 1, i + m, i + m + 1]]); sl = np.hypot(gx[s], gy[s]).ravel(); cc = np.c_[np.clip(sl * 1.1, 0, 1), np.clip(v[:, 2] / 160, 0, 1), np.clip((5.5 - v[:, 2]) / 3, 0, 1), np.ones(len(v))]
            write_glb(ART / f"SM_Terrain_{a}_{b}.glb", [dict(mat="M_Terrain", v=v, f=f, uv=v[:, :2] / 4, n=Nn[s].reshape(-1, 3), c=(cc * 255).astype(np.uint8))], f"SM_Terrain_{a}_{b}")
    k = np.unique(np.r_[np.linspace(-4000, -1000, 40), np.linspace(-1000, 1000, 33), np.linspace(1000, 4000, 40)]); BX, BY = np.meshgrid(k, k, indexing="ij"); cl = lambda a: np.clip(a, -HALF, HALF)
    d = np.hypot(BX - cl(BX), BY - cl(BY)); near = base_height(BX, BY); iT = np.round((np.stack([cl(BX), cl(BY)], -1) + HALF) / STEP).astype(int); atedge = T[iT[..., 0], iT[..., 1]]
    land = near + smooth(200, 1800, d) * (90 + 120 * fbm(BX, BY, 21, 4, 1 / 1500)) * smooth(-300, 900, BY - coast_y(BX)); B = np.where(d <= 0, atedge - 2.0, atedge * (1 - smooth(0, 320, d)) + land * smooth(0, 320, d)); B = np.where(BY - coast_y(BX) < -40, np.minimum(B, -9), B)
    m = len(k); i = (np.arange(m - 1)[:, None] * m + np.arange(m - 1)).ravel(); f = np.vstack([np.c_[i, i + m, i + 1], np.c_[i + 1, i + m, i + m + 1]]); v = np.stack([BX, BY, B], -1).reshape(-1, 3)
    inside = (np.abs(v[f][:, :, :2].mean(1)) < HALF).all(1); f = f[~inside]; v, f, _ = sub(v, f); f = ccw(v, f); sl = np.zeros(len(v)); write_glb(ART / "SM_Backdrop.glb", [dict(mat="M_Terrain", v=v, f=f, uv=v[:, :2] / 4, n=smooth_up(v, f), c=(np.c_[sl + .25, np.clip(v[:, 2] / 160, 0, 1), np.clip((5.5 - v[:, 2]) / 3, 0, 1), sl + 1] * 255).astype(np.uint8))], "SM_Backdrop")
    s = 6000.; write_glb(ART / "SM_Sea.glb", [dict(mat="M_Sea", v=np.array([[-s, -s, 0], [s, -s, 0], [s, s, 0], [-s, s, 0]]), f=np.array([[0, 1, 2], [0, 2, 3]]), uv=np.array([[0, 0], [1, 0], [1, 1], [0, 1.]]) * 600, n=np.tile([[0, 0, 1.]], (4, 1)))], "SM_Sea")
    print(f"meshes {time.time() - t0:.1f}s, {count} road tiles")

    inst, foot = place(net, sf, T, H); races, missions = gameplay(net)
    R = lambda a, n=2: np.round(a, n).tolist()
    E = []
    for e in net["edges"]:
        k = np.unique(np.r_[np.arange(0, len(e["xy"]), 2), len(e["xy"]) - 1]); E.append(dict(a=e["a"], b=e["b"], type=e["type"], lanes=TYPES[e["type"]]["lanes"], laneWidth=TYPES[e["type"]]["lw"], side=TYPES[e["type"]]["side"], speed=TYPES[e["type"]]["speed"], urban=TYPES[e["type"]]["urban"], trimA=round(e["trimA"], 2), trimB=round(e["trimB"], 2), pts=R(np.c_[e["xy"], e["z"], e["camber"]][k], 3)))
    walks = []
    for p in sf["pads"] + sf["parks"]:                    # pedestrian loop on the pavement around each block
        ring = np.asarray(shapely.segmentize(p.buffer(1.7).simplify(.4).exterior, 6).coords); z, r = H(ring)
        if np.isfinite(z).all() and (r >= 2).all(): walks.append(R(np.c_[ring, z]))
    spawn = net["edges"][next(i for i, e in enumerate(net["edges"]) if e["type"] == "avenue")]; DATA.mkdir(parents=True, exist_ok=True)
    w = dict(version=1, half=HALF, nodes=[dict(name=n["name"], p=R([*n["p"], n["z"]], 3), signal=n["signal"], city=n["city"]) for n in net["nodes"]], edges=E, walks=walks, races=races, missions=missions, garage=dict(node=17), seaLevel=0)
    (DATA / "world.json").write_text(json.dumps(w, separators=(",", ":"))); (DATA / "instances.json").write_text(json.dumps(inst, separators=(",", ":")))
    # Minimap, 2048 px, north up.
    S = 2048; q = lambda p: ((p[1] + HALF) * S / 2000, (HALF - p[0]) * S / 2000); hh = T[::-1]; sh = np.clip(.8 - .35 * gx + .25 * gy, .45, 1.15)[::-1]; base = np.where((hh < 0)[..., None], (24, 44, 58), (46, 54, 50)) * sh[..., None]
    im = Image.fromarray(np.clip(base, 0, 255).astype(np.uint8)).resize((S, S), Image.LANCZOS); d = ImageDraw.Draw(im)
    for p in foot: d.polygon([q(c) for c in p.exterior.coords], fill=(66, 74, 74))
    for wd, c in ((5, (20, 24, 26)), (0, None)):
        for e in net["edges"]: d.line([q(p) for p in e["xy"]], fill=c or dict(avenue=(238, 236, 226), street=(206, 206, 198), coast=(244, 196, 96), hill=(240, 150, 84), gravel=(178, 142, 104))[e["type"]], width=int(e["hw"] * 2 * S / 2000 * 1.0) + wd, joint="curve")
    (ROOT / "SourceArt/Textures").mkdir(parents=True, exist_ok=True); im.save(ROOT / "SourceArt/Textures/T_Minimap.png")
    np.savez_compressed(sys.argv[1] if len(sys.argv) > 1 else "/tmp/world_debug.npz", T=T)
    print(f"done {time.time() - t0:.1f}s:", sum(len(v) for v in inst.values()), "instances", {k: len(v) for k, v in inst.items()}, "walks", len(walks))
main()
