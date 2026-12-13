#!/usr/bin/env python3
"""Доводка .gcode.3mf после CLI: id модели принтера (A1 = N2S) и превью-картинки."""
import sys, zipfile, io, re, struct, numpy as np
import matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
src, model_id, stls = sys.argv[1], sys.argv[2], sys.argv[3:]
parts = []; x0 = 0.0
for stl in stls:
    d = open(stl, "rb").read()
    if d[:5] == b"solid" and b"facet" in d[:300]:   # OpenSCAD пишет текстовый STL
        t = np.array(re.findall(rb"vertex\s+(\S+)\s+(\S+)\s+(\S+)", d), dtype=float).reshape(-1, 3, 3)
    else:
        n = struct.unpack("<I", d[80:84])[0]
        t = np.frombuffer(d[84:84+50*n], dtype=np.dtype([("n","<3f4"),("v","<9f4"),("a","<u2")]))["v"].reshape(-1, 3, 3).astype(float)
    w = t[:, :, 0].max() - t[:, :, 0].min(); t[:, :, 0] += x0 - t[:, :, 0].min(); x0 += w + 4
    parts.append(t)
T = np.concatenate(parts)
def png(px):
    fig = plt.figure(figsize=(px/100, px/100), dpi=100); ax = fig.add_subplot(projection="3d")
    nrm = np.cross(T[:,1]-T[:,0], T[:,2]-T[:,0]); nrm /= np.linalg.norm(nrm, axis=1)[:,None] + 1e-9
    L = np.array([0.5, 0.3, 0.8]); L /= np.linalg.norm(L); k = 0.35 + 0.65*np.clip(np.abs(nrm @ L), 0, 1)
    cols = np.c_[np.outer(k, [0.56, 0.47, 1.0]), np.ones(len(k))]
    pc = Poly3DCollection(T, facecolors=cols, edgecolors=cols, linewidths=0.1)
    ax.add_collection3d(pc); c = T.reshape(-1,3); m = (c.max(0)-c.min(0)).max()/2+1; mid=(c.max(0)+c.min(0))/2
    for f,i in ((ax.set_xlim,0),(ax.set_ylim,1),(ax.set_zlim,2)): f(mid[i]-m, mid[i]+m)
    ax.view_init(30, 45); ax.set_box_aspect((1,1,1)); ax.axis("off"); fig.subplots_adjust(0,0,1,1)
    b = io.BytesIO(); fig.savefig(b, format="png", transparent=True); plt.close(fig); return b.getvalue()
zin = zipfile.ZipFile(src); files = {i.filename: zin.read(i.filename) for i in zin.infolist()}; zin.close()
si = files["Metadata/slice_info.config"].decode()
si = re.sub(r'(key="printer_model_id" value=")[^"]*(")', r'\g<1>' + model_id + r'\2', si)
files["Metadata/slice_info.config"] = si.encode()
big, small = png(512), png(128)
for k, v in {"Metadata/plate_1.png": big, "Metadata/plate_1_small.png": small,
             "Metadata/top_1.png": big, "Metadata/pick_1.png": big}.items():
    files.setdefault(k, v)
g = files["Metadata/plate_1.gcode"].decode(errors="ignore")
assert "machine: A1" in g, "start G-code is not the A1 one!"
with zipfile.ZipFile(src, "w", zipfile.ZIP_DEFLATED) as z:
    for k, v in files.items(): z.writestr(k, v)
print("fixed", src, "model_id", model_id, "files", len(files))
