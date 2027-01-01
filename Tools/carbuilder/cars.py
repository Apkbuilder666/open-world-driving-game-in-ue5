"""Parametric car bodies. All shapes and names are original to this game."""
import json, pathlib, sys, numpy as np, shapely
from scipy.interpolate import PchipInterpolator, make_interp_spline
sys.path[:0] = [str(pathlib.Path(__file__).parent), str(pathlib.Path(__file__).resolve().parents[1] / "worldgen")]
from meshkit import *
ROOT = pathlib.Path(__file__).resolve().parents[2]

# Side profile as fractions: x along the car (0 nose, 1 tail); z as a fraction of overall height.
# hood/deck: top of lower body; cab: windscreen base, roof front, roof rear, rear glass base.
BASE = dict(top=[(0, .43), (.05, .50), (.16, .565), (.30, .615), (.42, .645), (.72, .665), (.88, .665), (.96, .645), (1, .60)], bot=[(0, .17), (.08, .125), (.5, .115), (.9, .13), (1, .24)],
            wid=[(0, .80), (.05, .885), (.14, .955), (.25, .985), (.45, .965), (.62, .975), (.78, 1.0), (.92, .955), (1, .865)], cab=(.315, .475, .665, .855), cabw=.90, roofw=.63, rear="notch", bow=(.20, .13), rake=(.10, -.05), fo=.198,
            lamp="blade", tail="bar", grille="low", spokes=10, spoiler=None, doors=2, haunch=.022, flare=.016, crown=.030, shoulder=.70, exhaust=2)
def V(**k): d = dict(BASE); d.update(k); return d
STYLE = dict(
    kestane_vanta=V(),
    kestane_aurel=V(top=[(0, .43), (.05, .52), (.17, .60), (.33, .655), (.45, .675), (.72, .69), (.88, .70), (.965, .69), (1, .63)], cab=(.36, .515, .665, .875), roofw=.60, haunch=.034, flare=.022, grille="wide", spokes=14, lamp="round", tail="round", exhaust=4, spoiler="lip", fo=.182),
    solenne_strix=V(top=[(0, .40), (.05, .50), (.13, .645), (.22, .69), (.34, .70), (.50, .715), (.64, .755), (.80, .785), (.93, .765), (1, .70)], cab=(.225, .435, .575, .80), cabw=.84, roofw=.55, haunch=.05, flare=.026, crown=.02, grille="split", spokes=7, lamp="slit", tail="slit", spoiler="wing", exhaust=1, fo=.212, bow=(.30, .10), rake=(.20, -.02), bot=[(0, .13), (.08, .10), (.5, .095), (.9, .12), (1, .30)]),
    kestane_lido=V(top=[(0, .46), (.05, .55), (.16, .63), (.32, .675), (.45, .69), (.74, .70), (.88, .705), (.96, .69), (1, .63)], cab=(.36, .48, .60, .74), rear="open", roofw=.70, lamp="round", tail="round", grille="smile", spokes=8, haunch=.03, fo=.19, exhaust=2),
    orlo_pip=V(top=[(0, .40), (.06, .50), (.16, .57), (.26, .615), (.42, .635), (.75, .66), (.92, .67), (.98, .65), (1, .62)], cab=(.225, .375, .86, .985), cabw=.93, roofw=.74, rear="hatch", lamp="oval", tail="tall", grille="smile", spokes=6, doors=4, fo=.175, bow=(.22, .10), rake=(.05, -.02), haunch=.012, exhaust=1, bot=[(0, .19), (.08, .14), (.5, .13), (.9, .145), (1, .22)]),
    orlo_skirr=V(top=[(0, .42), (.05, .50), (.16, .57), (.27, .615), (.42, .64), (.75, .665), (.92, .68), (.98, .66), (1, .62)], cab=(.245, .40, .84, .98), cabw=.92, roofw=.70, rear="hatch", lamp="blade", tail="bar", grille="wide", spokes=5, doors=4, fo=.19, spoiler="roof", haunch=.026, flare=.022),
    morrow_eighty=V(top=[(0, .53), (.03, .585), (.15, .605), (.30, .62), (.42, .635), (.75, .64), (.88, .625), (.97, .61), (1, .57)], cab=(.30, .395, .675, .80), cabw=.90, roofw=.74, lamp="square", tail="blocks", grille="chrome", spokes=12, doors=4, bow=(.05, .04), rake=(-.02, .0), haunch=.0, flare=.008, crown=.014, wid=[(0, .93), (.04, .955), (.15, .985), (.5, 1.0), (.85, .985), (.96, .955), (1, .93)], fo=.175, shoulder=.76, exhaust=1, bot=[(0, .20), (.08, .155), (.5, .145), (.9, .16), (1, .22)]),
    tidal_ebb=V(top=[(0, .44), (.05, .515), (.15, .57), (.26, .605), (.42, .635), (.72, .66), (.88, .685), (.965, .68), (1, .62)], cab=(.245, .43, .69, .925), roofw=.66, lamp="slit", tail="bar", grille="none", spokes=9, doors=4, exhaust=0, haunch=.016, fo=.178),
    brannock_fell=V(top=[(0, .46), (.03, .555), (.13, .595), (.27, .615), (.42, .63), (.75, .64), (.93, .645), (.985, .63), (1, .60)], cab=(.265, .375, .86, .975), cabw=.93, roofw=.76, rear="hatch", lamp="square", tail="tall", grille="wide", spokes=6, doors=4, bow=(.12, .08), rake=(.03, -.02), fo=.185, bot=[(0, .20), (.07, .155), (.5, .15), (.92, .165), (1, .24)], flare=.026, clad=True, rails=True, haunch=.01),
    brannock_tor=V(top=[(0, .46), (.02, .56), (.12, .585), (.27, .60), (.40, .605), (.62, .605), (.80, .605), (.985, .605), (1, .59)], cab=(.265, .355, .555, .60), cabw=.93, roofw=.78, rear="notch", lamp="square", tail="tall", grille="chrome", spokes=6, doors=4, bow=(.07, .02), rake=(.0, .0), fo=.172, bot=[(0, .23), (.06, .19), (.5, .185), (.92, .20), (1, .24)], wid=[(0, .90), (.04, .96), (.15, .985), (.5, .985), (.85, .985), (.97, .98), (1, .965)], flare=.03, clad=True, bed=True, haunch=.0, crown=.02, exhaust=1))

