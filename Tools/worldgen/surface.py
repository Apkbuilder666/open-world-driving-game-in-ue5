"""Roads, kerbs, pavements, verges and block pads as ONE Delaunay sheet split by region, so junctions cannot leave holes."""
import numpy as np, shapely
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union, polygonize
from scipy.spatial import Delaunay, cKDTree
from scipy.interpolate import LinearNDInterpolator
from layout import TYPES, RoadField

REGIONS = ["road", "gravel_road", "kerb", "sidewalk", "pad", "park", "verge", "bank"]
KERB = .15

def polys(g): return [p for p in (g.geoms if hasattr(g, "geoms") else [g]) if isinstance(p, Polygon) and p.area > .05]

def build_surface(net):
    nodes, edges = net["nodes"], net["edges"]; field = RoadField(edges); line = [LineString(e["xy"]) for e in edges]
    urban = [k for k, e in enumerate(edges) if TYPES[e["type"]]["urban"]]; rural = [k for k in range(len(edges)) if k not in urban]
    buf = lambda ks, extra=0, r=0: unary_union([line[k].buffer(edges[k]["hw"] + extra(k) + r if callable(extra) else edges[k]["hw"] + extra + r, quad_segs=6) for k in ks])
    side = lambda k: TYPES[edges[k]["type"]]["side"]
    allk = range(len(edges))
    way = buf(allk).buffer(5.5, quad_segs=6).buffer(-5.5, quad_segs=6).simplify(.03)
    grav = buf([k for k in rural if edges[k]["type"] == "gravel"]).difference(buf([k for k in allk if edges[k]["type"] != "gravel"], 5)).intersection(way)
    faces = [f for f in polygonize(unary_union([line[k] for k in urban])) if f.area < 120000]
    walk = buf(urban, side).simplify(.03); pads, parks = [], []
    for f in faces:
        for p in polys(f.difference(walk).difference(way).buffer(-.02)):
            if p.area > 60: (parks if p.area > 30000 else pads).append(p)
    pad_u, park_u = unary_union(pads), unary_union(parks)
    kerb = way.buffer(.28).difference(way).intersection(walk)
    verge = buf(rural, side).difference(way).difference(walk).simplify(.03); core = unary_union([way, walk, verge, pad_u.buffer(.03), park_u.buffer(.03)])
    reg = dict(road=way.difference(grav), gravel_road=grav, kerb=kerb, sidewalk=walk.difference(way).difference(kerb), pad=pad_u.buffer(.03), park=park_u.buffer(.03), verge=verge)
    reg["bank"] = core.buffer(4.0).difference(core)

    # Points: region outlines first, then interior rows that carry camber and crown.
    B = []
    for g in reg.values():
        for p in polys(g):
            for ring in [p.exterior, *p.interiors]: B.append(np.asarray(shapely.segmentize(ring, 2.2).coords)[:-1])
    B = np.vstack(B); I = []
    for e in edges:
        t = e["xy"][::2]; r = np.stack([-e["t"][::2, 1], e["t"][::2, 0]], 1)
        for f in (-.98, -.72, -.36, 0, .36, .72, .98): I.append(t + r * f * e["hw"])
    g = np.stack(np.meshgrid(np.arange(-1000, 1000, 7.), np.arange(-1000, 1000, 7.), indexing="ij"), -1).reshape(-1, 2) + .37
    for u in (reg["pad"], reg["park"]): shapely.prepare(u); I.append(g[shapely.contains_xy(u, g)])
    I = np.vstack(I)
    def thin(P, r):
        q = np.round(P / r).astype(np.int64); _, i = np.unique(q, axis=0, return_index=True); return P[np.sort(i)]
    B = thin(B, .06); d, _ = cKDTree(B).query(I); I = I[d > .5]; P = np.vstack([B, thin(I, .4)])
    P = P[(np.abs(P) < 1000).all(1)]
    tri = Delaunay(P); F = tri.simplices; C = P[F].mean(1); u, w = P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]; area = np.abs(u[:, 0] * w[:, 1] - u[:, 1] * w[:, 0]) * .5
    lab = np.full(len(F), -1)
    for k in range(len(REGIONS) - 1, -1, -1):
        u = reg[REGIONS[k]]; shapely.prepare(u); lab[shapely.contains_xy(u, C)] = k
    # Slivers on a shared outline can fall between regions; give them to a labelled neighbour.
    for _ in range(4):
        near = tri.neighbors; hole = np.where((lab < 0) & (area < .6))[0]
        for t in hole:
            nb = [lab[q] for q in near[t] if q >= 0 and lab[q] >= 0]
            if len(nb) >= 2: lab[t] = max(set(nb), key=nb.count)

    zr, lat, over, j = field.query(P, 8); sd = field.S[j]; urb = np.array([TYPES[e["type"]]["urban"] for e in edges])[field.e[j]]
    O = np.maximum(over, 0); Z = np.zeros((len(REGIONS), len(P)))
    Z[0] = Z[1] = zr; Z[2] = Z[3] = zr + KERB; Z[6] = zr - .05 * O
    Z[7] = np.where(urb, zr + KERB, zr - .05 * sd) - .35 * np.maximum(over - sd, 0)
    edge_pts = np.unique(F[(lab == 2) | (lab == 3)]); inter = LinearNDInterpolator(P[edge_pts], zr[edge_pts] + KERB)
    for k in (4, 5):
        z = inter(P); bad = ~np.isfinite(z); z[bad] = zr[bad] + KERB; on = np.isin(np.arange(len(P)), edge_pts); Z[k] = np.where(on, zr + KERB, z)

    # Split by region, then wall every seam where two regions disagree in height (kerb faces and the like).
    walls = []; E = {}
    for a, b in ((0, 1), (1, 2), (2, 0)):
        opp = {0: 2, 1: 0, 2: 1}[a]; nb = tri.neighbors[:, opp]; m = (nb >= 0) & (np.arange(len(F)) < nb); m &= (lab >= 0) & (np.where(nb >= 0, lab[nb], -1) >= 0) & (lab != np.where(nb >= 0, lab[nb], -1))
        t = np.where(m)[0]; p, q = F[t, a], F[t, b]; la, lb = lab[t], lab[nb[t]]
        gap = np.maximum(np.abs(Z[la, p] - Z[lb, p]), np.abs(Z[la, q] - Z[lb, q])) > .002; walls.append(np.stack([p[gap], q[gap], la[gap], lb[gap]], 1))
    return dict(P=P, F=F, lab=lab, Z=Z, walls=np.vstack(walls), field=field, lat=lat, over=over, j=j, tri=tri, reg=reg, pads=pads, parks=parks, faces=faces, way=way, walk=walk)

