# Radio por Internet DIY con ESP32-S3

Radio streaming de sobremesa autónoma y de cero mantenimiento basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal), reutilizando el chasis y transductor de un **Google Nest Mini**.

Diseñada para un uso sencillo y directo: arranca en pocos segundos sintonizando la última emisora y volumen guardados, con interfaz de cruceta física de 5 direcciones, pantalla OLED con reloj, tiempo meteorológico y soporte para actualización inalámbrica (OTA).

---

## Hardware y Periféricos

| Periférico | Módulo / Componente | Pines / Conexión |
|---|---|---|
| **MCU** | ESP32-S3-DevKitC-1 N16R8 | USB nativo (USB Serial/JTAG) |
| **Audio I2S** | MAX98357A Clase D (Mono) | `BCLK=4`, `LRC=5`, `DIN=6` → Cono 4Ω Nest Mini (`OUT+`/`OUT-`) |
| **Pantalla** | OLED SH1106 1.3" 128x64 I2C | `SDA=8`, `SCL=9` (addr `0x3C`, librería U8g2) |
| **Botonera** | Cruceta física 5 direcciones | `UP=10` (Vol+), `DOWN=11` (Vol−), `OK=12` (Power/Standby), `PREV=1`, `NEXT=2` |
| **Chasis / Botonera** | Soporte impreso en 3D | Modelos STL y generador en `hardware/` |
| **Alimentación** | USB-C 5V 2A | Alimentación compartida / desacoplo en la línea de 5V |

---

## Características Principales

* **Audio Streaming Robusto**: Decodificación de streams MP3, AAC y FLAC mediante búferes optimizados en PSRAM Octal de 8 MB.
* **Persistencia NVS**: Emisora y volumen se guardan en memoria flash no volátil tras 1 segundo de inactividad (protección de ciclos de escritura).
* **Wi-Fi con Roaming Inteligente**: Escaneo automático de nodos del mismo SSID para conectarse siempre al BSSID con mejor señal RSSI y migración transparente.
* **Reloj y Clima**: Sincronización horaria automática por **NTP** (hora peninsular con cambio estacional) y consulta periódica del tiempo a través de **Open-Meteo** (Vigo / Yecla).
* **Actualización OTA**: Permite reprogramar el firmware de forma inalámbrica a través de la red local (puerto `3232`, hostname `radio-esp32`).
* **Seguridad de Credenciales**: Las claves Wi-Fi se gestionan fuera del repositorio en `include/secrets.h` (aislado mediante `.gitignore`).

---

## Estructura del Proyecto

```text
include/
  config.h             → Pines, temporizaciones y configuración general
  secrets.example.h    → Plantilla pública para credenciales Wi-Fi
  secrets.h            → (Privado) Credenciales reales de red
src/
  main.cpp             → Punto de entrada
  RadioApp.cpp / .h    → Bucle principal y orquestación de servicios
lib/
  AudioEngine/         → Wrapper de ESP32-audioI2S con gestión de búferes
  DisplayManager/      → Control de pantalla OLED SH1106 con U8g2
  InputController/     → Gestión de pulsadores, debounce y auto-repetición
  ConfigStorage/       → Persistencia en Preferences / NVS
  Stations/            → Lista de emisoras preconfiguradas
  WeatherService/      → Cliente HTTP ligero y parseo JSON de Open-Meteo
hardware/
  generar_stl_botonera.py → Generador OpenSCAD del soporte
  *.stl                   → Modelos 3D listos para impresión
```

---

## Compilación y Carga (PlatformIO)

```bash
# 1. Configurar credenciales (si es la primera vez que se clona)
cp include/secrets.example.h include/secrets.h
# Editar include/secrets.h con tu SSID y contraseña WiFi

# 2. Compilar
pio run

# 3. Flashear por cable USB
pio run -t upload

# 4. Monitor serie (115200 baudios)
pio device monitor

# 5. O flashear por OTA (inalámbrico, una vez conectada a la red)
pio run -t upload --upload-port 192.168.0.X
```
