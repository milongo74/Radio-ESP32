# Radio por Internet con ESP32-S3

## Descripción del proyecto

Radio de streaming por Internet de sobremesa, autónoma y de cero mantenimiento, basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal). Reproduce emisoras de radio en MP3, AAC y HLS (`m3u8`) por I2S hacia un DAC **`PCM5102`** y un amplificador mono **`TPA3118 PBTL`** alimentado a `14 V`, conectado al **módulo acústico sellado completo de un Google Nest Mini (2ª generación, 40 mm, 4 Ω)**. Cuenta con pantalla **OLED SH1106 1.3" 128×64 (I2C)**, **10 pulsadores físicos** (cruceta de 5 direcciones + barra de 5 *presets*), portal web local / AP cautivo de rescate, **actualización Pull OTA desde GitHub Releases con *rollback***, sincronización remota de emisoras en `LittleFS` y **caja de madera con frontal impreso en 3D (`165 × 136 × 3 mm`)**.

---

## Hardware (estado actual — Fase 2 validada en banco, pendiente de cerrar caja)

| Componente | Detalle actual |
|---|---|
| **MCU** | ESP32-S3 N16R8 DevKitC-1 montado sobre placa base de expansión con bornas de tornillo y doble hilera de pines; **resistencia pull-up externa de 4,7 kΩ entre `GPIO0` y `3V3`** (garantiza arranque limpio en frío sin entrar en ROM Download Mode) |
| **Alimentación principal** | Adaptador original **Google Nest Mini 2ª Gen (`14 V / 1,1 A`)** directo a borna `IN` del *buck* (`13,7 V DC` en carga), derivado en paralelo hacia **`P1` (`+ DC −`)** del `TPA3118` |
| **Regulador 5 V (*buck*)** | **ICQUANZX DC `9–36 V → 5–5,2 V / 5 A`** síncrono (`100 µF / 50 V` en entrada, `470 µF / 16 V` en salida; **`5,22 V` en vacío / `5,2 V` estables bajo carga**), cableado **en estrella**: Par 1 a `5V/GND` de la placa ESP32-S3 y Par 2 a `VIN/GND` del `PCM5102` |
| **DAC I2S** | **DAOKAI `PCM5102` (GY-PCM5102 morada)**: 4 puentes traseros soldados con orientación verificada (`H1L`, `H2L`, `H4L` → centro+derecha `GND`; `H3L`/`XSMT` → centro+izquierda `A3V3`, medido `3,2 V DC`), **`SCK` puenteado a `GND`** (PLL interno) y 3 hilos cortos I2S (`GPIO 4/5/6`) |
| **Mezcla y atenuador *fail-safe*** | Cable jack 3,5 mm del `PCM5102` (`Tip/L` rojo, `Ring/R` negro, `Sleeve/GND` blanco) con mezcla mono y divisor pasivo *through-hole* **¼ W al 1 %**: `2 × 10 kΩ` (`L` y `R` → nodo `IN+`) + **`150 Ω`** (`IN+` ↔ `IN−`/blanco). Atenúa `30,9 dB`, limitando por hardware la salida a **`~3,6 W` RMS en 4 Ω** (`≤ 0,51 A` peor caso en 14 V) sin depender del firmware ni tocar SMD |
| **Amplificador** | **Socobeta `TPA3118 PBTL` mono** (placa azul con filtro LC doble bobina `330`, ganancia de fábrica `36 dB` con `R3 = 75 kΩ` / `R4 = 47 kΩ`, `Z_in = 9 kΩ`, DC diferencial en `P3` medido en **`−2,5 mV DC`**) |
| **Transductor acústico** | Conjunto acústico sellado completo de **Google Nest Mini (2ª Gen)** (cono 40 mm, 4 Ω en su cámara original), conectado a **`P3` (`OUT+`/`OUT−`)** del `TPA3118` |
| **Pantalla** | OLED SH1106 1.3" 128×64 de 4 pines (`U8g2` Hardware I2C 400 kHz en GPIO 8/9 con recuperación de bus). **Operativa y validada** |
| **Controles físicos (10 botones)** | **Cruceta de 5 direcciones** (montada ya en las torretas traseras del frontal 3D) + **barra de 5 *presets*** (montada en su soporte impreso 3D), todos con común a `GND` y `INPUT_PULLUP` interno. **Operativos y validados** |
| **Mueble y soportes 3D** | Caja de madera mecanizada + panel frontal blanco impreso en PLA (`165 × 136 × 3 mm`, pared antitransparencia de 1,4 mm y 4 orejetas traseras para bridas del Nest Mini). Pendiente únicamente de ordenar/fijar los nuevos módulos y cerrar la trasera |

---

## Mapeado de pines (`include/config.h`)

| Señal | GPIO / Conexión | Notas |
|---|---|---|
| I2S BCLK (`BCK`) | `4` | Reloj de bit I2S hacia `PCM5102` |
| I2S LRC (`LCK`) | `5` | Word Select / Left-Right Clock hacia `PCM5102` |
| I2S DIN (`DOUT`) | `6` | Datos PCM hacia `PCM5102` |
| `PCM5102` `SCK` | Puenteado a **`GND`** del `PCM5102` | Activa el PLL interno del DAC |
| `PCM5102` `VIN`/`GND` | Par independiente desde `OUT+/OUT−` del *buck* (`5,2 V`) | Alimentación en estrella (LDO interno entrega `3,2 V` en `A3V3`) |
| OLED SCL | `9` | Hardware I2C 400 kHz (`U8G2_SH1106_128X64_NONAME_F_HW_I2C`) con recuperación de bus en arranque |
| OLED SDA | `8` | Dirección `0x3C` (vista frontal conector arriba, izq→der: `1:VDD→3V3`, `2:GND`, `3:SCK→9`, `4:SDA→8`) |
| Cruceta UP (Vol+) | `10` | Repetición rápida continua (`180 ms` retardo, `45 ms` cadencia); en Standby nocturno activa ojeada 12 s |
| Cruceta DOWN (Vol−) | `11` | Repetición rápida continua (`45 ms`); en Standby nocturno activa ojeada 12 s |
| Cruceta OK (Power / EQ / Rescate) | `12` | Corta: Standby / Wake · **Mantener 1,5 s (en reproducción)**: ciclar EQ con overlay · **Mantener 8 s**: portal Wi-Fi `Radio-Config` |
| Cruceta PREV (Emisora − / Vista −) | `13` | En reproducción: emisora anterior (`500 ms`) · **En Standby**: vista anterior del carrusel (28 s de pausa) o ojeada nocturna |
| Cruceta NEXT (Emisora + / Vista +) | `14` | En reproducción: emisora siguiente (`500 ms`) · **En Standby**: vista siguiente del carrusel (28 s de pausa) o ojeada nocturna |
| Preset 1 .. 5 | `7, 15, 16, 17, 18` | Todos en lateral `J1`, libres de PSRAM Octal. Corta: cargar emisora (despierta directo desde Standby) · **Larga (> 2 s)**: memorizar con aviso OLED |
| Arranque (`BOOT`) | `0` (`GPIO0` → `4,7 kΩ` → `3V3`) | Pull-up externo en bornas para asegurar `GPIO0 = 1` antes que `EN` en arranques en frío |

---

## Firmware y Arquitectura de Software

Build: **PlatformIO**, `pioarduino/platform-espressif32` **`54.03.21-2`** (**Arduino Core 3.2.1 / ESP-IDF 5.4**), placa `esp32-s3-devkitc1-n16r8`, CPU 240 MHz, `qio_opi` (16 MB Flash Quad + 8 MB PSRAM Octal), particiones `default_16MB.csv`, versión `FW_VERSION "1.0.0"`.

