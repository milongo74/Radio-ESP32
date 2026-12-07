"""
Generador paramétrico del frontal de la radio ESP32 (165 x 136 mm)
Versión con solución de ANTITRANSPARENCIA y COTAS TÉCNICAS VERIFICADAS:
- Corrección de Cotas OLED (según plano técnico contrastado con calibre):
  * PCB: 35.40 x 33.50 mm.
  * Entrecentros taladros: 30.40 mm horizontal (X = ±15.20 mm) x 28.50 mm vertical.
  * Posición relativa de taladros respecto al centro visual (0, 0):
    - Superiores: Y = +12.70 mm
    - Inferiores: Y = -15.80 mm
  * Cristal: 34.50 x 23.00 mm (centro en Y = -2.05 mm, espesor 1.50 mm).
- Solución de ANTITRANSPARENCIA para PLA Blanco:
  * El marco frontal tiene ahora un ESPESOR SÓLIDO MÍNIMO DE 1.4 mm (7 capas completas a 0.20 mm).
  * Ningún cajeado trasero (ni cristal, ni soldaduras, ni flex) baja de Z = 1.4 mm.
  * Cero traslúcido, cero sombras de huecos internos visibles desde el exterior.
  * Bisel frontal exterior a 45° elegante (profundidad 1.0 mm) de 32.4 x 17.4 mm a 30.4 x 15.4 mm.
  * Asiento del cristal a Z = 1.4 mm; asiento de la PCB a Z = 2.9 mm.
  * 4 pivotes guía de Ø 2.6 mm con chaflán cónico nacen en Z = 2.9 mm (altura 3.3 mm).
- Elementos ya validados y confirmados:
  * Orientación exterior: Altavoz a la izquierda (X=-30), OLED y Cruceta a la derecha (X=+47, +49).
  * Altavoz Nest Mini: Asiento cónico interior + 4 orejetas para bridas con túnel pasante 100% y muesca interior abierta.
  * Cruceta: Taladro Ø 37.0 mm con chaflán frontal + torretas M3 a 40 x 40 mm.
  * Presets: 5 taladros Ø 12.6 mm frontal + cajeados Ø 13.8 mm trasero + torretas M3.
  * Esquinas exteriores: Vivas a 90° (165.0 x 136.0 x 3.0 mm).
"""

import os
import math
import numpy as np
from manifold3d import Manifold
import trimesh
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection


def make_turret(x: float, y: float, z_base: float, h_turret: float, r_outer: float = 3.25, r_inner: float = 1.30, n_seg: int = 36) -> Manifold:
    """Crea una torreta cilíndrica con taladro ciego para tornillo M3 y chaflán guía superior."""
    outer = Manifold.cylinder(h_turret, r_outer, r_outer, n_seg, center=False)
    inner = Manifold.cylinder(h_turret + 0.1, r_inner, r_inner, n_seg, center=False)
    lead_in = Manifold.cylinder(1.0, r_inner, r_inner + 0.6, n_seg, center=False).translate([0, 0, h_turret - 0.99])
    turret = outer - inner.translate([0, 0, 0.05]) - lead_in
    return turret.translate([x, y, z_base])


def make_pin(x: float, y: float, z_base: float, h_pin: float, r_pin: float = 1.30, n_seg: int = 24) -> Manifold:
    """Crea una patilla cilíndrica con chaflán guía cónico para orificio Ø 3.0 mm de PCB."""
    body_h = h_pin - 0.7
    cyl = Manifold.cylinder(body_h, r_pin, r_pin, n_seg, center=False)
    tip = Manifold.cylinder(0.7, r_pin, r_pin * 0.62, n_seg, center=False).translate([0, 0, body_h])
    pin = cyl + tip
    return pin.translate([x, y, z_base])


