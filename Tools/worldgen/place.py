"""Buildings, street furniture, vegetation, races and delivery stops."""
import numpy as np, shapely
from shapely.geometry import Polygon, Point
from shapely.strtree import STRtree
from layout import TYPES, coast_y, fbm, HALF, STEP

# name: footprint width, depth, height (m), district
BUILDINGS = dict(tower_a=(24, 24, 87.5, "core"), tower_b=(28, 21, 66.5, "core"), tower_c=(21, 28, 56, "core"), tower_d=(31.5, 24.5, 45.5, "core"),
                 mid_a=(17.5, 14, 24.5, "mid"), mid_b=(21, 14, 21, "mid"), mid_c=(14, 14, 28, "mid"), mid_d=(28, 17.5, 21, "mid"), mid_e=(17.5, 17.5, 17.5, "mid"),
                 low_a=(10.5, 10.5, 10.5, "low"), low_b=(14, 10.5, 10.5, "low"), low_c=(10.5, 14, 14, "low"), low_d=(21, 14, 7, "low"))

def yaw_of(v): return float(np.degrees(np.arctan2(v[1], v[0])))

def place(net, sf, H, sample, seed=11):
    rng = np.random.default_rng(seed); nodes, edges = net["nodes"], net["edges"]; inst = {}
    def put(n, p, z, yaw=0., s=1.): inst.setdefault(n, []).append([round(float(p[0]), 2), round(float(p[1]), 2), round(float(z), 3), round(yaw % 360, 1), round(float(s), 3)])
    # Buildings: walk each block outline and pack frontages side by side.
    foot = []
    for poly in sf["pads"]:
        ring = poly.buffer(-.6).simplify(1.2)
        if ring.is_empty or ring.geom_type != "Polygon": continue
        ring = shapely.geometry.polygon.orient(ring, 1.0); c = np.asarray(ring.exterior.coords); mine = []; centre = np.array(poly.centroid.coords[0]); dc = np.hypot(centre[0] + 290, centre[1] + 110)
        for a, b in zip(c[:-1], c[1:]):
            L = np.hypot(*(b - a))
            if L < 12: continue
            t = (b - a) / L; nout = np.array([t[1], -t[0]]); q = .4
            while q < L - 10:
                band = "core" if dc < 190 else ("mid" if dc < 370 else "low")
                pick = [n for n, v in BUILDINGS.items() if v[3] == band or (band == "core" and v[3] == "mid") or (band == "mid" and v[3] == "low" and rng.random() < .4) or (band == "low" and n in ("mid_e", "mid_a") and rng.random() < .3)]
                rng.shuffle(pick); done = False
                for n in pick:
                    w, d, h, _ = BUILDINGS[n]
                    if q + w > L - .4: continue
                    m = a + t * (q + w / 2) - nout * (d / 2 + .2); r = np.stack([t * w / 2 - nout * d / 2, t * w / 2 + nout * d / 2, -t * w / 2 + nout * d / 2, -t * w / 2 - nout * d / 2]) + m; P = Polygon(r)
                    if not poly.contains(P) or any(P.buffer(.25).intersects(o) for o in mine): continue
                    zs, _ = sample(np.vstack([r, m])); put(n, m, np.nanmin(zs), yaw_of(nout)); mine.append(P); q += w + rng.choice([.5, .5, 3.0]); done = True; break
                if not done: q += 4
        foot += mine
    tree = STRtree(foot)
    clear = lambda p, r: len(tree.query(Point(p).buffer(r), predicate="intersects")) == 0
    # Street furniture.
    for k, e in enumerate(edges):
        T = TYPES[e["type"]]; L = e["s"][-1]; right = np.stack([-e["t"][:, 1], e["t"][:, 0]], 1)
        at = lambda s, o: (np.array([np.interp(s, e["s"], e["xy"][:, i]) for i in (0, 1)]) + o * np.array([np.interp(s, e["s"], right[:, i]) for i in (0, 1)]), np.array([np.interp(s, e["s"], right[:, i]) for i in (0, 1)]))
        def side_put(n, s, sg, off, face, z_from_road=False):
            p, r = at(s, sg * (e["hw"] + off)); z, reg = sample(p[None])
            if not np.isfinite(z[0]) or reg[0] in (0, 1): return
            put(n, p, z[0], yaw_of(r * -sg) + face)
        if T["urban"]:
            for m, s in enumerate(np.arange(e["trimA"] + 6, L - e["trimB"] - 4, 28 if e["type"] == "avenue" else 34)): side_put("lamp_city", s, 1 if m % 2 else -1, .7, 0)
            for sg in (-1, 1):
                for s in np.arange(e["trimA"] + 13, L - e["trimB"] - 8, 14 if e["type"] == "avenue" else 23): side_put("tree_street", s + rng.uniform(-1, 1), sg, 1.3, rng.uniform(0, 360))
                for s in np.arange(e["trimA"] + 19, L - e["trimB"] - 10, 46): side_put(rng.choice(["bench", "bin", "hydrant", "planter"]), s, sg, 1.0, 0)
        else:
            z_t = lambda p: H[tuple(np.clip(np.round((p + HALF) / STEP).astype(int), 0, H.shape[0] - 1))]
            for sg in (-1, 1):
                last = -99
                for s in np.arange(e["trimA"] + 4, L - e["trimB"] - 4, 4.0):
                    zr = np.interp(s, e["s"], e["z"]); p, r = at(s + 2, sg * (e["hw"] + 13)); drop = zr - z_t(p); kap = np.interp(s, e["s"], e["k"]) * -sg
                    if drop > 3.2 or (kap > 1 / 70 and drop > 1.2): side_put("guardrail", s + 2, sg, 1.05, 0); last = s
                    elif s - last > 24 and int(s / 4) % 8 == 0 and e["type"] != "gravel": side_put("marker_post", s, sg, .8, 0)
            if e["type"] == "coast":
                for m, s in enumerate(np.arange(e["trimA"] + 10, L - e["trimB"] - 10, 60)): side_put("lamp_road", s, 1, 1.0, 0)
            for s in np.arange(30, L - 30, 6.0):         # chevrons on the outside of tight bends
                kk = np.interp(s, e["s"], e["k"])
                if abs(kk) > 1 / 42 and int(s / 6) % 3 == 0: side_put("chevron", s, -np.sign(kk), 1.35, 0)
    # Signals: one post per inbound arm, right-hand kerb, facing the driver.
    for i, n in enumerate(nodes):
        if not n["signal"]: continue
        for m, (k, end) in enumerate(n["arms"]):
            e = edges[k]; s = e["s"][-1] - e["trimB"] if end else e["trimA"]; q = int(np.interp(s, e["s"], np.arange(len(e["s"])))); t = e["t"][q] * (1 if end else -1); r = np.array([-t[1], t[0]])
            c = e["xy"][q]; p = c + r * (e["hw"] + .75) - t * .4; z, reg = sample(p[None])
            z0 = z[0] if np.isfinite(z[0]) else n["z"] + .15; put("signal", p, z0, yaw_of(-t)); inst["signal"][-1] += [i, m]
    # Courtyards behind the frontages.
    for pk in sf["pads"]:
        y = pk.buffer(-20)
        if y.is_empty: continue
        x0, y0, x1, y1 = y.bounds
        for p in rng.uniform((x0, y0), (x1, y1), (int(y.area / 55), 2)):
            if y.contains(Point(p)) and clear(p, 2.5): z, _ = sample(p[None]); put(rng.choice(["tree_oak", "tree_street", "bush", "bench"], p=[.30, .28, .36, .06]), p, z[0], rng.uniform(0, 360), rng.uniform(.75, 1.1))
    # Park and countryside.
    for pk in sf["parks"]:
        x0, y0, x1, y1 = pk.bounds
        for p in rng.uniform((x0, y0), (x1, y1), (520, 2)):
            if pk.buffer(-5).contains(Point(p)): z, _ = sample(p[None]); put(rng.choice(["tree_oak", "tree_oak", "bush", "tree_street", "planter"], p=[.38, .2, .3, .1, .02]), p, z[0], rng.uniform(0, 360), rng.uniform(.75, 1.2))
    P = rng.uniform(-990, 990, (110000, 2)); _, _, over, j = sf["field"].query(P, 8); gx, gy = np.gradient(H, STEP); ij = np.clip(np.round((P + HALF) / STEP).astype(int), 0, H.shape[0] - 1); fu = (P + HALF) / STEP; i0 = np.clip(fu.astype(int), 0, H.shape[0] - 2); a, b = (fu - i0).T; i, k_ = i0.T; z = np.where(a + b <= 1, H[i, k_] + a * (H[i + 1, k_] - H[i, k_]) + b * (H[i, k_ + 1] - H[i, k_]), H[i + 1, k_ + 1] + (1 - a) * (H[i, k_ + 1] - H[i + 1, k_ + 1]) + (1 - b) * (H[i + 1, k_] - H[i + 1, k_ + 1])); sl = np.hypot(gx, gy)[ij[:, 0], ij[:, 1]]
    _, reg = sample(P); den = np.clip(.42 + .42 * fbm(P[:, 0], P[:, 1], 9, 3, 1 / 160), 0.03, 1); ok = (reg < 0) & (over > 7) & (z > 3.2) & (sl < .75) & (rng.random(len(P)) < den * .46)
    dry = P[:, 1] - np.array([coast_y(x) for x in P[:, 0]]) < 95
    for p, zz, s, c in zip(P[ok], z[ok], sl[ok], dry[ok]):
        if c: n = rng.choice(["tree_palm", "bush", "rock"], p=[.4, .45, .15])
        elif zz > 62 or s > .5: n = rng.choice(["tree_pine", "rock", "bush"], p=[.62, .2, .18])
        else: n = rng.choice(["tree_oak", "tree_pine", "bush", "rock"], p=[.42, .2, .34, .04])
        put(n, p, zz - .12, rng.uniform(0, 360), rng.uniform(.75, 1.35))
    lx = 905; put("lighthouse", (lx, coast_y(lx) + 60), H[int((lx + HALF) / STEP), int((coast_y(lx) + 60 + HALF) / STEP)] - .4)
    return inst, foot