Librerías externas (`platformio.ini`):
- `schreibfaul1/ESP32-audioI2S` **`v3.4.4`** — decodificación MP3/AAC/`libfaad2` (HE-AAC + SBR)/FLAC/OPUS/HLS, driver moderno `i2s_std`, volumen logarítmico de alta resolución y filtros IIR en `float32`
- `olikraus/U8g2@~2.36.0` — renderizado gráfico OLED SH1106
- `bblanchon/ArduinoJson@^7.0.0` — parseo de Open-Meteo, `stations.json` y manifiesto OTA `version.json`
- `ricmoo/QRCode@^0.0.1` — generación ligera de códigos QR (Versión 2/3) en pantalla OLED para emisoras a la carta

### Módulos del proyecto

| Ruta | Responsabilidad |
|---|---|
| `src/main.cpp` | Arranque, neutralización en enlace de `esp_brownout_init` (`-Wl,--wrap=esp_brownout_init`), registro de `esp_reset_reason()` y bucle principal de `RadioApp` |
| `src/RadioApp.{h,cpp}` | Orquestador: Wi-Fi con *roaming* BSSID, máquina de standby, eventos de entrada, comandos serie, coordinación de OTA local/remoto y telemetría `[beat]` cada 5 s |
| `lib/AudioEngine/` | Construcción diferida de `Audio` en `begin()`, tarea de red (`audioplay`, prioridad 1 en **Core 0**) + tarea interna de decodificación/I2S (`PeriodicTask` fijada al **Core 1**), cola de control (`xQueueCreate(10)`), volumen atómico *último gana*, fundidos *anti-pop*, EQ fija plana (`0/0/0 dB`) y DSP por muestra en `audio_process_i2s` (paso alto 90 Hz con frecuencia nativa y *soft clipper* ~−1 dBFS) |
| `lib/InputController/` | Máquina de estados para **10 botones** con *debounce*, auto-repetición y *cooldown* independientes por botón (`OK`: 8 s rescate Wi-Fi; *presets*: 2 s memorizar) |
| `lib/DisplayManager/` | Interfaz OLED SH1106 v3 (UTF-8 `_tf` + `WeatherIcons.h` + `QRCode`): reproducción estilo **Hi-Fi Dial** dinámico con nombre completo en 1–2 líneas, ticker **ICY** (*marquee*), **modo QR persistente** en mitad izquierda (`64×64` px) para emisoras con `qrUrl` (*Radio a la carta*) y *overlays* de volumen/preset; **Standby de 3 vistas** en carrusel de 5 pasos (`Hora → Clima → Hora → Clima → Diario`), clima dual Vigo/Yecla con iconos `24×20` y cifras de `18 px`, flechas `< >` a altura variable, *pixel-shift* orbital, brillo adaptativo solar y apagado nocturno (`01:00–06:00`) con ojeada de 12 s |
| `lib/DailyContent/` | Cliente HTTPS con `Authorization: Bearer` y `ETag` hacia `LittleFS` (`/daily.json`) para refranes, efemérides y eventos personales por fecha (`MM-DD` / `YYYY-MM-DD`) con alternancia 2:1 y 50 % |
| `lib/WeatherService/` | Consulta HTTP única multicoordenada a Open-Meteo (`forecast_days=1`) cada 15 min (con *backoff* `30 s → 60 s → 5 min` en fallo) para **Vigo** y **Yecla**, validación estricta JSON, `is_day` real, orto/ocaso y caducidad independiente de 2 h por ciudad |
| `lib/ConfigStorage/` | Persistencia en NVS (`Preferences`, diferida 1 s): emisora activa y 5 *presets* por **URL** (`st_url`, `preset_u0..4`, inmunes al reordenamiento), volumen, credenciales Wi-Fi personalizadas, **2 emisoras privadas** (`PRIVATE_STATION_*` y `PRIVATE_STATION2_*` + `qrUrl` sembradas desde `include/secrets.h`) y contadores de validación post-OTA |
| `lib/Stations/` | Catálogo de hasta `32` emisoras cargado desde `LittleFS` (`/stations.json`) con respaldo de 25 emisoras compilado en flash, filtrado de emisoras ocultas (`"hidden": true`) sin huecos en el dial, búsqueda por URL (`stationsFindByUrl`), sincronización HTTPS desde GitHub (`main/stations.json`) e inyección automática al final de las emisoras privadas desde NVS |
| `lib/RemoteOta/` | Actualización Pull OTA contra GitHub Releases (`version.json` semver + descarga HTTPS de `.bin`) y guardián de **rollback automático** (`esp_ota_set_boot_partition`) tras 3 arranques fallidos o 3 min sin Wi-Fi post-OTA |
| `lib/WebPortal/` | Servidor web en puerto `80` (`http://radio-esp32.local/`) + portal cautivo DNS en modo AP (`Radio-Config`): estado con frecuencia de audio (`Hz`) y telemetría DSP, escaneo y guardado de Wi-Fi, subida manual de firmware `.bin` por navegador, sincronización de emisoras y comprobación OTA |
| `hardware/` | Scripts Python (`manifold3d` + `trimesh`) y STLs verificados del frontal `165 × 136 × 3 mm` y soportes de cruceta y barra de *presets* (variantes PCB plana 1,6 mm y Dupont) |
| `.github/workflows/` | `ci-build.yml` (compilación en cada `push`/`PR` sobre `main`) y `release-firmware.yml` (compilación en tags `v*.*.*` generando `firmware.bin` + `version.json` con hash `sha256` en GitHub Releases) |

---

### Emisoras configuradas actualmente (`stations.json` — 25 emisoras)

