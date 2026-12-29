# Radio por Internet DIY con ESP32-S3

Radio de streaming por Internet de sobremesa, autónoma y de cero mantenimiento, basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal). Reutiliza el **conjunto acústico sellado de un Google Nest Mini (2ª generación)** integrado en una **caja de madera con panel frontal impreso en 3D (`165 × 136 mm`)**.

Diseñada para un uso cotidiano inmediato y fiable: arranca en modo reposo seguro tras cortes de luz, sintoniza la última emisora y volumen guardados, cuenta con **cruceta de navegación de 5 direcciones**, **barra de 5 memorias (*presets*) físicas**, pantalla **OLED de 1,3"** con carrusel en Standby (**Hora, Clima dual Vigo/Yecla y Tarjeta diaria desde GitHub**), vista Hi-Fi con dial y ticker ICY en reproducción, portal web de configuración y **actualizaciones OTA automáticas desde GitHub Releases** con *rollback* de seguridad.

---

## Hardware y Periféricos

| Periférico | Módulo / Componente | Pines / Detalle de conexión |
|---|---|---|
| **MCU** | ESP32-S3-DevKitC-1 N16R8 sobre placa de expansión con bornas | 16 MB Flash + 8 MB PSRAM Octal (240 MHz); pull-up **4,7 kΩ** en `GPIO0 → 3V3` para arranque en frío fiable |
| **Audio I2S y etapa** | DAC `PCM5102` + divisor pasivo *fail-safe* (`2×10 kΩ + 150 Ω`) + amplificador mono `TPA3118 PBTL` | `BCLK=4`, `LRC=5`, `DIN=6`, `SCK→GND`; techo físico ~3,6 W RMS en 4 Ω |
| **Transductor** | Cámara acústica completa Google Nest Mini (2ª Gen, 40 mm, 4 Ω) | Conectada a `OUT+`/`OUT-` del `TPA3118`; anclada al frontal con 4 bridas |
| **Pantalla** | OLED SH1106 1.3" 128×64 I2C (4 pines) | `SDA=8`, `SCL=9` (`0x3C`, Hardware I2C 400 kHz con `U8g2` y recuperación de bus) |
| **Cruceta (5 botones)** | Navegación y volumen (común a `GND`, `INPUT_PULLUP`) | `UP=10` (Vol+), `DOWN=11` (Vol−), `OK=12` (Standby / 8 s Portal WiFi), `PREV=13` / `NEXT=14` (Emisora o vistas Standby) |
| **Presets (5 botones)** | Memorias directas 1–5 (común a `GND`, `INPUT_PULLUP`) | `P1=7`, `P2=15`, `P3=16`, `P4=17`, `P5=18` (corta: cargar / >2 s: guardar; todo en lateral `J1`) |
| **Chasis y Soportes** | Caja de madera + frontal y soportes impresos en PLA | Frontal `165 × 136 × 3 mm` y generadores paramétricos en `hardware/` |
| **Alimentación** | Adaptador original Google Nest Mini (`14 V / 1,1 A`) + *buck* `5,2 V / 5 A` en estrella | `14 V` directos al `TPA3118` y al *buck*; `5,2 V` en estrella al ESP32-S3 y al `PCM5102` |

> **Estado físico actual:** Electrónica Fase 2, frontal 3D, botoneras, pantalla y conjunto acústico validados en banco de pruebas, pendientes únicamente de fijar los módulos y cerrar la trasera de la caja de madera.

---

## Características Principales

* **Motor de Audio Aislado (Dual-Core) + DSP de Volumen Limpio**: Decodificación MP3, AAC (incl. HE-AAC/SBR), FLAC, Opus, Vorbis y HLS (`m3u8`) con `ESP32-audioI2S` 3.4.4 sobre `i2s_std`, apoyada en 8 MB de PSRAM Octal. La red y la cola de comandos corren en una tarea FreeRTOS en Core 0 (con volumen atómico *último gana*), mientras el decodificador y la salida I2S se aíslan en Core 1 (`setAudioTaskCore(1)`). Incluye cadena DSP por muestra en `audio_process_i2s` (paso alto 1 polo a 90 Hz adaptado a la frecuencia nativa del stream, atenuación opcional `trimDb` por emisora en `stations.json`, *soft clipper* a ~−1 dBFS y ecualización fija en modo plano 0/0/0 dB), transiciones *anti-pop* y autorreconexión ante cortes de CDN.
* **5 Memorias Físicas (*Presets*)**: Pulsación corta para sintonizar al instante (incluso despertando desde Standby); pulsación larga (> 2 s) para memorizar la emisora actual con confirmación en pantalla OLED.
* **Interfaz OLED v3 (UTF-8 completo) con Protección Anti-*Burn-in***:
  * **En reproducción (Estilo Hi-Fi Dial y modo QR)**: Cabecera limpia (`▶ n/N` + hora local o alerta `Sin Wi-Fi`), **nombre completo de emisora garantizado** en 1–2 líneas balanceadas (`_tf` UTF-8), **dial dinámico** adaptado al catálogo de emisoras, estado `Conectando...`, **ticker ICY** con *marquee* sustituyendo al dial cuando el stream envía canción/programa, **modo QR persistente** en la mitad izquierda (`64×64` px, QR Versión 2 a `2×2` px/módulo con marco blanco y *pixel-shift*) para emisoras a la carta con `qrUrl`, y *overlays* Hi-Fi de Volumen (21 bloques) y Memoria Guardada.
  * **En reposo (Standby)**: Carrusel automático de **5 pasos** (`Hora → Clima → Hora → Clima → Diario`) navegable manualmente con `PREV`/`NEXT` entre las 3 vistas (flechas `< >` a altura variable por pantalla y pausa de cortesía de 28 s), vista dual **Vigo / Yecla** limpia con iconos 1-bit `24×20` y temperaturas grandes de `18 px`, tarjeta diaria de refranes/efemérides/eventos (`daily.json`), *pixel-shift* orbital, **contraste adaptativo solar** y **apagado nocturno** (`01:00–06:00`) con **ojeada de 12 s** al pulsar la cruceta sin encender el audio.
