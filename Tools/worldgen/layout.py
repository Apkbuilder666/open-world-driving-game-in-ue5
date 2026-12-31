"""Road network, heights and terrain for the 2 x 2 km island. Unreal axes, metres: X north, Y east, Z up."""
import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d
from scipy.spatial import cKDTree

HALF = 1000.0
N = 512                                   # terrain cells per side
STEP = 2 * HALF / N
#             lanes/dir, lane width, shoulder/sidewalk, speed m/s, max grade, urban
TYPES = dict(avenue=dict(lanes=2, lw=3.4, side=4.0, speed=15.3, grade=.05, urban=True),
             street=dict(lanes=1, lw=3.6, side=3.5, speed=12.5, grade=.06, urban=True),
             coast=dict(lanes=1, lw=3.8, side=1.5, speed=22.2, grade=.07, urban=False),
             hill=dict(lanes=1, lw=3.7, side=1.5, speed=18.0, grade=.10, urban=False),
             gravel=dict(lanes=1, lw=3.3, side=1.2, speed=13.9, grade=.10, urban=False))
def hw(t): return TYPES[t]["lanes"] * TYPES[t]["lw"]

def smooth(a, b, v):
    t = np.clip((v - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

def fbm(x, y, seed, octaves=5, base=1 / 260):
    rng = np.random.default_rng(seed); out = 0; amp = 1; f = base
    for _ in range(octaves):
        for _ in range(3):
            a = rng.uniform(0, 2 * np.pi); p = rng.uniform(0, 2 * np.pi)
            out = out + amp / 3 * np.sin((x * np.cos(a) + y * np.sin(a)) * f * 2 * np.pi + p + 1.3 * np.sin((x * np.sin(a) - y * np.cos(a)) * f * 4 + p))
        amp *= .5; f *= 2.03
    return out

def coast_y(x): return -705 + 48 * np.sin(x / 230 + .6) + 26 * np.sin(x / 97 + 1.0)

def base_height(x, y):
    d = y - coast_y(x)
    city = smooth(-1000, -900, x) * (1 - smooth(30, 190, x)) * smooth(-640, -560, y) * (1 - smooth(370, 520, y))
    g = lambda cx, cy, sx, sy, h: h * np.exp(-((x - cx) / sx) ** 2 - ((y - cy) / sy) ** 2)
    hills = g(610, 470, 250, 270, 128) + g(840, 60, 170, 210, 66) + g(300, 860, 260, 190, 60) + g(690, -370, 190, 130, 42) + g(-560, 900, 300, 170, 46)
    land = 9 + 2.2 * np.sin(x / 310) + 1.8 * np.sin(y / 240 + 1) + (1 - city) * (7 + hills * (1 + .10 * fbm(x, y, 5, 3, 1 / 190)) + 5 * fbm(x, y, 3))
    shore = 14 + 24 * smooth(420, 700, x) * (1 - smooth(850, 990, x))          # taller cliffs to the north
    inland = smooth(8, 62, d)
    beach = np.where(d < 8, -7 + 8.6 * smooth(-70, 8, d), 1.6)
    return beach * (1 - inland) + np.maximum(land, 1.6 + inland * shore * .55) * inland

def catmull(pts, step=1.5, sigma=5.0):
    """Smooth curve through control points, resampled evenly; ends stay exactly on the nodes."""
    p = np.asarray(pts, float)
    if len(p) == 2:
        n = max(8, int(np.hypot(*(p[1] - p[0])) / step)); d = np.linspace(0, 1, n + 1)[:, None]; return p[0] * (1 - d) + p[1] * d
    q = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]]); out = []
    for i in range(1, len(q) - 2):
        a, b, c, d = q[i - 1:i + 3]; t0 = 0; t1 = t0 + np.linalg.norm(b - a) ** .5; t2 = t1 + np.linalg.norm(c - b) ** .5; t3 = t2 + np.linalg.norm(d - c) ** .5
        for t in np.linspace(t1, t2, 40, endpoint=False):
            A1 = (t1 - t) / (t1 - t0) * a + (t - t0) / (t1 - t0) * b; A2 = (t2 - t) / (t2 - t1) * b + (t - t1) / (t2 - t1) * c; A3 = (t3 - t) / (t3 - t2) * c + (t - t2) / (t3 - t2) * d
            B1 = (t2 - t) / (t2 - t0) * A1 + (t - t0) / (t2 - t0) * A2; B2 = (t3 - t) / (t3 - t1) * A2 + (t - t1) / (t3 - t1) * A3
            out.append((t2 - t) / (t2 - t1) * B1 + (t - t1) / (t2 - t1) * B2)
    out = resample(np.vstack([out, p[-1]]), step)
    k = int(sigma / step * 4) + 1                       # smooth with point-reflected padding, which pins both ends
    ext = np.vstack([2 * out[0] - out[k:0:-1], out, 2 * out[-1] - out[-2:-k - 2:-1]])
    sm = gaussian_filter1d(ext, sigma / step, axis=0)[k:-k]; sm[0], sm[-1] = p[0], p[-1]
    return resample(sm, step)