| # | Emisora | Stream / Formato | Ámbito |
|---|---|---|---|
| 1 (idx 0) | **SER Radio Vigo** | `SER_ASO_VIGO.mp3` (StreamTheWorld) | **Por defecto**, Generalista / Local Vigo |
| 2 (idx 1) | Onda Cero Vigo | `OC_VIGOAAC.aac` (StreamTheWorld) | Generalista / Local Vigo |
| 3 (idx 2) | Radio Galega | `playlist.m3u8` (CRTVG HLS) | Autonómica Galicia |
| 4 (idx 3) | Son Galicia Radio | `playlist.m3u8` (CRTVG HLS) | Música tradicional gallega |
| 5 (idx 4) | Radio Nacional Galicia | `rne1/gal/aac/high` (RTVE AAC) | Pública / Desconexión Galicia |
| 6 (idx 5) | COPE Vigo | `copesedes/vigo.mp3` (Flumotion) | Generalista / Local Vigo |
| 7 (idx 6) | Radio 5 Galicia | `rne5/lcg/aac/high` (RTVE AAC) | Noticias 24 h / Galicia |
| 8 (idx 7) | Europa FM Vigo | `EFM_VIGOAAC.aac` (StreamTheWorld) | Pop-Rock / Vigo |
| 9 (idx 8) | LOS40 | `LOS40.mp3` (StreamTheWorld) | Éxitos actuales (emisión nacional directa, +6,8 dB dinámica frente a local) |
| 10 (idx 9) | LOS40 Classic | `LOS40_CLASSIC.mp3` (StreamTheWorld) | Clásicos 80s-90s (emisión nacional directa) |
| 11 (idx 10) | Cadena Dial | `CADENADIAL.mp3` (StreamTheWorld) | Pop en español |
| 12 (idx 11) | Kiss FM | `adhandler.../get_link?...:8443/bbkissfm/mp3/icecast.audio` (Cires21, 1 salto) | Adult Contemporary / España |
| 13 (idx 12) | Melodía FM | `MELODIA_FMAAC.aac` (StreamTheWorld) | Pop melódico 70s-90s |
| 14 (idx 13) | Cadena 100 | `flucast09.../cope/cadena100.mp3` (directo) | Pop y variedades |
| 15 (idx 14) | Radio Galega Música | `playlist.m3u8` (CRTVG HLS) | Musical autonómica |
| 16 (idx 15) | Radiolé | `RADIOLE.mp3` (StreamTheWorld) | Música española / Copla / Rumba |
| 17 (idx 16) | Radio Swiss Jazz | `rsj/aac/192` (SRG SSR AAC 192k) | Jazz sin publicidad |
| 18 (idx 17) | Radio Swiss Classic | `rsc_de/aac/192` (SRG SSR AAC 192k) | Clásica sin publicidad |
| 19 (idx 18) | FIP Radio France | `fip-hifi.aac` (Radio France AAC HiFi) | Ecléctica / Jazz / Soul sin publi |
| 20 (idx 19) | SomaFM Groove Salad | `groovesalad-128-aac` (Icecast AAC 128k) | Ambient / Chillout sin publi |
| 21 (idx 20) | Radio Swiss Pop | `rsp/aac/192` (SRG SSR AAC 192k) | Pop internacional melódico sin publi |
| 22 (idx 21) | FIP Pop | `fippop-hifi.aac` (Radio France AAC 194k) | Pop clásico y elegante sin publi |
| 23 (idx 22) | Radio Paradise Mellow | `mellow-128` (AAC 128k, `trimDb: -2`) | Soft-rock / clásicos suaves sin publi |
| 24 (idx 23) | M80 Rádio | `m80.aac` (Bauer PT AAC 127k, `trimDb: -2`) | Oldies 70s, 80s y 90s |
| 25 (idx 24) | Smooth FM | `smooth.aac` (Bauer PT AAC 126k, `trimDb: -2`) | Soul suave, baladas y pop melódico |

---

### Comandos por puerto serie (115200 baudios)

| Tecla | Acción |
|---|---|
| `+` / `-` | Subir / bajar volumen (`0..21`, persiste en NVS tras 1 s) |
| `n` / `p` | Siguiente / anterior emisora en reproducción (en Standby navega entre las 3 vistas) |
| `1` .. `5` | Cargar *preset* 1 .. 5 (despierta si estaba en Standby) |
| `s` | Alternar Standby / reproducción |
| `e` | Rotar modo de ecualización (`0`: Plana · `1`: Cálida `+4/-2/0` · `2`: Nest/Home Mini `+6/-4/+1` · `3`: Graves+ `+6/-6/+2`) con *overlay* OLED |
| `u` | Forzar comprobación inmediata de actualización Pull OTA en GitHub Releases |
| `l` | Forzar sincronización inmediata de `stations.json` desde GitHub hacia `LittleFS` |
| `d` | Forzar sincronización inmediata de `daily.json` desde GitHub privado hacia `LittleFS` |
| `w` | Abrir / cerrar manualmente el portal cautivo Wi-Fi de rescate (`Radio-Config`) |
| `r` | Reiniciar el ESP32-S3 |

---

### Contrato de contenido diario (`daily.json` en repositorio privado de GitHub)

Para mantener la privacidad de eventos/cumpleaños sin comprometer el Pull OTA del repositorio público `milongo74/Radio-ESP32`, `daily.json` se aloja en un **segundo repositorio privado** (p. ej. `milongo74/Radio-ESP32-data`) configurado en `include/secrets.h` (`REMOTE_DAILY_URL` + `REMOTE_DAILY_TOKEN` con permiso *Fine-grained PAT* `Contents: Read-only`):

```json
{
  "version": 1,
  "events": [
    { "date": "05-14", "title": "¡Cumpleaños de Mamá!", "note": "Llamar por la mañana" },
    { "date": "2026-12-24", "title": "Cena Nochebuena", "note": "21:00 en casa" }
  ],
  "days": {
    "12-11": [
      "En diciembre, se hielan las cañas y se asan castañas.",
      "1948: La ONU aprueba la Declaración de Derechos Humanos."
    ]
  }
}
```

- **Sincronización:** Al arrancar tras conectar Wi-Fi y cada 6 h en Standby usando `If-None-Match` (`ETag`) para evitar escrituras en `LittleFS` si el archivo no cambia. Si no hay contenido para hoy, la vista `Diario` se omite automáticamente del carrusel.
- **Regla de turnos:** Sin evento hoy, alterna al 50 % entre los textos de `days["MM-DD"]`. Con evento hoy, muestra **Evento en vueltas 1 y 2** y **Refrán/Efeméride en vuelta 3** (alternando entre sí al 50 % si hay dos).
- **Límites recomendados (UTF-8 en 128×64):** `days` ≤ 72 caracteres; `events.title` ≤ 20 caracteres; `events.note` ≤ 44 caracteres.

---

## Estado actual (29/12/2026)

**Funcionando y confirmado:**
- **Electrónica completa Fase 2 operativa y validada en banco** (sin cambios de firmware): fuente Nest Mini `14 V / 1,1 A` (`13,7 V` en carga), *buck* `ICQUANZX` a `5,2 V` estables bajo carga en estrella hacia ESP32-S3 y `PCM5102` (`A3V3 = 3,2 V`), atenuador pasivo *fail-safe* `2×10 kΩ + 150 Ω`, amplificador `TPA3118 PBTL` (`P3 = −2,5 mV DC`), altavoz Nest Mini 2ª Gen, OLED SH1106 y los 10 botones físicos. **Sonido limpio, potente y sin siseo audible en silencio.**
- **Audio dual-core sin bloqueos ni *pops***: tarea en Core 0 con drenaje rápido de TCP, fundidos suaves de entrada/salida, puente *thread-safe* para metadatos ICY (`StreamTitle`) hacia la UI y reconexión automática cada 2 s si cae el stream.
- **Interfaz OLED v3 y meteorología auditada**:
  - **Standby**: carrusel de 5 pasos (`Hora 15 s → Clima 12 s → Hora 15 s → Clima 12 s → Diario 12 s`), navegación manual con `PREV`/`NEXT` entre las 3 vistas (flechas `< >` a altura variable, pausa de cortesía de 28 s), clima dual Vigo/Yecla sin texto inferior con iconos `24×20` y cifras de `18 px`, *pixel-shift* orbital, contraste adaptativo solar (`Día 70 / Noche 18`) y apagado nocturno (`01:00–06:00`) con ojeada de 12 s (`contraste 10`).
  - **Reproducción (Hi-Fi Dial)**: cabecera limpia sin `P1..P5`, nombre completo en 1–2 líneas UTF-8, dial dinámico adaptado a `stationsCount()`, estado `Conectando...`, ticker ICY con *marquee* sustituyendo al dial, contraste adaptativo (`Día 180 / Noche 60`) y *overlays* de Volumen (21 bloques) y Memoria Guardada.
  - **Clima Open-Meteo (Vigo/Yecla)**: sin datos falsos *hardcoded*, *backoff* en fallos, validación estricta JSON, `is_day` real y caducidad independiente por ciudad.
- **Ecosistema OTA, administración y webapp móvil PWA**: portal web local, AP cautivo automático a los 2 min sin Wi-Fi, *roaming* inteligente entre puntos de acceso del mismo SSID, sincronización remota de `stations.json` (con emisoras ocultas y *presets* por URL inmunes al reordenamiento) y `daily.json` en `LittleFS` al pasar a Standby, Pull OTA desde GitHub con validación a los 20 s de Wi-Fi estable y *rollback* automático, y webapp móvil PWA instalable (*«La radio de la abuela»*, estilo *Postal Vintage*, 4 pestañas: **A la carta**, **Radio Abuela**, **Eventos** y **Emisoras**).

