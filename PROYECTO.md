# Radio por Internet con ESP32-S3

## Descripción del proyecto

Radio de streaming por Internet de sobremesa, autónoma y de cero mantenimiento, basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal). Reproduce emisoras de radio en MP3, AAC y HLS (`m3u8`) por I2S hacia un amplificador **MAX98357A** conectado al **módulo acústico sellado completo de un Google Nest Mini (2ª generación, 40 mm, 4 Ω)**. Cuenta con pantalla **OLED SH1106 1.3" 128×64 (I2C)**, **10 pulsadores físicos** (cruceta de 5 direcciones + barra de 5 *presets*), portal web local / AP cautivo de rescate, **actualización Pull OTA desde GitHub Releases con *rollback***, sincronización remota de emisoras en `LittleFS` y **caja de madera con frontal impreso en 3D (`165 × 136 × 3 mm`)**.

---

## Hardware (estado actual — banco pre-ensamblaje)

| Componente | Detalle actual |
|---|---|
| **MCU** | ESP32-S3 N16R8 DevKitC-1 montado sobre placa base de expansión con bornas de tornillo y doble hilera de pines; **resistencia pull-up externa de 4,7 kΩ entre `GPIO0` y `3V3`** (garantiza arranque limpio en frío sin entrar en ROM Download Mode) |
| **Alimentación** | Fuente **5 V / 2 A** cableada **en estrella**: un par de cables directo desde la fuente al MAX98357A y otro par independiente a la placa ESP32-S3 |
| **Desacoplo del amplificador** | **Electrolítico de 470 µF + cerámico de 100 nF** soldados directamente sobre `VIN–GND` del MAX98357A |
| **Amplificador** | MAX98357A — `BCLK`/`LRC`/`DIN` por I2S (actualmente mediante cables Dupont en banco), `SD` al aire (sin conectar, confirmado), **`GAIN` al aire (9 dB)** |
| **Transductor acústico** | Conjunto acústico sellado completo de **Google Nest Mini (2ª Gen)** (cono 40 mm, 4 Ω en su cámara original), conectado por par rojo/negro a las bornas `OUT+`/`OUT−` del MAX98357A |
| **Pantalla** | OLED SH1106 1.3" 128×64 de 4 pines (`U8g2` Hardware I2C 400 kHz en GPIO 8/9 con recuperación de bus). **Operativa y validada** |
| **Controles físicos (10 botones)** | **Cruceta de 5 direcciones** (montada ya en las torretas traseras del frontal 3D) + **barra de 5 *presets*** (montada en su soporte impreso 3D), todos con común a `GND` y `INPUT_PULLUP` interno. **Operativos y validados** |
| **Mueble y soportes 3D** | Caja de madera mecanizada + panel frontal blanco impreso en PLA (`165 × 136 × 3 mm`, pared antitransparencia de 1,4 mm y 4 orejetas traseras para bridas del Nest Mini). Pendiente de ensamblar todo el conjunto dentro de la caja |

---

## Mapeado de pines (`include/config.h`)

| Señal | GPIO / Conexión | Notas |
|---|---|---|
| I2S BCLK | `4` | Reloj de bit I2S |
| I2S LRC | `5` | Word Select / Left-Right Clock |
| I2S DIN (DOUT) | `6` | Datos PCM hacia MAX98357A |
| I2S SD_MODE | **Al aire (sin conectar, confirmado)** | *Estado real actual.* No está conectado a `VIN` ni a `GND`. |
| I2S GAIN | **Sin conectar (9 dB)** | Tabla real datasheet MAX98357A: `100k→GND`=15 dB · `GND`=12 dB · **Flotante=9 dB** · `VIN`=6 dB · `100k→VIN`=3 dB |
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

### Módulos del proyecto

