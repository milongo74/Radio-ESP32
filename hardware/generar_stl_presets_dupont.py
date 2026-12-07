"""
Generador paramétrico del soporte 3D (STL) para la barra de 5 botones de Presets (12x12 mm, paso 20 mm)
CON HUECOS DUPONT HEMBRA (3.0 x 3.0 mm) en diagonal para conectar cables directamente sin soldar.
Malla 100% cerrada (watertight 2-manifold), sin soportes.
"""

import os
import struct
import numpy as np
from scipy.spatial import Delaunay
from matplotlib.path import Path


def make_circle(cx: float, cy: float, r: float, n: int = 40) -> np.ndarray:
    ang = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return np.column_stack([cx + r * np.cos(ang), cy + r * np.sin(ang)])


def make_rect_loop(cx: float, cy: float, w: float, h: float, r: float = 0.8, step: float = 0.25) -> np.ndarray:
    hw, hh = w / 2.0, h / 2.0
    pts = []
    corners = [
        (cx + hw - r, cy + hh - r, 0.0, 0.5 * np.pi),
        (cx - hw + r, cy + hh - r, 0.5 * np.pi, np.pi),
        (cx - hw + r, cy - hh + r, np.pi, 1.5 * np.pi),
        (cx + hw - r, cy - hh + r, 1.5 * np.pi, 2.0 * np.pi),
    ]
    n_corner = max(6, int(np.ceil(0.5 * np.pi * r / step)))
    for i, (ox, oy, a0, a1) in enumerate(corners):
        ang = np.linspace(a0, a1, n_corner, endpoint=False)
        for a in ang:
            pts.append([ox + r * np.cos(a), oy + r * np.sin(a)])
        nx, ny, na0, _ = corners[(i + 1) % 4]
        p_start = np.array([ox + r * np.cos(a1), oy + r * np.sin(a1)])
        p_end = np.array([nx + r * np.cos(na0), ny + r * np.sin(na0)])
        dist = np.linalg.norm(p_end - p_start)
        n_seg = max(1, int(np.ceil(dist / step)))
        for k in range(n_seg):
            t = k / n_seg
            pts.append((1 - t) * p_start + t * p_end)
    return np.array(pts)


def make_outer_bar_with_center_ears(
    bar_w: float = 116.0, bar_h: float = 20.0, end_r: float = 5.0, step: float = 0.35
) -> np.ndarray:
    hw = bar_w / 2.0
    hh = bar_h / 2.0
    r_ear = 7.0
    cy_ear = hh - 0.5  # 9.5 mm -> extremo de orejeta en Y = ±16.5 mm
    x_int = np.sqrt(r_ear**2 - (hh - cy_ear) ** 2)
    ang_int = np.arcsin((hh - cy_ear) / r_ear)

    pts = []

    def add_seg(p0, p1):
        p0, p1 = np.array(p0), np.array(p1)
        d = np.linalg.norm(p1 - p0)
        n = max(1, int(np.ceil(d / step)))
        for k in range(n):
            pts.append((1 - k / n) * p0 + (k / n) * p1)

    def add_arc(cx, cy, r, a0, a1):
        arc_len = abs(a1 - a0) * r
        n = max(12, int(np.ceil(arc_len / step)))
        for a in np.linspace(a0, a1, n, endpoint=False):
            pts.append(np.array([cx + r * np.cos(a), cy + r * np.sin(a)]))

    add_arc(hw - end_r, hh - end_r, end_r, 0.0, 0.5 * np.pi)
    add_seg((hw - end_r, hh), (x_int, hh))
    add_arc(0.0, cy_ear, r_ear, ang_int, np.pi - ang_int)
    add_seg((-x_int, hh), (-hw + end_r, hh))
    add_arc(-hw + end_r, hh - end_r, end_r, 0.5 * np.pi, np.pi)
    add_seg((-hw, hh - end_r), (-hw, -hh + end_r))
    add_arc(-hw + end_r, -hh + end_r, end_r, np.pi, 1.5 * np.pi)
    add_seg((-hw + end_r, -hh), (-x_int, -hh))
    add_arc(0.0, -cy_ear, r_ear, np.pi + ang_int, 2 * np.pi - ang_int)
    add_seg((x_int, -hh), (hw - end_r, -hh))
    add_arc(hw - end_r, -hh + end_r, end_r, 1.5 * np.pi, 2.0 * np.pi)
    add_seg((hw, -hh + end_r), (hw, hh - end_r))
    return np.array(pts)