**Abierto / Pendiente:**
1. **Ensamblaje ordenado en la caja de madera:** Fijar los nuevos módulos (`buck`, `PCM5102`, `TPA3118`, cable atenuador), añadir alivio de tirón en el cable de `14 V` y cerrar la trasera de la caja.
2. **Ajuste fino opcional post-montaje:** Valorar si conviene reactivar el detector de *brownout* ahora que la alimentación de `5,2 V` es completamente estable.

---

## Registro cronológico de problemas e hitos técnicos

### P1 — «Slow stream, dropouts» en streams de alto bitrate [RESUELTO]
- **Observado inicialmente:** En versiones tempranas de un solo bucle, `groovesalad-256-mp3` y algunos nodos de StreamTheWorld oscilaban con búfer bajo (`< 4 KB`) porque los divisores internos de `Audio::loop()` y la latencia del bucle principal frenaban la lectura de la ventana TCP.
- **Solución definitiva:** Desactivar ahorro Wi-Fi (`WiFi.setSleep(false)`), aislar `AudioEngine` en Core 0 ejecutando **hasta 6 iteraciones seguidas de `m_audio.loop()` por tick** (`AudioEngine.cpp:283`) y añadir *roaming* automático al BSSID con mejor señal (`connectBestWifi` / `roamIfBetterAp`). Permite reproducir de nuevo streams de 192–256 kbps (`groovesalad-256-mp3`, `fip-hifi.aac`, `rsj/aac/192`).

### P2 — Diagnóstico de calidad de sonido, migración a ESP-IDF 5.4 / `v3.4.4` y techo de potencia del MAX98357A [DIAGNOSTICADO — EN VALORACIÓN FASE 2]
- **Pruebas diagnósticas realizadas (07/12/2026):**
  1. **Fuente 5 V / 2 A en estrella + 470 µF + 100 nF en `VIN–GND`:** sin mejora sustancial (descarta alimentación).
  2. **Tonos puros I2S (150 Hz – 10 kHz + silencio DMA + 1 kHz a −30 dBFS):** todos los tonos suenan **perfectos y nítidos**, y el silencio sin ruido; se detectó chisporroteo puntual al mover los Dupont en el lado de la placa (falso contacto mecánico).
  3. **Clip musical PCM puro (`Pink-Panther.wav` 44 100 Hz / 16 bits directo a `i2s_write()`, sin Wi-Fi ni decodificador):** suena bien y **sin siseo**, exonerando al altavoz y al bus I2S.
  4. **Selector de EQ en web y `GAIN → VIN` (6 dB):** cambiar a EQ Plana o bajar `GAIN` a 6 dB no elimina la falta de nitidez en emisoras comprimidas.
  5. **Migración completa de software:** actualización de `espressif32@~6.9.0` + `ESP32-audioI2S 2.3.0` a **`pioarduino 54.03.21-2` (Arduino Core 3.2.1 / ESP-IDF 5.4) + `schreibfaul1/ESP32-audioI2S v3.4.4`** (`libfaad2` HE-AAC/SBR, `i2s_std`, volumen logarítmico, decodificador en Core 1 y red en Core 0; neutralización de `esp_brownout_init` en enlace para ESP-IDF 5.4).
  6. **Auditoría de las 20 emisoras:** las 20 están en la mejor fuente pública disponible; **SomaFM Groove Salad** pasó de `groovesalad-256-mp3` (que petardeaba en `v3.4.4`) a **`groovesalad-128-aac`** (suena muy bien y limpia). Confirmado mediante prueba A/B en la propia radio que **SER Radio Vigo** viene ya comprimida/sucia de origen (`96 kbps MP3 JointStereo` y `48 kbps HE-AAC` suenan igual).
- **Conclusión técnica:** El software y las fuentes ya están al máximo. El límite real pendiente es el **MAX98357A a 5 V (~2,5 W limpios en 4 Ω, sin filtro LC)**: volumen máximo insuficiente para escuchar la radio por toda la casa. Para resolverlo se valora pasar a etapa de **12–14 V** (**PCM5102A + TPA3118 PBTL mono** como opción más sencilla sin tocar firmware, o **TAS5805M** con DSP I2C) + *buck* 12–14 V → 5 V.

### P3 — Respuesta lenta de controles tras el arranque [RESUELTO]
- **Solución:** Refactor de `AudioEngine` a tarea FreeRTOS independiente en Core 0 con cola no bloqueante (`timeout = 0`). Respuesta instantánea de los 10 botones desde el primer milisegundo incluso durante negociación TLS o *rebuffering*.

### P4 — Bloqueo de arranque con OLED en bus Hardware I2C [RESUELTO]
- **Causa:** *Deadlock* de `Wire.endTransmission()` en ESP-IDF v4.4 ante líneas I2C colgadas/ruidosas durante `setup()`.
- **Solución:** Migración a **Software I2C (`U8G2_SH1106_128X64_NONAME_F_SW_I2C`)** en GPIO 8/9, completamente inmune a bloqueos de bus.

### P5 y P6 — Reinicio por Task Watchdog a los 3 s en Standby y despertar limpio [RESUELTO]
- **Causa y solución:** Cuando el audio está detenido (`!m_active`), la tarea `audioplay` duerme bloqueada en `xQueueReceive(..., portMAX_DELAY)` consumiendo **0,0 % de CPU** sin asfixiar a `IDLE0`. Cualquier botón de navegación (`OK`, `PREV`, `NEXT`) o de memoria (`P1`–`P5`) despierta limpiamente la pantalla y el audio.

### P7 y P8 — Arranque en frío (Cold Boot), USB y Standby seguro por defecto [RESUELTO]
- **Solución:** Configuración `-DARDUINO_USB_MODE=0` y `-DARDUINO_USB_CDC_ON_BOOT=0` (flasheo y monitor por UART hardware sin bloqueos cuando se alimenta desde cargador de pared de 5 V sin PC) y arranque directo en **modo Standby silencioso** para evitar que la radio suene sola de madrugada tras un corte eléctrico.

### P9 — Cortes tras ~30 min y autorreconexión autónoma [RESUELTO]
- **Solución:** Separación entre estado deseado (`m_active`) y estado de stream (`m_runningCache`), reintentando conexión limpia cada 2000 ms ante rotación de tokens de CDN o microcortes Wi-Fi, y cierre explícito `client.stop()` en las peticiones HTTP periódicas.

### P10 — Catálogo de 20 emisoras optimizado (local Vigo/Galicia + selección musical) [RESUELTO]
- **Solución:** Lista de 20 emisoras con **SER Radio Vigo** por defecto (`idx 0`), emisoras locales de Vigo/Galicia, incorporación de **Radiolé** (en sustitución de Radio 3) y mejora de calidad en streams musicales (SRG SSR en AAC 192 kbps, FIP en AAC HiFi, SomaFM a 256 kbps y enlace directo rápido para Cadena 100).

### P11 — Eliminación de chasquidos (*anti-pop* digital) [RESUELTO]
- **Solución:** Rampa `performFadeOut()` (~35 ms) + drenaje DMA + suspensión a nivel bajo de pines I2S al parar, silencio absoluto durante el reenganche de frecuencia de muestreo I2S y `fade-in` gradual tras llenarse los primeros 8 KB de búfer y 4 tramas de estabilización.