def resample(p, step):
    s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(p[:, :2], axis=0), axis=1))]; n = max(4, int(round(s[-1] / step))); t = np.linspace(0, s[-1], n + 1)
    return np.stack([np.interp(t, s, p[:, k]) for k in range(p.shape[1])], 1)

def build_network():
    warp = lambda x, y: (x + 16 * np.sin(y / 170), y + 18 * np.sin(x / 210))
    xs = [-800, -680, -545, -410, -280, -150, -40]; ys = [-520, -390, -255, -120, 20, 160, 300]
    nodes, edges, gid = [], [], {}
    for i, x in enumerate(xs):
        for j, y in enumerate(ys):
            if (i, j) == (1, 5): continue               # two-by-two block left open as the city park
            gid[i, j] = len(nodes); nodes.append(dict(p=warp(x, y), name=f"grid_{i}_{j}", city=True))
    def link(a, b, t, mid=()): edges.append(dict(a=a, b=b, type=t, ctrl=list(mid)))
    for (i, j), a in gid.items():
        for di, dj in ((1, 0), (0, 1)):
            b = gid.get((i + di, j + dj))
            if b is None: continue
            x0, y0, x1, y1 = xs[i], ys[j], xs[i + di], ys[j + dj]
            avenue = (di == 1 and j in (2, 4)) or (dj == 1 and i in (3, 5))
            link(a, b, "avenue" if avenue else "street", [warp(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t) for t in (.33, .67)])
    def node(name, x, y): nodes.append(dict(p=(x, y), name=name, city=False)); return len(nodes) - 1
    cst = lambda x, off=58: (x, float(coast_y(x)) + off)
    C0 = node("coast_gate", -405, coast_y(-405) + 72); J1 = node("cove", *cst(235)); J2 = node("quarry_turn", *cst(520, 62)); C2 = node("north_cape", 850, -330)
    H1 = node("saddle", 640, 70); H2 = node("summit", 560, 500); E1 = node("mill", 70, 640); G1 = node("orchard", 250, 90); S0 = node("south_quay", -900, -395); E2 = node("terrace", -620, 640)
    link(gid[3, 0], C0, "street")
    link(C0, J1, "coast", [cst(x) for x in (-330, -230, -120, -10, 110)])
    link(J1, J2, "coast", [cst(x) for x in (320, 420)])
    link(J2, C2, "coast", [cst(x, 66) for x in (610, 700, 780)] + [(850, -575), (890, -480), (885, -400)])
    link(C2, H1, "hill", [(800, -265), (760, -190), (830, -110), (900, -40), (850, 40), (740, 25)])
    link(H1, H2, "hill", [(590, 130), (520, 175), (470, 235), (505, 285), (590, 280), (680, 285), (715, 335), (670, 385), (590, 390), (540, 430)])
    link(H2, E1, "hill", [(580, 570), (560, 650), (480, 670), (420, 610), (370, 560), (300, 590), (280, 660), (210, 700), (130, 690)])
    link(E1, gid[5, 6], "coast", [(10, 560), (-50, 470), (-130, 400)])
    link(E1, E2, "coast", [(0, 730), (-110, 790), (-240, 770), (-360, 700), (-480, 690)])
    link(E2, gid[2, 6], "street", [(-600, 560), (-560, 450), (-545, 380)])
    link(E2, gid[0, 5], "coast", [(-740, 620), (-850, 540), (-900, 420), (-900, 290), (-862, 210)])
    link(gid[0, 1], S0, "street", [(-850, -388)])
    link(S0, C0, "coast", [(-920, -470), (-880, -560), (-790, -610), (-680, -625), (-560, -612), (-470, -622)])
    link(J1, gid[6, 2], "coast", [(226, -548), (185, -470), (110, -385), (30, -330)])
    link(gid[6, 4], G1, "coast", [(30, 45), (130, 60)])
    link(G1, H1, "hill", [(340, 100), (420, 60), (500, 10), (570, 20)])
    link(J2, G1, "gravel", [(490, -560), (440, -480), (460, -390), (400, -300), (410, -200), (340, -110), (330, -20), (280, 40)])
    link(G1, E1, "gravel", [(270, 170), (230, 260), (270, 350), (200, 440), (110, 520)])
    return nodes, edges

