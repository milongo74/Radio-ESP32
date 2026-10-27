"""
Generador paramétrico del soporte 3D (STL) para la botonera de navegación de 5 direcciones.
Genera mallas 100% cerradas (watertight 2-manifold) listas para laminar e imprimir sin soportes.
"""

import os
import struct
import numpy as np
from scipy.spatial import Delaunay
from matplotlib.path import Path


def make_circle(cx: float, cy: float, r: float, n: int = 48) -> np.ndarray:
    ang = np.linspace(0, 2 * np.pi, n, endpoint=False)
    return np.column_stack([cx + r * np.cos(ang), cy + r * np.sin(ang)])


def make_rounded_rect(w: float, h: float, r: float, step: float = 0.35) -> np.ndarray:
    hw, hh = w / 2.0, h / 2.0
    pts = []
    corners = [
        (hw - r, hh - r, 0.0, 0.5 * np.pi),
        (-hw + r, hh - r, 0.5 * np.pi, np.pi),
        (-hw + r, -hh + r, np.pi, 1.5 * np.pi),
        (hw - r, -hh + r, 1.5 * np.pi, 2.0 * np.pi),
    ]
    n_corner = max(14, int(np.ceil(0.5 * np.pi * r / step)))
    for i, (cx, cy, a0, a1) in enumerate(corners):
        ang = np.linspace(a0, a1, n_corner, endpoint=False)
        for a in ang:
            pts.append([cx + r * np.cos(a), cy + r * np.sin(a)])
        nx, ny, na0, _ = corners[(i + 1) % 4]
        p_start = np.array([cx + r * np.cos(a1), cy + r * np.sin(a1)])
        p_end = np.array([nx + r * np.cos(na0), ny + r * np.sin(na0)])
        dist = np.linalg.norm(p_end - p_start)
        n_seg = max(1, int(np.ceil(dist / step)))
        for k in range(n_seg):
            t = k / n_seg
            pts.append((1 - t) * p_start + t * p_end)
    return np.array(pts)


def make_pocket_boundary(
    r_circ: float = 18.60,
    arm_half_w: float = 6.60,
    arm_half_l: float = 19.65,
    step: float = 0.30,
) -> np.ndarray:
    y_int = np.sqrt(r_circ**2 - arm_half_w**2)
    ang_int = np.arctan2(arm_half_w, y_int)
    pts = []
    for k in range(4):
        rot = k * (0.5 * np.pi)
        c, s = np.cos(rot), np.sin(rot)

        def tr(x, y):
            return np.array([c * x - s * y, s * x + c * y])

        n1 = max(4, int(np.ceil((arm_half_l - y_int) / step)))
        for x in np.linspace(y_int, arm_half_l, n1, endpoint=False):
            pts.append(tr(x, -arm_half_w))
        n2 = max(8, int(np.ceil((2 * arm_half_w) / step)))
        for y in np.linspace(-arm_half_w, arm_half_w, n2, endpoint=False):
            pts.append(tr(arm_half_l, y))
        for x in np.linspace(arm_half_l, y_int, n1, endpoint=False):
            pts.append(tr(x, arm_half_w))
        a_start = rot + ang_int
        a_end = rot + 0.5 * np.pi - ang_int
        arc_len = r_circ * (a_end - a_start)
        n_arc = max(10, int(np.ceil(arc_len / step)))
        for a in np.linspace(a_start, a_end, n_arc, endpoint=False):
            pts.append(np.array([r_circ * np.cos(a), r_circ * np.sin(a)]))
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

    valid_tris = simplices[inside].copy()
    for i in range(len(valid_tris)):
        a, b, c = pts[valid_tris[i]]
        if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) < 0:
            valid_tris[i, 1], valid_tris[i, 2] = valid_tris[i, 2], valid_tris[i, 1]
    return pts, valid_tris


