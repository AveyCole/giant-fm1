"""Giant FM-1: the wind-up walker's model -> src/robot.bin (embedded in the app).

The model: "Vintage Toy Robot" by Tom Scudder, https://sketchfab.com/3d-models/vintage-toy-robot-7780d6de101b47e085fc5397f7e33701
licensed CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/). Its parts are joined into one mesh, scaled to a
toy's height with its feet at 0, and its colour texture is shrunk to 512 x 512.

  python tools/robot/make_robot.py

The file: "ROBO", u32 vertices, u32 indices, u32 texture width, u32 height; then the vertices (12 floats each: position,
normal, uv, colour rgba as the app's GfxVtx), the u32 indices, then the texture's RGBA bytes, rows top to bottom.
"""
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

HEIGHT = 0.11            # metres, head to feet
TEX = 512
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "vintage_toy_robot.glb")
OUT = os.path.join(HERE, "..", "..", "src", "robot.bin")

COMP = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def main():
    d = open(SRC, "rb").read()
    jl = struct.unpack("<I", d[12:16])[0]
    j = json.loads(d[20:20 + jl])
    bin_off = 20 + jl + 8
    blob = d[bin_off:]

    def view(i):
        bv = j["bufferViews"][i]
        o = bv.get("byteOffset", 0)
        return blob[o:o + bv["byteLength"]], bv.get("byteStride")

    def acc(i):
        a = j["accessors"][i]
        raw, stride = view(a["bufferView"])
        dt, nc = COMP[a["componentType"]], NCOMP[a["type"]]
        o, n = a.get("byteOffset", 0), a["count"]
        isz = np.dtype(dt).itemsize * nc
        if stride and stride != isz:
            rows = [np.frombuffer(raw, dt, nc, o + k * stride) for k in range(n)]
            return np.array(rows)
        return np.frombuffer(raw, dt, n * nc, o).reshape(n, nc) if nc > 1 else np.frombuffer(raw, dt, n, o)

    def local(nd):
        if "matrix" in nd:
            return np.array(nd["matrix"], dtype=np.float64).reshape(4, 4).T
        m = np.eye(4)
        if "scale" in nd: m = np.diag(list(nd["scale"]) + [1]) @ m
        if "rotation" in nd:
            x, y, z, w = nd["rotation"]
            r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
            rm = np.eye(4); rm[:3, :3] = r; m = rm @ m
        if "translation" in nd:
            t = np.eye(4); t[:3, 3] = nd["translation"]; m = t @ m
        return m

    P, N, T, I = [], [], [], []
    base = 0

    def walk(ni, parent):
        nonlocal base
        nd = j["nodes"][ni]
        m = parent @ local(nd)
        if "mesh" in nd:
            for pr in j["meshes"][nd["mesh"]]["primitives"]:
                p = acc(pr["attributes"]["POSITION"]).astype(np.float64)
                n = acc(pr["attributes"]["NORMAL"]).astype(np.float64)
                t = acc(pr["attributes"]["TEXCOORD_0"]).astype(np.float64)
                ix = acc(pr["indices"]).astype(np.uint32)
                p = (np.c_[p, np.ones(len(p))] @ m.T)[:, :3]
                nm = np.linalg.inv(m[:3, :3]).T
                n = n @ nm.T
                n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
                P.append(p); N.append(n); T.append(t); I.append(ix + base)
                base += len(p)
        for c in nd.get("children", []):
            walk(c, m)

    for r in j["scenes"][j.get("scene", 0)]["nodes"]:
        walk(r, np.eye(4))
    P, N, T, I = np.vstack(P), np.vstack(N), np.vstack(T), np.concatenate(I)
    lo, hi = P.min(0), P.max(0)
    s = HEIGHT / (hi[1] - lo[1])
    P = (P - np.array([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2])) * s
    print("size (m):", np.round((hi - lo) * s, 3), "vertices", len(P), "indices", len(I))

    img = j["images"][j["textures"][j["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
    raw, _ = view(img["bufferView"])
    tex = Image.open(io.BytesIO(raw)).convert("RGBA").resize((TEX, TEX), Image.LANCZOS)

    V = np.zeros((len(P), 12), np.float32)
    V[:, 0:3] = P; V[:, 3:6] = N; V[:, 6:8] = T; V[:, 8:11] = 1.0
    out = bytearray(b"ROBO" + struct.pack("<IIII", len(V), len(I), TEX, TEX))
    out += V.tobytes() + I.astype(np.uint32).tobytes() + tex.tobytes()
    open(OUT, "wb").write(out)
    print(f"robot: {len(out)} bytes -> {os.path.normpath(OUT)}")


if __name__ == "__main__":
    sys.exit(main())