### P12 — Ampliación a 5 botones de *presets* físicos y diseño CAD/STL del frontal [IMPLEMENTADO Y VALIDADO]
- **Implementado:**
  - 5 pulsadores dedicados en `GPIO 38–42` (pines seguros fuera del bus Octal de la PSRAM del N16R8).
  - Lógica dual en `InputController`: pulsación corta (al soltar) sintoniza el *preset*; pulsación mantenida (`≥ 2000 ms`) guarda la emisora actual en NVS, muestra aviso en el OLED y emite un doble tono sinusoidal ascendente (`880 Hz → 1320 Hz`) sintetizado directamente sobre I2S con envolvente suave de 6 ms.
  - Generadores paramétricos en Python (`manifold3d`) para el frontal `165 × 136 × 3 mm` (con espesor frontal mínimo continuo de `1,4 mm` anti-transparencia en PLA blanco, bisel OLED a 45°, asiento cónico y 4 orejetas para bridas del Nest Mini) y soportes traseros M3 para cruceta y botonera de *presets*.

### P13 — Standby anti-*burn-in* de 4 caras, clima dual (Vigo + Yecla) y apagado nocturno [IMPLEMENTADO Y VALIDADO]
- **Implementado:**
  - `WeatherService` consulta en una sola petición HTTP ligera a Open-Meteo las coordenadas de **Vigo** y **Yecla**, incluyendo `sunrise` y `sunset` diarios para conmutar automáticamente iconos de sol/luna.
  - En Standby, `DisplayManager` rota cada **120 s** entre 4 composiciones (`a1`–`d1`) alternando la mitad izquierda y derecha del OLED entre reloj digital vertical grande (`logisoso28`), reloj analógico con segundero y bloque climático Vigo/Yecla, repartiendo el desgaste de píxeles.
  - Entre las **`01:00` y las `06:00`**, apaga físicamente el panel OLED (`setPowerSave(1)`) y lo reactiva automáticamente por la mañana o al pulsar cualquier botón.

### P14 — Portal Web, AP de rescate, *Roaming* Wi-Fi, Pull OTA con *Rollback* y `stations.json` remoto [IMPLEMENTADO Y VALIDADO]
- **Implementado:**
  - **Roaming Wi-Fi:** Al arrancar escanea todos los canales para conectarse al nodo (BSSID) con mayor RSSI, y en funcionamiento migra proactivamente si el RSSI cae por debajo de `-63 dBm` de forma sostenida.
  - **Portal Web y Rescate (`WebPortal`):** Accesible siempre en `http://radio-esp32.local/` y como AP cautivo `Radio-Config` si pasan 2 min sin Wi-Fi o se mantiene `OK` durante 8 s.
  - **Pull OTA seguro (`RemoteOta`) + CI:** Flujo GitHub Actions publica `firmware.bin` y `version.json` en cada release; la radio comprueba actualizaciones en Standby (nunca interrumpe una escucha activa) y, tras actualizar, exige 20 s de conexión Wi-Fi estable para confirmar la partición o ejecuta **rollback automático** a la versión previa si falla 3 arranques o pasa 3 min sin red.
  - **Emisoras en `LittleFS`:** Sincronización remota de `stations.json` desde la rama `main` de GitHub sin necesidad de actualizar el firmware.

### P15 — Pantalla negra / entrada en ROM Download Mode tras arranque en frío [RESUELTO]
- **Síntoma:** Tras dejar la radio desenchufada un tiempo (condensadores descargados), la primera reconexión dejaba la pantalla en negro y el firmware no arrancaba; solo se recuperaba pulsando Reset o desconectando y reconectando rápidamente.
- **Diagnóstico:** Lectura directa por USB sin reiniciar (`esptool --before no-reset`) confirmó que el ESP32-S3 se quedaba detenido en **ROM Download Mode** (`RTC_CNTL_RESET_STATE_REG = 0x0000f041` → `POWERON_RESET`; `GPIO_STRAP_REG = 0x00000000` → `GPIO0 = 0` al muestrear `EN`, mientras que `GPIO_IN_REG = 0xfc067e01` ya mostraba `GPIO0 = 1` instantes después). Carrera RC en frío entre el pin `EN` y el pull-up interno débil de `GPIO0`.
- **Solución:** **Resistencia pull-up externa de 4,7 kΩ entre `GPIO0` y `3V3`** en las bornas de la placa de expansión (acelera la carga de `GPIO0` para que alcance `3,3 V` antes que `EN`) + refuerzo en firmware en `DisplayManager::begin()` (retardo inicial de 250 ms, recuperación de bus I2C `recoverI2cBus` y sondeo ACK `probeI2cAck` en `0x3C`). Validado en arranques en frío sin fallos.

### P16 — Rediseño integral UI OLED v3, auditoría meteorológica Vigo/Yecla y `daily.json` [IMPLEMENTADO — 11/12/2026]
- **Auditoría Open-Meteo (`WeatherService`):** Corregidos 6 fallos que mostraban datos erróneos en Vigo/Yecla: eliminación de valores falsos *hardcoded* (`14 °C Sol` / `15 °C Lluvia`) en expiración, *backoff* rápido (`30 s → 60 s → 5 min`) tras errores HTTP/DNS, uso efectivo de `is_day` en pantalla, validación estricta del array JSON antes de sobrescribir, `&forecast_days=1`, caducidad independiente por ciudad y mapeo WMO ajustado (`80/81 → Lluvia`, `65/82 → Intensa`).
- **UI Standby v3:** Eliminado el reloj analógico y los puntos inferiores. Carrusel automático de 6 pasos (`Hora → Clima → Calendario → Hora → Clima → Diario`) con navegación manual `PREV`/`NEXT` entre las 4 vistas (flechas `< >` a altura variable, pausa de cortesía 28 s), nuevo set de iconos 1-bit de contorno (`WeatherIcons.h`: `20×16` y `12×12`), calendario mensual real `L–D`, *pixel-shift* orbital, contraste adaptativo solar y ojeada nocturna de 12 s (`01:00–06:00`).
- **UI Reproducción v3 (Hi-Fi Dial):** Cabecera limpia sin badges `P1..P5`, auto-ajuste UTF-8 completo (`_tf`) en 1–2 líneas balanceadas sin recortar emisoras largas, dial dinámico según `stationsCount()`, estado `Conectando...`, ticker ICY filtrado (`StreamTitle` vía puente *thread-safe* Core 0 → Core 1) con *marquee* sustituyendo al dial, acceso al EQ manteniendo `OK` 1,5 s (sin conflicto con el volumen continuo en `UP`/`DOWN`) y despertar directo con `Preset 1..5` desde Standby.
- **Contenido diario (`DailyContent`):** Nuevo módulo con caché `LittleFS` (`/daily.json` + `/daily.etag`) y soporte de repositorio privado en GitHub mediante token `Read-only` en `include/secrets.h`.

