#!/usr/bin/env python3
"""Milestone 2 geometry gate. Reads only the exported files, never the generator's internals.
Needs: pip install numpy trimesh embreex pygltflib networkx"""
import json, pathlib, sys, time
import numpy as np, networkx as nx, trimesh
from trimesh.ray.ray_pyembree import RayMeshIntersector
ROOT = pathlib.Path(__file__).resolve().parents[1]; W = json.loads((ROOT / "Content/Data/world.json").read_text()); I = json.loads((ROOT / "Content/Data/instances.json").read_text())
fails = 0
def check(ok, msg):
    global fails; print(("ok    " if ok else "FAIL  ") + msg); fails += not ok
t0 = time.time(); V, F, M, NZ, n = [], [], [], [], 0; names = []
for f in sorted((ROOT / "SourceArt/World").glob("SM_*.glb")):
    if f.stem in ("SM_Sea", "SM_Backdrop"): continue
    for g in trimesh.load(f, process=False).geometry.values():
        v = np.asarray(g.vertices)[:, [0, 2, 1]]; k = g.visual.material.name
        if k not in names: names.append(k)
        V.append(v); F.append(np.asarray(g.faces) + n); n += len(v); M.append(np.full(len(g.faces), names.index(k)))
V, F, M = np.vstack(V), np.vstack(F), np.concatenate(M); mesh = trimesh.Trimesh(V, F, process=False); rt = RayMeshIntersector(mesh)
print(f"{len(F):,} triangles, materials {names}, {time.time() - t0:.1f}s")
def down(p):
    o = np.c_[p, np.full(len(p), 400.)]; tri = rt.intersects_first(o, np.tile([0, 0, -1.], (len(p), 1))); z = np.full(len(p), np.nan); h = tri >= 0
    a, b, c = (V[F[tri[h], k]] for k in range(3)); nn = np.cross(b - a, c - a); q = p[h]; nz = np.where(np.abs(nn[:, 2]) < 1e-9, 1e-9, nn[:, 2]); z[h] = a[:, 2] - (nn[:, 0] * (q[:, 0] - a[:, 0]) + nn[:, 1] * (q[:, 1] - a[:, 1])) / nz
    return z, np.where(h, M[tri], -1), tri
drive = [names.index(m) for m in ("M_Asphalt", "M_Gravel", "M_RoadPaint", "M_Rumble") if m in names]
holes = wrong = 0; worst = 0; pts = 0; bad = []
for ei, e in enumerate(W["edges"]):
    p = np.array(e["pts"]); s = np.r_[0, np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))]; hw = e["lanes"] * e["laneWidth"]; q = np.arange(0, s[-1], .5); c = np.stack([np.interp(q, s, p[:, k]) for k in (0, 1)], 1)
    t = np.gradient(c, axis=0); t /= np.linalg.norm(t, axis=1)[:, None]; r = np.stack([-t[:, 1], t[:, 0]], 1)
    for o in np.r_[0, np.outer([-1, 1], [.25, .5, .8]).ravel()] * hw:
        z, m, _ = down(c + r * o); pts += len(z); holes += np.isnan(z).sum(); w = ~np.isin(m, drive); wrong += w.sum()
        if w.any(): bad.append((ei, round(o, 1), names[m[w][0]], round(q[w][0])))
        st = np.abs(np.diff(z)); d = np.abs(np.diff(z, 2)); worst = max(worst, np.nanmax(d))
        if np.nanmax(d) > .05: bad.append((ei, round(o, 1), "bump", round(float(np.nanmax(d)), 3), round(q[int(np.nanargmax(d))])))
check(holes == 0, f"no holes under {pts:,} wheel samples on {len(W['edges'])} roads ({holes})")
check(wrong == 0, f"terrain, kerbs and verges never cover a driving lane ({wrong}) {bad[:6]}")
check(worst < .05, f"largest bump between half-metre samples {worst * 100:.1f} cm (limit 5)")
g = np.stack(np.meshgrid(np.arange(-998, 998, 1.3), np.arange(-998, 998, 1.3), indexing="ij"), -1).reshape(-1, 2); z, m, tri = down(g); check(np.isfinite(z).all(), f"no holes anywhere in {len(g):,} map samples ({np.isnan(z).sum()})")
a = 0; tot = 0; half = {}
for e in W["edges"]:
    for k in (e["a"], e["b"]): half[k] = min(half.get(k, 99), e["lanes"] * e["laneWidth"])
for ni, nd in enumerate(W["nodes"]):
    q = np.array(nd["p"][:2]) + np.stack(np.meshgrid(np.arange(-26, 26, .4), np.arange(-26, 26, .4), indexing="ij"), -1).reshape(-1, 2); q = q[(np.abs(q) < 999).all(1)]; z, m, _ = down(q); on = np.isin(m, drive); near = np.hypot(*(q - nd["p"][:2]).T) < half[ni] * .95; a += (~on & near).sum(); tot += near.sum()
check(a == 0, f"junction centres are fully paved: {tot:,} samples ({a} not road)")
G = nx.DiGraph(); [G.add_edges_from([(e["a"], e["b"]), (e["b"], e["a"])]) for e in W["edges"]]; check(nx.is_strongly_connected(G) and len(G) == len(W["nodes"]), "every junction reachable from every other"); check(min(dict(G.out_degree()).values()) >= 2, "no dead ends")
mr, mg = 1e9, 0
for e in W["edges"]:
    p = np.array(e["pts"]); d = np.diff(p[:, :2], axis=0); L = np.hypot(*d.T); th = np.unwrap(np.arctan2(d[:, 1], d[:, 0])); k = np.abs(np.diff(th)) / ((L[1:] + L[:-1]) / 2); mr = min(mr, 1 / max(np.convolve(k, np.ones(3) / 3, "valid").max(), 1e-6)); mg = max(mg, np.abs(np.diff(p[:, 2]) / L).max())
check(mr > 14, f"tightest bend radius {mr:.1f} m (limit 14)"); check(mg < .125, f"steepest grade {mg * 100:.1f}% (limit 12.5)")
from scipy.spatial import cKDTree
S = np.vstack([np.c_[np.array(e["pts"])[:, :2], np.full(len(e["pts"]), e["lanes"] * e["laneWidth"])] for e in W["edges"]]); tree = cKDTree(S[:, :2]); hit = 0
for n_, L in I.items():
    P = np.array([x[:2] for x in L]); d, j = tree.query(P, 8); hit += ((d - S[j, 2]).min(1) < .25).sum()
check(hit == 0, f"no object origin stands on a road ({hit} of {sum(map(len, I.values()))})")
u = 0; tot = 0
for n_, L in I.items():
    P = np.array([x[:3] for x in L]); z, _, _ = down(P[:, :2]); dz = P[:, 2] - z; tol = 3.0 if n_[:3] in ("low", "mid", "tow", "lig") else .8; b_ = np.abs(dz) > tol; u += b_.sum(); tot += len(P)
    if b_.any(): print(f"        {n_}: {b_.sum()} off by {dz[b_].min():.2f}..{dz[b_].max():.2f} m, e.g. {P[b_][0]}")
check(u == 0, f"objects sit on the ground ({u} of {tot} floating or buried)")
print(f"{time.time() - t0:.1f}s, {fails} failed"); sys.exit(fails > 0)