def body_grid(c, st):
    L, W, H = c["length"], c["width"] / 2, c["height"]; nose = st["fo"] * L + c["wheelbase"] / 2; tail = nose - L
    f = {k: PchipInterpolator(*np.array(st[k]).T) for k in ("top", "bot", "wid")}; t = np.unique(np.r_[np.linspace(0, .06, 14), np.linspace(.06, .94, 150), np.linspace(.94, 1, 14)]); X = nose - t * L
    top, bot, wid = f["top"](t) * H, f["bot"](t) * H, f["wid"](t) * W; ax = np.array([c["wheelbase"] / 2, -c["wheelbase"] / 2]); ra = c["wheelRadius"] * 1.13; sh = st["shoulder"]
    v = np.linspace(0, 1, 60); rows = []
    for i in range(len(t)):
        w, b, z = wid[i], bot[i], top[i]; h = z - b; hump = st["haunch"] * np.exp(-((X[i] - ax) / (ra * 1.05)) ** 2).sum(); s = b + sh * h
        ctl = np.array([(0, b), (.62 * w, b), (.86 * w, b + .012), (.935 * w, b + .10 * h), (.955 * w, b + .32 * h), (.985 * w, s - .10 * h), (w, s), (w * .998, s + .012), (.965 * w, s + .55 * (z - s)), (.90 * w, z - .006 + hump), (.74 * w, z + .006 + hump * .8), (.42 * w, z + st["crown"] * .7), (0, z + st["crown"])])
        k = 3; n = len(ctl); kn = np.r_[np.zeros(k), np.linspace(0, 1, n - k + 1), np.ones(k)]; from scipy.interpolate import BSpline; rows.append(BSpline(kn, ctl, k)(v))
    G = np.zeros((len(t), len(v), 3)); G[..., 0] = X[:, None]; G[..., 1:] = np.array(rows)
    # Wheel-arch flares, then nose and tail curvature in plan and side view.
    for a in ax:
        d = np.hypot(G[..., 0] - a, G[..., 2] - c["wheelRadius"]); G[..., 1] += st["flare"] * np.exp(-((d - ra) / .075) ** 2) * np.clip((G[..., 1] / W - .6) / .3, 0, 1)
    yn = np.clip(G[..., 1] / W, 0, 1.05); zn = np.clip((G[..., 2] / H - .15) / .45, 0, 1.2)
    fr = np.clip(1 - t / .16, 0, 1)[:, None] ** 1.3; rr = np.clip(1 - (1 - t) / .14, 0, 1)[:, None] ** 1.3
    G[..., 0] -= fr * (st["bow"][0] * yn ** 2.4 + st["rake"][0] * np.maximum(zn - .35, 0)); G[..., 0] += rr * (st["bow"][1] * yn ** 2.6 + st["rake"][1] * np.maximum(zn - .3, 0))
    m = G[:, -2:0:-1].copy(); m[..., 1] *= -1; R = np.concatenate([G, m], 1)       # closed ring, both sides
    def cap(ring, d):
        c0 = ring.mean(0); c0[1] = 0; out = []
        for q in (.35, .7, 1.0): a = q * np.pi / 2; k = 1 - .035 * (1 - np.cos(a)) / W; z = ring.copy(); z[:, 1:] = c0[1:] + (ring[:, 1:] - c0[1:]) * [k, 1 - .05 * (1 - np.cos(a))]; z[:, 0] += d * .028 * np.sin(a); out.append(z)
        for q in np.linspace(.93, .05, 12): z = out[2].copy(); z[:, 1:] = c0[1:] + (out[2][:, 1:] - c0[1:]) * q; z[:, 0] = c0[0] + d * .028 + (out[2][:, 0] - c0[0] - d * .028) * q ** 1.5 + d * .02 * (1 - q * q); out.append(z)
        return out
    A, B = cap(R[0], 1), cap(R[-1], -1); allr = np.array(A[::-1] + list(R) + B); nu, nv = allr.shape[:2]; P = allr.reshape(-1, 3); F = grid_faces(nu, nv, True); k = len(P); P = np.vstack([P, allr[0].mean(0), allr[-1].mean(0)]); j = np.arange(nv); e = (nu - 1) * nv
    F = np.vstack([F, np.c_[np.full(nv, k), j, (j + 1) % nv], np.c_[np.full(nv, k + 1), e + (j + 1) % nv, e + j]]); return P, outward(P, F), nose, tail, f, np.r_[np.tile(np.r_[v, v[-2:0:-1]], nu), 0, 0]

def rrect(x0, x1, y0, y1, r, n=5):
    return shapely.box(min(x0, x1) + r, min(y0, y1) + r, max(x0, x1) - r, max(y0, y1) - r).buffer(r, quad_segs=n)