def triangulate_domain(outer_loop: np.ndarray, hole_loops: list) -> tuple:
    all_pts = [outer_loop] + hole_loops
    pts = np.vstack(all_pts)
    tri = Delaunay(pts)
    simplices = tri.simplices
    outer_path = Path(outer_loop)
    hole_paths = [Path(h) for h in hole_loops]
    centroids = pts[simplices].mean(axis=1)
    inside = outer_path.contains_points(centroids)
    for hp in hole_paths:
        inside &= ~hp.contains_points(centroids)

    a = pts[simplices[:, 0]]
    b = pts[simplices[:, 1]]
    c = pts[simplices[:, 2]]
    areas = 0.5 * np.abs((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]))
    inside &= areas > 1e-5

    valid_tris = simplices[inside].copy()
    for i in range(len(valid_tris)):
        pa, pb, pc = pts[valid_tris[i]]
        if (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0]) < 0:
            valid_tris[i, 1], valid_tris[i, 2] = valid_tris[i, 2], valid_tris[i, 1]
    return pts, valid_tris


def build_presets_dupont_mesh(z_pocket: float = 1.6, z_frame: float = 3.0) -> tuple:
    pin_r = 0.80        # Ø1.60 mm para las 2 patillas de apoyo no cableadas
    dupont_size = 3.00  # Cuadrado 3.0 x 3.0 mm (conector Dupont hembra 2.54 mm + holgura FDM)
    dupont_r = 0.45
    m3_r = 1.60         # Ø3.20 mm para tornillos M3

    centers_x = [-40.0, -20.0, 0.0, 20.0, 40.0]
    pockets = []
    dupont_holes_all = []
    pin_holes_all = []
    holes_per_pocket = []

    for cx in centers_x:
        # Cajeado ampliado a 17.2 x 13.0 mm para dar holgura completa a los huecos Dupont en cx ± 6.25 (±1.50 = ±7.75)
        pockets.append(make_rect_loop(cx, 0.0, 17.2, 13.0, r=0.8, step=0.35))
        d_holes = []
        p_holes = []
        for dx, dy in [(-6.25, 2.50), (6.25, -2.50)]:
            d_holes.append(make_rect_loop(cx + dx, dy, dupont_size, dupont_size, r=dupont_r, step=0.22))
        for dx, dy in [(-6.25, -2.50), (6.25, 2.50)]:
            p_holes.append(make_circle(cx + dx, dy, pin_r, n=32))
        dupont_holes_all.extend(d_holes)
        pin_holes_all.extend(p_holes)
        holes_per_pocket.append(d_holes + p_holes)

    m3_coords = [(-53.0, 0.0), (53.0, 0.0), (0.0, 11.5), (0.0, -11.5)]
    m3_holes = [make_circle(mx, my, m3_r, n=48) for (mx, my) in m3_coords]
    outer_loop = make_outer_bar_with_center_ears(bar_w=116.0, bar_h=20.0, end_r=5.0, step=0.35)

    triangles_3d = []

    def add_tri(p0, p1, p2):
        triangles_3d.append((p0, p1, p2))

    def add_wall(loop, z_low, z_high, outward_ccw=True):
        n = len(loop)
        for i in range(n):
            p0, p1 = loop[i], loop[(i + 1) % n]
            b0, b1 = (p0[0], p0[1], z_low), (p1[0], p1[1], z_low)
            t0, t1 = (p0[0], p0[1], z_high), (p1[0], p1[1], z_high)
            if outward_ccw:
                add_tri(b0, b1, t1)
                add_tri(b0, t1, t0)
            else:
                add_tri(b0, t1, b1)
                add_tri(b0, t0, t1)

    pocket_meshes = []
    for p_loop, holes in zip(pockets, holes_per_pocket):
        pts_p, tris_p = triangulate_domain(p_loop, holes)
        pocket_meshes.append((pts_p, tris_p))
        for t in tris_p:
            a, b, c = pts_p[t[0]], pts_p[t[1]], pts_p[t[2]]
            add_tri((a[0], a[1], 0.0), (c[0], c[1], 0.0), (b[0], b[1], 0.0))
            add_tri((a[0], a[1], z_pocket), (b[0], b[1], z_pocket), (c[0], c[1], z_pocket))
        for h in holes:
            add_wall(h, 0.0, z_pocket, outward_ccw=False)
        if abs(z_frame - z_pocket) > 1e-6:
            add_wall(p_loop, z_pocket, z_frame, outward_ccw=False)

    pts_f, tris_f = triangulate_domain(outer_loop, pockets + m3_holes)
    for t in tris_f:
        a, b, c = pts_f[t[0]], pts_f[t[1]], pts_f[t[2]]
        add_tri((a[0], a[1], 0.0), (c[0], c[1], 0.0), (b[0], b[1], 0.0))
        add_tri((a[0], a[1], z_frame), (b[0], b[1], z_frame), (c[0], c[1], z_frame))

    add_wall(outer_loop, 0.0, z_frame, outward_ccw=True)
    for h in m3_holes:
        add_wall(h, 0.0, z_frame, outward_ccw=False)

    return triangles_3d, outer_loop, pockets, dupont_holes_all, pin_holes_all, m3_holes, pocket_meshes, (pts_f, tris_f)


