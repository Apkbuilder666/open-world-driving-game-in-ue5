"""Small modelling kit: part lists, booleans, surface projection, creased normals."""
import numpy as np, shapely, trimesh
from scipy.spatial import Delaunay

class Parts:
    """Collects (material, vertices, faces). Faces wind counter-clockwise seen from outside, right-handed XYZ."""
    def __init__(s): s.items = []
    def add(s, mat, v, f, crease=32): s.items.append((mat, np.asarray(v, float), np.asarray(f, int), crease)); return s
    def mirror(s, mat, v, f, crease=32): s.add(mat, v, f, crease); w = np.array(v, float); w[:, 1] *= -1; s.add(mat, w, np.asarray(f)[:, ::-1], crease)
    def prims(s):
        by = {}
        for mat, v, f, c in s.items:
            if len(f): by.setdefault(mat, []).append(shade(v, f, c))
        out = []
        for mat, L in by.items():
            o = 0; V, N, F = [], [], []
            for v, n, f in L: V.append(v); N.append(n); F.append(f + o); o += len(v)
            v, n = np.vstack(V), np.vstack(N); a = np.abs(n); k = a.argmax(1)            # box-mapped UVs, 1 unit = 1 m
            uv = np.where((k == 0)[:, None], v[:, [1, 2]], np.where((k == 1)[:, None], v[:, [0, 2]], v[:, [0, 1]]))
            out.append(dict(mat=mat, v=v, f=np.vstack(F), uv=uv, n=n))
        return out

def shade(v, f, angle):
    f = f[(f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 0] != f[:, 2])]; fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]); ar = np.linalg.norm(fn, axis=1); f, fn, ar = f[ar > 1e-12], fn[ar > 1e-12], ar[ar > 1e-12]; u = fn / ar[:, None]
    _, weld = np.unique(np.round(v * 2e4).astype(np.int64), axis=0, return_inverse=True); weld = weld.ravel(); cv = weld[f].ravel(); cf = np.repeat(np.arange(len(f)), 3); o = np.argsort(cv, kind="stable"); cv_, cf_ = cv[o], cf[o]
    st = np.r_[0, np.where(np.diff(cv_))[0] + 1, len(cv_)]; n = np.diff(st); g = np.repeat(np.arange(len(n)), n); cnt = n[g]; i = np.repeat(np.arange(len(cv_)), cnt); base = np.repeat(st[g], cnt); j = base + (np.arange(len(i)) - np.repeat(np.r_[0, np.cumsum(cnt)[:-1]], cnt))
    keep = (u[cf_[i]] * u[cf_[j]]).sum(1) > np.cos(np.radians(angle)); N = np.zeros((len(cv_), 3)); np.add.at(N, i[keep], fn[cf_[j[keep]]]); N /= np.maximum(np.linalg.norm(N, axis=1), 1e-12)[:, None]
    M = np.empty_like(N); M[o] = N; key = np.c_[weld[f].ravel(), np.round(M * 200).astype(int)]; _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True); return v[f.ravel()[first]], M[first], inv.reshape(-1, 3)

def grid_faces(nu, nv, close_v=False):
    m = nv if close_v else nv - 1; i = np.arange(nu - 1)[:, None] * nv; j = np.arange(m); a = (i + j).ravel(); b = (i + (j + 1) % nv).ravel(); return np.vstack([np.c_[a, a + nv, b], np.c_[b, a + nv, b + nv]])

def outward(v, f):
    v, f = np.asarray(v, float), np.asarray(f); vol = np.einsum("ij,ij->i", v[f[:, 0]], np.cross(v[f[:, 1]], v[f[:, 2]])).sum(); return f if vol > 0 else f[:, ::-1]

def box(c, s, bevel=0.0, taper=None):
    c, s = np.array(c, float), np.array(s, float) / 2; b = min(bevel, *(s * .95)); pts = []
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                k = np.array([x, y, z]); t = 1 - (taper or 0) * (z > 0); e = s * [t, t, 1]
                if b > 0:
                    for q in ((0, .3, 1), (.3, 0, 1), (1, .3, 0), (.3, 1, 0), (1, 0, .3), (0, 1, .3), (.42, .42, .42)): pts.append(c + k * (e - b * (np.array(q))))
                else: pts.append(c + k * e)
    h = trimesh.Trimesh(np.array(pts)).convex_hull; return h.vertices, outward(h.vertices, h.faces)