### P17 — DSP de volumen limpio (paso alto 90 Hz, `trimDb` por emisora, *soft clipper* y EQ sustractiva) [IMPLEMENTADO Y VALIDADO — 11/12/2026]
- **Objetivo:** Exprimir el máximo volumen limpio del conjunto MAX98357A (5 V) + altavoz sellado de 40 mm sin romper en subgraves ni sufrir saltos de nivel entre emisoras habladas y musicales comerciales.
- **Implementación (`AudioEngine`, `Stations`, `RadioApp`, `DisplayManager`, `WebPortal`, `stations.json`):**
  - **Paso alto 1 polo a `90 Hz`** (`DSP_HIGHPASS_ENABLED`) en el gancho `audio_process_i2s` (tras volumen/EQ, justo antes de I2S), recalculando el coeficiente con la frecuencia real del stream (`getSampleRate()`, con *fallback* `44100 Hz` al no estar activo `SR_48K`).
  - **Atenuación por emisora (`trimDb`)** opcional en `stations.json` (`-9..0 dB`, `DSP_STATION_TRIM_ENABLED`), fijada a `-2 dB` en las 8 musicales comerciales más comprimidas.
  - ***Soft clipper* ~−1 dBFS** (`DSP_PEAK_CEILING_ENABLED`, rodilla `0,25×` por encima de `29204` Q15) para suavizar picos a volumen máximo sin capar el rango (`DSP_VOLUME_CEILING_ENABLED = 0` por defecto).
  - **Modos EQ 1–3 sustractivos sin realces** (`DSP_SUBTRACTIVE_EQ_ENABLED`): `0| Plana (0/0/0)`, `1| Cálida (0/-5/-10)`, `2| Nest (0/-8/-3)` (**por defecto al arrancar**, persistido en NVS) y `3| Voz (-10/0/-3)`, sincronizados en OLED y portal web.
  - Cada bloque es descartable de forma independiente mediante flags en `include/config.h`.
- **Validación en radio:** Validado de oído por OTA; emisoras con rango dinámico limpio (Radio Swiss Jazz AAC 192 kbps, SomaFM AAC 128 kbps) suenan muy limpias, mientras que la aspereza en PRISA (SER 96 kbps MP3, LOS40 128 kbps MP3) se debe a la compresión FM de origen y mejora con `trimDb` y `EQ 1`/`EQ 2`.

