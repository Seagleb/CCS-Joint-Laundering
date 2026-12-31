r"""Turns the model of the other players (art/crew) into the files that the mod loads.

  python -I pack.py <folder with crew.glb, crew_*.png, palette.json> <output folder> [texture size]

Output: crew.bin (the pieces in Unreal's axes and centimetres), color_0..7.jpg (one per player colour), orm.png, normal.png
Most pieces are stiff. These bend: sleeves that go on below the elbow, trouser legs (Thigh) that go on below the knee, Hood and Waist. The second UV
map "Follow" says in u how much each corner of them follows the part that moves: head (Hood), hips (Waist), arm (Sleeve), thigh (Thigh). 0 = it stays with
the chest, or in the case of the trouser legs with the hips. Hood and Waist need it; sleeves and legs without it follow the limb everywhere.
Axes: the GLB has Y up and the figure looks along +Z with its right hand at -X. Unreal: x forward, y right, z up.
"""
import json, os, struct, sys
import numpy as np
from PIL import Image

PIECES = ["Torso", "Head", "ThighL", "ThighR", "ShinL", "ShinR", "FootL", "FootR", "SleeveL", "SleeveR", "Hips", "Hood", "Waist"]      # the order of figure.h
ELBOW, KNEE = 30.3, 48.0                                           # cm: from the shoulder down to the elbow of the game's arms; height of the knee when there is no shin
SOFT = 2600                                                        # corners a bending piece may have without costing too much
Image.MAX_IMAGE_PIXELS = None


def read_glb(path):
    d = open(path, "rb").read()
    if d[:4] != b"glTF":
        sys.exit("not a GLB file: " + path)
    n = struct.unpack_from("<I", d, 12)[0]
    j = json.loads(d[20:20 + n])
    b = d[20 + n + 8:]

    def acc(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        t = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]]
        k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        s = v.get("byteStride", 0)
        size = np.dtype(t).itemsize * k
        if s and s != size:
            r = np.stack([np.frombuffer(b, t, k, o + q * s) for q in range(a["count"])])
        else:
            r = np.frombuffer(b, t, a["count"] * k, o).reshape(-1, k)
        if a.get("normalized"):
            r = r.astype(np.float32) / np.iinfo(t).max
        return r
    return j, acc


def ue(v):                                                        # GLB direction -> Unreal direction
    return np.stack([v[:, 2], -v[:, 0], v[:, 1]], -1)


def tangents(p, n, uv, tri):                                      # when the file has none
    e1, e2 = p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]]
    d1, d2 = uv[tri[:, 1]] - uv[tri[:, 0]], uv[tri[:, 2]] - uv[tri[:, 0]]
    det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    r = np.where(np.abs(det) < 1e-12, 0, 1 / np.where(det == 0, 1, det))[:, None]
    t, b = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) * r, (e2 * d1[:, :1] - e1 * d2[:, :1]) * r
    T, B = np.zeros_like(p), np.zeros_like(p)
    for k in range(3):
        np.add.at(T, tri[:, k], t)
        np.add.at(B, tri[:, k], b)
    T -= n * (n * T).sum(1, keepdims=True)
    T /= np.maximum(np.linalg.norm(T, axis=1, keepdims=True), 1e-9)
    w = np.sign((np.cross(n, T) * -B).sum(1))                     # the picture's "up" is towards smaller v
    return np.concatenate([T, np.where(w == 0, 1, w)[:, None]], 1)