def lathe(profile, n=48, axis=1, centre=(0, 0, 0)):
    p = np.asarray(profile, float); a = np.linspace(0, 2 * np.pi, n, endpoint=False); r, h = p[:, 0], p[:, 1]
    v = np.stack([np.outer(r, np.cos(a)), np.repeat(h[:, None], n, 1), np.outer(r, np.sin(a))], -1).reshape(-1, 3); f = grid_faces(len(p), n, True)
    if axis == 0: v = v[:, [1, 0, 2]]
    if axis == 2: v = v[:, [0, 2, 1]]
    return v + centre, f
def solid_lathe(profile, n=48, axis=1, centre=(0, 0, 0)):
    v, f = lathe(profile, n, axis); return v + np.asarray(centre), outward(v, f)

def tube(path, r, n=10, caps=True):
    p = np.asarray(path, float); r = np.broadcast_to(r, len(p)); t = np.gradient(p, axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; up = np.array([0, 0, 1.]) if abs(t[0, 2]) < .9 else np.array([1., 0, 0]); V = []; a = np.linspace(0, 2 * np.pi, n, endpoint=False)
    for i in range(len(p)): s = np.cross(up, t[i]); s /= np.linalg.norm(s); q = np.cross(t[i], s); V.append(p[i] + r[i] * (np.outer(np.cos(a), s) + np.outer(np.sin(a), q)))
    v = np.vstack(V); f = grid_faces(len(p), n, True)
    if caps: k = len(v); v = np.vstack([v, p[0], p[-1]]); j = np.arange(n); e = (len(p) - 1) * n; f = np.vstack([f, np.c_[np.full(n, k), j, (j + 1) % n], np.c_[np.full(n, k + 1), e + (j + 1) % n, e + j]])
    return v, outward(v, f)

def solid(v, f):
    m = trimesh.Trimesh(v, f, process=False); m.merge_vertices(digits_vertex=6); m.update_faces(m.nondegenerate_faces(height=1e-9)); m.remove_unreferenced_vertices(); m.faces = outward(m.vertices, m.faces)
    if not m.is_volume: raise ValueError(f"not a closed solid: watertight {m.is_watertight}, winding {m.is_winding_consistent}, {len(m.faces)} faces")
    return m

def boolean(v, f, cutters):
    r = trimesh.boolean.difference([solid(v, f), *[solid(a, b) for a, b in cutters]], engine="manifold"); return np.asarray(r.vertices), np.asarray(r.faces)

class Projector:
    """Drapes 2D outlines onto a mesh along an axis."""
    def __init__(s, v, f): s.m = trimesh.Trimesh(v, f, process=False); s.r = trimesh.ray.ray_pyembree.RayMeshIntersector(s.m)
    def cast(s, p2, axis, sign):
        o = np.zeros((len(p2), 3)); k = [i for i in range(3) if i != axis]; o[:, k] = p2; o[:, axis] = sign * 20.0; d = np.zeros_like(o); d[:, axis] = -sign; loc, ray, tri = s.r.intersects_location(o, d, multiple_hits=False); P = np.full_like(o, np.nan); N = np.zeros_like(o); P[ray] = loc; N[ray] = s.m.face_normals[tri]; return P, N
    def patch(s, outline, axis, sign, lift=.003, step=.03, depth=0.0):
        poly = outline if hasattr(outline, "area") else shapely.Polygon(outline); poly = poly.buffer(0); b = np.vstack([np.asarray(shapely.segmentize(r, step).coords)[:-1] for g in (poly.geoms if hasattr(poly, "geoms") else [poly]) for r in [g.exterior, *g.interiors]])
        x0, y0, x1, y1 = poly.bounds; g = np.stack(np.meshgrid(np.arange(x0, x1, step), np.arange(y0, y1, step), indexing="ij"), -1).reshape(-1, 2); inn = poly.buffer(-step * .45); g = g[shapely.contains_xy(inn, g)] if not inn.is_empty else g[:0]; q = np.vstack([b, g]); q = np.unique(np.round(q, 5), axis=0); t = Delaunay(q).simplices; t = t[shapely.contains_xy(poly, q[t].mean(1))]
        P, N = s.cast(q, axis, sign); ok = np.isfinite(P).all(1); t = t[ok[t].all(1)]; span = np.ptp(P[t][:, :, axis], axis=1); t = t[span < .22]; nn = N.copy(); nn[:, axis] += sign * .6; nn /= np.maximum(np.linalg.norm(nn, axis=1), 1e-9)[:, None]; P = P + nn * lift; P[:, axis] -= sign * depth
        e = np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]); bad = e[:, axis] * sign < 0; t[bad] = t[bad][:, ::-1]; return P, t
    def line(s, pts, axis, sign, w=.005, lift=.0012):
        l = shapely.LineString(pts); return s.patch(l.buffer(w / 2, cap_style="flat", join_style="mitre"), axis, sign, lift, .035)