### P18 — Catálogo hi-fi de 25 emisoras, emisora privada en NVS y ajustes finales [IMPLEMENTADO — 12/12/2026]
- **Auditoría de emisoras locales vs. nacionales:** Comprobado por medición de bitrate y *crest factor* que Atresmedia (Onda Cero 135k AAC, Europa FM 132k AAC), RNE (128k AAC 48 kHz) y COPE mantienen la misma calidad en local que en nacional, mientras que los re-encodes locales `_ASO_VIGO` de PRISA degradaban notablemente el rango dinámico. Cambiadas **LOS40** (`LOS40.mp3`, +6,8 dB de dinámica) y **LOS40 Classic** (`LOS40_CLASSIC.mp3`) a emisión nacional directa, manteniendo **SER Radio Vigo** en local.
- **Ampliación a 25 emisoras públicas:** Añadidas 5 emisoras musicales de alta calidad pensadas para escucha diaria (**Radio Swiss Pop** 191k AAC, **FIP Pop** 194k AAC, **Radio Paradise Mellow** 128k AAC, **M80 Rádio** 127k AAC y **Smooth FM** 126k AAC), replicando `trimDb` en el respaldo embebido de `Stations.cpp`.
- **Soporte de emisora privada a prueba de Pull OTA:** `PRIVATE_STATION_NAME`, `PRIVATE_STATION_URL` y `PRIVATE_STATION_TRIM_DB` se definen únicamente en `include/secrets.h` (ignorado por git), se persisten automáticamente en **NVS** (`ConfigStorage`) para sobrevivir a futuros Pull OTA compilados en GitHub Actions sin `secrets.h`, y `Stations` la inyecta automáticamente al final del catálogo (#26) tanto al arrancar como tras sincronizaciones remotas de `stations.json`.
- **Pulido UI OLED:** Rediseñados los iconos de luna creciente en `WeatherIcons.h` sin estrellas para mejorar su legibilidad en 1-bit.
- **Estado mecánico:** Frontal impreso en 3D, altavoz Nest Mini, botoneras y electrónica ya montados en la caja de madera con alimentación en estrella; pendientes únicamente el cierre trasero, pirografía lateral y barniz ligero (y revisar caída de `0,4 V` en el ramal del MAX98357A).

### P19 — Bug de offset I2S en escrituras parciales MP3 de `ESP32-audioI2S v3.4.4` [RESUELTO — 12/12/2026]
- **Síntoma:** En comparación directa frente a un Nest Mini original con el mismo stream privado (MP3 256 kbps / 48 kHz sobre HTTPS), la radio ESP32 sonaba a lata, con ruido y distorsión incluso a volumen moderado (`15/21`), mientras que tonos puros I2S y emisoras AAC (SomaFM 128k, Swiss Jazz 192k / 48 kHz) sonaban limpias.
- **Diagnóstico:**
  1. Telemetría en vivo añadida a `/api/status` (`bufFilled`, `bufMin`, `codec`, `bitRate`, `pcmPeak`, `outPeak`, `clipCount`, `audioLog`) descartó hambre de búfer HTTPS (`bufMin ≈ 64 KB`), errores de sincronía MP3 y recorte digital (`clipCount = 0`).
  2. Una captura temporal de 2 s de PCM en PSRAM justo en `audio_process_i2s` demostró que el audio decodificado y procesado por el DSP salía **100 % limpio** (`big_jumps = 0`), aislando el fallo al bloque `i2swrite` entre `audio_process_i2s` y `i2s_channel_write()`.
- **Causa raíz (`ESP32-audioI2S v3.4.4`):** En `Audio.h:356`, `m_outBuff` es `ps_ptr<int32_t>` (4 bytes por elemento), pero en `Audio.cpp:3499-3504` (rama sin `SR_48K`) se llamaba a `i2s_channel_write(..., m_outBuff.get() + m_plCh.count, ..., 20)` actualizando `m_plCh.count += m_plCh.i2s_bytesConsumed / 2`. Al dividir por 2 sobre un `int32_t*`, cada escritura parcial avanzaba el puntero el **doble de bytes**, leyendo memoria fuera de la trama válida. Como una trama MP3 de 1152 muestras dura `24,0 ms` (48 kHz) o `26,1 ms` (44,1 kHz) —superando el timeout de `20 ms`—, ocurría en prácticamente todas las tramas MP3 (incluido el petardeo previo de `groovesalad-256-mp3`), mientras que AAC (1024 muestras) casi siempre cabía en una única escritura.
- **Solución:** Creado el script de parcheo previo [`scripts/patch_audio_i2s.py`](scripts/patch_audio_i2s.py) registrado en `platformio.ini` (`extra_scripts = pre:scripts/patch_audio_i2s.py`) para que se aplique automáticamente en compilaciones locales y CI: convierte el puntero a `const uint8_t*` con `m_plCh.count += m_plCh.i2s_bytesConsumed` y eleva el timeout de `i2s_channel_write` a `50 ms`. Validado por OTA con mejora inmediata en MP3.
- **Pendiente de valorar:** Revisar si conviene suprimir `trimDb` (`DSP_STATION_TRIM_ENABLED` / `stations.json` / `PRIVATE_STATION_TRIM_DB`) ahora que las emisoras MP3 suenan limpias sin esa distorsión.

### P20 — Higiene de concurrencia entre núcleos (`std::atomic` y `m_audioMux`) [RESUELTO — 12/12/2026]
- **Cambios (`AudioEngine`, `RadioApp`):**
  - Sustituidas las cachés `volatile` y el estado compartido `m_state` en `AudioEngine` (`m_runningCache`, `m_rateCache`, `m_bitRateCache`, `m_channelsCache`, `m_bpsCache`, `m_codecCache`, `m_bufFilledCache`, `m_bufFreeCache`) por `std::atomic` con ordenación explícita (`acquire`/`release` en `m_state` y `relaxed` en contadores/telemetría), y `m_active` (exclusivo de `taskLoop`) pasado a `bool` normal.
  - Protegido el acceso concurrente a `m_lastAudioInfo` en `RadioApp` (`onAudioInfo` y *heartbeat* en `loop`) mediante la sección crítica `m_audioMux`.
- **Verificación:** Compilación limpia (`esp32-s3-n16r8-ota`) sin errores ni advertencias.

### P21 — Cortes y reinicios (`PANIC` / `INT_WDT`) en Radio Abuela con AAC 260 kbps [RESUELTO — 13/12/2026]
- **Síntoma:** Al cambiar el stream privado **Radio Abuela** a **AAC ADTS 48 kHz ~260 kbps** sobre HTTPS (Tailscale Funnel + nginx), la reproducción sufría cierres prematuros de TLS, cortes de audio y reinicios (`PANIC` e `INT_WDT`), mientras el resto de emisoras (incluidas **Smooth FM** y **M80 Rádio**, también HTTPS AAC 48 kHz a 128 kbps) funcionaban estables.
- **Diagnóstico en tiempo real:**
  - Añadidos los campos `uptimeSec` y `resetReason` (`esp_reset_reason()`) a `/api/status` en [`WebPortal.cpp`](lib/WebPortal/WebPortal.cpp) para distinguir reinicios por software, *panic* o *watchdog* sin acceso al UART.
  - Comparación directa en vivo entre **Smooth FM** (`128 kbps`, `bufFilled ≈ 160 KB`, estable) y **Radio Abuela** (`~260 kbps`, caídas TLS y `PANIC`/`INT_WDT`), frente al comportamiento previo estable de **Radio Abuela** en MP3 256 kbps (P19), aislando el problema al bitrate excesivo de AAC (~260 kbps) para `ESP32-audioI2S v3.4.4` (`PeriodicTask` con `AUDIO_STACK_SIZE = 3500` B).
- **Solución:**
  - En el servidor de **Radio Abuela**: bajado el codificador AAC a **160 kbps / 48 kHz estéreo** y expuesta la ruta `.aac`.
  - En [`include/secrets.h`](include/secrets.h) (privado, no versionado): actualizada `PRIVATE_STATION_URL` a la ruta `.aac`.
  - En [`lib/WebPortal/WebPortal.cpp`](lib/WebPortal/WebPortal.cpp): mantenidos `uptimeSec` y `resetReason` en `/api/status`.
- **Verificación en vivo:** Monitorización continua en `192.168.0.30/api/status` (`up=447–466 s`, `rst=POWERON`, `heap=128004` constante, `bufFilled=65–66 KB`, `bufMin=60–65 KB`, `bitRate ≈ 164 kbps`) sin cortes, sin caídas TLS ni reinicios.

### P22 — Desactivación de `trimDb`, migración a etapa de audio 14 V (`PCM5102` + `TPA3118 PBTL`) y atenuador *fail-safe* [RESUELTO — 21–24/12/2026]
- **Desactivación de `trimDb` por OTA (21/12/2026):**
  - Telemetría `/api/status` en `Radio Abuela` (`EQ 0`, `vol 21/21`) mostró `clipCount = 0`, `pcmPeak = 17489` (−5,5 dBFS) y `outPeak = 10132` (−10,2 dBFS) por culpa de `trimDb = -4`.
  - Puesto `DSP_STATION_TRIM_ENABLED 0` en [`include/config.h`](include/config.h) (con guarda en [`AudioEngine.cpp`](lib/AudioEngine/AudioEngine.cpp) y [`RadioApp.cpp`](src/RadioApp.cpp) para reportar `trimDb = 0`), compilado y subido por OTA a `192.168.0.35`. Validado en vivo: `trimDb = 0`, `outPeak ≈ pcmPeak`, `bufMin = 130 KB`.
- **Diagnóstico definitivo del hardware anterior:**
  - Al recuperar nivel digital (`EQ 0`, `trimDb = 0`), el cargador de pared `5 V / 2 A` (4,8 V medios en ampli) provocó audio entrecortado y reinicios en todas las emisoras a volumen alto, desapareciendo al bajar el volumen a `8–10` y al alimentar con *power bank* (caída de tensión en picos de corriente).
  - La falta de pureza del sonido se mantuvo idéntica en todas las emisoras (incluidas AAC limpias) incluso con *power bank* y a volumen bajo, confirmando el límite del `MAX98357A` sin filtro LC a 5 V.
- **Montaje y validación Fase 2 (23–24/12/2026 — cero cambios de firmware):**
  - **Fuente:** Adaptador original **Google Nest Mini 2ª Gen (`14 V / 1,1 A`, 15 W)** directo a borna `IN` del *buck* y derivado a `P1` del `TPA3118`.
  - **Conversor *buck*:** **ICQUANZX DC `9–36 V → 5–5,2 V / 5 A`** síncrono (`5,22 V` en vacío, `5,2 V` estables bajo carga), salida cableada en estrella a ESP32-S3 y `PCM5102`.
  - **DAC I2S (`PCM5102` morada):** Puentes traseros soldados tras verificar serigrafía invertida (`H1L`, `H2L`, `H4L` → centro+derecha `GND`; `H3L`/`XSMT` → centro+izquierda `A3V3`), **`SCK` → `GND`**, I2S en `GPIO 4/5/6`.
  - **Amplificador (`TPA3118 PBTL`) + atenuador *fail-safe*:** Detectado en placa `R3 = 753` (`75 kΩ`) y `R4 = 473` (`47 kΩ`) → ganancia de fábrica **`36 dB`** (`63,1×`, `Z_in = 9 kΩ`). Para garantizar protección *fail-safe* independiente del firmware sin microsoldadura SMD, se instaló una mezcla mono + divisor pasivo *through-hole* **¼ W al 1 %** en el cable jack (`L` rojo → `10 kΩ`, `R` negro → `10 kΩ` → nodo `IN+`; **`150 Ω`** entre `IN+` e `IN−`/blanco). Atenuación `30,9 dB` → techo físico de **`3,61 W` RMS en 4 Ω** y **`≤ 0,51 A`** en el peor caso sobre los `14 V`, con `0 dB` de pérdida de rango dinámico digital.
  - **Verificación en banco (24/12/2026):** Mediciones previas a conectar altavoz: `P1 = 13,7 V DC`, *buck* bajo carga (Standby y reproduciendo) `= 5,2 V DC`, `A3V3 = 3,2 V DC`, diferencial `P3 = −2,5 mV DC`. Con altavoz conectado: **sonido limpio, potente, sin siseo audible en silencio** y todos los botones/*presets* validados.

### P23 — EQ fija en modo plano y ajuste de sensibilidad de botones [RESUELTO — 28/12/2026]
- **Ecualización fija en plano (`0/0/0 dB`):** Con la etapa Fase 2 (`PCM5102` + `TPA3118`) la respuesta plana suena equilibrada sin necesidad de ecualizador. Se fija `m_audio->setTone(0, 0, 0)` en [`AudioEngine.cpp`](lib/AudioEngine/AudioEngine.cpp) y se elimina la opción de cambiar EQ del firmware (pulsación media de `OK`, *overlay* OLED, selector `/api/eq` del portal web, persistencia `eq_mode` en NVS y comando serie `e`).
- **Prevención de dobles disparos en `PREV`/`NEXT` y `OK` (Power):**
  - *Causa:* `PREV`/`NEXT` compartían `BTN_REPEAT_DELAY_MS = 180 ms` con el volumen y `BTN_DEBOUNCE_MS = 30 ms` sin *cooldown* post-evento, provocando dobles saltos de emisora en pulsaciones pausadas y rebotes al soltar `OK`.
  - *Solución ([`config.h`](include/config.h), [`InputController.cpp`](lib/InputController/InputController.cpp)):* Parámetros independientes por botón: **Volumen (`UP`/`DOWN`)** intacto (`30 ms` debounce, `180 ms` retardo, `45 ms` repetición, `0 ms` cooldown); **Emisoras (`PREV`/`NEXT`)** con `55 ms` debounce, `750 ms` retardo de repetición y `350 ms` cooldown; **Power (`OK`)** con `60 ms` debounce y `800 ms` cooldown; **Presets (`P1`–`P5`)** con `55 ms` debounce y `350 ms` cooldown.

### P24 — Emisora privada «Radio a la carta» con QR persistente en el OLED [IMPLEMENTADO Y VALIDADO — 28/12/2026]
- **Soporte multi-emisora privada en NVS (`ConfigStorage`, `Stations`, `RadioApp`, `config.h`):** Ampliado el soporte de emisora privada a 2 slots persistidos en NVS (`PRIVATE_STATION_*` para **Radio Abuela** #26 y `PRIVATE_STATION2_*` + `PRIVATE_STATION2_QR` para **Radio a la carta** #27), sembrados desde `include/secrets.h` para sobrevivir a futuros Pull OTA.
- **QR persistente en OLED SH1106 (`DisplayManager` + `ricmoo/QRCode@^0.0.1`):** Cuando la emisora activa incluye `qrUrl`, el modo reproducción muestra siempre en la mitad izquierda (`64×64` px) un **QR Versión 2 (`25×25` módulos a `2×2` px/módulo + marco blanco de 7 px y *pixel-shift* suave de ±2 px cada 2 min)** con contraste alto para enfoque rápido, y en la mitad derecha (`62×64` px) el índice, nombre de emisora y título ICY en *marquee* (o `"Escanea QR / para elegir"` en reposo).
- **Webapp móvil asociada (LXC `radio-abuela`):** Al escanear el QR se abre la webapp móvil *"La radio de la abuela"* (`/P/<TOKEN>/`, HTTPS vía Tailscale Funnel) conectada a Music Assistant, con pestaña **Radio a la carta** (música bajo demanda con `radio_mode`, hasta 15 resultados ampliables con *"Buscar más"*, control de cola y auto-limpieza tras 20 min sin oyentes) y pestaña **Radio Abuela** (añadir temas a `Abuela - golden.m3u` con detección de duplicados y opción de encolar siguiente). Validado en vivo tras flasheo OTA.

### P25 — Rediseño UI retro cálido («Postal Vintage») y PWA instalable en la webapp móvil [IMPLEMENTADO Y VALIDADO — 29/12/2026]
- **Rediseño visual «Postal Vintage · Cabecera Nogal y Dial FM» (`/opt/radio-abuela/radio_pedir.py` en LXC `radio-abuela`):**
  - Sustituido el modo oscuro genérico por una estética cálida retro sobre papel lino (`#F1E9DC`) con grano sutil, tarjetas algodón (`#FCF9F3`), botones táctiles con relieve suave y tipografía editorial (`Cormorant Garamond` + `Plus Jakarta Sans`).
  - Cabecera diferenciada en madera nogal oscuro (`#3E281C`–`#251710`) con veta sutil, filete inferior de latón cepillado y **dial FM retro (`88–108 MHz`)** en SVG con aguja iluminada; retrato extraído en marco tipo *Polaroid* (`/opt/radio-abuela/retrato_madre.jpg`, servido vía `retrato.jpg?v=1` con caché de 7 días), título **«La radio de la abuela»** en marfil sin icono de radio y frase *«Quemando ondas desde mil novecientos... y algo. / Que la música no pare»*.
  - Paleta cromática vintage diferenciada para las 3 pestañas iniciales (ampliadas a 4 con **Emisoras** en P26): **A la carta** (terracota `#B44B3A`, mostrando *«Nada en reproducción»* e indicador `EN ESPERA`/`EN EL AIRE` mientras el OLED mantiene el texto ICY del QR), **Radio Abuela** (mostaza `#C48422`) y **Eventos** (verde bosque `#466E53`), incluyendo formulario de recordatorios (`daily.json`), resultados, modales y avisos *toast*.
- **PWA instalable con actualizaciones automáticas:**
  - Añadidos `manifest.webmanifest` (`name`/`short_name`: *"La radio de la abuela"*, `display: standalone`, `scope`/`start_url: "./"`, `theme_color: "#301E15"`, fondo lino `#F1E9DC`), etiquetas iOS (`apple-touch-icon`, `apple-mobile-web-app-capable`) e icono de radio retro cálido en `180×180`, `192×192` y `512×512` (`icon-*.png` con margen seguro *maskable*).
  - Service Worker `sw.js` en modo solo red (`skipWaiting` + `clients.claim`, sin cachear HTML ni `/api/*`) para que cualquier cambio en la interfaz o funciones se propague automáticamente al reabrir la app sin reinstalar.
  - Botón discreto de instalación al pie (*«Instalar "La radio de la abuela" en este móvil»*) con soporte nativo `beforeinstallprompt` en Android y guía modal en iOS Safari, oculto automáticamente cuando se ejecuta ya instalada. Validado en vivo por HTTPS (`200 OK` en todos los recursos).

### P26 — Pestaña «Emisoras» en la webapp móvil, emisoras ocultas y presets por URL [IMPLEMENTADO Y VALIDADO — 29/12/2026]
- **Emisoras ocultas sin saltos en el dial (`Stations`):** `parseAndApplyJson` en [`Stations.cpp`](lib/Stations/Stations.cpp) ignora cualquier entrada con `"hidden": true` antes de añadirla a la lista activa (sin consumir slots de `STATION_COUNT_MAX` ni RAM), generando siempre una numeración correlativa sin huecos. Añadida `stationsFindByUrl()`.
- **Presets y emisora activa inmunes al reordenamiento (`ConfigStorage`, `RadioApp`):** Los 5 presets y la última emisora se persisten en NVS por URL (`preset_u0`..`preset_u4` y `st_url`) con migración automática única desde los índices heredados al arrancar. Reordenar u ocultar emisoras mantiene intacta la asignación de cada preset; si se pulsa un preset cuya emisora fue ocultada, el OLED muestra brevemente `"MEMORIA P# / Emisora oculta"` y vuelve al estado previo.
- **Sincronización al pasar a Standby:** Al entrar en reposo (`OK`), además de `daily.json` se programa la sincronización de `stations.json` (con *throttle* de 60 s) para aplicar cambios del móvil sin esperar al ciclo de 6 h.
- **4.ª pestaña «Emisoras» en la webapp móvil (`/opt/radio-abuela/radio_pedir.py` en LXC `radio-abuela`):** Navegación en cuadrícula `2×2` con tono azul pizarra (`#3D5E78`), numeración correlativa del dial en tiempo real, botones táctiles `▲`/`▼` para reordenar, botón `Ocultar`/`Mostrar` sin borrar (garantizando al menos 1 emisora visible), barra superior fija (*sticky*) con Guardar/Deshacer y endpoints `GET /api/stations` + `POST /api/stations/save` contra `milongo74/Radio-ESP32/stations.json` (preservando `trimDb` y `qrUrl`).

---

## Próximos pasos planificados

1. **Ordenar y fijar los módulos dentro de la caja de madera:** Colocar `buck`, `PCM5102`, `TPA3118` y cableado con alivio de tirón en la entrada de `14 V`, y cerrar la tapa trasera.
2. **Prueba final con la caja cerrada:** Valorar si conviene reactivar el detector de *brownout* ahora que la alimentación de `5,2 V` es completamente estable.