def profile(e, nodes, blur):
    """Vertical alignment: follow the land, stay inside the grade limit, level off at both junctions."""
    p = e["xy"]; s = e["s"]; g = TYPES[e["type"]]["grade"]; L = s[-1]
    za, zb = nodes[e["a"]]["z"], nodes[e["b"]]["z"]; flat = 20.0
    u = np.clip((s - flat) / (L - 2 * flat), 0, 1); ds = s[1] - s[0]
    z = np.maximum(blur(p), 4.5)
    z = gaussian_filter1d(z, 28 / ds)
    lo = np.maximum(za - g * np.maximum(s - flat, 0), zb - g * np.maximum(L - flat - s, 0)); hi = np.minimum(za + g * np.maximum(s - flat, 0), zb + g * np.maximum(L - flat - s, 0))
    if (lo > hi + 1e-6).any(): raise SystemExit(f"grade limit impossible on edge {nodes[e['a']]['name']}-{nodes[e['b']]['name']}: {abs(za - zb) / (L - 2 * flat):.3f}")
    z = np.clip(z, lo, hi)
    for _ in range(60):
        for i in range(1, len(z)): z[i] = min(max(z[i], z[i - 1] - g * ds), z[i - 1] + g * ds)
        for i in range(len(z) - 2, -1, -1): z[i] = min(max(z[i], z[i + 1] - g * ds), z[i + 1] + g * ds)
        z = np.clip(gaussian_filter1d(z, 7 / ds, mode="nearest"), lo, hi)
    z[s <= flat] = za; z[s >= L - flat] = zb
    k = int(6 / ds); zz = np.convolve(np.pad(z, k, mode="edge"), np.ones(2 * k + 1) / (2 * k + 1), "valid"); zz[s <= flat - 7] = za; zz[s >= L - flat + 7] = zb
    return zz