def cabin(P, c, st, nose, f):
    """Greenhouse: rings from beltline to roof with real pillar positions, so glass edges are clean."""
    L, W, H = c["length"], c["width"] / 2, c["height"]; x = [nose - t * L for t in st["cab"]]; zb = lambda X: f["top"]((nose - X) / L) * H; opn = st["rear"] == "open"
    hw0, hw1 = W * st["cabw"], W * st["roofw"]; seg = [("ws", 26), ("a", 5), ("s1", 22), ("b", 5), ("s2", 22), ("c", 7), ("rw", 26)]
    split = .56 if st["doors"] == 2 else .50; bez = lambda a, b, n: np.linspace(a, b, n, endpoint=False)
    def ring(k):                                          # k 0 belt .. 1 roof edge; half loop from front centre to rear centre
        xf, xr = x[0] + (x[1] - x[0]) * k, x[3] + (x[2] - x[3]) * k; w = hw0 + (hw1 - hw0) * k ** 1.12; wf, wr = w * (.80 + .10 * k), w * (.76 + .12 * k); bf, br = (x[0] - x[1]) * .30 * (1 - .45 * k), .16 * (1 - .3 * k); p = []; tag = []; side = xf - bf - (xr + br)
        for name, n in seg:
            if name == "ws": y = bez(0, wf, n); q = np.c_[xf - bf * .55 * (y / wf) ** 2, y]
            elif name == "a": u = bez(0, 1, n); q = np.c_[xf - bf * .55 - u * bf * .45 * 1.0, wf + (w * .955 - wf) * u ** .75]
            elif name in ("s1", "b", "s2"): lo, hi = dict(s1=(0, split - .018), b=(split - .018, split + .018), s2=(split + .018, 1))[name]; u = bez(lo, hi, n); q = np.c_[xf - bf - u * side, w * (.955 + .045 * np.sin(np.pi * np.clip(u, 0, 1)) ** .8)]
            elif name == "c": u = bez(0, 1, n); q = np.c_[xr + br * (1 - u) + br * .55 * 0, w * .955 + (wr - w * .955) * u ** 1.5]
            else: y = np.r_[bez(wr, 0, n), 0]; q = np.c_[xr - (0.055 * (1 - (y / wr) ** 2)), y]
            p.append(q); tag += [name] * len(q)
        q = np.vstack(p); z = zb(q[:, 0]) - .012; return q, z, tag
    lev = np.r_[0, .05, np.linspace(.07, .90, 12), .92, .965, 1.0]; roofz = H - .078; rings = []
    for k in lev:
        q, z0, tag = ring(k); z = z0 + (roofz - z0) * k; bulge = .018 * np.sin(np.pi * k); q = q.copy(); q[:, 1] += bulge * np.sign(q[:, 1]) * (q[:, 1] > .5 * hw1); rings.append(np.c_[q, z])
    G = np.array(rings); n = G.shape[1]; tag = np.array(tag); lk = (lev[:-1] + lev[1:]) / 2; glassrow = (lk > .06) & (lk < .91); f_all = grid_faces(len(lev), n); r = np.concatenate([np.arange((len(lev) - 1) * (n - 1))] * 2); row, colm = r // (n - 1), r % (n - 1); seg_t = tag[colm]; isg = glassrow[row] & np.isin(seg_t, ["ws", "s1", "s2", "rw"]); v = G.reshape(-1, 3)
    def orient(v, f): m = v[f].mean(1); e = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]); ce = np.array([(x[0] + x[3]) / 2, 0, zb(x[1]) - .3]); b = (e * (m - ce)).sum(1) < 0; f = f.copy(); f[b] = f[b][:, ::-1]; return f
    f_all = orient(v, f_all); body, glass = P["body"], P["glass"]
    if opn:
        keep = np.isin(seg_t, ["ws", "a"]) & (v[f_all].mean(1)[:, 0] > x[1] - .32); lim = lev[row] < .62; g = keep & isg & lim; fr = keep & ~isg & lim; glass.mirror("M_CarGlass", v, f_all[g], 60); body.mirror("M_CarTrim", v, f_all[fr]); return x, zb, None
    glass.mirror("M_CarGlass", v, f_all[isg], 60); pill = ~isg; dark = pill & np.isin(seg_t, ["b"]) | (pill & (lk[row] < .06)); body.mirror("M_CarTrim", v, f_all[dark], 50); body.mirror("M_CarPaint", v, f_all[pill & ~dark], 50)
    e = G[-1]; cx = np.array([(x[1] + x[2]) / 2, 0]); rr = []
    wall = G[-1] - G[-2]; wall /= np.maximum(wall[:, 2:3], 1e-6); d_ = cx - e[:, :2]; ln = np.maximum(np.linalg.norm(d_, axis=1), 1e-6)[:, None]; p1 = e + wall * .034; p1[:, :2] += 0; p2 = p1.copy(); p2[:, :2] += d_ / ln * np.minimum(.11, ln * .6); p2[:, 2] += .010
    for u in np.linspace(0, 1, 8): rr.append(e * (1 - u) ** 2 + p1 * 2 * u * (1 - u) + p2 * u * u)
    e2 = rr[-1].copy(); crown = H - e2[0, 2]
    for q in np.linspace(.95, 0, 14): p = e2.copy(); p[:, :2] = cx + (e2[:, :2] - cx) * q; p[:, 2] = e2[:, 2] + crown * (1 - q ** 2.0); rr.append(p)
    R = np.array(rr); vr = R.reshape(-1, 3); fr = orient(vr, grid_faces(len(rr), n)); body.mirror("M_CarPaint", vr, fr, 50)
    ce = np.array([(x[0] + x[3]) / 2, 0, zb(x[1])]); inn = lambda q: q + (ce - q) / np.linalg.norm(ce - q, axis=1)[:, None] * .016     # headliner and inner pillars
    P["interior"].mirror("M_Interior", inn(v), f_all[pill][:, ::-1], 50); P["interior"].mirror("M_Interior", inn(vr), fr[:, ::-1], 50); return x, zb, G

