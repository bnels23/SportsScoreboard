"""Small orthographic software renderer (painter's algorithm) for manifold3d solids.

World axes follow the enclosure generator: X = across, Y = up (bottom of display = 0), Z = depth (0 = front bezel, +Z = rear).
"""
import math
import numpy as np
import trimesh
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import matplotlib.colors as mcolors
from matplotlib.collections import PolyCollection
from matplotlib.patches import Patch
from PIL import Image, ImageDraw, ImageFont
import manifold3d as m3d


def to_tm(m):
    mesh = m.to_mesh()
    v = np.array(mesh.vert_properties[:, :3], dtype=np.float64)
    f = np.array(mesh.tri_verts, dtype=np.int64)
    return v, f


def S(m, color, bias=0.0, edge=None):
    """A drawable spec."""
    return dict(m=m, color=color, bias=bias, edge=edge)


def _unit(v):
    v = np.asarray(v, dtype=float)
    return v / np.linalg.norm(v)


def _basis(cam, up):
    cam = _unit(cam)
    right = _unit(np.cross(up, cam))
    upv = np.cross(cam, right)
    return cam, right, upv


def _prep(specs, max_edge):
    out = []
    for s in specs:
        m = s["m"]
        if m.is_empty():
            continue
        v, f = to_tm(m)
        if max_edge:
            v, f = trimesh.remesh.subdivide_to_size(v, f, max_edge=max_edge, max_iter=9)
        out.append((v, f, s))
    return out


def render(specs, cam, up=(0, 1, 0), width=1100, max_edge=5.0, title=None, labels=None,
           arrows=None, extent=None, pad=0.07, legend=None, dpi=130, title_color="#0f172a", _depth=0):
    cam, right, upv = _basis(cam, np.array(up, dtype=float))
    L1 = _unit(0.55 * cam + 0.65 * upv - 0.45 * right)
    L2 = _unit(0.65 * cam + 0.1 * upv + 0.7 * right)
    prepped = _prep(specs, max_edge)

    polys, cols, keys = [], [], []
    allpts = []
    dmin, dmax = 1e9, -1e9
    for v, f, s in prepped:
        d = v @ cam
        dmin, dmax = min(dmin, d.min()), max(dmax, d.max())
    for v, f, s in prepped:
        tri = v[f]
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        ln = np.linalg.norm(n, axis=1, keepdims=True)
        n = np.divide(n, ln, out=np.zeros_like(n), where=ln > 1e-12)
        vis = (n @ cam) > 1e-6
        if not vis.any():
            continue
        tri, n = tri[vis], n[vis]
        shade = 0.40 + 0.46 * np.clip(n @ L1, 0, 1) + 0.22 * np.clip(n @ L2, 0, 1)
        cen = tri.mean(axis=1)
        dep = cen @ cam
        t = (dep - dmin) / max(dmax - dmin, 1e-6)
        shade = np.clip(shade * (0.86 + 0.14 * t), 0.2, 1.08)
        base = np.array(mcolors.to_rgb(s["color"]))
        fc = np.clip(base[None, :] * shade[:, None], 0, 1)
        p2 = np.stack([tri @ right, tri @ upv], axis=-1)  # (n,3,2)
        polys.append(p2)
        cols.append(fc)
        keys.append(dep + s["bias"])
        allpts.append(p2.reshape(-1, 2))
    polys = np.concatenate(polys)
    cols = np.concatenate(cols)
    keys = np.concatenate(keys)
    order = np.argsort(keys)
    polys, cols = polys[order], cols[order]

    pts = np.concatenate(allpts)
    if extent is None:
        x0, y0 = pts.min(axis=0)
        x1, y1 = pts.max(axis=0)
        px, py = (x1 - x0) * pad + 2, (y1 - y0) * pad + 2
        extent = (x0 - px, x1 + px, y0 - py - (8 if legend else 0), y1 + py + (6 if title else 0))
    ex0, ex1, ey0, ey1 = extent
    w_in = width / dpi
    h_in = w_in * (ey1 - ey0) / (ex1 - ex0)
    fig = plt.figure(figsize=(w_in, h_in), dpi=dpi, facecolor="white")
    ax = fig.add_axes([0, 0, 1, 1])
    ax.set_xlim(ex0, ex1)
    ax.set_ylim(ey0, ey1)
    ax.set_axis_off()
    pc = PolyCollection(polys, facecolors=cols, edgecolors=cols, linewidths=0.35, antialiaseds=True)
    ax.add_collection(pc)

    def proj(p):
        p = np.asarray(p, dtype=float)
        return (float(p @ right), float(p @ upv))

    for a in (arrows or []):
        p0, p1 = proj(a[0]), proj(a[1])
        col = a[2] if len(a) > 2 else "#0f172a"
        ax.annotate("", xy=p1, xytext=p0, arrowprops=dict(arrowstyle="-|>", color=col, lw=2.6,
                                                          mutation_scale=22, shrinkA=0, shrinkB=0))
    for lb in (labels or []):
        # (target3d, text, color, (dx, dy) in screen mm)
        tgt, text, col, off = lb
        tx, ty = proj(tgt)
        ax.annotate(text, xy=(tx, ty), xytext=(tx + off[0], ty + off[1]), fontsize=9.5, color="white",
                    fontweight="bold", ha="center", va="center",
                    bbox=dict(boxstyle="round,pad=0.35", fc=col, ec="white", lw=1.2),
                    arrowprops=dict(arrowstyle="-", color=col, lw=1.8, shrinkA=0, shrinkB=0))
        ax.plot([tx], [ty], marker="o", ms=5, color=col, mec="white", mew=1.0, zorder=10)
    if title:
        ax.text((ex0 + ex1) / 2, ey1 - 1.2, title, ha="center", va="top", fontsize=13, fontweight="bold",
                color=title_color)
    if legend:
        handles = [Patch(fc=c, ec="none", label=l) for c, l in legend]
        ax.legend(handles=handles, loc="lower center", ncol=len(handles), frameon=False, fontsize=9.5,
                  bbox_to_anchor=(0.5, 0.0), handlelength=1.1, columnspacing=1.4)
    fig.canvas.draw()
    if _depth < 4 and (labels or legend):
        rend = fig.canvas.get_renderer()
        inv = ax.transData.inverted()
        lx0, lx1, ly0, ly1 = ex0, ex1, ey0, ey1
        for t in ax.texts:
            bbx = t.get_window_extent(rend)
            (a0, b0), (a1, b1) = inv.transform([(bbx.x0, bbx.y0), (bbx.x1, bbx.y1)])
            lx0, lx1, ly0, ly1 = min(lx0, a0 - 2), max(lx1, a1 + 2), min(ly0, b0 - 2), max(ly1, b1 + 2)
        if (lx0, lx1, ly0, ly1) != (ex0, ex1, ey0, ey1):
            plt.close(fig)
            return render(specs, cam, up, width, max_edge, title, labels, arrows, (lx0, lx1, ly0, ly1), pad, legend, dpi, title_color, _depth=_depth + 1)
    buf = np.asarray(fig.canvas.buffer_rgba())[:, :, :3].copy()
    plt.close(fig)
    return Image.fromarray(buf), extent