def build():
    nodes, edges = build_network()
    ax = np.linspace(-HALF, HALF, N + 1); X, Y = np.meshgrid(ax, ax, indexing="ij"); H0 = base_height(X, Y)
    HB = gaussian_filter(H0, 34 / STEP)
    def grid(F):
        def f(p):
            q = np.clip((np.asarray(p)[:, :2] + HALF) / STEP, 0, N - 1e-6); i = q.astype(int); t = q - i; a, b = i[:, 0], i[:, 1]; u, v = t[:, 0], t[:, 1]
            return F[a, b] * (1 - u) * (1 - v) + F[a + 1, b] * u * (1 - v) + F[a, b + 1] * (1 - u) * v + F[a + 1, b + 1] * u * v
        return f
    blur = grid(HB)
    for n in nodes: n["z"] = float(max(blur([n["p"]])[0], 5.0)); n["arms"] = []
    for e in edges:
        e["xy"] = catmull([nodes[e["a"]]["p"], *e["ctrl"], nodes[e["b"]]["p"]]); e["s"] = np.r_[0, np.cumsum(np.linalg.norm(np.diff(e["xy"], axis=0), axis=1))]
    # Relax junction heights until each edge can climb between its ends at 80% of the allowed grade.
    for _ in range(400):
        worst = 0
        for e in edges:
            a, b = nodes[e["a"]], nodes[e["b"]]; lim = .8 * TYPES[e["type"]]["grade"] * (e["s"][-1] - 40); dz = b["z"] - a["z"]
            if abs(dz) > lim: c = (abs(dz) - lim) * .5 * np.sign(dz); a["z"] += c; b["z"] -= c; worst = max(worst, abs(c))
        if worst < 1e-4: break
    for k, e in enumerate(edges):
        e["z"] = profile(e, nodes, blur); t = np.gradient(e["xy"], axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; e["t"] = t
        ds = e["s"][1]; th = np.unwrap(np.arctan2(t[:, 1], t[:, 0])); kap = gaussian_filter1d(np.gradient(th, ds), 6 / ds, mode="nearest"); e["k"] = kap
        ty = TYPES[e["type"]]; e["hw"] = hw(e["type"]); L = e["s"][-1]
        near = smooth(18, 42, np.minimum(e["s"], L - e["s"]))
        e["camber"] = np.zeros_like(kap) if ty["urban"] else np.clip(ty["speed"] ** 2 * kap / 9.81 * .35, -.06, .06) * near
        e["crown"] = (.015 if ty["urban"] else .008) * near
        nodes[e["a"]]["arms"].append((k, 0)); nodes[e["b"]]["arms"].append((k, 1))
    # Trim: distance from node centre to the stop line on each arm.
    for n in nodes:
        dirs = []
        for k, end in n["arms"]:
            e = edges[k]; i = min(8, len(e["xy"]) - 1); v = e["xy"][i] - e["xy"][0] if end == 0 else e["xy"][-1 - i] - e["xy"][-1]; dirs.append(np.arctan2(v[1], v[0]))
        n["dirs"] = dirs
        for m, (k, end) in enumerate(n["arms"]):
            trim = 9.0
            for q, (k2, _) in enumerate(n["arms"]):
                if q == m: continue
                th = abs((dirs[m] - dirs[q] + np.pi) % (2 * np.pi) - np.pi)
                if th < 2.7: trim = max(trim, (edges[k2]["hw"] + edges[k]["hw"] * np.cos(th)) / np.sin(th) + 5.0)
            edges[k]["trimB" if end else "trimA"] = float(min(trim, 26))
        n["signal"] = bool(n["city"] and len(n["arms"]) >= 3 and any(edges[k]["type"] == "avenue" for k, _ in n["arms"]))
    return dict(nodes=nodes, edges=edges, ax=ax, X=X, Y=Y, H0=H0)

class RoadField:
    """Height of the road surface at any point near a road, shared by the road mesh, markings, props and terrain."""
    def __init__(self, edges):
        P, self.e, self.i = [], [], []
        for k, e in enumerate(edges): P.append(e["xy"]); self.e += [k] * len(e["xy"]); self.i += range(len(e["xy"]))
        self.edges = edges; self.P = np.vstack(P); self.e = np.array(self.e); self.i = np.array(self.i); self.tree = cKDTree(self.P)
        col = lambda key: np.concatenate([np.broadcast_to(e[key], len(e["xy"])) if np.ndim(e[key]) == 0 else e[key] for e in edges])
        self.T = np.vstack([e["t"] for e in edges]); self.Z = col("z"); self.C = col("camber"); self.K = col("crown"); self.W = col("hw"); self.S = np.concatenate([np.full(len(e["xy"]), TYPES[e["type"]]["side"]) for e in edges])
        self.G = np.concatenate([np.gradient(e["z"], e["s"]) for e in edges])
    def query(self, p, k=6):
        """Returns surface z (camber held beyond the edge), lateral offset, overhang beyond the road edge, sample index."""
        p = np.asarray(p, float)[:, :2]; d, idx = self.tree.query(p, k=k); v = p[:, None] - self.P[idx]; T = self.T[idx]
        along = (v * T).sum(-1); lat = T[..., 0] * v[..., 1] - T[..., 1] * v[..., 0]
        over = d - self.W[idx]; m = over.argmin(1); r = np.arange(len(p)); j = idx[r, m]
        la = lat[r, m]; w = self.W[j]; cl = np.clip(la, -w, w); al = np.clip(along[r, m], -1.0, 1.0)
        z = self.Z[j] + self.G[j] * al - self.C[j] * cl - self.K[j] * np.abs(cl)
        return z, la, d[r, m] - w, j

def terrain(net, field, pad_z=None):
    X, Y, H = net["X"], net["Y"], net["H0"].copy(); pts = np.stack([X.ravel(), Y.ravel()], 1)
    z, _, over, j = field.query(pts, 8); z = z.reshape(X.shape); out = (over - field.S[j]).reshape(X.shape)
    w = smooth(4.5, 48, out); fixed = out < 4.5; T = np.where(fixed, z - .5, 0); R = z * (1 - w) + H * w
    R = np.where(fixed, T, R)
    if pad_z is not None: m = np.isfinite(pad_z); fixed |= m; R = np.where(m, pad_z - .5, R)
    for _ in range(24):                                   # relax the ground between close roads; road beds stay put
        A = R.copy(); A[1:-1, 1:-1] = .25 * (R[2:, 1:-1] + R[:-2, 1:-1] + R[1:-1, 2:] + R[1:-1, :-2]); m = ~fixed & (out < 60); R = np.where(m, A, R)
    return R