def wheel(c, st):
    R, w = c["wheelRadius"], c["wheelWidth"]; P = Parts(); h = w / 2; rim = R * (.74 if R < .39 else .66); s = R - rim
    prof = [(rim - .004, -h * .80), (rim + .012, -h * .92), (rim + s * .45, -h * 1.0), (R - .022, -h * .93), (R - .006, -h * .80)]; g = np.linspace(-h * .72, h * .72, 5)
    for a, b in zip(g[:-1], g[1:]): prof += [(R, a + .004), (R, b - .004), (R - .008, b - .003), (R - .008, b + .003)] if b < g[-1] else [(R, a + .004), (R, b)]
    prof += [(R - .006, h * .80), (R - .022, h * .93), (rim + s * .45, h), (rim + .012, h * .92), (rim - .004, h * .80), (rim - .004, -h * .80)]; v, f = solid_lathe(prof, 72); P.add("M_Tyre", v, f, 28)
    # Barrel and lip. +Y is the outboard face.
    prof = [(rim, h * .80), (rim + .006, h * .86), (rim - .008, h * .88), (rim - .020, h * .80), (rim - .030, h * .45), (rim - .045, -h * .6), (rim - .012, -h * .82), (rim, -h * .80), (rim, h * .80)]; v, f = solid_lathe(prof, 72); P.add("M_Rim", v, f, 30)
    n = st["spokes"]; hub = R * .20; twin = n in (10, 14, 5); face = h * .66
    for i in range(n):
        a0 = 2 * np.pi * i / n; wide = (.62 if n <= 6 else .42 if n <= 9 else .30) * 2 * np.pi / n
        for sgn in ((-1, 1) if twin and n != 14 else (0,)):
            q = np.linspace(0, 1, 9); rr = hub * .8 + (rim - .018 - hub * .8) * q; da = a0 + sgn * wide * (.30 + .28 * q); wd = (wide * .34 if sgn else wide * .55) * (rr * (1.0 - .35 * q) + .02) * .5; yy = face - .030 * np.sin(np.pi * q) + .018 * q; V_ = []
            for r_, a_, w_, y_ in zip(rr, da, wd, yy): e, t = np.array([np.cos(a_), 0, np.sin(a_)]), np.array([-np.sin(a_), 0, np.cos(a_)]); V_ += [e * r_ + t * k * w_ + np.array([0, y_ - d, 0]) for k, d in ((-1, .004), (-.72, 0), (.72, 0), (1, .004), (.7, .034), (-.7, .034))]
            v = np.array(V_); P.add("M_Rim", v, outward(v, np.vstack([grid_faces(9, 6, True), [[0, 1, 2], [0, 2, 3], [0, 3, 4], [0, 4, 5]], np.array([[0, 2, 1], [0, 3, 2], [0, 4, 3], [0, 5, 4]]) + 48])), 35)
    v, f = solid_lathe([(0, face + .008), (hub * .55, face + .008), (hub * .72, face + .002), (hub, face - .004), (hub * 1.05, face - .05), (0, face - .05)], 32); P.add("M_Rim", v, f, 30); v, f = solid_lathe([(0, face + .012), (hub * .42, face + .011), (hub * .46, face + .004), (0, face + .004)], 24); P.add("M_CarTrim", v, f)
    for i in range(5): a = 2 * np.pi * i / 5; v, f = solid_lathe([(0, .010), (.007, .010), (.008, 0), (0, 0)], 6); P.add("M_Chrome", v + [np.cos(a) * hub * .72, face, np.sin(a) * hub * .72], f)
    dr = rim * .80; v, f = solid_lathe([(hub, .012), (dr, .012), (dr, -.014), (hub, -.014), (hub, .012)], 64); P.add("M_BrakeDisc", v, f)
    return P

def caliper(c):
    P = Parts(); rim = c["wheelRadius"] * (.74 if c["wheelRadius"] < .39 else .66); a = np.linspace(-.45, .45, 12); r0, r1 = rim * .52, rim * .90; V_ = []
    for q in a: e = np.array([np.cos(q), 0, np.sin(q)]); V_ += [e * r0 + [0, .040, 0], e * r1 + [0, .040, 0], e * r1 + [0, -.045, 0], e * r0 + [0, -.045, 0]]
    v = np.array(V_); P.add("M_Caliper", v, outward(v, np.vstack([grid_faces(12, 4, True), [[0, 1, 2], [0, 2, 3]], [[44, 46, 45], [44, 47, 46]]])), 35); return P