def side_by_side(img_a, img_b, label_a, label_b, col_a="#ef4444", col_b="#10b981", out=None, gap=24, bar=46):
    h = max(img_a.height, img_b.height)
    W = img_a.width + img_b.width + gap
    canvas = Image.new("RGB", (W, h + bar), "white")
    d = ImageDraw.Draw(canvas)
    try:
        f = ImageFont.truetype("arialbd.ttf", 26)
    except Exception:
        f = ImageFont.load_default()
    d.rectangle([0, 0, img_a.width, bar - 6], fill=col_a)
    d.rectangle([img_a.width + gap, 0, W, bar - 6], fill=col_b)
    d.text((16, 6), label_a, fill="white", font=f)
    d.text((img_a.width + gap + 16, 6), label_b, fill="white", font=f)
    canvas.paste(img_a, (0, bar))
    canvas.paste(img_b, (img_a.width + gap, bar))
    if out:
        canvas.save(out, optimize=True)
    return canvas


def add_banner(img, text, color, out=None, bar=46):
    canvas = Image.new("RGB", (img.width, img.height + bar), "white")
    d = ImageDraw.Draw(canvas)
    try:
        f = ImageFont.truetype("arialbd.ttf", 26)
    except Exception:
        f = ImageFont.load_default()
    d.rectangle([0, 0, img.width, bar - 6], fill=color)
    d.text((16, 6), text, fill="white", font=f)
    canvas.paste(img, (0, bar))
    if out:
        canvas.save(out, optimize=True)
    return canvas