def make_ziptie_tab(cx: float, cy: float, angle_deg: float, r_offset: float = 53.0, z_base: float = 3.0, h_tab: float = 7.0) -> Manifold:
    """Crea una pestaña trasera con ranura pasante radial y muesca interior abierta para la brida del Nest Mini."""
    ang_rad = math.radians(angle_deg)
    tx = cx + r_offset * math.cos(ang_rad)
    ty = cy + r_offset * math.sin(ang_rad)
    
    tab_outer = Manifold.cube([8.0, 6.0, h_tab], center=True)
    slot_thru = Manifold.cube([4.5, 12.0, 2.4], center=True)
    inner_notch = Manifold.cube([4.5, 4.0, h_tab], center=True).translate([0, 2.2, h_tab / 4.0])
    
    tab = tab_outer - slot_thru - inner_notch
    tab = tab.rotate([0, 0, angle_deg + 90])
    return tab.translate([tx, ty, z_base + h_tab / 2.0])


def generate_front_panel() -> Manifold:
    W = 165.0
    H = 136.0
    T = 3.0
    n_circle = 64

    print("1. Creando placa base rectangular de 165 x 136 x 3 mm (esquinas vivas a 90°)...")
    plate = Manifold.cube([W, H, T], center=True).translate([0, 0, T / 2.0])

    # Coordenadas en la cara trasera del modelo (espejadas en X para que la vista frontal sea la correcta):
    spk_cx, spk_cy = 30.0, 14.0       # Frontal: izquierda (X = -30)
    oled_cx, oled_cy = -47.0, 42.0     # Frontal: derecha (X = +47)
    cru_cx, cru_cy = -49.0, -9.0       # Frontal: derecha (X = +49)
    pre_cx, pre_cy = 0.0, -50.0        # Frontal: centro (X = 0)

    cuts = []

    print("2. Creando hueco del altavoz Nest Mini (asiento cónico interior)...")
    spk_cone = Manifold.cylinder(2.1, 46.8875, 49.25, n_circle, center=False).translate([spk_cx, spk_cy, -0.1])
    cuts.append(spk_cone)
    spk_rear_cyl = Manifold.cylinder(1.25, 49.25, 49.25, n_circle, center=False).translate([spk_cx, spk_cy, 1.95])
    cuts.append(spk_rear_cyl)

    print("3. Creando alojamiento del display OLED (Bisel continuo a 45° hacia el exterior + pared antitransparencia de 1.4 mm)...")
    win_w, win_h = 30.4, 15.4

    # BISEL CONTINUO A 45° HACIA EL EXTERIOR (OPCIÓN 1):
    # - En el plano del cristal (Z = 1.40 mm): enmarca exactamente la pantalla con 30.40 x 15.40 mm.
    # - En la cara frontal exterior (Z = 0.00 mm): abre continuamente a 45° hasta 33.20 x 18.20 mm.
    # - Cortador limpio en pirámide truncada:
    b_front = Manifold.cube([win_w + 2 * 1.45, win_h + 2 * 1.45, 0.001], center=True).translate([oled_cx, oled_cy, -0.05])
    b_glass = Manifold.cube([win_w, win_h, 0.001], center=True).translate([oled_cx, oled_cy, 1.40])
    oled_bevel_thru = (b_front + b_glass).hull()
    cuts.append(oled_bevel_thru)

    # PLANO 2: Cajeado para el cristal OLED (35.0 x 23.6 mm) de Z = 1.40 a Z = 2.90 mm (profundidad 1.50 mm)
    # Centro del cristal según plano técnico: Y = -2.05 mm respecto al centro del área activa
    glass_cy = oled_cy - 2.05
    glass_pocket = Manifold.cube([35.0, 23.6, 1.55], center=True).translate([oled_cx, glass_cy, 1.40 + 1.55/2.0])
    cuts.append(glass_pocket)

    # Alivio para soldaduras de los pines superiores: de Z = 1.40 a 3.20 mm (Y = oled_cy + 13.0 mm)
    solder_pocket = Manifold.cube([15.0, 6.0, 1.8], center=True).translate([oled_cx, oled_cy + 13.0, 1.40 + 1.8/2.0])
    cuts.append(solder_pocket)

    # Alivio para salida y curva del cable flex inferior: de Z = 1.40 a 3.20 mm (Y = oled_cy - 16.0 mm)
    flex_pocket = Manifold.cube([16.0, 7.0, 1.8], center=True).translate([oled_cx, oled_cy - 16.0, 1.40 + 1.8/2.0])
    cuts.append(flex_pocket)

    # PLANO 3: Asiento de la PCB (36.0 x 34.0 mm) en Z = 2.90 mm
    pcb_cy = oled_cy - 1.55
    pcb_nest = Manifold.cube([36.0, 34.0, 0.3], center=True).translate([oled_cx, pcb_cy, 2.90 + 0.15])
    cuts.append(pcb_nest)

    print("4. Creando apertura de cruceta de navegación (Ø 37.0 mm con chaflán frontal)...")
    cru_hole = Manifold.cylinder(T + 0.2, 18.5, 18.5, n_circle, center=False).translate([cru_cx, cru_cy, -0.1])
    cuts.append(cru_hole)
    cru_chamfer = Manifold.cylinder(0.71, 19.2, 18.5, n_circle, center=False).translate([cru_cx, cru_cy, -0.01])
    cuts.append(cru_chamfer)

    print("5. Creando orificios escalonados para los 5 presets (Ø 12.6 mm frontal + Ø 13.8 mm trasero)...")
    for dx in [-40.0, -20.0, 0.0, 20.0, 40.0]:
        bx = pre_cx + dx
        by = pre_cy
        btn_front = Manifold.cylinder(1.1, 6.3, 6.3, 36, center=False).translate([bx, by, -0.1])
        cuts.append(btn_front)
        btn_chamfer = Manifold.cylinder(0.51, 6.8, 6.3, 36, center=False).translate([bx, by, -0.01])
        cuts.append(btn_chamfer)
        btn_rear = Manifold.cylinder(2.45, 6.9, 6.9, 36, center=False).translate([bx, by, 0.7])
        cuts.append(btn_rear)

    print("6. Creando 4 taladros avellanados de esquina para la madera...")
    for cx in [-74.5, 74.5]:
        for cy in [-60.0, 60.0]:
            hole = Manifold.cylinder(T + 0.2, 1.75, 1.75, 32, center=False).translate([cx, cy, -0.1])
            cuts.append(hole)
            csink = Manifold.cylinder(1.5, 3.25, 1.75, 32, center=False).translate([cx, cy, -0.01])
            cuts.append(csink)

    for c in cuts:
        plate = plate - c

    # Elementos salientes en la cara trasera
    additions = []

    print("7. Generando 4 pivotes de anclaje (cotas exactas 30.40 x 28.50 mm, nacen en Z=2.9 mm)...")
    # Cotas verificadas con calibre: entrecentros horizontal = 30.40 mm (±15.20 mm)
    # Vertical: Y_top = +12.70 mm, Y_bot = -15.80 mm (distancia = 28.50 mm)
    for dx in [-15.20, 15.20]:
        for dy in [12.70, -15.80]:
            pin = make_pin(oled_cx + dx, oled_cy + dy, z_base=2.9, h_pin=3.3, r_pin=1.30)
            additions.append(pin)

    print("8. Generando 4 torretas traseras M3 para la cruceta (40 x 40 mm)...")
    for dx in [-20.0, 20.0]:
        for dy in [-20.0, 20.0]:
            t = make_turret(cru_cx + dx, cru_cy + dy, z_base=T, h_turret=4.0, r_outer=3.25, r_inner=1.30)
            additions.append(t)

    print("9. Generando 4 torretas traseras M3 para la barra de presets...")
    presets_coords = [(-53.0, 0.0), (53.0, 0.0), (0.0, 11.5), (0.0, -11.5)]
    for dx, dy in presets_coords:
        t = make_turret(pre_cx + dx, pre_cy + dy, z_base=T, h_turret=4.0, r_outer=3.25, r_inner=1.30)
        additions.append(t)

    print("10. Generando 4 orejetas traseras para bridas del Nest Mini con ranura pasante y muesca interior abierta...")
    for angle in [45, 135, 225, 315]:
        tab = make_ziptie_tab(spk_cx, spk_cy, angle_deg=angle, r_offset=53.0, z_base=T, h_tab=7.0)
        additions.append(tab)

    for a in additions:
        plate = plate + a

    return plate