| Ruta | Responsabilidad |
|---|---|
| `src/main.cpp` | Arranque, neutralización en enlace de `esp_brownout_init` (`-Wl,--wrap=esp_brownout_init`), registro de `esp_reset_reason()` y bucle principal de `RadioApp` |
| `src/RadioApp.{h,cpp}` | Orquestador: Wi-Fi con *roaming* BSSID, máquina de standby, eventos de entrada, comandos serie, coordinación de OTA local/remoto y telemetría `[beat]` cada 5 s |
| `lib/AudioEngine/` | Construcción diferida de `Audio` en `begin()`, tarea de red (`audioplay`, prioridad 1 en **Core 0**) + tarea interna de decodificación/I2S (`PeriodicTask` fijada al **Core 1**), cola de control (`xQueueCreate(10)`), volumen atómico *último gana*, fundidos *anti-pop*, EQ sustractiva (`setTone`) y DSP por muestra en `audio_process_i2s` (paso alto 90 Hz con frecuencia nativa, `trimDb` por emisora y *soft clipper* ~−1 dBFS) |
| `lib/InputController/` | Máquina de estados para **10 botones** con *debounce* (30 ms), auto-repetición diferenciada y doble umbral de pulsación larga (`OK`: 1,5 s EQ / 8 s rescate Wi-Fi; *presets*: 2 s memorizar) |
| `lib/DisplayManager/` | Interfaz OLED SH1106 v3 (UTF-8 `_tf` + `WeatherIcons.h`): reproducción estilo **Hi-Fi Dial** dinámico con nombre completo en 1–2 líneas, ticker **ICY** (*marquee*), *overlays* de volumen/preset/EQ; **Standby de 4 vistas** en carrusel de 6 pasos (`Hora → Clima → Calendario → Hora → Clima → Diario`), flechas `< >` a altura variable, *pixel-shift* orbital, brillo adaptativo solar y apagado nocturno (`01:00–06:00`) con ojeada de 12 s |
| `lib/DailyContent/` | Cliente HTTPS con `Authorization: Bearer` y `ETag` hacia `LittleFS` (`/daily.json`) para refranes, efemérides y eventos personales por fecha (`MM-DD` / `YYYY-MM-DD`) con alternancia 2:1 y 50 % |
| `lib/WeatherService/` | Consulta HTTP única multicoordenada a Open-Meteo (`forecast_days=1`) cada 15 min (con *backoff* `30 s → 60 s → 5 min` en fallo) para **Vigo** y **Yecla**, validación estricta JSON, `is_day` real, orto/ocaso y caducidad independiente de 2 h por ciudad |
| `lib/ConfigStorage/` | Persistencia en NVS (`Preferences`, diferida 1 s): emisora, volumen, modo EQ (`DEFAULT_EQ_MODE = 2`), array de 5 *presets*, credenciales Wi-Fi personalizadas, **emisora privada** (`PRIVATE_STATION_*` sembrada desde `include/secrets.h`) y contadores de validación post-OTA |
| `lib/Stations/` | Catálogo de hasta `32` emisoras cargado desde `LittleFS` (`/stations.json`) con respaldo de 25 emisoras compilado en flash, sincronización HTTPS desde GitHub (`main/stations.json`) e inyección automática al final de la emisora privada desde NVS |
| `lib/RemoteOta/` | Actualización Pull OTA contra GitHub Releases (`version.json` semver + descarga HTTPS de `.bin`) y guardián de **rollback automático** (`esp_ota_set_boot_partition`) tras 3 arranques fallidos o 3 min sin Wi-Fi post-OTA |
| `lib/WebPortal/` | Servidor web en puerto `80` (`http://radio-esp32.local/`) + portal cautivo DNS en modo AP (`Radio-Config`): estado con frecuencia de audio (`Hz`), **selector de EQ en tiempo real (`EQ 0..3`)**, escaneo y guardado de Wi-Fi, subida manual de firmware `.bin` por navegador, sincronización de emisoras y comprobación OTA |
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
| `n` / `p` | Siguiente / anterior emisora en reproducción (en Standby navega entre las 4 vistas) |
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

## Estado actual (11/12/2026)