def height_sampler(sf):
    """Exact height of the triangulated sheet (what a wheel touches), by barycentric lookup."""
    T = sf["tri"].transform; F, lab, Z = sf["F"], sf["lab"], sf["Z"]
    def f(p):
        p = np.asarray(p, float); s = sf["tri"].find_simplex(p); ok = (s >= 0); r = np.full(len(p), np.nan); k = np.where(ok, lab[s], -1); ok &= k >= 0
        t = s[ok]; b = np.einsum("nij,nj->ni", T[t, :2], p[ok] - T[t, 2]); w = np.c_[b, 1 - b.sum(1)]; r[ok] = (Z[k[ok][:, None], F[t]] * w).sum(1); return r, k
    return f

def markings(net, sf):
    """Thin paint strips that sit 12 mm above the sheet and follow it exactly."""
    H = height_sampler(sf); V, F, n = [], [], 0
    def quad_strip(L, R):
        nonlocal n
        zl, _ = H(L); zr_, _ = H(R); ok = np.isfinite(zl) & np.isfinite(zr_)
        if ok.sum() < 2 or not ok.all(): return
        v = np.empty((2 * len(L), 3)); v[0::2] = np.c_[L, zl + .012]; v[1::2] = np.c_[R, zr_ + .012]; i = np.arange(len(L) - 1) * 2 + n
        V.append(v); F.append(np.vstack([np.c_[i, i + 2, i + 1], np.c_[i + 1, i + 2, i + 3]])); n += len(v)
    for e in net["edges"]:
        if e["type"] == "gravel": continue
        s, L = e["s"], e["s"][-1]; right = np.stack([-e["t"][:, 1], e["t"][:, 0]], 1); lw = TYPES[e["type"]]["lw"]; lanes = TYPES[e["type"]]["lanes"]
        def strip(o, w, s0, s1):
            m = max(2, int((s1 - s0) / 1.0) + 1); q = np.linspace(s0, s1, m); c = np.stack([np.interp(q, s, e["xy"][:, k]) for k in (0, 1)], 1); r = np.stack([np.interp(q, s, right[:, k]) for k in (0, 1)], 1)
            quad_strip(c + r * (o - w / 2), c + r * (o + w / 2))
        a, b = e["trimA"], L - e["trimB"]
        if b - a < 6: continue
        curvy = np.abs(e["k"])
        if lanes == 2:
            for o in (-.16, .16): strip(o, .12, a, b)
            for sg in (-1, 1):
                for q in np.arange(a + 2, b - 3, 9): strip(sg * lw, .12, q, q + 3)
        else:
            q = a
            while q < b - 3:
                tight = np.interp(q, s, curvy) > 1 / 75
                if tight: strip(-.13, .11, q, min(q + 6, b)); strip(.13, .11, q, min(q + 6, b)); q += 6
                else: strip(0, .12, q, q + 3); q += 9
        for sg in (-1, 1):
            if TYPES[e["type"]]["urban"]: continue
            for q in np.arange(a, b - .5, 40): strip(sg * (e["hw"] - .22), .13, q, min(q + 40, b))
        for end, st in ((0, a), (1, b)):                 # stop line and zebra on signalled arms
            nd = net["nodes"][e["b"] if end else e["a"]]
            if len(nd["arms"]) < 3: continue
            o0, o1 = (0.2, e["hw"] - .15) if end else (-e["hw"] + .15, -0.2)
            c = np.array([np.interp(st, s, e["xy"][:, k]) for k in (0, 1)]); r = np.array([np.interp(st, s, right[:, k]) for k in (0, 1)]); t = np.array([r[1], -r[0]])
            q = np.linspace(o0, o1, 8)[:, None]; quad_strip(c + r * q - t * .2, c + r * q + t * .2)
            if nd["signal"]:
                back = -1 if end else 1; c2 = c - t * back * 2.6
                for o in np.arange(-e["hw"] + .5, e["hw"] - .5, 1.0):
                    q = np.linspace(-1.4, 1.4, 4)[:, None]; quad_strip(c2 + r * o + t * q, c2 + r * (o + .5) + t * q)
    return np.vstack(V), np.vstack(F)

