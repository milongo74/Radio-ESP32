# Radio por Internet DIY con ESP32-S3

Radio de streaming por Internet de sobremesa, autónoma y de cero mantenimiento, basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal). Reutiliza el **conjunto acústico sellado de un Google Nest Mini (2ª generación)** integrado en una **caja de madera con panel frontal impreso en 3D (`165 × 136 mm`)**.

Diseñada para un uso cotidiano inmediato y fiable: arranca en modo reposo seguro tras cortes de luz, sintoniza la última emisora y volumen guardados, cuenta con **cruceta de navegación de 5 direcciones**, **barra de 5 memorias (*presets*) físicas**, pantalla **OLED de 1,3"** con reloj y meteorología dual (**Vigo / Yecla**), portal web de configuración y **actualizaciones OTA automáticas desde GitHub Releases** con *rollback* de seguridad.

---

## Hardware y Periféricos

| Periférico | Módulo / Componente | Pines / Detalle de conexión |
|---|---|---|
| **MCU** | ESP32-S3-DevKitC-1 N16R8 sobre placa de expansión con bornas | 16 MB Flash + 8 MB PSRAM Octal (240 MHz); pull-up **4,7 kΩ** en `GPIO0 → 3V3` para arranque en frío fiable |
| **Audio I2S** | MAX98357A Clase D (Mono) | `BCLK=4`, `LRC=5`, `DIN=6`, `SD` al aire (sin conectar, confirmado), `GAIN` al aire (**9 dB**) |
| **Transductor** | Cámara acústica completa Google Nest Mini (2ª Gen, 40 mm, 4 Ω) | Conectada a `OUT+`/`OUT-`; anclada al frontal con 4 bridas |
| **Pantalla** | OLED SH1106 1.3" 128×64 I2C (4 pines) | `SDA=8`, `SCL=9` (`0x3C`, Software I2C con `U8g2`) |
| **Cruceta (5 botones)** | Navegación y volumen (común a `GND`, `INPUT_PULLUP`) | `UP=10` (Vol+), `DOWN=11` (Vol−), `OK=12` (Standby / 8 s Portal WiFi), `PREV=13`, `NEXT=14` |
| **Presets (5 botones)** | Memorias directas 1–5 (común a `GND`, `INPUT_PULLUP`) | `P1=7`, `P2=15`, `P3=16`, `P4=17`, `P5=18` (corta: cargar / >2 s: guardar; todo en lateral `J1`) |
| **Chasis y Soportes** | Caja de madera + frontal y soportes impresos en PLA | Frontal `165 × 136 × 3 mm` y generadores paramétricos en `hardware/` |
| **Alimentación** | Fuente 5 V / 2 A cableada **en estrella** | Ramal directo al MAX98357A (**470 µF + 100 nF** soldados en `VIN–GND`) y ramal independiente al ESP32-S3 |

> **Estado físico actual:** Electrónica, frontal 3D, botoneras, pantalla y conjunto acústico validados en banco de pruebas (cableado de señal mediante jumpers Dupont), pendientes del ensamblaje mecánico final en la caja de madera.

---

## Características Principales

* **Motor de Audio Aislado (Dual-Core)**: Decodificación MP3, AAC (incl. HE-AAC/SBR), FLAC, Opus, Vorbis y HLS (`m3u8`) con `ESP32-audioI2S` 3.4.4 sobre `i2s_std`, apoyada en 8 MB de PSRAM Octal. La red y la cola de comandos corren en una tarea FreeRTOS en Core 0, mientras el decodificador y la salida I2S se aíslan en Core 1 (`setAudioTaskCore(1)`), con transiciones *anti-pop* (fundidos digitales suaves) y autorreconexión ante cortes de CDN.
* **5 Memorias Físicas (*Presets*)**: Pulsación corta para sintonizar al instante (incluso despertando desde Standby); pulsación larga (> 2 s) para memorizar la emisora actual con confirmación en pantalla OLED.
* **Interfaz OLED con Protección Anti-*Burn-in***:
  * **En reproducción**: Indicador `n/N`, nombre de emisora centrado, hora local y clima actual de Vigo con iconos día/noche.
  * **En reposo (Standby)**: Brillo atenuado, **4 diseños rotativos** cada 2 minutos (reloj digital vertical o reloj analógico con segundero alternando izquierda/derecha junto al panel meteorológico dual **Vigo + Yecla**) y **apagado nocturno automático** de pantalla entre las `01:00` y las `06:00`.
* **Wi-Fi con *Roaming* Inteligente y Portal de Rescate**: Escaneo multicanal para fijar el nodo (BSSID) con mejor RSSI, migración automática si la señal cae de `-63 dBm` y punto de acceso cautivo (`Radio-Config`) si no hay red tras 2 minutos o al mantener `OK` durante 8 segundos.
* **Gestión Remota Cero Mantenimiento**:
  * **Pull OTA desde GitHub Releases**: Comprobación periódica en Standby de `version.json` con descarga HTTPS, barra de progreso en OLED y **rollback automático** si el nuevo firmware falla al arrancar o no conecta a Wi-Fi.
  * **Lista de Emisoras Dinámica (`stations.json`)**: Sincronización remota desde GitHub hacia `LittleFS` sin necesidad de recompilar el firmware (con lista de respaldo de 20 emisoras embebida).
  * **Panel Web Local (`http://radio-esp32.local/`)**: Estado en tiempo real, configuración Wi-Fi, subida manual de `.bin` por navegador y disparo de sincronización remota.

---

## Estructura del Proyecto

```text
include/
  config.h                  → Pines, temporizaciones, URLs remotas y parámetros globales
  secrets.example.h         → Plantilla pública para credenciales Wi-Fi de respaldo
  secrets.h                 → (Privado, ignorado por git) Credenciales Wi-Fi locales
src/
  main.cpp                  → Punto de entrada y diagnóstico de motivo de reset
  RadioApp.{h,cpp}          → Orquestador principal (Wi-Fi, roaming, UI, audio, OTA, comandos serie)
lib/
  AudioEngine/              → Tarea FreeRTOS de red/cola en Core 0, anti-pop y EQ; decodificador I2S en Core 1
  ConfigStorage/            → Persistencia en NVS (emisora, volumen, 5 presets, Wi-Fi, flags OTA)
  DisplayManager/           → Interfaz OLED SH1106 (reproducción, 4 caras standby, iconos clima, OTA)
  InputController/          → Lectura de 10 botones con debounce, repetición continua y pulsación larga
  RemoteOta/                → Cliente HTTPS Pull OTA contra GitHub Releases y control de rollback
  Stations/                 → Gestor de emisoras en LittleFS (/stations.json) y sincronización remota
  WeatherService/           → Cliente Open-Meteo (Vigo y Yecla, orto/ocaso, caducidad 2 h)
  WebPortal/                → Servidor HTTP (puerto 80) y portal cautivo DNS de rescate
hardware/
  generar_stl_frontal.py    → Generador paramétrico Manifold3D del frontal (165 × 136 × 3 mm)
  generar_stl_botonera*.py  → Generadores de soportes traseros para la cruceta de 5 botones
  generar_stl_presets*.py   → Generadores de soportes traseros para la barra de 5 presets
  *.stl                     → Modelos 3D listos para impresión
stations.json               → Catálogo maestro de 20 emisoras sincronizable en remoto
```

---

## Compilación y Carga (PlatformIO)

Plataforma: **pioarduino `platform-espressif32` 54.03.21-2** (Arduino Core 3.2.1 / ESP-IDF 5.4) y **`schreibfaul1/ESP32-audioI2S` 3.4.4** como dependencia externa (`platformio.ini`).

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