def gameplay(net):
    ix = {n["name"]: i for i, n in enumerate(net["nodes"])}; g = lambda i, j: ix[f"grid_{i}_{j}"]
    col = lambda i, a, b: [g(i, j) for j in (range(a, b + 1) if a < b else range(a, b - 1, -1))]; row = lambda j, a, b: [g(i, j) for i in (range(a, b + 1) if a < b else range(a, b - 1, -1))]
    races = [
        dict(id="grid_circuit", name="Grid Circuit", kind="circuit", laps=3, reward=6000, rivals=7, nodes=col(3, 0, 4) + row(4, 3, 5)[1:] + col(5, 4, 0)[1:] + row(0, 5, 3)[1:]),
        dict(id="harbour_dash", name="Harbour Dash", kind="sprint", laps=1, reward=4500, rivals=7, nodes=[g(0, 0), g(0, 1), ix["south_quay"], ix["coast_gate"], ix["cove"], ix["quarry_turn"], ix["north_cape"]]),
        dict(id="summit_run", name="Summit Run", kind="sprint", laps=1, reward=7500, rivals=5, nodes=[g(5, 6), ix["mill"], ix["summit"], ix["saddle"], ix["north_cape"]]),
        dict(id="quarry_cut", name="Quarry Cut", kind="sprint", laps=1, reward=5500, rivals=5, nodes=[ix["mill"], ix["orchard"], ix["quarry_turn"], ix["cove"], g(6, 2)]),
        dict(id="grand_loop", name="Grand Loop", kind="circuit", laps=1, reward=14000, rivals=7, nodes=[ix["coast_gate"], ix["cove"], ix["quarry_turn"], ix["north_cape"], ix["saddle"], ix["summit"], ix["mill"], ix["terrace"], g(0, 5), g(0, 4), g(0, 3), g(0, 2), g(0, 1), ix["south_quay"], ix["coast_gate"]]),
        dict(id="tt_old_town", name="Old Town Lap", kind="timetrial", laps=1, reward=3000, rivals=0, nodes=col(1, 0, 4) + [g(2, 4), g(3, 4)] + col(3, 4, 0)[1:] + [g(2, 0), g(1, 0)]),
        dict(id="tt_hairpins", name="Hairpin Trial", kind="timetrial", laps=1, reward=4000, rivals=0, nodes=[ix["orchard"], ix["saddle"], ix["summit"], ix["mill"]]),
        dict(id="tt_coast", name="Coast Trial", kind="timetrial", laps=1, reward=3500, rivals=0, nodes=[ix["north_cape"], ix["quarry_turn"], ix["cove"], ix["coast_gate"]])]
    m = lambda id, name, frm, to, cargo, limit, pay, frag: dict(id=id, name=name, **{"from": frm, "to": to}, cargo=cargo, timeLimit=limit, pay=pay, fragility=frag)
    missions = [m("bread", "Morning Bread", g(2, 1), g(6, 5), "Bakery crates", 110, 900, .2), m("vinyl", "Rare Pressings", g(1, 4), ix["cove"], "Vinyl records", 130, 1500, .6), m("parts", "Parts Run", g(6, 0), ix["mill"], "Gearbox", 170, 1800, .1),
                m("survey", "Summit Survey", g(3, 6), ix["summit"], "Survey drone", 190, 2600, .8), m("catch", "Fresh Catch", ix["north_cape"], g(3, 3), "Fish on ice", 160, 2200, .3), m("glass", "Handle With Care", g(5, 1), ix["terrace"], "Stained glass", 200, 3200, 1.0),
                m("post", "Island Post", ix["orchard"], g(0, 0), "Mail sacks", 180, 1900, .1), m("quarry", "Core Samples", ix["quarry_turn"], g(4, 5), "Rock cores", 190, 2100, .3)]
    return races, missions