def pieces(path):
    j, acc = read_glb(path)
    out = {}
    for nd in j["nodes"]:
        name = nd.get("name", "").split(".")[0]
        if name not in PIECES or "mesh" not in nd:
            continue
        if any(abs(x - y) > 1e-4 for x, y in zip(nd.get("rotation", [0, 0, 0, 1]), [0, 0, 0, 1])) or any(abs(x - 1) > 1e-4 for x in nd.get("scale", [1, 1, 1])):
            sys.exit(f"{name}: the object still has a rotation or a scale; apply it")
        P, N, T, U, F, I, base = [], [], [], [], [], [], 0
        for pr in j["meshes"][nd["mesh"]]["primitives"]:
            a = pr["attributes"]
            p, n, uv = acc(a["POSITION"]).astype(np.float64), acc(a["NORMAL"]).astype(np.float64), acc(a["TEXCOORD_0"]).astype(np.float64)
            tri = acc(pr["indices"]).astype(np.int64).reshape(-1, 3)
            t = acc(a["TANGENT"]).astype(np.float64) if "TANGENT" in a else tangents(p, n, uv, tri)
            if name in ("Hood", "Waist") and "TEXCOORD_1" not in a:
                sys.exit(f'{name}: the second UV map "Follow" is missing')
            f = acc(a["TEXCOORD_1"]).astype(np.float64)[:, 0] if "TEXCOORD_1" in a else np.full(len(p), float(name[:-1] in ("Sleeve", "Thigh")))
            P.append(p); N.append(n); T.append(t); U.append(uv); F.append(np.clip(f, 0, 1)); I.append(tri + base)
            base += len(p)
        p, n, t, uv, fol, tri = map(np.concatenate, (P, N, T, U, F, I))
        up = np.cross(n, t[:, :3]) * t[:, 3:]                      # where the normal map's green points
        q, m, x, y = ue(p) * 100, ue(n), ue(t[:, :3]), ue(up)
        m /= np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-9)
        flip = (np.cross(m, x) * y).sum(1) < 0
        face = np.cross(q[tri[:, 1]] - q[tri[:, 2]], q[tri[:, 0]] - q[tri[:, 2]])      # Unreal's rule for the front side
        good = ((face * (m[tri[:, 0]] + m[tri[:, 1]] + m[tri[:, 2]])).sum(1) > 0).mean()
        if good < 0.5:
            tri = tri[:, [0, 2, 1]]
            good = 1 - good
        if good < 0.97:
            print(f"  note: {name}: {100 * (1 - good):.1f}% of the triangles look away from their normals")
        piv = np.array(nd.get("translation", [0, 0, 0]), np.float64)[None]
        out[name] = (ue(piv)[0] * 100, q, m, x, flip, uv, tri, fol)
    return complete(out)


def reach(piece):                                                 # how far a piece goes down below its joint
    return -piece[1][:, 2].min()


def complete(ps):
    """checks the pieces and adds empty ones for those that a model may leave out"""
    need = ["Torso", "Head", "ThighL", "ThighR", "FootL", "FootR"]
    for a, b in (("SleeveL", "SleeveR"), ("ShinL", "ShinR")):
        if a in ps or b in ps:
            need += [a, b]
    if "Waist" in ps:
        need.append("Hips")
    if "Hips" in ps:
        need.append("SleeveL")
    miss = [x for x in need if x not in ps]
    if miss:
        sys.exit("missing in the GLB: " + ", ".join(miss))
    none = lambda *at: (np.array(at, np.float64), np.zeros((0, 3)), np.zeros((0, 3)), np.zeros((0, 3)), np.zeros(0, bool), np.zeros((0, 2)), np.zeros((0, 3), np.int64), np.zeros(0))
    for c, y in (("L", -1), ("R", 1)):
        hip, foot = ps["Thigh" + c][0], ps["Foot" + c][0]
        if "Shin" + c not in ps:
            if reach(ps["Thigh" + c]) < hip[2] - KNEE + 12:
                sys.exit(f"Shin{c} is missing, and Thigh{c} ends above or at the knee")
            ps["Shin" + c] = none(hip[0], hip[1], KNEE)
        ps.setdefault("Sleeve" + c, none(0.7, 20 * y, 148))
        if soft(ps, "Thigh" + c) and max(abs(ps[q + c][0][k] - hip[k]) for q in ("Shin", "Foot") for k in (0, 1)) > 0.05:
            sys.exit(f"Thigh{c} bends at the knee: its origin and that of Foot{c} (and Shin{c}) must be exactly above each other")
    ps.setdefault("Hips", none(*ps["Torso"][0]))
    ps.setdefault("Hood", none(*ps["Head"][0]))
    ps.setdefault("Waist", none(*ps["Hips"][0]))
    for a, b in (("Hood", "Head"), ("Waist", "Hips")):
        if np.abs(ps[a][0] - ps[b][0]).max() > 0.05:
            sys.exit(f"{a} must have the same origin as {b}")
    return ps


def soft(ps, name):                                               # does it bend? The mod decides by the same rule (figure.cpp, share)
    if len(ps[name][1]) == 0:
        return False
    if name in ("Hood", "Waist"):
        return True
    if name.startswith("Sleeve"):
        return reach(ps[name]) >= ELBOW + 12
    return name.startswith("Thigh") and reach(ps[name]) >= ps[name][0][2] - ps["Shin" + name[-1]][0][2] + 12