def rumble(net, sf):
    """Red and white kerbs on the inside and exit of tight hill corners."""
    V, F, C, n = [], [], [], 0; f = sf["field"]
    for e in net["edges"]:
        if e["type"] not in ("hill", "coast"): continue
        m = np.abs(e["k"]) > 1 / 60; m[:20] = m[-20:] = False; idx = np.where(m)[0]
        if len(idx) < 6: continue
        for run in np.split(idx, np.where(np.diff(idx) > 1)[0] + 1):
            if len(run) < 8: continue
            r = np.stack([-e["t"][run, 1], e["t"][run, 0]], 1); sg = np.sign(e["k"][run].mean()); zc = e["z"][run] - (e["camber"][run] * sg + e["crown"][run]) * e["hw"]
            for q in range(len(run) - 1):
                w = np.array([e["hw"] - .15, e["hw"] + .25, e["hw"] + .75, e["hw"] + .8]); h = np.array([.004, .045, .05, -.25])
                for o in range(3):
                    a = [np.r_[e["xy"][run[q + d]] + r[q + d] * sg * w[o + u], zc[q + d] + h[o + u]] for d, u in ((0, 0), (1, 0), (0, 1), (1, 1))]
                    V += a; col = (205, 40, 34, 255) if (run[q] // 1) % 2 else (235, 235, 230, 255); C += [col] * 4; F += [[n, n + 1, n + 2], [n + 2, n + 1, n + 3]]; n += 4
    return np.array(V), np.array(F), np.array(C, np.uint8)