def write_binary_stl(filename: str, triangles: list) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(filename)), exist_ok=True)
    with open(filename, "wb") as f:
        header = b"5-Preset Buttons Support Bar DUPONT - Radio ESP32 (mm)".ljust(80, b"\x00")
        f.write(header)
        f.write(struct.pack("<I", len(triangles)))
        for p0, p1, p2 in triangles:
            v0 = np.array(p0, dtype=np.float64)
            v1 = np.array(p1, dtype=np.float64)
            v2 = np.array(p2, dtype=np.float64)
            n = np.cross(v1 - v0, v2 - v0)
            norm = np.linalg.norm(n)
            if norm > 0:
                n /= norm
            f.write(
                struct.pack(
                    "<12fH",
                    float(n[0]), float(n[1]), float(n[2]),
                    float(v0[0]), float(v0[1]), float(v0[2]),
                    float(v1[0]), float(v1[1]), float(v1[2]),
                    float(v2[0]), float(v2[1]), float(v2[2]),
                    0,
                )
            )


def verify_manifold(triangles: list, name: str) -> None:
    def q(p):
        return (round(p[0], 4), round(p[1], 4), round(p[2], 4))

    he = {}
    for p0, p1, p2 in triangles:
        q0, q1, q2 = q(p0), q(p1), q(p2)
        for u, v in [(q0, q1), (q1, q2), (q2, q0)]:
            he[(u, v)] = he.get((u, v), 0) + 1
    dup = sum(1 for c in he.values() if c != 1)
    unm = sum(1 for (u, v) in he if he.get((v, u), 0) != 1)
    print(f"[{name}] tris={len(triangles)}, half-edges={len(he)}, duplicate={dup}, unmatched={unm}")
    assert dup == 0 and unm == 0, f"Malla no cerrada en {name}!"


if __name__ == "__main__":
    base_dir = os.path.dirname(os.path.abspath(__file__))
    tris_ref, *_ = build_presets_dupont_mesh(1.6, 3.0)
    verify_manifold(tris_ref, "soporte_presets_5btn_dupont.stl")
    write_binary_stl(os.path.join(base_dir, "soporte_presets_5btn_dupont.stl"), tris_ref)
    print("STL presets Dupont generado correctamente.")
