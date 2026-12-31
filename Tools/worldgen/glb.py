"""Minimal GLB writer. Input is Unreal-axis metres; glTF stores (x, z, y), which Unreal's importer maps straight back."""
import json, struct, numpy as np

def write_glb(path, prims, name):
    """prims: list of dict(mat, v[n,3], f[m,3], uv[n,2], n[n,3] or None, c[n,4] uint8 or None, uv1)"""
    blob = bytearray(); views, acc, out, mats = [], [], [], []
    def add(a, comp, typ, target=None, mm=False, norm=False):
        while len(blob) % 4: blob.append(0)
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=a.nbytes, **({"target": target} if target else {}))); blob.extend(a.tobytes())
        d = dict(bufferView=len(views) - 1, componentType=comp, count=len(a) if typ != "SCALAR" else a.size, type=typ)
        if mm: d["min"] = a.min(0).tolist(); d["max"] = a.max(0).tolist()
        if norm: d["normalized"] = True
        acc.append(d); return len(acc) - 1
    for p in prims:
        if len(p["f"]) == 0: continue
        v = np.asarray(p["v"], np.float32)[:, [0, 2, 1]]; f = np.asarray(p["f"], np.uint32).copy(); n = p.get("n")
        fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        if n is not None:                                 # wind every face to agree with its shading normal
            n = np.asarray(n, np.float32)[:, [0, 2, 1]]; bad = (fn * n[f].sum(1)).sum(1) < 0; f[bad] = f[bad][:, ::-1]
        else:                                             # faces arrive wound counter-clockwise in right-handed XYZ
            f = f[:, ::-1]; fn = -fn; n = np.zeros_like(v)
            for k in range(3): np.add.at(n, f[:, k], fn)
        n = n / np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]; n[np.linalg.norm(n, axis=1) < .5] = (0, 1, 0)
        at = dict(POSITION=add(v, 5126, "VEC3", 34962, True), NORMAL=add(n.astype(np.float32), 5126, "VEC3", 34962), TEXCOORD_0=add(np.asarray(p["uv"], np.float32), 5126, "VEC2", 34962))
        if p.get("c") is not None: at["COLOR_0"] = add(np.asarray(p["c"], np.uint8), 5121, "VEC4", 34962, norm=True)
        if p["mat"] not in mats: mats.append(p["mat"])
        out.append(dict(attributes=at, indices=add(f.ravel().astype(np.uint32), 5125, "SCALAR", 34963), material=mats.index(p["mat"])))
    while len(blob) % 4: blob.append(0)
    g = dict(asset=dict(version="2.0", generator="saltline worldgen"), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0, name=name)], meshes=[dict(name=name, primitives=out)],
             materials=[dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.6, .6, .6, 1], metallicFactor=0, roughnessFactor=.8)) for m in mats], accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(blob))])
    j = json.dumps(g, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(blob))); fh.write(struct.pack("<II", len(j), 0x4E4F534A)); fh.write(j); fh.write(struct.pack("<II", len(blob), 0x004E4942)); fh.write(blob)