def write(ps, path):
    w = [b"CCF2", struct.pack("<I", len(PIECES))]
    nt = nv = 0
    lo, hi = np.full(3, 1e9), np.full(3, -1e9)
    for name in PIECES:
        piv, q, m, x, flip, uv, tri, fol = ps[name]
        w += [name.encode().ljust(16, b"\0"), struct.pack("<3f2I", *piv, len(q), len(tri))] + [a.astype("<f4").tobytes() for a in (q, m, x, flip, uv, fol)] + [tri.astype("<u4").tobytes()]
        if not len(q):
            continue
        nv += len(q); nt += len(tri)
        lo, hi = np.minimum(lo, (q + piv).min(0)), np.maximum(hi, (q + piv).max(0))
        bends = soft(ps, name)
        print(f"  {name:7s} joint {piv[0]:6.1f} {piv[1]:6.1f} {piv[2]:6.1f}   {len(tri):6d} triangles" + (f"   bends, {len(q)} corners" if bends else ""))
        if bends and len(q) > SOFT:
            print(f"  note: {name} should not have more than {SOFT} corners, the mod has to move each of them")
        if bends and (fol.min() > 0.02 and fol.min() < 1 or fol.max() < 0.98):
            print(f"  note: {name}: Follow goes from {fol.min():.2f} to {fol.max():.2f} instead of 0 to 1")
        if bends and name[:-1] in ("Sleeve", "Thigh"):
            low = -q[fol < 0.999][:, 2].min() if (fol < 0.999).any() else 0
            if low > (ELBOW - 8 if name[0] == "S" else piv[2] - ps["Shin" + name[-1]][0][2] - 11):
                print(f"  note: {name}: Follow is below 1 as far as {low:.0f} cm below the origin; that is too near the joint")
    open(path, "wb").write(b"".join(w))
    print(f"  {nt} triangles, {nv} corners, from {lo.round(1)} to {hi.round(1)} cm")


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(np.maximum(c, 0), 1 / 2.4) - 0.055)


def picture(path, mode, size):
    im = Image.open(path).convert(mode)
    return im if im.size == (size, size) else im.resize((size, size), Image.LANCZOS)


def main(src, dst, size=2048):
    os.makedirs(dst, exist_ok=True)
    write(pieces(os.path.join(src, "crew.glb")), os.path.join(dst, "crew.bin"))
    base = srgb_to_lin(np.asarray(picture(os.path.join(src, "crew_basecolor.png"), "RGB", size), np.float32) / 255)
    tint = np.asarray(picture(os.path.join(src, "crew_tint.png"), "L", size), np.float32)[..., None] / 255
    pal = json.load(open(os.path.join(src, "palette.json"), encoding="utf-8"))
    cols = pal if isinstance(pal, list) else pal.get("colors") or pal.get("players") or list(pal.values())
    cols = [c.get("hex", c.get("srgb")) if isinstance(c, dict) else c for c in cols][:8]
    if len(cols) != 8:
        sys.exit("palette.json needs eight colours")
    rgb = [srgb_to_lin(np.array([int(c.lstrip("#")[k:k + 2], 16) for k in (0, 2, 4)], np.float32) / 255) for c in cols]
    for k, c in enumerate(rgb):
        a = lin_to_srgb(base * (1 + tint * (c - 1)))
        Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(dst, f"color_{k}.jpg"), quality=92, subsampling=0)
    # The game's import function takes every 8 bit picture for sRGB and turns it into linear light, so data maps are stored the other way round.
    for a, b in (("crew_orm.png", "orm.png"), ("crew_normal.png", "normal.png")):
        v = np.asarray(picture(os.path.join(src, a), "RGB", size), np.float32) / 255
        if b == "normal.png" and size != 0:
            n = v * 2 - 1
            n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
            v = n * 0.5 + 0.5
        Image.fromarray((np.clip(lin_to_srgb(v), 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(dst, b), optimize=True)
    with open(os.path.join(dst, "colors.txt"), "w", newline="\n") as f:                      # linear light, for the name tags and the sleeves
        for c in rgb:
            f.write("%.5f %.5f %.5f\n" % tuple(c))
    print(f"  textures {size} x {size}, {sum(os.path.getsize(os.path.join(dst, f)) for f in os.listdir(dst)) // 1024} KB")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 2048)