**Funcionando y confirmado:**
- **Electrónica completa operativa en banco de pruebas** (verificada antes de cerrar en la caja de madera): ESP32-S3 sobre base de bornas, OLED SH1106 (Hardware I2C 400 kHz), cruceta de 5 botones ya fijada al frontal 3D impreso, barra de 5 *presets* en su soporte 3D, conjunto acústico del Nest Mini 2ª Gen y fuente de 5 V / 2 A cableada en estrella con condensadores de 470 µF + 100 nF soldados en el MAX98357A.
- **Audio dual-core sin bloqueos ni *pops***: tarea en Core 0 con drenaje rápido de TCP, fundidos suaves de entrada/salida, puente *thread-safe* para metadatos ICY (`StreamTitle`) hacia la UI y reconexión automática cada 2 s si cae el stream.
- **Interfaz OLED v3 y meteorología auditada**:
  - **Standby**: carrusel de 6 pasos (`Hora 15 s → Clima 12 s → Calendario 10 s → Hora 15 s → Clima 12 s → Diario 12 s`), navegación manual con `PREV`/`NEXT` entre las 4 vistas (flechas `< >` a altura variable, pausa de cortesía de 28 s), iconos 1-bit de contorno limpio, *pixel-shift* orbital, contraste adaptativo solar (`Día 70 / Noche 18`) y apagado nocturno (`01:00–06:00`) con ojeada de 12 s (`contraste 10`).
  - **Reproducción (Hi-Fi Dial)**: cabecera limpia sin `P1..P5`, nombre completo en 1–2 líneas UTF-8, dial dinámico adaptado a `stationsCount()`, estado `Conectando...`, ticker ICY con *marquee* sustituyendo al dial, contraste adaptativo (`Día 180 / Noche 60`) y *overlays* de Volumen (21 bloques), Memoria Guardada y EQ (mantener `OK` 1,5 s).
  - **Clima Open-Meteo (Vigo/Yecla)**: sin datos falsos *hardcoded*, *backoff* en fallos, validación estricta JSON, `is_day` real y caducidad independiente por ciudad.
- **Ecosistema OTA y administración**: portal web local, AP cautivo automático a los 2 min sin Wi-Fi, *roaming* inteligente entre puntos de acceso del mismo SSID, sincronización remota de `stations.json` y `daily.json` en `LittleFS`, y Pull OTA desde GitHub con validación a los 20 s de Wi-Fi estable y *rollback* automático ante fallos.

**Abierto / Pendiente:**
1. **Techo de potencia y calidad del MAX98357A a 5 V (P2)**: Descartados en banco fuente de alimentación, ganancia `GAIN`, EQ, formato I2S y librería de audio (migrada a `pioarduino` + `ESP32-audioI2S v3.4.4`), el MAX98357A a 5 V (~2,5 W limpios en 4 Ω, sin filtro LC) se queda corto de volumen máximo para escuchar la radio por toda la casa. En valoración sustituirlo por **PCM5102A (DAC I2S) + TPA3118 PBTL mono** (o **TAS5805M**) alimentado a **12–14 V** + *buck* a 5 V.
2. **Valorar suprimir `trimDb`:** Con la corrección del bug I2S en MP3 (P19), revisar si conviene desactivar o eliminar la atenuación `trimDb` por emisora (`stations.json` y `PRIVATE_STATION_TRIM_DB`) para recuperar margen de volumen limpio ahora que las emisoras MP3 ya no distorsionan.
3. **Fijación de conexiones I2S y *brownout***: Pasar los 3 cables I2S (`GPIO 4/5/6`) a las bornas de tornillo de la placa de expansión para eliminar el chisporroteo detectado al mover los Dupont. Valorar reactivar el detector de *brownout* una vez estabilizado el cableado definitivo.
4. **Ensamblaje final en la caja de madera**: Fijar el Nest Mini con las 4 bridas al frontal 3D, alojar OLED y barra de *presets* y atornillar el frontal de `165 × 136 mm` al mueble de madera.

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

---

## Próximos pasos planificados

1. **Valorar suprimir `trimDb`:**
   - Probar emisoras MP3 y emisora privada con `trimDb = 0` (o `DSP_STATION_TRIM_ENABLED = 0`) para recuperar volumen neto tras la corrección del bug I2S (P19).
2. **Mejora de potencia y calidad de sonido (etapa 12–14 V):**
   - Valorar sustitución del MAX98357A (5 V, ~2,5 W) por **PCM5102A (DAC I2S) + TPA3118 PBTL mono** (con filtro LC real, sin cambios de firmware) o **TAS5805M** (I2S + DSP I2C), alimentado a **12–14 V** + conversor *buck* a 5 V para el ESP32-S3.
3. **Cableado I2S firme:**
   - Fijar `BCLK`, `LRC` y `DIN` en las bornas de tornillo de la placa de expansión para eliminar el chisporroteo por holgura de los Dupont.
4. **Ensamblaje mecánico definitivo** en el mueble de madera con el frontal impreso de `165 × 136 mm`.