def build_3d_triangles(z_pocket: float = 1.6, z_frame: float = 3.0) -> list:
    pin_r = 0.80  # Ø1.60 mm (nominal Ø1.20 mm + holgura FDM)
    peg_r = 1.00  # Ø2.00 mm (nominal Ø1.70 mm + holgura FDM)
    m3_r = 1.60   # Ø3.20 mm para tornillos M3

    switch_holes = []
    # 3 pulsadores verticales (OK, UP, DOWN) a 0°: pines a 12.5 x 5.0 mm, tetones a 9.0 mm en Y
    for cy in [-13.25, 0.0, 13.25]:
        for dx in [-6.25, 6.25]:
            for dy in [-2.50, 2.50]:
                switch_holes.append(make_circle(dx, cy + dy, pin_r, n=36))
        for dy_peg in [-4.50, 4.50]:
            switch_holes.append(make_circle(0.0, cy + dy_peg, peg_r, n=40))

    # 2 pulsadores laterales (LEFT, RIGHT) girados 90°: pines a 5.0 x 12.5 mm, tetones a 9.0 mm en X
    for cx in [-13.25, 13.25]:
        for dx in [-2.50, 2.50]:
            for dy in [-6.25, 6.25]:
                switch_holes.append(make_circle(cx + dx, dy, pin_r, n=36))
        for dx_peg in [-4.50, 4.50]:
            switch_holes.append(make_circle(cx + dx_peg, 0.0, peg_r, n=40))

    m3_holes = []
    for cx in [-20.0, 20.0]:
        for cy in [-20.0, 20.0]:
            m3_holes.append(make_circle(cx, cy, m3_r, n=48))

    outer_loop = make_rounded_rect(48.0, 48.0, 4.0, step=0.35)
    pocket_loop = make_pocket_boundary(r_circ=18.60, arm_half_w=6.60, arm_half_l=19.65, step=0.30)

    pts1, tris1 = triangulate_domain(pocket_loop, switch_holes)
    pts2, tris2 = triangulate_domain(outer_loop, [pocket_loop] + m3_holes)

    triangles_3d = []

    def add_tri(p0, p1, p2):
        triangles_3d.append((p0, p1, p2))

    for t in tris1:
        a, b, c = pts1[t[0]], pts1[t[1]], pts1[t[2]]
        add_tri((a[0], a[1], 0.0), (c[0], c[1], 0.0), (b[0], b[1], 0.0))
    for t in tris2:
        a, b, c = pts2[t[0]], pts2[t[1]], pts2[t[2]]
        add_tri((a[0], a[1], 0.0), (c[0], c[1], 0.0), (b[0], b[1], 0.0))

    for t in tris1:
        a, b, c = pts1[t[0]], pts1[t[1]], pts1[t[2]]
        add_tri((a[0], a[1], z_pocket), (b[0], b[1], z_pocket), (c[0], c[1], z_pocket))

    for t in tris2:
        a, b, c = pts2[t[0]], pts2[t[1]], pts2[t[2]]
        add_tri((a[0], a[1], z_frame), (b[0], b[1], z_frame), (c[0], c[1], z_frame))

    def add_wall(loop, z_low, z_high, outward_ccw=True):
        n = len(loop)
        for i in range(n):
            p0 = loop[i]
            p1 = loop[(i + 1) % n]
            b0 = (p0[0], p0[1], z_low)
            b1 = (p1[0], p1[1], z_low)
            t0 = (p0[0], p0[1], z_high)
            t1 = (p1[0], p1[1], z_high)
            if outward_ccw:
                add_tri(b0, b1, t1)
                add_tri(b0, t1, t0)
            else:
                add_tri(b0, t1, b1)
                add_tri(b0, t0, t1)

    add_wall(outer_loop, 0.0, z_frame, outward_ccw=True)
    if abs(z_frame - z_pocket) > 1e-6:
        add_wall(pocket_loop, z_pocket, z_frame, outward_ccw=False)
    for h in switch_holes:
        add_wall(h, 0.0, z_pocket, outward_ccw=False)
    for h in m3_holes:
        add_wall(h, 0.0, z_frame, outward_ccw=False)

    return triangles_3d


def write_binary_stl(filename: str, triangles: list) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(filename)), exist_ok=True)
    with open(filename, "wb") as f:
        header = b"5-Way Keypad Support Plate - Radio ESP32 (mm)".ljust(80, b"\x00")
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


if __name__ == "__main__":
    base_dir = os.path.dirname(os.path.abspath(__file__))
    write_binary_stl(os.path.join(base_dir, "soporte_botonera_5way.stl"), build_3d_triangles(1.6, 3.0))
    write_binary_stl(os.path.join(base_dir, "soporte_botonera_5way_plana_1.6mm.stl"), build_3d_triangles(1.6, 1.6))
    print("Archivos STL generados correctamente.")