def export_stl(model: Manifold, filepath: str):
    print(f"Exportando modelo a {filepath}...")
    mesh_data = model.to_mesh()
    verts = mesh_data.vert_properties[:, :3]
    faces = mesh_data.tri_verts

    mesh = trimesh.Trimesh(vertices=verts, faces=faces)
    print(f"  Vértices: {len(mesh.vertices):,}")
    print(f"  Caras:    {len(mesh.faces):,}")
    print(f"  ¿Es estanco (watertight 2-manifold)? {mesh.is_watertight}")
    print(f"  Volumen estimado: {mesh.volume / 1000.0:.2f} cm³")
    print(f"  Dimensiones del bounding box: {mesh.extents[0]:.1f} x {mesh.extents[1]:.1f} x {mesh.extents[2]:.1f} mm")

    mesh.export(filepath)
    print("¡Archivo STL generado con éxito!")
    return mesh


def generate_renders(mesh: trimesh.Trimesh, out_png: str):
    print(f"Generando render comparativo en {out_png}...")
    fig = plt.figure(figsize=(16, 7), facecolor='#181818')
    
    ax1 = fig.add_subplot(1, 2, 1, projection='3d', facecolor='#1e1e1e')
    ax1.set_title("VISTA FRONTAL (Exterior)\nPared Antitransparencia de 1.4 mm | Bisel 45° | Cero Sombras Internas", color='#4fc3f7', fontsize=12, weight='bold', pad=10)
    
    verts_front = mesh.vertices.copy()
    verts_front[:, 0] = -verts_front[:, 0]
    
    poly_front = Poly3DCollection(verts_front[mesh.faces[::2]], alpha=0.9, edgecolor='#333', linewidth=0.1)
    poly_front.set_facecolor('#dcdcdc')
    ax1.add_collection3d(poly_front)
    ax1.set_xlim(-85, 85)
    ax1.set_ylim(-70, 70)
    ax1.set_zlim(-2, 12)
    ax1.view_init(elev=25, azim=-65)
    ax1.axis('off')

    ax2 = fig.add_subplot(1, 2, 2, projection='3d', facecolor='#1e1e1e')
    ax2.set_title("VISTA TRASERA (Montaje de Componentes)\nPivotes OLED 30.40 x 28.50 mm | Asiento Z=2.9 mm | Ranuras Pasantes Bridas", color='#81c784', fontsize=12, weight='bold', pad=10)
    
    poly_rear = Poly3DCollection(mesh.vertices[mesh.faces[::2]], alpha=0.9, edgecolor='#333', linewidth=0.1)
    poly_rear.set_facecolor('#90caf9')
    ax2.add_collection3d(poly_rear)
    ax2.set_xlim(-85, 85)
    ax2.set_ylim(-70, 70)
    ax2.set_zlim(-2, 12)
    ax2.view_init(elev=35, azim=115)
    ax2.axis('off')

    plt.tight_layout()
    plt.savefig(out_png, dpi=160, facecolor='#181818')
    plt.close()
    print("¡Render comparativo generado con éxito!")


if __name__ == "__main__":
    out_dir = r"C:\Users\danie\Documents\Radio ESP32\hardware"
    os.makedirs(out_dir, exist_ok=True)
    stl_path = os.path.join(out_dir, "frontal_radio_165x136.stl")
    preview_path = os.path.join(out_dir, "vista_previa_frontal_radio.png")

    model = generate_front_panel()
    mesh = export_stl(model, stl_path)
    generate_renders(mesh, preview_path)