* **Wi-Fi con *Roaming* Inteligente y Portal de Rescate**: Escaneo multicanal para fijar el nodo (BSSID) con mejor RSSI, migración automática si la señal cae de `-63 dBm` y punto de acceso cautivo (`Radio-Config`) si no hay red tras 2 minutos o al mantener `OK` durante 8 segundos.
* **Gestión Remota Cero Mantenimiento**:
  * **Pull OTA desde GitHub Releases**: Comprobación periódica en Standby de `version.json` con descarga HTTPS, barra de progreso en OLED y **rollback automático** si el nuevo firmware falla al arrancar o no conecta a Wi-Fi.
  * **Lista de Emisoras Dinámica (`stations.json`), Emisoras Privadas en NVS y Contenido Diario (`daily.json`)**: Sincronización remota desde GitHub hacia `LittleFS` (al arrancar, periódicamente y al pasar a Standby) sin recompilar el firmware: catálogo público de 25 emisoras con respaldo embebido, soporte de emisoras ocultas (`"hidden": true`) sin huecos en el dial y *presets* persistidos por URL (inmunes al reordenamiento); soporte de hasta 2 **emisoras privadas** definidas en `include/secrets.h` (p. ej. *Radio Abuela* y *Radio a la carta* con `qrUrl`) persistidas en NVS para sobrevivir a Pull OTA; `daily.json` en repositorio privado con token `Read-only` y validación por `ETag`.
  * **Webapp Móvil PWA (*«La radio de la abuela»*) y Panel Web Local (`http://radio-esp32.local/`)**: Webapp móvil instalable en estilo retro *Postal Vintage* (accesible por QR desde *Radio a la carta*, con 4 pestañas: **A la carta**, **Radio Abuela**, **Eventos** y **Emisoras** para reordenar u ocultar emisoras desde el móvil) y panel web local para estado en tiempo real, Wi-Fi, subida manual de `.bin` y sincronización remota.

---

## Estructura del Proyecto

```text
include/
  config.h                  → Pines, temporizaciones, URLs remotas y parámetros globales
  secrets.example.h         → Plantilla pública para credenciales Wi-Fi, daily.json y emisora privada
  secrets.h                 → (Privado, ignorado por git) Credenciales Wi-Fi, PAT de daily.json y emisora privada
src/
  main.cpp                  → Punto de entrada y diagnóstico de motivo de reset
  RadioApp.{h,cpp}          → Orquestador principal (Wi-Fi, roaming, UI, audio, OTA, comandos serie)
lib/
  AudioEngine/              → Tarea FreeRTOS de red/cola en Core 0 (volumen atómico), anti-pop, EQ fija plana (0/0/0 dB) y DSP I2S (HPF 90 Hz, trimDb, soft clipper) en Core 1
  ConfigStorage/            → Persistencia en NVS (emisora, volumen, 5 presets, Wi-Fi, emisora privada, flags OTA)
  DailyContent/             → Cliente HTTPS con ETag/Bearer y caché LittleFS para daily.json (eventos/refranes)
  DisplayManager/           → Interfaz OLED SH1106 v3 (Standby 3 vistas, Reproducción Hi-Fi Dial/ICY, WeatherIcons.h)
  InputController/          → Lectura de 10 botones con debounce, retardo de repetición y cooldown independientes por botón
  RemoteOta/                → Cliente HTTPS Pull OTA contra GitHub Releases y control de rollback
  Stations/                 → Gestor de emisoras en LittleFS (/stations.json), sincronización remota e inyección de emisora privada
  WeatherService/           → Cliente Open-Meteo (Vigo y Yecla, is_day, backoff en fallo, caducidad independiente)
  WebPortal/                → Servidor HTTP (puerto 80) y portal cautivo DNS de rescate
hardware/
  generar_stl_frontal.py    → Generador paramétrico Manifold3D del frontal (165 × 136 × 3 mm)
  generar_stl_botonera*.py  → Generadores de soportes traseros para la cruceta de 5 botones
  generar_stl_presets*.py   → Generadores de soportes traseros para la barra de 5 presets
  *.stl                     → Modelos 3D listos para impresión
stations.json               → Catálogo maestro de 25 emisoras sincronizable en remoto
```

---

## Compilación y Carga (PlatformIO)

Plataforma: **pioarduino `platform-espressif32` 54.03.21-2** (Arduino Core 3.2.1 / ESP-IDF 5.4), **`schreibfaul1/ESP32-audioI2S` 3.4.4**, **`olikraus/U8g2`**, **`bblanchon/ArduinoJson` v7** y **`ricmoo/QRCode`**.

```bash
# 1. Configurar credenciales Wi-Fi por defecto (primera vez)
cp include/secrets.example.h include/secrets.h
# Editar include/secrets.h con tu SSID y contraseña (también configurable vía portal web)

# 2. Compilar firmware
pio run

# 3. Flashear por cable USB (UART)
pio run -t upload

# 4. Abrir monitor serie (115200 baudios)
pio device monitor

# 5. O actualizar inalámbricamente por red local (ArduinoOTA)
pio run -e esp32-s3-n16r8-ota -t upload
```
