# Radio por Internet DIY (Nest Mini Hack)

Radio streaming de sobremesa autónoma basada en ESP32-S3 N16R8 para una persona mayor.
Cero mantenimiento: arranca en <4 s con la última emisora y volumen, interfaz 100% física
(encoder + 2 botones) y OLED SH1106.

## Hardware

| Periférico | Módulo | Conexión |
|---|---|---|
| MCU | ESP32-S3-DevKitC-1 N16R8 (16 MB Flash / 8 MB PSRAM Octal) | USB-C 5V/2A |
| Audio | MAX98357A I2S Clase D | BCLK=15, LRC=16, DIN=17 → cono transductor 4Ω del Nest Mini (`OUT+`/`OUT-`), GAIN al aire (9 dB) |
| Pantalla | OLED SH1106 128x64 I2C | SDA=8, SCL=9 (pull-ups), addr 0x3C |
| Volumen/Power | Encoder EC11 | A=4, B=5, SW=6 (pull-up interno) |
| Dial | Pulsadores ◀/▶ | PREV=1, NEXT=2 (pull-up interno) |
| Antena | FPC externa al conector IPEX/U.FL | aislada del amplificador |
| Alimentación | USB-C 5V 2A + electrolítico 470-1000 µF en la línea de 5V del MAX98357A | |

## Emisoras preconfiguradas

| # | Nombre | URL |
|---|---|---|
| 1 | Europa FM Vigo | https://atres-live.europafm.com/live/delegaciones/efm/vigo/bitrate_1.m3u8 |
| 2 | Onda Cero Vigo | http://atres-live.ondacero.es/delegaciones/oc/vigo/master.m3u8 |
| 3 | SomaFM Groove Salad | http://ice1.somafm.com/groovesalad-128-mp3 |
| 4 | WDR 3 | http://wdr-wdr3-live.icecast.wdr.de/wdr/wdr3/live/mp3/128/stream.mp3 |
| 5 | Antenne Thüringen | http://stream.antennethueringen.de/live/aac-64/stream.antennethueringen.de/ |
| 6 | EBU Haydn (test) | http://icecast.ebu.ch/haydn.mp3 |

La lista es un array en `lib/Stations/Stations.cpp`. La emisora por defecto en el primer
arranque es la #5 (Antenne Thüringen) por ser la más fiable para el bring-up.

## Estructura

```
include/          config.h          → pines, constantes, credenciales WiFi
src/              main.cpp          → orquestación
lib/
  Stations/        lista de emisoras {nombre, url}
  AudioEngine/     wrapper de ESP32-audioI2S (I2S + PSRAM + estados)
  DisplayManager/  U8g2 SH1106 (layout, barra de volumen, standby)
  InputController/ EC11 + botones (interrupciones + debounce)
  ConfigStorage/   Preferences/NVS (última emisora y volumen, escritura diferida)
```

## Build y flash

```bash
pio run                 # compila
pio run -t upload       # flashea
pio device monitor      # logs (115200)
```

Cableado y credenciales WiFi: `include/config.h` (`WIFI_SSID` / `WIFI_PASS`).

## Notas de ingeniería

- La librería `ESP32-audioI2S` requiere PSRAM y asigna sus buffers (entrada + ring buffer de
  samples) automáticamente en PSRAM octal (8 MB). No se usa `allocatePSRAM` explícito.
- Salida I2S siempre a 48 kHz hacia el MAX98357A. Volumen 0..21.
- El volumen y la emisora se persisten en NVS solo tras 1 s de inactividad (menos escrituras
  de flash al girar rápido el encoder).
- Cambio de emisora: preview inmediato en pantalla con las pulsaciones ◀/▶ y conexión solo
  cuando pasan 1,2 s sin nuevas pulsaciones (no conecta emisoras intermedias).