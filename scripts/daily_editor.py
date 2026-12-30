#!/usr/bin/env python3
"""
Editor local de eventos diarios (daily.json) para Radio ESP32.
Incluye simulador en tiempo real de la OLED SH1106 128x64 y sincronización
directa con el repositorio privado en GitHub mediante `gh`.

Uso:
    python scripts/daily_editor.py
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import re
import subprocess
import sys
import threading
import webbrowser
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

ROOT_DIR = Path(__file__).resolve().parent.parent
DAILY_PATH = ROOT_DIR / "daily.json"
FONTS_CACHE_PATH = Path(__file__).resolve().parent / "u8g2_fonts_cache.json"
GITHUB_REPO = "milongo74/Radio-ESP32-data"
GITHUB_FILE = "daily.json"
GITHUB_BRANCH = "main"
MAX_BYTES = 32768

U8G2_FONT_MAP = [
    ("helvB18", "u8g2_font_helvB18_tf"),
    ("helvB14", "u8g2_font_helvB14_tf"),
    ("helvB12", "u8g2_font_helvB12_tf"),
    ("helvB10", "u8g2_font_helvB10_tf"),
    ("6x12",    "u8g2_font_6x12_tf"),
    ("6x10",    "u8g2_font_6x10_tf"),
]

_FONTS_MEM: dict[str, Any] | None = None


def _parse_c_string_bytes(body: str) -> bytes:
    out = bytearray()
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', body):
        s = m.group(1)
        i = 0
        n = len(s)
        while i < n:
            ch = s[i]
            if ch != "\\":
                out.append(ord(ch))
                i += 1
                continue
            i += 1
            if i >= n:
                break
            esc = s[i]
            if esc in "01234567":
                j = i
                while j < n and j < i + 3 and s[j] in "01234567":
                    j += 1
                out.append(int(s[i:j], 8) & 0xFF)
                i = j
            elif esc == "x":
                j = i + 1
                while j < n and j < i + 3 and s[j] in "0123456789abcdefABCDEF":
                    j += 1
                out.append(int(s[i + 1 : j], 16) & 0xFF)
                i = j
            else:
                table = {"n": 10, "r": 13, "t": 9, "\\": 92, '"': 34, "'": 39, "a": 7, "b": 8, "f": 12, "v": 11}
                out.append(table.get(esc, ord(esc)))
                i += 1
    return bytes(out)


def _int8(b: int) -> int:
    return b - 256 if b >= 128 else b


def _decode_u8g2_font(data: bytes) -> dict[str, Any]:
    bits_per_0 = data[2]
    bits_per_1 = data[3]
    bits_w = data[4]
    bits_h = data[5]
    bits_x = data[6]
    bits_y = data[7]
    bits_d = data[8]
    ascent_a = _int8(data[13])
    descent_g = _int8(data[14])

    def decode_glyph(offset: int) -> list[Any]:
        ptr = offset
        bit_pos = 0

        def get_u(cnt: int) -> int:
            nonlocal ptr, bit_pos
            if cnt == 0:
                return 0
            val = data[ptr] >> bit_pos
            bit_pos_plus = bit_pos + cnt
            if bit_pos_plus >= 8:
                s = 8 - bit_pos
                ptr += 1
                if ptr < len(data):
                    val |= data[ptr] << s
                bit_pos_plus -= 8
            val &= (1 << cnt) - 1
            bit_pos = bit_pos_plus
            return val

        def get_s(cnt: int) -> int:
            if cnt == 0:
                return 0
            return get_u(cnt) - (1 << (cnt - 1))

        gw = get_u(bits_w)
        gh = get_u(bits_h)
        gx = get_s(bits_x)
        gy = get_s(bits_y)
        gd = get_s(bits_d)

        if gw == 0 or gh == 0:
            return [0, 0, gx, gy, gd, ""]

        pixels = bytearray(gw * gh)
        lx = 0
        ly = 0

        def draw_run(cnt: int, fg: int) -> None:
            nonlocal lx, ly
            while cnt > 0 and ly < gh:
                rem = gw - lx
                cur = cnt if cnt < rem else rem
                if fg:
                    base = ly * gw + lx
                    for k in range(cur):
                        pixels[base + k] = 1
                if cnt < rem:
                    lx += cnt
                    return
                cnt -= rem
                lx = 0
                ly += 1

        while ly < gh:
            a = get_u(bits_per_0)
            b = get_u(bits_per_1)
            while True:
                draw_run(a, 0)
                draw_run(b, 1)
                if ly >= gh or get_u(1) == 0:
                    break

        # Empaquetar bits fila por fila en hex compacto
        packed = bytearray((len(pixels) + 7) // 8)
        for idx, p in enumerate(pixels):
            if p:
                packed[idx >> 3] |= 1 << (idx & 7)
        return [gw, gh, gx, gy, gd, packed.hex()]

    glyphs: dict[str, list[Any]] = {}
    pos = 23
    while pos + 1 < len(data) and data[pos + 1] != 0:
        code = data[pos]
        jump = data[pos + 1]
        if 32 <= code <= 255:
            glyphs[str(code)] = decode_glyph(pos + 2)
        pos += jump

    # Sección Unicode (Latin-1 suplementario: áéíóúñÁÉÍÓÚÑ¡¿° etc.)
    pos += 2
    if pos + 1 < len(data):
        lut_skip = (data[pos] << 8) | data[pos + 1]
        pos += lut_skip
        while pos + 2 < len(data):
            code = (data[pos] << 8) | data[pos + 1]
            if code == 0:
                break
            jump = data[pos + 2]
            if code <= 0x017F:
                glyphs[str(code)] = decode_glyph(pos + 3)
            pos += jump

    return {
        "asc": ascent_a,
        "desc": -descent_g if descent_g < 0 else 0,
        "glyphs": glyphs,
    }


def load_u8g2_fonts() -> dict[str, Any]:
    global _FONTS_MEM
    if _FONTS_MEM is not None:
        return _FONTS_MEM

    if FONTS_CACHE_PATH.exists():
        try:
            cached = json.loads(FONTS_CACHE_PATH.read_text(encoding="utf-8"))
            if all(short in cached for short, _ in U8G2_FONT_MAP):
                _FONTS_MEM = cached
                return _FONTS_MEM
        except Exception:
            pass

    candidates = list((ROOT_DIR / ".pio" / "libdeps").glob("**/U8g2/src/clib/u8g2_fonts.c"))
    if not candidates:
        _FONTS_MEM = {}
        return _FONTS_MEM

    src = candidates[0].read_text(encoding="latin1")
    result: dict[str, Any] = {}
    for short, sym in U8G2_FONT_MAP:
        m = re.search(rf"const uint8_t {sym}\[\d+\].*?=\s*(.*?);\r?\n", src, re.S)
        if not m:
            continue
        raw_font = _parse_c_string_bytes(m.group(1))
        result[short] = _decode_u8g2_font(raw_font)

    if result:
        try:
            FONTS_CACHE_PATH.write_text(json.dumps(result, separators=(",", ":")), encoding="utf-8")
        except Exception:
            pass
    _FONTS_MEM = result
    return _FONTS_MEM


def default_data() -> dict[str, Any]:
    return {"version": 1, "events": [], "days": {}}


def load_local_data() -> dict[str, Any]:
    if not DAILY_PATH.exists():
        return default_data()
    try:
        raw = DAILY_PATH.read_text(encoding="utf-8")
        obj = json.loads(raw)
        if not isinstance(obj, dict):
            return default_data()
        obj.setdefault("version", 1)
        if not isinstance(obj.get("events"), list):
            obj["events"] = []
        if not isinstance(obj.get("days"), dict):
            obj["days"] = {}
        return obj
    except Exception:
        return default_data()


def validate_and_serialize(data: Any) -> tuple[str, bytes]:
    if not isinstance(data, dict):
        raise ValueError("El documento raíz debe ser un objeto JSON.")
    events = data.get("events", [])
    days = data.get("days", {})
    if not isinstance(events, list) or not isinstance(days, dict):
        raise ValueError("'events' debe ser una lista y 'days' un objeto.")

    clean_events = []
    for ev in events:
        if not isinstance(ev, dict):
            continue
        dt = str(ev.get("date", "")).strip()
        title = str(ev.get("title", "")).strip()[:47]
        note = str(ev.get("note", "")).strip()[:127]
        if not dt or (not title and not note):
            continue
        clean_events.append({"date": dt, "title": title, "note": note})

    out = {
        "version": int(data.get("version", 1)),
        "events": clean_events,
        "days": days,
    }
    text = json.dumps(out, ensure_ascii=False, indent=2) + "\n"
    raw = text.encode("utf-8")
    if len(raw) > MAX_BYTES:
        raise ValueError(f"El archivo supera el límite de {MAX_BYTES} bytes ({len(raw)} bytes).")
    return text, raw


def run_gh(args: list[str], stdin_bytes: bytes | None = None) -> subprocess.CompletedProcess[bytes]:
    return subprocess.run(
        ["gh", *args],
        input=stdin_bytes,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )


def github_get_remote() -> tuple[dict[str, Any], str | None]:
    res = run_gh(["api", f"repos/{GITHUB_REPO}/contents/{GITHUB_FILE}?ref={GITHUB_BRANCH}"])
    if res.returncode != 0:
        err = res.stderr.decode("utf-8", errors="replace").strip()
        if "404" in err or "Not Found" in err:
            return default_data(), None
        raise RuntimeError(err or "Error consultando GitHub con 'gh'")
    meta = json.loads(res.stdout.decode("utf-8"))
    sha = meta.get("sha")
    content_b64 = meta.get("content", "")
    raw = base64.b64decode(content_b64).decode("utf-8")
    data = json.loads(raw)
    data.setdefault("version", 1)
    data.setdefault("events", [])
    data.setdefault("days", {})
    return data, sha


def github_push_daily(raw_bytes: bytes, message: str) -> dict[str, Any]:
    sha: str | None = None
    get_res = run_gh(["api", f"repos/{GITHUB_REPO}/contents/{GITHUB_FILE}?ref={GITHUB_BRANCH}"])
    if get_res.returncode == 0:
        try:
            sha = json.loads(get_res.stdout.decode("utf-8")).get("sha")
        except Exception:
            sha = None

    payload: dict[str, Any] = {
        "message": message,
        "content": base64.b64encode(raw_bytes).decode("ascii"),
        "branch": GITHUB_BRANCH,
    }
    if sha:
        payload["sha"] = sha

    put_res = run_gh(
        ["api", "-X", "PUT", f"repos/{GITHUB_REPO}/contents/{GITHUB_FILE}", "--input", "-"],
        stdin_bytes=json.dumps(payload).encode("utf-8"),
    )
    if put_res.returncode != 0:
        err = put_res.stderr.decode("utf-8", errors="replace").strip()
        out = put_res.stdout.decode("utf-8", errors="replace").strip()
        raise RuntimeError(err or out or "Error subiendo daily.json a GitHub")

    resp = json.loads(put_res.stdout.decode("utf-8"))
    commit_sha = resp.get("commit", {}).get("sha", "")[:7]
    return {"commit": commit_sha, "url": f"https://github.com/{GITHUB_REPO}/blob/{GITHUB_BRANCH}/{GITHUB_FILE}"}


HTML_PAGE = r"""<!DOCTYPE html>
<html lang="es">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Radio ESP32 — Editor de Eventos</title>
<style>
  :root {
    --bg: #0f131a;
    --panel: #171d27;
    --panel-2: #1e2633;
    --border: #2a3446;
    --text: #e7edf7;
    --muted: #8b98ae;
    --accent: #38bdf8;
    --accent-hover: #0ea5e9;
    --green: #22c55e;
    --green-hover: #16a34a;
    --amber: #f59e0b;
    --red: #ef4444;
    --oled-bg: #05090e;
    --oled-px: #d8f6ff;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    font-family: "Segoe UI", system-ui, -apple-system, sans-serif;
    background: var(--bg);
    color: var(--text);
    line-height: 1.45;
  }
  header {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 16px;
    padding: 16px 24px;
    border-bottom: 1px solid var(--border);
    background: #121720;
    flex-wrap: wrap;
  }
  .brand { display: flex; align-items: center; gap: 12px; }
  .brand h1 { font-size: 18px; margin: 0; font-weight: 650; }
  .brand span { font-size: 12px; color: var(--muted); display: block; }
  .header-actions { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
  .pill {
    font-size: 12px;
    padding: 4px 10px;
    border-radius: 999px;
    background: var(--panel-2);
    border: 1px solid var(--border);
    color: var(--muted);
  }
  .pill.dirty {
    color: #fde68a;
    border-color: rgba(245, 158, 11, 0.5);
    background: rgba(245, 158, 11, 0.12);
  }
  .pill.ok {
    color: #bbf7d0;
    border-color: rgba(34, 197, 94, 0.45);
    background: rgba(34, 197, 94, 0.12);
  }
  main {
    max-width: 1120px;
    margin: 0 auto;
    padding: 22px 24px 40px;
    display: grid;
    grid-template-columns: 1.05fr 0.95fr;
    gap: 22px;
    align-items: start;
  }
  @media (max-width: 860px) {
    main { grid-template-columns: 1fr; }
  }
  .card {
    background: var(--panel);
    border: 1px solid var(--border);
    border-radius: 14px;
    padding: 18px 20px;
  }
  .card h2 {
    margin: 0 0 14px;
    font-size: 15px;
    font-weight: 650;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 8px;
  }
  .field { margin-bottom: 14px; }
  label {
    display: flex;
    justify-content: space-between;
    font-size: 12.5px;
    color: var(--muted);
    margin-bottom: 6px;
    font-weight: 500;
  }
  input[type="text"], input[type="date"] {
    width: 100%;
    padding: 10px 12px;
    border-radius: 9px;
    border: 1px solid var(--border);
    background: var(--panel-2);
    color: var(--text);
    font-size: 14px;
    outline: none;
    transition: border-color .15s;
  }
  input[type="text"]:focus, input[type="date"]:focus {
    border-color: var(--accent);
  }
  input[type="date"]::-webkit-calendar-picker-indicator {
    filter: invert(0.85);
    cursor: pointer;
  }
  .date-row {
    display: grid;
    grid-template-columns: 1fr auto;
    gap: 10px;
    align-items: center;
  }
  .seg {
    display: inline-flex;
    background: var(--panel-2);
    border: 1px solid var(--border);
    border-radius: 9px;
    padding: 3px;
  }
  .seg button {
    border: 0;
    background: transparent;
    color: var(--muted);
    padding: 6px 11px;
    border-radius: 6px;
    font-size: 12.5px;
    font-weight: 600;
    cursor: pointer;
  }
  .seg button.active {
    background: var(--accent);
    color: #06131f;
  }
  .hint {
    font-size: 11.5px;
    color: var(--muted);
    margin-top: 5px;
  }
  .btn-row { display: flex; gap: 10px; flex-wrap: wrap; margin-top: 6px; }
  button.btn {
    border: 1px solid var(--border);
    background: var(--panel-2);
    color: var(--text);
    padding: 9px 15px;
    border-radius: 9px;
    font-size: 13.5px;
    font-weight: 600;
    cursor: pointer;
    display: inline-flex;
    align-items: center;
    gap: 7px;
    transition: background .15s, border-color .15s, opacity .15s;
  }
  button.btn:hover { background: #263142; }
  button.btn:disabled { opacity: 0.55; cursor: not-allowed; }
  button.btn-primary {
    background: var(--accent);
    border-color: var(--accent);
    color: #05131e;
  }
  button.btn-primary:hover { background: var(--accent-hover); border-color: var(--accent-hover); }
  button.btn-sync {
    background: var(--green);
    border-color: var(--green);
    color: #052010;
  }
  button.btn-sync:hover { background: var(--green-hover); border-color: var(--green-hover); }
  button.btn-danger {
    color: #fca5a5;
    border-color: rgba(239, 68, 68, 0.35);
    background: rgba(239, 68, 68, 0.08);
    padding: 5px 9px;
    font-size: 12px;
  }
  button.btn-danger:hover { background: rgba(239, 68, 68, 0.18); }
  button.btn-sm {
    padding: 5px 9px;
    font-size: 12px;
  }

  /* OLED Simulator */
  .oled-wrap {
    display: flex;
    flex-direction: column;
    align-items: center;
    gap: 12px;
  }
  .oled-bezel {
    background: #090c11;
    border: 2px solid #2b3547;
    border-radius: 14px;
    padding: 18px 20px;
    box-shadow: inset 0 0 24px rgba(0, 0, 0, 0.85), 0 10px 28px rgba(0, 0, 0, 0.45);
    width: 100%;
    display: flex;
    justify-content: center;
  }
  #oledCanvas {
    width: 384px;
    max-width: 100%;
    aspect-ratio: 2 / 1;
    height: auto;
    background: var(--oled-bg);
    border: 1px solid #1b2534;
    border-radius: 4px;
    image-rendering: pixelated;
    image-rendering: crisp-edges;
    box-shadow: 0 0 18px rgba(56, 189, 248, 0.14);
  }
  .sim-meta {
    display: flex;
    gap: 8px;
    flex-wrap: wrap;
    justify-content: center;
    font-size: 12px;
    color: var(--muted);
  }
  .sim-meta code {
    background: var(--panel-2);
    border: 1px solid var(--border);
    padding: 2px 7px;
    border-radius: 6px;
    color: var(--text);
  }

  /* Event list */
  .event-list {
    display: flex;
    flex-direction: column;
    gap: 8px;
    margin-top: 8px;
    max-height: 390px;
    overflow-y: auto;
  }
  .event-item {
    display: grid;
    grid-template-columns: auto 1fr auto;
    gap: 12px;
    align-items: center;
    padding: 10px 12px;
    background: var(--panel-2);
    border: 1px solid var(--border);
    border-radius: 10px;
    cursor: pointer;
    transition: border-color .15s;
  }
  .event-item:hover, .event-item.selected {
    border-color: var(--accent);
  }
  .date-badge {
    font-family: ui-monospace, Consolas, monospace;
    font-size: 12px;
    font-weight: 700;
    padding: 4px 8px;
    border-radius: 7px;
    background: rgba(56, 189, 248, 0.14);
    color: #7dd3fc;
    text-align: center;
    min-width: 72px;
  }
  .date-badge.once {
    background: rgba(245, 158, 11, 0.14);
    color: #fcd34d;
  }
  .ev-title { font-weight: 600; font-size: 14px; }
  .ev-note { font-size: 12px; color: var(--muted); margin-top: 2px; }
  .ev-actions { display: flex; gap: 6px; }
  .empty-state {
    text-align: center;
    color: var(--muted);
    padding: 22px 10px;
    font-size: 13px;
    border: 1px dashed var(--border);
    border-radius: 10px;
  }
  .toast {
    margin-top: 12px;
    padding: 10px 12px;
    border-radius: 9px;
    font-size: 13px;
    display: none;
  }
  .toast.show { display: block; }
  .toast.ok { background: rgba(34, 197, 94, 0.14); border: 1px solid rgba(34, 197, 94, 0.4); color: #bbf7d0; }
  .toast.err { background: rgba(239, 68, 68, 0.14); border: 1px solid rgba(239, 68, 68, 0.4); color: #fecaca; }
  .tabs {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 6px;
    background: var(--panel);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 5px;
  }
  .tabs button {
    border: 0;
    background: transparent;
    color: var(--muted);
    padding: 9px 12px;
    border-radius: 8px;
    font-size: 13.5px;
    font-weight: 650;
    cursor: pointer;
    transition: background .15s, color .15s;
  }
  .tabs button.active {
    background: var(--accent);
    color: #05131e;
  }
  textarea {
    width: 100%;
    padding: 10px 12px;
    border-radius: 9px;
    border: 1px solid var(--border);
    background: var(--panel-2);
    color: var(--text);
    font-family: inherit;
    font-size: 14px;
    outline: none;
    resize: vertical;
    min-height: 70px;
  }
  textarea:focus { border-color: var(--accent); }
  .footer-info {
    display: flex;
    justify-content: space-between;
    font-size: 12px;
    color: var(--muted);
    margin-top: 12px;
    padding-top: 10px;
    border-top: 1px solid var(--border);
  }
</style>
</head>
<body>
<header>
  <div class="brand">
    <div>
      <h1>Radio ESP32 — Editor de Eventos</h1>
      <span>Repositorio privado: <code>milongo74/Radio-ESP32-data</code> · <code>daily.json</code></span>
    </div>
  </div>
  <div class="header-actions">
    <span id="syncPill" class="pill">Cargando...</span>
    <button id="btnPull" class="btn" title="Descargar la versión actual de GitHub">↓ Traer de GitHub</button>
    <button id="btnSync" class="btn btn-sync" title="Guardar daily.json en local y subirlo a GitHub">↑ Sincronizar con GitHub</button>
  </div>
</header>

<main>
  <!-- Columna izquierda: Pestañas + Formulario + Lista -->
  <div style="display:flex; flex-direction:column; gap:18px;">
    <div class="tabs" role="tablist">
      <button type="button" id="tabEvents" class="active">Eventos (<span id="tabEvCount">0</span>)</button>
      <button type="button" id="tabDays">Refranes / Días (<span id="tabDayCount">0</span>)</button>
    </div>

    <!-- PANEL EVENTOS -->
    <div id="panelEvents" style="display:flex; flex-direction:column; gap:18px;">
      <section class="card">
        <h2>
          <span id="formHeading">Nuevo evento</span>
          <span id="dateKeyPreview" class="pill">12-29</span>
        </h2>

        <div class="field">
          <label for="evDate"><span>Fecha del evento</span><span>Calendario</span></label>
          <div class="date-row">
            <input type="date" id="evDate">
            <div class="seg" role="group" aria-label="Tipo de fecha">
              <button type="button" id="modeAnnual" class="active">Anual</button>
              <button type="button" id="modeOnce">Puntual</button>
            </div>
          </div>
          <div class="hint" id="dateHint">Se repetirá todos los años (cumpleaños, aniversarios, santos).</div>
        </div>

        <div class="field">
          <label for="evTitle"><span>Texto del evento</span><span id="titleCount">0 / 47</span></label>
          <input type="text" id="evTitle" maxlength="47" placeholder="Ej: Cumpleaños de Mario" autocomplete="off">
        </div>

        <div class="field">
          <label for="evNote"><span>Nota secundaria (opcional)</span><span id="noteCount">0 / 127</span></label>
          <input type="text" id="evNote" maxlength="127" placeholder="Déjalo vacío para ver el título al máximo tamaño" autocomplete="off">
        </div>

        <div class="btn-row">
          <button type="button" id="btnAdd" class="btn btn-primary">+ Añadir evento</button>
          <button type="button" id="btnCancelEdit" class="btn" style="display:none;">Cancelar edición</button>
        </div>
      </section>

      <section class="card">
        <h2>
          <span>Eventos configurados (<span id="evTotal">0</span>)</span>
          <span style="font-size:12px; font-weight:400; color:var(--muted);">Haz clic para previsualizar</span>
        </h2>
        <div id="eventList" class="event-list"></div>
        <div class="footer-info">
          <span id="bytesInfo">0 B / 32 KB</span>
          <span>Los cambios se guardan en local al añadir/borrar</span>
        </div>
      </section>
    </div>

    <!-- PANEL REFRANES / DAYS -->
    <div id="panelDays" style="display:none; flex-direction:column; gap:18px;">
      <section class="card">
        <h2>
          <span id="dayFormHeading">Nuevo refrán / texto del día</span>
          <span id="dayDateKeyPreview" class="pill">12-29</span>
        </h2>

        <div class="field">
          <label for="dayDate"><span>Fecha</span><span>Calendario</span></label>
          <div class="date-row">
            <input type="date" id="dayDate">
            <div class="seg" role="group" aria-label="Tipo de fecha refrán">
              <button type="button" id="dayModeAnnual" class="active">Anual</button>
              <button type="button" id="dayModeOnce">Puntual</button>
            </div>
          </div>
          <div class="hint">Si ese día también tiene evento, la radio muestra el evento 2 de cada 3 vueltas y el refrán en la 3.ª.</div>
        </div>

        <div class="field">
          <label for="dayText"><span>Refrán o efeméride</span><span id="dayTextCount">0 / 127</span></label>
          <textarea id="dayText" maxlength="127" placeholder="Ej: Por San Blas, la cigüeña verás."></textarea>
        </div>

        <div class="btn-row">
          <button type="button" id="btnDayAdd" class="btn btn-primary">+ Añadir refrán</button>
          <button type="button" id="btnDayCancel" class="btn" style="display:none;">Cancelar edición</button>
        </div>
      </section>

      <section class="card">
        <h2>
          <span>Refranes configurados (<span id="dayTotal">0</span>)</span>
          <span style="font-size:12px; font-weight:400; color:var(--muted);">Haz clic para previsualizar</span>
        </h2>
        <div id="dayList" class="event-list"></div>
        <div class="footer-info">
          <span id="bytesInfoDays">0 B / 32 KB</span>
          <span>Hasta 6 textos por fecha (alternan al 50 %)</span>
        </div>
      </section>
    </div>
  </div>

  <!-- Columna derecha: Simulador OLED en tiempo real -->
  <div style="display:flex; flex-direction:column; gap:18px;">
    <section class="card">
      <h2>
        <span>Simulador OLED SH1106 (128×64)</span>
        <span class="pill">Tiempo real</span>
      </h2>
      <div class="oled-wrap">
        <div class="oled-bezel">
          <canvas id="oledCanvas" width="128" height="64"></canvas>
        </div>
        <div class="sim-meta" id="simMeta"></div>
        <div class="hint" style="text-align:center;">
          Replica el autoajuste de <code>DisplayManager::drawStandbyDaily</code> (sin recuadro, márgenes seguros de 108×42 px y flechas laterales).
        </div>
      </div>
      <div id="toast" class="toast"></div>
    </section>
  </div>
</main>

<script>
const MON_FULL_ES = [
  "ENERO", "FEBRERO", "MARZO", "ABRIL", "MAYO", "JUNIO",
  "JULIO", "AGOSTO", "SEPTIEMBRE", "OCTUBRE", "NOVIEMBRE", "DICIEMBRE"
];

let state = { version: 1, events: [], days: {} };
let activeTab = "events"; // "events" | "days"
let isAnnual = true;
let dayIsAnnual = true;
let editingIdx = -1;
let selectedIdx = -1;
let editingDay = null; // { date, idx }
let selectedDayKey = "";
let dirtyGitHub = false;

const elTabEvents = document.getElementById("tabEvents");
const elTabDays = document.getElementById("tabDays");
const elTabEvCount = document.getElementById("tabEvCount");
const elTabDayCount = document.getElementById("tabDayCount");
const elPanelEvents = document.getElementById("panelEvents");
const elPanelDays = document.getElementById("panelDays");

const elDate = document.getElementById("evDate");
const elModeAnnual = document.getElementById("modeAnnual");
const elModeOnce = document.getElementById("modeOnce");
const elDateHint = document.getElementById("dateHint");
const elDateKey = document.getElementById("dateKeyPreview");
const elTitle = document.getElementById("evTitle");
const elNote = document.getElementById("evNote");
const elTitleCount = document.getElementById("titleCount");
const elNoteCount = document.getElementById("noteCount");
const elBtnAdd = document.getElementById("btnAdd");
const elBtnCancel = document.getElementById("btnCancelEdit");
const elFormHeading = document.getElementById("formHeading");
const elEventList = document.getElementById("eventList");
const elEvTotal = document.getElementById("evTotal");
const elBytesInfo = document.getElementById("bytesInfo");

const elDayDate = document.getElementById("dayDate");
const elDayModeAnnual = document.getElementById("dayModeAnnual");
const elDayModeOnce = document.getElementById("dayModeOnce");
const elDayDateKey = document.getElementById("dayDateKeyPreview");
const elDayText = document.getElementById("dayText");
const elDayTextCount = document.getElementById("dayTextCount");
const elBtnDayAdd = document.getElementById("btnDayAdd");
const elBtnDayCancel = document.getElementById("btnDayCancel");
const elDayFormHeading = document.getElementById("dayFormHeading");
const elDayList = document.getElementById("dayList");
const elDayTotal = document.getElementById("dayTotal");
const elBytesInfoDays = document.getElementById("bytesInfoDays");

const elSyncPill = document.getElementById("syncPill");
const elBtnSync = document.getElementById("btnSync");
const elBtnPull = document.getElementById("btnPull");
const elToast = document.getElementById("toast");
const elSimMeta = document.getElementById("simMeta");
const canvas = document.getElementById("oledCanvas");
const ctx = canvas.getContext("2d");

function todayIso() {
  const d = new Date();
  const y = d.getFullYear();
  const m = String(d.getMonth() + 1).padStart(2, "0");
  const day = String(d.getDate()).padStart(2, "0");
  return `${y}-${m}-${day}`;
}

function showToast(msg, ok = true) {
  elToast.textContent = msg;
  elToast.className = "toast show " + (ok ? "ok" : "err");
}

function setSyncStatus(text, cls = "") {
  elSyncPill.textContent = text;
  elSyncPill.className = "pill" + (cls ? " " + cls : "");
}

function getDateKeyFromInput() {
  const v = elDate.value || todayIso();
  const parts = v.split("-");
  if (parts.length !== 3) return v;
  return isAnnual ? `${parts[1]}-${parts[2]}` : v;
}

function getDayDateKeyFromInput() {
  const v = elDayDate.value || todayIso();
  const parts = v.split("-");
  if (parts.length !== 3) return v;
  return dayIsAnnual ? `${parts[1]}-${parts[2]}` : v;
}

function parseDateForHeader(dateKey) {
  const parts = (dateKey || "").split("-");
  let m = 1, d = 1;
  if (parts.length === 2) {
    m = parseInt(parts[0], 10) || 1;
    d = parseInt(parts[1], 10) || 1;
  } else if (parts.length === 3) {
    m = parseInt(parts[1], 10) || 1;
    d = parseInt(parts[2], 10) || 1;
  }
  const mon = MON_FULL_ES[(m - 1 + 12) % 12];
  return `${d} ${mon}`;
}

// =========================================================================
// Simulador OLED 128x64 píxel a píxel usando las fuentes bitmap reales de U8g2
// =========================================================================
let U8G2_FONTS = null;
const fb = new Uint8Array(128 * 64);

const HERO_FONTS = [
  { name: "helvB18", extraGap: 2 },
  { name: "helvB14", extraGap: 2 },
  { name: "helvB12", extraGap: 2 },
  { name: "helvB10", extraGap: 2 },
  { name: "6x12",    extraGap: 1 },
  { name: "6x10",    extraGap: 0 },
];
const BODY_FONTS = HERO_FONTS.slice(2);

function setPx(x, y) {
  if (x >= 0 && x < 128 && y >= 0 && y < 64) {
    fb[y * 128 + x] = 1;
  }
}

function drawHLine(x, y, w) {
  for (let i = 0; i < w; i++) setPx(x + i, y);
}

function getGlyph(fontObj, codePoint) {
  if (!fontObj || !fontObj.glyphs) return null;
  return fontObj.glyphs[String(codePoint)] || fontObj.glyphs["63"] || fontObj.glyphs["32"] || null;
}

function measureU8g2Width(fontName, text) {
  const f = U8G2_FONTS && U8G2_FONTS[fontName];
  if (!f || !text) return 0;
  let penX = 0;
  let lastRight = 0;
  for (const ch of text) {
    const g = getGlyph(f, ch.codePointAt(0));
    if (!g) continue;
    const [gw, , gx, , gd] = g;
    lastRight = Math.max(penX + gd, penX + gx + gw);
    penX += gd;
  }
  return Math.max(penX, lastRight);
}

function drawU8g2Text(fontName, x0, baselineY, text) {
  const f = U8G2_FONTS && U8G2_FONTS[fontName];
  if (!f || !text) return;
  let penX = Math.round(x0);
  const by = Math.round(baselineY);
  for (const ch of text) {
    const g = getGlyph(f, ch.codePointAt(0));
    if (!g) continue;
    const [gw, gh, gx, gy, gd, hex] = g;
    if (gw > 0 && gh > 0 && hex) {
      const tx = penX + gx;
      const ty = by - (gh + gy);
      for (let i = 0; i < hex.length; i += 2) {
        const byteVal = parseInt(hex.slice(i, i + 2), 16);
        if (byteVal === 0) continue;
        const baseBit = (i >> 1) * 8;
        for (let b = 0; b < 8; b++) {
          if (byteVal & (1 << b)) {
            const idx = baseBit + b;
            const ly = Math.floor(idx / gw);
            const lx = idx - ly * gw;
            setPx(tx + lx, ty + ly);
          }
        }
      }
    }
    penX += gd;
  }
}

function wrapTextForFont(fontName, text, maxW, maxLines) {
  if (measureU8g2Width(fontName, text) <= maxW) return [text];
  if (maxLines === 1) return null;

  // 2 líneas balanceadas minimizando max(w1, w2)
  let bestMaxW = 99999;
  let bestSplit = -1;
  for (let i = 0; i < text.length; i++) {
    if (text[i] !== " ") continue;
    const l1 = text.slice(0, i);
    const l2 = text.slice(i + 1);
    const mx = Math.max(measureU8g2Width(fontName, l1), measureU8g2Width(fontName, l2));
    if (mx < bestMaxW) {
      bestMaxW = mx;
      bestSplit = i;
    }
  }
  if (bestSplit > 0 && bestMaxW <= maxW) {
    return [text.slice(0, bestSplit), text.slice(bestSplit + 1)];
  }

  // Greedy por palabras hasta maxLines
  const words = text.split(/\s+/).filter(Boolean);
  const lines = [];
  for (const w of words) {
    if (measureU8g2Width(fontName, w) > maxW) return null;
    if (lines.length === 0) {
      lines.push(w);
    } else {
      const cand = lines[lines.length - 1] + " " + w;
      if (measureU8g2Width(fontName, cand) <= maxW) {
        lines[lines.length - 1] = cand;
      } else if (lines.length < maxLines) {
        lines.push(w);
      } else {
        return null;
      }
    }
  }
  return lines.length ? lines : null;
}

function drawAutoFit(text, centerX, topY, bottomY, maxW, maxLines, heroBold) {
  const clean = (text || "").trim();
  if (!clean || !U8G2_FONTS) return null;
  const boxH = bottomY - topY;
  const fonts = heroBold ? HERO_FONTS : BODY_FONTS;

  for (const f of fonts) {
    const fo = U8G2_FONTS[f.name];
    if (!fo) continue;
    const lineH = fo.asc + fo.desc + f.extraGap;
    const lines = wrapTextForFont(f.name, clean, maxW, maxLines);
    if (!lines) continue;
    const totalH = fo.asc + (lines.length - 1) * lineH + fo.desc;
    if (totalH > boxH) continue;

    const firstBaselineY = topY + Math.floor((boxH - totalH) / 2) + fo.asc;
    let maxLineW = 0;
    for (let i = 0; i < lines.length; i++) {
      const lw = measureU8g2Width(f.name, lines[i]);
      if (lw > maxLineW) maxLineW = lw;
      const x = centerX - Math.floor(lw / 2);
      drawU8g2Text(f.name, x, firstBaselineY + i * lineH, lines[i]);
    }
    return { font: f.name, lines: lines.length, width: maxLineW, height: totalH, truncated: false };
  }

  // Fallback mínimo 6x10 con recorte
  const fo = U8G2_FONTS["6x10"];
  const words = clean.split(/\s+/);
  const lines = [];
  for (const w of words) {
    if (!lines.length) lines.push(w);
    else if (measureU8g2Width("6x10", lines[lines.length - 1] + " " + w) <= maxW) lines[lines.length - 1] += " " + w;
    else if (lines.length < maxLines) lines.push(w);
    else { lines[lines.length - 1] += "..."; break; }
  }
  const y0 = topY + (fo ? fo.asc : 8);
  for (let i = 0; i < lines.length; i++) {
    const lw = measureU8g2Width("6x10", lines[i]);
    drawU8g2Text("6x10", Math.max(4, centerX - Math.floor(lw / 2)), y0 + i * 10, lines[i]);
  }
  return { font: "6x10", lines: lines.length, width: maxW, height: lines.length * 10, truncated: true };
}

function drawNavArrows(y) {
  setPx(3, y); setPx(2, y + 1); setPx(1, y + 2); setPx(2, y + 3); setPx(3, y + 4);
  setPx(124, y); setPx(125, y + 1); setPx(126, y + 2); setPx(125, y + 3); setPx(124, y + 4);
}

function renderOledPreview() {
  const dateKey = activeTab === "days" ? getDayDateKeyFromInput() : getDateKeyFromInput();
  const title = elTitle.value.trim();
  const note = elNote.value.trim();
  const dayTxt = elDayText.value.trim();

  elDateKey.textContent = getDateKeyFromInput();
  elDayDateKey.textContent = getDayDateKeyFromInput();
  elTitleCount.textContent = `${elTitle.value.length} / 47`;
  elNoteCount.textContent = `${elNote.value.length} / 127`;
  elDayTextCount.textContent = `${elDayText.value.length} / 127`;

  fb.fill(0);

  // Cabecera: fecha centrada + línea fina (u8g2_font_6x12_tf real)
  const hdr = parseDateForHeader(dateKey);
  const hw = measureU8g2Width("6x12", hdr);
  drawU8g2Text("6x12", Math.floor((128 - hw) / 2), 11, hdr);
  drawHLine(8, 14, 112);

  // Flechas laterales Y=42
  drawNavArrows(42);

  let metaParts = [];
  if (!U8G2_FONTS) {
    metaParts.push("<span>Cargando fuentes U8g2...</span>");
  } else if (activeTab === "days") {
    if (!dayTxt) {
      drawAutoFit("Escribe un refrán...", 64, 18, 60, 108, 2, false);
      metaParts.push("<span>Esperando refrán</span>");
    } else {
      const r = drawAutoFit(dayTxt, 64, 18, 60, 108, 4, false);
      if (r) {
        metaParts.push(`<span>Refrán: <code>${r.font}</code></span>`);
        metaParts.push(`<span>Líneas: <code>${r.lines}</code></span>`);
        metaParts.push(`<span>Caja: <code>${r.width}×${r.height} px</code></span>`);
        if (r.truncated) metaParts.push(`<span style="color:#fca5a5;">Texto recortado</span>`);
      }
    }
  } else if (!title && !note) {
    drawAutoFit("Escribe un evento...", 64, 18, 60, 108, 2, false);
    metaParts.push("<span>Esperando texto</span>");
  } else if (title && note) {
    const r1 = drawAutoFit(title, 64, 18, 38, 108, 2, true);
    const r2 = drawAutoFit(note,  64, 40, 60, 108, 2, false);
    if (r1) metaParts.push(`<span>Título: <code>${r1.font}</code> (${r1.lines} lín.)</span>`);
    if (r2) metaParts.push(`<span>Nota: <code>${r2.font}</code> (${r2.lines} lín.)</span>`);
  } else {
    const r = drawAutoFit(title || note, 64, 18, 60, 108, 3, true);
    if (r) {
      metaParts.push(`<span>Fuente: <code>${r.font}</code></span>`);
      metaParts.push(`<span>Líneas: <code>${r.lines}</code></span>`);
      metaParts.push(`<span>Caja: <code>${r.width}×${r.height} px</code></span>`);
      if (r.truncated) metaParts.push(`<span style="color:#fca5a5;">Texto recortado</span>`);
    }
  }
  elSimMeta.innerHTML = metaParts.join("");

  // Volcar framebuffer 1-bit exacto al canvas 128x64
  const img = ctx.createImageData(128, 64);
  const d = img.data;
  for (let i = 0; i < fb.length; i++) {
    const on = fb[i] === 1;
    const p = i * 4;
    d[p]     = on ? 222 : 5;
    d[p + 1] = on ? 248 : 9;
    d[p + 2] = on ? 255 : 14;
    d[p + 3] = 255;
  }
  ctx.putImageData(img, 0, 0);
}

// =========================================================================
// Gestión de lista y API local
// =========================================================================
function sortKey(ev) {
  const p = (ev.date || "").split("-");
  if (p.length === 2) return `${p[0]}-${p[1]}-0000`;
  if (p.length === 3) return `${p[1]}-${p[2]}-${p[0]}`;
  return "99-99-9999";
}

function renderList() {
  const list = state.events || [];
  elEvTotal.textContent = list.length;
  elTabEvCount.textContent = list.length;
  const approxBytes = new TextEncoder().encode(JSON.stringify(state, null, 2) + "\n").length;
  elBytesInfo.textContent = `${approxBytes} B / 32 KB`;
  elBytesInfoDays.textContent = `${approxBytes} B / 32 KB`;
  renderDaysList();

  if (list.length === 0) {
    elEventList.innerHTML = `<div class="empty-state">Todavía no hay eventos en <code>daily.json</code>.</div>`;
    return;
  }

  const indexed = list.map((ev, idx) => ({ ev, idx }));
  indexed.sort((a, b) => sortKey(a.ev).localeCompare(sortKey(b.ev)));

  elEventList.innerHTML = "";
  for (const { ev, idx } of indexed) {
    const isOnce = (ev.date || "").split("-").length === 3;
    const item = document.createElement("div");
    item.className = "event-item" + (idx === selectedIdx ? " selected" : "");
    item.innerHTML = `
      <div class="date-badge ${isOnce ? "once" : ""}" title="${isOnce ? "Fecha puntual" : "Repetición anual"}">
        ${ev.date}
      </div>
      <div>
        <div class="ev-title"></div>
        ${ev.note ? `<div class="ev-note"></div>` : ""}
      </div>
      <div class="ev-actions">
        <button type="button" class="btn btn-sm" data-act="edit">Editar</button>
        <button type="button" class="btn btn-danger" data-act="del">Borrar</button>
      </div>
    `;
    item.querySelector(".ev-title").textContent = ev.title || "(Sin título)";
    if (ev.note) item.querySelector(".ev-note").textContent = ev.note;

    item.addEventListener("click", (e) => {
      const act = e.target.getAttribute("data-act");
      if (act === "del") {
        e.stopPropagation();
        deleteEvent(idx);
        return;
      }
      if (act === "edit") {
        e.stopPropagation();
        startEdit(idx);
        return;
      }
      previewEvent(idx);
    });
    elEventList.appendChild(item);
  }
}

function loadEventIntoForm(ev) {
  const parts = (ev.date || "").split("-");
  if (parts.length === 3) {
    setMode(false);
    elDate.value = ev.date;
  } else if (parts.length === 2) {
    setMode(true);
    const yr = new Date().getFullYear();
    elDate.value = `${yr}-${parts[0]}-${parts[1]}`;
  }
  elTitle.value = ev.title || "";
  elNote.value = ev.note || "";
  renderOledPreview();
}

function previewEvent(idx) {
  selectedIdx = idx;
  if (editingIdx === -1) {
    loadEventIntoForm(state.events[idx]);
  }
  renderList();
}

function startEdit(idx) {
  editingIdx = idx;
  selectedIdx = idx;
  elFormHeading.textContent = "Editando evento";
  elBtnAdd.textContent = "✓ Guardar cambios";
  elBtnCancel.style.display = "inline-flex";
  loadEventIntoForm(state.events[idx]);
  renderList();
  elTitle.focus();
}

function resetForm(clearText = true) {
  editingIdx = -1;
  elFormHeading.textContent = "Nuevo evento";
  elBtnAdd.textContent = "+ Añadir evento";
  elBtnCancel.style.display = "none";
  if (clearText) {
    elTitle.value = "";
    elNote.value = "";
  }
  renderOledPreview();
}

async function saveLocal() {
  const res = await fetch("/api/save", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(state),
  });
  const json = await res.json();
  if (!res.ok || !json.ok) {
    throw new Error(json.error || "Error guardando daily.json");
  }
  dirtyGitHub = true;
  setSyncStatus("Cambios sin subir a GitHub", "dirty");
}

async function onAddOrSave() {
  const title = elTitle.value.trim();
  const note = elNote.value.trim();
  if (!title && !note) {
    showToast("Escribe al menos un texto para el evento.", false);
    elTitle.focus();
    return;
  }
  const ev = { date: getDateKeyFromInput(), title, note };
  if (editingIdx >= 0) {
    state.events[editingIdx] = ev;
    selectedIdx = editingIdx;
  } else {
    state.events.push(ev);
    selectedIdx = state.events.length - 1;
  }
  try {
    await saveLocal();
    const wasEdit = editingIdx >= 0;
    resetForm(false);
    renderList();
    showToast(wasEdit ? "Evento actualizado en local. Pulsa «Sincronizar con GitHub» para publicarlo."
                      : "Evento añadido en local. Pulsa «Sincronizar con GitHub» para publicarlo.", true);
  } catch (err) {
    showToast(err.message, false);
  }
}

async function deleteEvent(idx) {
  state.events.splice(idx, 1);
  if (editingIdx === idx) resetForm(true);
  else if (editingIdx > idx) editingIdx--;
  if (selectedIdx === idx) selectedIdx = -1;
  try {
    await saveLocal();
    renderList();
    showToast("Evento eliminado en local. Pulsa «Sincronizar con GitHub» para actualizar.", true);
  } catch (err) {
    showToast(err.message, false);
  }
}

async function syncToGitHub() {
  elBtnSync.disabled = true;
  elBtnSync.textContent = "Sincronizando...";
  try {
    const res = await fetch("/api/sync", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(state),
    });
    const json = await res.json();
    if (!res.ok || !json.ok) {
      throw new Error(json.error || "Error sincronizando con GitHub");
    }
    dirtyGitHub = false;
    setSyncStatus(`Sincronizado (${json.commit})`, "ok");
    showToast(`Subido correctamente a GitHub (commit ${json.commit}, ${json.bytes} B). La radio lo descargará automáticamente.`, true);
  } catch (err) {
    showToast("Error al sincronizar: " + err.message, false);
  } finally {
    elBtnSync.disabled = false;
    elBtnSync.textContent = "↑ Sincronizar con GitHub";
  }
}

async function pullFromGitHub() {
  elBtnPull.disabled = true;
  elBtnPull.textContent = "Descargando...";
  try {
    const res = await fetch("/api/pull", { method: "POST" });
    const json = await res.json();
    if (!res.ok || !json.ok) {
      throw new Error(json.error || "Error leyendo de GitHub");
    }
    state = json.data;
    dirtyGitHub = false;
    resetForm(false);
    renderList();
    if (state.events.length > 0) loadEventIntoForm(state.events[0]);
    setSyncStatus("Al día con GitHub", "ok");
    showToast(`Descargado daily.json desde GitHub (${state.events.length} eventos).`, true);
  } catch (err) {
    showToast("Error al traer de GitHub: " + err.message, false);
  } finally {
    elBtnPull.disabled = false;
    elBtnPull.textContent = "↓ Traer de GitHub";
  }
}

function setMode(annual) {
  isAnnual = annual;
  elModeAnnual.classList.toggle("active", annual);
  elModeOnce.classList.toggle("active", !annual);
  elDateHint.textContent = annual
    ? "Se repetirá todos los años (cumpleaños, aniversarios, santos)."
    : "Solo se mostrará en este año concreto (citas, reuniones).";
  renderOledPreview();
}

function setDayMode(annual) {
  dayIsAnnual = annual;
  elDayModeAnnual.classList.toggle("active", annual);
  elDayModeOnce.classList.toggle("active", !annual);
  renderOledPreview();
}

function setActiveTab(tab) {
  activeTab = tab;
  elTabEvents.classList.toggle("active", tab === "events");
  elTabDays.classList.toggle("active", tab === "days");
  elPanelEvents.style.display = tab === "events" ? "flex" : "none";
  elPanelDays.style.display = tab === "days" ? "flex" : "none";
  if (tab === "days" && !elDayText.value.trim()) {
    const flat = getFlatDays();
    if (flat.length > 0) loadDayIntoForm(flat[0].date, flat[0].text);
  }
  renderOledPreview();
}

function getFlatDays() {
  const days = state.days || {};
  const rows = [];
  for (const [date, val] of Object.entries(days)) {
    const arr = Array.isArray(val) ? val : [val];
    arr.forEach((item, idx) => {
      const text = typeof item === "string" ? item : (item && item.text ? item.text : "");
      if (text) rows.push({ date, idx, text });
    });
  }
  rows.sort((a, b) => sortKey({ date: a.date }).localeCompare(sortKey({ date: b.date })));
  return rows;
}

function renderDaysList() {
  const rows = getFlatDays();
  elDayTotal.textContent = rows.length;
  elTabDayCount.textContent = rows.length;

  if (rows.length === 0) {
    elDayList.innerHTML = `<div class="empty-state">Todavía no hay refranes ni textos en <code>days</code>.</div>`;
    return;
  }

  elDayList.innerHTML = "";
  for (const row of rows) {
    const isOnce = row.date.split("-").length === 3;
    const key = `${row.date}#${row.idx}`;
    const item = document.createElement("div");
    item.className = "event-item" + (key === selectedDayKey ? " selected" : "");
    item.innerHTML = `
      <div class="date-badge ${isOnce ? "once" : ""}">${row.date}</div>
      <div><div class="ev-title" style="font-weight:500; font-size:13.5px;"></div></div>
      <div class="ev-actions">
        <button type="button" class="btn btn-sm" data-act="edit">Editar</button>
        <button type="button" class="btn btn-danger" data-act="del">Borrar</button>
      </div>
    `;
    item.querySelector(".ev-title").textContent = row.text;
    item.addEventListener("click", (e) => {
      const act = e.target.getAttribute("data-act");
      if (act === "del") {
        e.stopPropagation();
        deleteDayEntry(row.date, row.idx);
        return;
      }
      if (act === "edit") {
        e.stopPropagation();
        startDayEdit(row.date, row.idx, row.text);
        return;
      }
      selectedDayKey = key;
      if (!editingDay) loadDayIntoForm(row.date, row.text);
      renderDaysList();
    });
    elDayList.appendChild(item);
  }
}

function loadDayIntoForm(dateKey, text) {
  const parts = (dateKey || "").split("-");
  if (parts.length === 3) {
    setDayMode(false);
    elDayDate.value = dateKey;
  } else if (parts.length === 2) {
    setDayMode(true);
    elDayDate.value = `${new Date().getFullYear()}-${parts[0]}-${parts[1]}`;
  }
  elDayText.value = text || "";
  renderOledPreview();
}

function startDayEdit(dateKey, idx, text) {
  editingDay = { date: dateKey, idx };
  selectedDayKey = `${dateKey}#${idx}`;
  elDayFormHeading.textContent = "Editando refrán";
  elBtnDayAdd.textContent = "✓ Guardar cambios";
  elBtnDayCancel.style.display = "inline-flex";
  loadDayIntoForm(dateKey, text);
  renderDaysList();
  elDayText.focus();
}

function resetDayForm(clearText = true) {
  editingDay = null;
  elDayFormHeading.textContent = "Nuevo refrán / texto del día";
  elBtnDayAdd.textContent = "+ Añadir refrán";
  elBtnDayCancel.style.display = "none";
  if (clearText) elDayText.value = "";
  renderOledPreview();
}

async function onDayAddOrSave() {
  const text = elDayText.value.trim();
  if (!text) {
    showToast("Escribe el texto del refrán o efeméride.", false);
    elDayText.focus();
    return;
  }
  const dateKey = getDayDateKeyFromInput();
  if (!state.days || typeof state.days !== "object") state.days = {};

  if (editingDay) {
    const oldArr = Array.isArray(state.days[editingDay.date]) ? state.days[editingDay.date] : [];
    if (editingDay.date === dateKey) {
      oldArr[editingDay.idx] = text;
      state.days[dateKey] = oldArr;
    } else {
      oldArr.splice(editingDay.idx, 1);
      if (oldArr.length === 0) delete state.days[editingDay.date];
      else state.days[editingDay.date] = oldArr;
      if (!Array.isArray(state.days[dateKey])) state.days[dateKey] = [];
      state.days[dateKey].push(text);
    }
  } else {
    if (!Array.isArray(state.days[dateKey])) state.days[dateKey] = [];
    state.days[dateKey].push(text);
  }

  try {
    await saveLocal();
    const wasEdit = !!editingDay;
    resetDayForm(false);
    renderList();
    showToast(wasEdit ? "Refrán actualizado en local. Pulsa «Sincronizar con GitHub» para publicarlo."
                      : "Refrán añadido en local. Pulsa «Sincronizar con GitHub» para publicarlo.", true);
  } catch (err) {
    showToast(err.message, false);
  }
}

async function deleteDayEntry(dateKey, idx) {
  const arr = Array.isArray(state.days[dateKey]) ? state.days[dateKey] : [];
  arr.splice(idx, 1);
  if (arr.length === 0) delete state.days[dateKey];
  else state.days[dateKey] = arr;
  if (editingDay && editingDay.date === dateKey && editingDay.idx === idx) resetDayForm(true);
  try {
    await saveLocal();
    renderList();
    showToast("Refrán eliminado en local. Pulsa «Sincronizar con GitHub» para actualizar.", true);
  } catch (err) {
    showToast(err.message, false);
  }
}

elTabEvents.addEventListener("click", () => setActiveTab("events"));
elTabDays.addEventListener("click", () => setActiveTab("days"));
elModeAnnual.addEventListener("click", () => setMode(true));
elModeOnce.addEventListener("click", () => setMode(false));
elDayModeAnnual.addEventListener("click", () => setDayMode(true));
elDayModeOnce.addEventListener("click", () => setDayMode(false));
elDate.addEventListener("input", renderOledPreview);
elTitle.addEventListener("input", renderOledPreview);
elNote.addEventListener("input", renderOledPreview);
elDayDate.addEventListener("input", renderOledPreview);
elDayText.addEventListener("input", renderOledPreview);
elBtnAdd.addEventListener("click", onAddOrSave);
elBtnCancel.addEventListener("click", () => resetForm(true));
elBtnDayAdd.addEventListener("click", onDayAddOrSave);
elBtnDayCancel.addEventListener("click", () => resetDayForm(true));
elBtnSync.addEventListener("click", syncToGitHub);
elBtnPull.addEventListener("click", pullFromGitHub);
elTitle.addEventListener("keydown", (e) => { if (e.key === "Enter") onAddOrSave(); });
elNote.addEventListener("keydown", (e) => { if (e.key === "Enter") onAddOrSave(); });

async function init() {
  elDate.value = todayIso();
  elDayDate.value = todayIso();
  try {
    const [resData, resFonts] = await Promise.all([
      fetch("/api/data"),
      fetch("/api/fonts"),
    ]);
    const jsonData = await resData.json();
    const jsonFonts = await resFonts.json();
    U8G2_FONTS = jsonFonts.fonts || null;
    state = jsonData.data || { version: 1, events: [], days: {} };
    renderList();
    if (state.events.length > 0) {
      selectedIdx = 0;
      loadEventIntoForm(state.events[0]);
      renderList();
    } else {
      renderOledPreview();
    }
    setSyncStatus("Cargado desde local", "ok");
  } catch (err) {
    setSyncStatus("Error de carga", "dirty");
    showToast("No se pudo cargar daily.json: " + err.message, false);
    renderOledPreview();
  }
}

init();
</script>
</body>
</html>
"""


class DailyEditorHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args: Any) -> None:
        pass  # Consola limpia

    def send_json(self, code: int, payload: dict[str, Any]) -> None:
        raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def read_json_body(self) -> Any:
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length) if length > 0 else b"{}"
        return json.loads(body.decode("utf-8"))

    def do_GET(self) -> None:
        if self.path == "/" or self.path.startswith("/?"):
            raw = HTML_PAGE.encode("utf-8")
            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)
            return

        if self.path == "/api/data":
            data = load_local_data()
            self.send_json(HTTPStatus.OK, {"ok": True, "data": data, "repo": GITHUB_REPO})
            return

        if self.path == "/api/fonts":
            fonts = load_u8g2_fonts()
            self.send_json(HTTPStatus.OK, {"ok": True, "fonts": fonts})
            return

        self.send_error(HTTPStatus.NOT_FOUND)

    def do_POST(self) -> None:
        try:
            if self.path == "/api/save":
                data = self.read_json_body()
                text, raw = validate_and_serialize(data)
                DAILY_PATH.write_text(text, encoding="utf-8")
                self.send_json(HTTPStatus.OK, {"ok": True, "bytes": len(raw)})
                return

            if self.path == "/api/sync":
                data = self.read_json_body()
                text, raw = validate_and_serialize(data)
                DAILY_PATH.write_text(text, encoding="utf-8")
                n = len(json.loads(text).get("events", []))
                gh_res = github_push_daily(raw, f"Update daily.json ({n} eventos)")
                self.send_json(
                    HTTPStatus.OK,
                    {"ok": True, "bytes": len(raw), "commit": gh_res["commit"], "url": gh_res["url"]},
                )
                return

            if self.path == "/api/pull":
                data, _ = github_get_remote()
                text, raw = validate_and_serialize(data)
                DAILY_PATH.write_text(text, encoding="utf-8")
                self.send_json(HTTPStatus.OK, {"ok": True, "data": json.loads(text), "bytes": len(raw)})
                return

            self.send_error(HTTPStatus.NOT_FOUND)
        except Exception as exc:
            self.send_json(HTTPStatus.BAD_REQUEST, {"ok": False, "error": str(exc)})


def main() -> None:
    parser = argparse.ArgumentParser(description="Editor local de daily.json para Radio ESP32")
    parser.add_argument("--port", type=int, default=8765, help="Puerto local (defecto: 8765)")
    parser.add_argument("--no-browser", action="store_true", help="No abrir el navegador automáticamente")
    args = parser.parse_args()

    port = args.port
    server = None
    for candidate in range(port, port + 10):
        try:
            server = ThreadingHTTPServer(("127.0.0.1", candidate), DailyEditorHandler)
            port = candidate
            break
        except OSError:
            continue

    if server is None:
        print("Error: no se encontró ningún puerto libre.", file=sys.stderr)
        sys.exit(1)

    url = f"http://127.0.0.1:{port}/"
    print(f"Editor de eventos Radio ESP32 activo en: {url}")
    print(f"Archivo local : {DAILY_PATH}")
    print(f"Repo privado  : {GITHUB_REPO} ({GITHUB_BRANCH}/{GITHUB_FILE})")
    print("Pulsa Ctrl+C para cerrar.")

    if not args.no_browser:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nCerrando editor...")
        server.server_close()


if __name__ == "__main__":
    main()