def build(cid):
    c = json.loads((ROOT / f"Content/Data/Cars/{cid}.json").read_text()); st = STYLE[cid]; L, W, H = c["length"], c["width"] / 2, c["height"]; R = c["wheelRadius"]; wb = c["wheelbase"] / 2; tr = c["track"] / 2; ra = R * 1.13
    P = dict(body=Parts(), glass=Parts(), interior=Parts()); B, G, I = P["body"], P["glass"], P["interior"]; v, f, nose, tail, fn, vrow = body_grid(c, st); raw = Projector(v, f); zt = lambda X: fn["top"]((nose - X) / L) * H; zu = lambda X: fn["bot"]((nose - X) / L) * H
    x, zb, _ = cabin(P, c, st, nose, fn); inner = tr - c["wheelWidth"] * .5 - .05
    cut = []
    for ax in (wb, -wb):
        for s in (1, -1): cv, cf = solid_lathe([(0, inner), (ra, inner), (ra, W + .3), (0, W + .3), (0, inner)], 64, 1, (ax, 0, R)); cv = cv * [1, s, 1]; cut.append((cv, cf))
    floor = zu(0) + .07; tubx = (x[0] - (.10 if st["rear"] != "open" else .02), x[3] + (.10 if st["rear"] != "hatch" else .16)); tw = W * st["cabw"] - .085
    if st["rear"] == "open": tubx = (x[1] + .18, x[3] + .12)
    if st.get("bed"): tubx = (x[0] - .10, x[3] + .06)
    cut.append(box(((tubx[0] + tubx[1]) / 2, 0, floor + 1), (tubx[0] - tubx[1], 2 * tw, 2.0), .06))
    if st.get("bed"): bx0, bx1 = x[3] - .10, tail + .09; cut.append(box(((bx0 + bx1) / 2, 0, R * 1.62 + 1), (bx0 - bx1, 2 * (W - .13), 2.0), .02))
    bv, bf = boolean(v, f, cut); m = bv[bf].mean(1); n = np.cross(bv[bf[:, 1]] - bv[bf[:, 0]], bv[bf[:, 2]] - bv[bf[:, 0]]); n /= np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None]
    arch = np.zeros(len(bf), bool); vd = np.min([np.hypot(bv[:, 0] - a, bv[:, 2] - R) for a in (wb, -wb)], 0) < ra + .002; arch = vd[bf].all(1) & (np.abs(m[:, 1]) > inner - .01) & (np.abs(bv[bf][:, :, 1]).min(1) > inner - .01); arch &= (np.abs(n[:, 1]) < .5) | (np.abs(np.abs(m[:, 1]) - inner) < .01)
    tub = (np.abs(m[:, 1]) < tw + .001) & (m[:, 0] < tubx[0] + .001) & (m[:, 0] > tubx[1] - .001) & (m[:, 2] > floor - .001) & (raw.cast(m[:, :2], 2, 1)[0][:, 2] - m[:, 2] > .004) if True else None; bed = np.zeros(len(bf), bool)
    if st.get("bed"): bed = (np.abs(m[:, 1]) < W - .129) & (m[:, 0] < bx0 + .001) & (m[:, 0] > bx1 - .001) & (m[:, 2] > R * 1.62 - .001) & (raw.cast(m[:, :2], 2, 1)[0][:, 2] - m[:, 2] > .004)
    from scipy.spatial import cKDTree; near = cKDTree(v[:-2]); vv = vrow[near.query(bv)[1]][bf]; low = (vv.max(1) < (.25 if not st.get("clad") else .33)) & ~arch; under = (n[:, 2] < -.8) & (m[:, 2] < H * .4)
    mat = np.where(arch | under, "M_CarUnder", np.where(tub, "M_Interior", np.where(bed, "M_CarTrimMatte", np.where(low, "M_CarTrimMatte", "M_CarPaint"))))
    for k in np.unique(mat): (I if k == "M_Interior" else B).add(k, bv, bf[mat == k], 34)
    if st.get("clad"):                                   # moulded arch extensions
        for ax in (wb, -wb):
            a = np.linspace(-.18, np.pi + .18, 40); o = np.c_[ax + np.cos(a) * (ra + .055), R + np.sin(a) * (ra + .055)]; i_ = np.c_[ax + np.cos(a) * (ra + .002), R + np.sin(a) * (ra + .002)]; pl = shapely.Polygon(np.vstack([o, i_[::-1]]))
            for s in (1, -1): q, t = raw.patch(pl, 1, s, .010, .03); B.add("M_CarTrimMatte", q, t, 60)
    # Shut lines.
    zs = lambda X, k: zu(X) + (zt(X) - zu(X)) * k; s0 = x[0] - .10; mid = x[0] + (x[3] - x[0]) * (.60 if st["doors"] == 2 else .485); lines = []; rx = -wb + ra + .05
    def door(xa, xb): return [(xa, zs(xa, .985)), (xa + .015, zs(xa, .5)), (xa - .02, zs(xa, .13)), (xb + .03, zs(xb, .13)), (xb, zs(xb, .5)), (xb - .03, zs(xb, .985))]
    if st["doors"] == 2: lines.append(door(min(s0, wb - ra - .07), max(mid, rx)))
    else:
        lines.append(door(min(s0, wb - ra - .07), mid)); e = x[3] + (.42 if st["rear"] == "hatch" else .30); xa = mid - .012; rr = [(xa, zs(xa, .985)), (xa, zs(xa, .13)), (max(rx + .05, e), zs(xa, .13))]; ang = np.linspace(.15, 1.05, 9); rr += [(-wb + np.cos(q) * (ra + .06), R + np.sin(q) * (ra + .06)) for q in ang if np.cos(q) * (ra + .06) - wb > e + .02]; rr += [(e, zs(e, .985))]; lines.append(rr)
    for l in lines:
        for s in (1, -1): q, t = raw.line(l, 1, s); B.add("M_CarGap", q, t, 60)
    hy = W * .80; hx0 = nose - .055 * L - .06; hx1 = x[0] + .03
    for s in (1, -1): q, t = raw.line([(hx1, s * hy * .97), (hx0 + .25, s * hy * .93), (hx0, s * hy * .60), (hx0, 0)], 2, 1); B.add("M_CarGap", q, t, 60)
    if st["rear"] == "notch" and not st.get("bed"):
        for s in (1, -1): q, t = raw.line([(x[3] - .02, s * W * .74), (tail + .10, s * W * .72), (tail + .06, s * W * .5), (tail + .06, 0)], 2, 1); B.add("M_CarGap", q, t, 60)
    for s in (1, -1):                                   # handles and side repeaters
        for hx in ([mid + .20] if st["doors"] == 2 else [mid + .16, x[3] + (.56 if st["rear"] == "hatch" else .44)]):
            q, t = raw.patch(rrect(hx - .085, hx + .085, zs(hx, .80), zs(hx, .80) + .024, .011), 1, s, .016, .02); B.add("M_CarPaint", q, t, 60); q, t = raw.patch(rrect(hx - .095, hx + .095, zs(hx, .80) - .012, zs(hx, .80) + .034, .014), 1, s, .002, .02); B.add("M_CarGap", q, t, 60)
    # Mirrors.
    for s in (1, -1):
        mx, my, mz = x[0] - (x[0] - x[1]) * .62, W * st["cabw"] + .07, zb(x[0]) + .085; q, t = box((mx, s * (my + .05), mz), (.11, .19, .125), .045); B.add("M_CarPaint", q, t, 50); q, t = box((mx + .02, s * (my - .06), mz - .055), (.05, .14, .022), .008); B.add("M_CarTrim", q, t); q, t = box((mx - .058, s * (my + .05), mz), (.006, .155, .095), .002); B.add("M_Mirror", q, t)
    front, rear = lambda o, mt, lift=.003, step=.02, d=0.: B.add(mt, *raw.patch(o, 0, 1, lift, step, d), 60), lambda o, mt, lift=.003, step=.02, d=0.: B.add(mt, *raw.patch(o, 0, -1, lift, step, d), 60)
    zf = zt(nose - .06); zl = zu(nose - .05); hh = zf - zl; zl2 = zu(tail + .02); ht = zt(tail + .02) - zl2; lp = st["lamp"]; by = W * .80
    def lens(shape, put, outer="M_LampHousing", inner="M_Headlight", inset=.012):
        put(shape, outer, .003); g = shape.buffer(-inset)
        if not g.is_empty: put(g, inner, .007)
    for s in (1, -1):
        y = lambda a: s * a * W; zq = lambda k: zl + hh * k; pick = dict(blade=lambda: shapely.Polygon([(y(.86), zq(.86)), (y(.84), zq(.72)), (y(.50), zq(.66)), (y(.46), zq(.72)), (y(.60), zq(.80))]), slit=lambda: shapely.Polygon([(y(.88), zq(.88)), (y(.86), zq(.80)), (y(.44), zq(.70)), (y(.42), zq(.745))]), round=lambda: shapely.Point(y(.66), zq(.74)).buffer(min(.088, hh * .19)), oval=lambda: shapely.affinity.scale(shapely.Point(y(.68), zq(.74)).buffer(.095), 1.25, .85), square=lambda: rrect(y(.86), y(.56), zq(.88), zq(.66), .02))[lp]().buffer(.004)
        lens(pick, front); c0 = np.array(pick.centroid.coords[0])
        for o in (-.055, .055) if lp in ("blade", "square", "slit") else (0,): front(shapely.Point(c0[0] + o, c0[1]).buffer(min(.026, (pick.bounds[3] - pick.bounds[1]) * .3)), "M_HeadlightCore", .011, .012)
        front(rrect(y(.84), y(.62), zq(.36), zq(.335), .005), "M_Indicator", .004)
        tl = st["tail"]; zr = lambda k: zl2 + ht * k; shp = dict(bar=lambda: rrect(y(.90), y(.42), zr(.86), zr(.74), .018), slit=lambda: rrect(y(.92), y(.30), zr(.86), zr(.80), .010), round=lambda: shapely.Point(y(.60), zr(.74)).buffer(.062), tall=lambda: rrect(y(.93), y(.74), zr(.92), zr(.48), .02), blocks=lambda: rrect(y(.92), y(.56), zr(.84), zr(.60), .010))[tl]()
        lens(shp, rear, "M_LampHousing", "M_Taillight", .010)
        if tl == "round": sh2 = shapely.Point(y(.79), zr(.74)).buffer(.050); lens(sh2, rear, "M_LampHousing", "M_Taillight", .009)
        rear(rrect(y(.40) if tl not in ("tall",) else y(.92), y(.30) if tl != "tall" else y(.76), zr(.66) if tl != "tall" else zr(.46), zr(.61) if tl != "tall" else zr(.40), .006), "M_ReverseLight", .004)
    if st["tail"] == "bar": rear(rrect(-W * .43, W * .43, zr(.81), zr(.785), .006), "M_Taillight", .005)
    g = st["grille"]; q = lambda a, b, k0, k1, r=.02: rrect(-a * W, a * W, zl + hh * k0, zl + hh * k1, r); bars = []
    def grille(shape, step=.032, chrome=False):
        front(shape.buffer(.010), "M_Chrome" if chrome else "M_CarTrim", .004); front(shape, "M_Grille", .007); x0, z0, x1, z1 = shape.bounds
        for z in np.arange(z0 + step, z1 - .008, step):
            b = rrect(x0, x1, z - .004, z + .004, .003).intersection(shape.buffer(-.004))
            if not b.is_empty and b.area > 1e-5: front(b, "M_Chrome" if chrome else "M_CarTrim", .013, .04)
    if g == "low": grille(shapely.Polygon([(-.50 * W, zl + hh * .52), (.50 * W, zl + hh * .52), (.62 * W, zl + hh * .22), (-.62 * W, zl + hh * .22)]).buffer(-.02).buffer(.02)); [front(rrect(s * .70 * W, s * .86 * W, zl + hh * .52, zl + hh * .22, .02), "M_Grille", .004) for s in (1, -1)]
    if g == "wide": grille(q(.52, 0, .46, .68)); front(q(.60, 0, .14, .32), "M_Grille", .004)
    if g == "chrome": grille(q(.52, 0, .62, .90, .008), .026, True); front(q(.96, 0, .28, .44, .02), "M_Chrome", .022, .03); rear(rrect(-.95 * W, .95 * W, zl2 + ht * .28, zl2 + ht * .44, .02), "M_Chrome", .022, .03)
    if g == "smile": grille(shapely.affinity.scale(shapely.Point(0, zl + hh * .38).buffer(1, 24), .52 * W, hh * .15)); 
    if g == "split": [grille(shapely.Polygon([(s * .22 * W, zl + hh * .48), (s * .72 * W, zl + hh * .56), (s * .84 * W, zl + hh * .20), (s * .30 * W, zl + hh * .20)]).buffer(-.015).buffer(.015)) for s in (1, -1)]
    if g == "none": front(q(.66, 0, .16, .30), "M_Grille", .004)
    front(rrect(-.26, .26, zl + hh * .50, zl + hh * .50 + .10, .006) if g in ("smile", "none", "split") else rrect(-.24, .24, zl + hh * .335, zl + hh * .335 + .105, .006), "M_Plate", .020); rear(rrect(-.26, .26, zl2 + ht * .50 - .02, zl2 + ht * .50 + .09, .006), "M_Plate", .012)
    rear(rrect(-.66 * W, .66 * W, zl2 + ht * .06, zl2 + ht * .26, .02), "M_CarTrimMatte", .004)
    for i in range(st["exhaust"]):
        ys = [(-.52,), (-.52, .52), (0,), (-.58, -.44, .44, .58)][0 if st["exhaust"] == 1 and g != "split" else 1 if st["exhaust"] == 2 else 2 if st["exhaust"] == 1 else 3][i]; r_ = .042 if st["exhaust"] < 4 else .038; e, _ = raw.cast(np.array([[ys * W, zl2 + ht * .15]]), 0, -1); xx = e[0, 0] if np.isfinite(e[0, 0]) else tail; q_, t = solid_lathe([(r_ * .82, .03), (r_ * .82, .15), (r_, .15), (r_, .028), (r_ * .91, .022), (r_ * .82, .03)], 28, 0, (0, 0, 0)); q_[:, 0] *= -1; t = t[:, ::-1]; q_ = q_ + [xx + .055, ys * W, zl2 + ht * .15]; B.add("M_Chrome", q_, t); q_, t = solid_lathe([(0, 0), (r_ * .84, 0), (r_ * .84, .01), (0, .01)], 20, 0); B.add("M_CarGap", q_ + [xx + .01, ys * W, zl2 + ht * .15], t)
    if st["spoiler"] == "wing":
        zz = zt(tail + .15) + .24; q_, t = box((tail + .16, 0, zz), (.30, 2 * W * .88, .030), .012); q_[:, 2] += (tail + .16 - q_[:, 0]) * .16; B.add("M_Carbon", q_, t, 40)
        for s in (1, -1): q_, t = box((tail + .18, s * W * .48, zz - .13), (.16, .018, .25), .005); B.add("M_Carbon", q_, t); q_, t = box((tail + .16, s * W * .885, zz), (.33, .014, .13), .004); B.add("M_Carbon", q_, t)
    if st["spoiler"] == "roof": q_, t = box((x[2] - .07, 0, H - .022), (.24, 2 * W * st["roofw"] * .92, .026), .010); q_[:, 2] -= (x[2] - q_[:, 0]) * .06; B.add("M_CarPaint", q_, t, 40)
    if st["spoiler"] == "lip": q_, t = box((tail + .10, 0, zt(tail + .1) + st["crown"] + .008), (.12, 2 * W * .70, .022), .009); q_[:, 2] -= .028 * (q_[:, 1] / W) ** 2 - (tail + .1 - q_[:, 0]) * .20; B.add("M_CarPaint", q_, t, 40)
    if st["spoiler"] == "wing":                          # splitter follows the bumper in plan
        yy = np.linspace(-.86 * W, .86 * W, 41); hit, _ = raw.cast(np.c_[yy, np.full(41, zl + .05)], 0, 1); ok = np.isfinite(hit[:, 0]); pl = shapely.Polygon(np.vstack([np.c_[hit[ok, 0] + .055, yy[ok]], [[nose - .5, .8 * W], [nose - .5, -.8 * W]]])); m_ = trimesh.creation.extrude_polygon(pl, .014); B.add("M_Carbon", m_.vertices + [0, 0, zl - .01], outward(m_.vertices, m_.faces))
    for s in (1, -1): q_, t = box((0, s * (W * .865), zu(0) + .030), (2 * (wb - ra) - .06, .06, .05), .016); B.add("M_CarTrimMatte", q_, t)
    if st.get("rails"):
        for s in (1, -1): yy = s * W * st["roofw"] * .93; q_, t = tube([(x[1] - .15, yy, H - .02), (x[1] - .22, yy, H + .028), (x[2] + .28, yy, H + .028), (x[2] + .2, yy, H - .02)], .013); B.add("M_Chrome", q_, t)
    if st["rear"] != "open":
        for s in (-1, .1): q_, t = tube([(x[0] + .02, s * W * .42, zb(x[0]) + .015), (x[0] - (x[0] - x[1]) * .10, s * W * .42 + W * .30, zb(x[0]) + .030 + (H - zb(x[0])) * .10)], .006, 6); B.add("M_CarTrim", q_, t)
    # Cabin: seats, dash, wheel. Driver sits on the left (negative Y).
    fz = floor + .01; sx = x[1] - .30 if st["rear"] != "open" else x[1] - .10; sx = min(sx, x[0] - .95); seatw = min(.50, tw * .62); top = min(H - .16, fz + .98)
    def seat(px, py, w=seatw):
        q_, t = box((px + .04, py, fz + .20), (.50, w, .17), .06); I.add("M_Seat", q_, t, 50); q_, t = box((px - .24, py, (fz + .24 + top) / 2 - .06), (.15, w * .94, top - fz - .36), .06); q_[:, 0] -= (q_[:, 2] - fz - .2) * .24; I.add("M_Seat", q_, t, 50); q_, t = box((px - .24 - (top - fz - .30) * .24, py, top - .08), (.09, w * .52, .15), .04); I.add("M_Seat", q_, t, 50)
    ys = tw * .50
    for s in (1, -1): seat(sx, s * ys)
    if st["doors"] == 4: q_, t = box((sx - .92, 0, fz + .22), (.48, tw * 1.7, .18), .06); (tubx[1] < sx - 1.15) and I.add("M_Seat", q_, t, 50); q_, t = box((sx - 1.18, 0, (fz + .26 + top) / 2 - .06), (.15, tw * 1.7, top - fz - .34), .06); q_[:, 0] -= (q_[:, 2] - fz - .2) * .22; (tubx[1] < sx - 1.25) and I.add("M_Seat", q_, t, 50)
    dx = max(sx + .66, x[0] - .42); dz = zb(x[0]) - .015; q_, t = box((dx + .12, 0, dz - .13), (.40, 2 * tw - .02, .26), .07); I.add("M_Dash", q_, t, 50); q_, t = box((dx + .02, -ys, dz + .015), (.18, .36, .085), .035); I.add("M_Dash", q_, t, 50); q_, t = box((dx - .072, -ys, dz + .012), (.006, .29, .062), .002); I.add("M_Gauge", q_, t); q_, t = box((dx - .082, .02, dz - .065), (.008, .25, .13), .003); I.add("M_Gauge", q_, t); q_, t = box((sx + .30, 0, fz + .16), (.78, .19, .26), .04); I.add("M_Dash", q_, t, 50)
    a = np.linspace(0, 2 * np.pi, 41); rw = .175; loop = np.c_[np.zeros(41), np.cos(a) * rw, np.sin(a) * rw]; wc = np.array([dx - .20, -ys, dz - .045]); tilt = .38; rot = np.array([[np.cos(tilt), 0, np.sin(tilt)], [0, 1, 0], [-np.sin(tilt), 0, np.cos(tilt)]]); sw = Parts(); q_, t = tube(loop, .0145, 10, False); sw.add("M_Seat", q_, t, 60); q_, t = box((.012, 0, 0), (.045, .11, .085), .02); sw.add("M_Dash", q_, t, 50)
    for an in (0, np.pi, -np.pi / 2): q_, t = tube([(0.01, 0, 0), (0, np.cos(an) * rw, np.sin(an) * rw)], .010, 8); sw.add("M_Dash", q_, t)
    q_, t = tube([(.02, 0, 0), (.24, 0, 0)], .022, 10); sw.add("M_Dash", q_, t)
    meta = dict(steering=dict(pos=wc.round(4).tolist(), tilt=round(float(np.degrees(tilt)), 1)), eye=[round(sx - .02, 3), round(-ys, 3), round(min(top + .02, H - .155), 3)], hood=[round(x[0] + .25, 3), 0, round(float(zt(x[0] + .25)) + .22, 3)], nose=round(nose, 3), tail=round(tail, 3), headlight=[round(nose - .12, 3), round(W * .68, 3), round(zl + hh * .74, 3)], taillight=[round(tail + .05, 3), round(W * .68, 3), round(zl2 + ht * .74, 3)], exhaust=[round(tail, 3), 0, round(zl2 + ht * .15, 3)], ride=round(float(zu(0)), 3))
    return c, P, wheel(c, st), caliper(c), sw, meta

if __name__ == "__main__":
    from glb import write_glb
    art = ROOT / "SourceArt/Cars"; art.mkdir(parents=True, exist_ok=True); metas = {}
    for cid in (sys.argv[1:] or STYLE):
        c, P, wh, cal, sw, meta = build(cid); tot = 0
        for part, ob in dict(Body=P["body"], Glass=P["glass"], Interior=P["interior"], Wheel=wh, Caliper=cal, Steering=sw).items(): pr = ob.prims(); tot += sum(len(p["f"]) for p in pr); write_glb(art / f"SM_{cid}_{part}.glb", pr, f"SM_{cid}_{part}")
        meta["tris"] = int(tot); mp = ROOT / "Content/Data/car_geometry.json"; metas = json.loads(mp.read_text()) if mp.exists() else {}; metas[cid] = meta; mp.write_text(json.dumps(metas, indent=1, sort_keys=True) + "\n"); print(cid, tot, "triangles")
