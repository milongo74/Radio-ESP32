# Radio por Internet con ESP32-S3

## Descripción del proyecto

Radio de streaming por Internet basada en **ESP32-S3 N16R8** (16 MB Flash Quad, 8 MB PSRAM Octal). Reproduce emisoras de radio en MP3/AAC por I2S hacia un amplificador **MAX98357A**, con **OLED SH1106 1.3" 128x64 (I2C)**, **5 pulsadores físicos** y **persistencia en NVS** (emisora + volumen). Durante la fase de pruebas el control principal es el **puerto serie (teclado)** y hay elementos hardware cableados que se están validando por separado.

## Hardware (estado actual)

| Componente | Detalle |
|---|---|
| MCU | ESP32-S3 N16R8 DevKitC-1 — USB nativo (USB Serial/JTAG), sin chip USB-UART |
| Alimentación | 5V USB (alimenta directamente MAX98357A vía VIN) |
| Amplificador | MAX98357A — BCLK/LRC/DIN por I2S, mono, salida OUT+/OUT− |
| Altavoz | Conectado a OUT+ / OUT− del MAX98357A |
| Pantalla | OLED SH1106 1.3" 128x64 4 pines (Software I2C, pines 8/9, U8g2). **Operativo y validado** |
| Botones | **5 pulsadores** (vol+, vol−, power/OK, prev, next), común a GND, pull-up interno. **Operativos y validados** |
| Fuente del amplificador | Compartida con la placa (USB) — fuente aparte 2A+ pendiente de probar |

## Mapeado de pines (`include/config.h`)

| Señal | GPIO |
|---|---|
| I2S BCLK | 4 |
| I2S LRC | 5 |
| I2S DIN (DOUT) | 6 |
| I2S SD (shutdown) | `VIN` (activo) |
| I2S GAIN | sin conectar (≈ 9 dB) / probado también a GND (≈ 3 dB) |
| OLED SCL | 9 |
| OLED SDA | 8 |
| OLED addr | `0x3C` (4 pines: VDD→3V3, GND, SCK→9, SDA→8) |
| Botón vol+ (UP) | 10 |
| Botón vol− (DOWN) | 11 |
| Botón power/standby (OK) | 12 |
| Botón emisora anterior (PREV) | 1 |
| Botón siguiente emisora (NEXT) | 2 |
| WiFi | SSID `BEIRADOMAR` (credencial en `config.h`) |

## Firmware

Build: **PlatformIO**, Framework Arduino, placa `esp32-s3-devkitc-1`, CPU 240 MHz,
`qio_opi` para 16 MB Flash + 8 MB PSRAM, particiones `default_16MB.csv`.

Librerías:
- `esphome/ESP32-audioI2S@^2.3.0` (decodificación MP3/AAC/FLAC, salida I2S)
- `olikraus/U8g2@~2.36.0` (pantalla OLED)
- `bblanchon/ArduinoJson@^7.0.0` (parseo ligero de la respuesta de Open-Meteo)

### Estructura

| Archivo | Contenido |
|---|---|
| `src/main.cpp` | Bucle principal: imprime motivo de reset (`esp_reset_reason()`) y arranca `RadioApp` |
| `src/RadioApp.{h,cpp}` | Orquestador: WiFi, audio, config, UI, comandos serie, standby, reloj y clima |
| `lib/AudioEngine/` | **Refactorizado a tarea de audio separada** (audio en core 0, UI en core 1, cola de comandos no-bloqueante) |
| `lib/InputController/` | 5 botones con debounce (25 ms), auto-repetición continua diferenciada |
| `lib/DisplayManager/` | OLED SH1106/U8g2 — Software I2C (`SW_I2C`), iconos climáticos 8x8, reloj grande en standby |
| `lib/WeatherService/` | Cliente Open-Meteo HTTP (Vigo), refresco cada 15m / forzado en standby, caducidad a las 2h |
| `lib/ConfigStorage/` | Persistencia NVS de emisora y volumen |
| `lib/Stations/` | Lista de emisoras y URLs |
| `include/config.h` | Pines, WiFi, coordenadas clima, parámetros de comportamiento |

### Arquitectura de audio actual (refactor aplicado)

- La librería `ESP32-audioI2S` corre en una **tarea FreeRTOS dedicada (`audioplay`) en el core 0**, prioridad 2.
- El loop principal (`RadioApp::loop()`, core 1) nunca llama a `m_audio.loop()`; no se bloquea con SSL/redirects/buffering.
- `play()`, `stop()` y `setVolume()` **no son bloqueantes**: encolan mensajes en una cola `xQueueCreate(10)`, timeout 0.
- La tarea refresca caches (`isRunning`, `sampleRate`, `bufferFilled`, `volume`) que el loop principal lee para el beat y la UI.

### Emisoras configuradas (20)

| # | Emisora | URL / Servidor | Tipo / Ámbito |
|---|---|---|---|
| 0 | SER Radio Vigo | `SER_ASO_VIGOAAC.aac` (StreamTheWorld) | **Default**, Generalista / Local Vigo |
| 1 | Onda Cero Vigo | `OC_VIGOAAC.aac` (StreamTheWorld) | Generalista / Local Vigo |
| 2 | Radio Galega | `playlist.m3u8` (CRTVG Flumotion HLS) | Autonómica Galicia |
| 3 | Son Galicia Radio | `playlist.m3u8` (CRTVG Flumotion HLS) | Música tradicional y folk gallego |
| 4 | Radio Nacional Galicia | `rne1/gal/mp3/high` (RTVE Dispatcher) | Pública / Desconexión Galicia |
| 5 | COPE Vigo | `copesedes/vigo.mp3` (Flumotion MP3) | Generalista / Local Vigo |
| 6 | Radio 5 Galicia | `rne5/lcg/mp3/high` (RTVE Dispatcher) | Información continua / Galicia |
| 7 | Europa FM Vigo | `EFM_VIGOAAC.aac` (StreamTheWorld) | Pop-Rock / Desconexión Vigo |
| 8 | LOS40 Vigo | `LOS40_ASO_VIGOAAC.aac` (StreamTheWorld) | Pop actual / Desconexión Vigo |
| 9 | LOS40 Classic Vigo | `LOS40CL_ASO_VIGO.mp3` (StreamTheWorld) | Éxitos 80s/90s / Desconexión Vigo |
| 10 | Cadena Dial | `CADENADIALAAC.aac` (StreamTheWorld) | Pop en español |
| 11 | Kiss FM Galicia | `server8.emitironline.com:18394/stream` | Adult Contemporary / Galicia |
| 12 | Melodía FM | `MELODIAFMAAC.aac` (StreamTheWorld) | Pop melódico / Éxitos 70s-90s |
| 13 | Cadena 100 | `cope/cadena100.mp3` (Flumotion) | Pop y variedades |
| 14 | Radio Galega Música | `playlist.m3u8` (CRTVG Flumotion HLS) | Musical autonómica |
| 15 | SomaFM Groove Salad | `groovesalad-128-mp3` (Icecast) | Ambient / Chillout (sin publi) |
| 16 | Radio Swiss Jazz | `rsj/mp3_128` (SRG SSR) | Jazz suizo (sin publi) |
| 17 | Radio Swiss Classic | `rsc_de/mp3_128` (SRG SSR) | Clásica suiza (sin publi) |
| 18 | FIP Radio France | `fip-midfi.mp3` (Radio France) | Ecléctica / Jazz / Soul (sin publi) |
| 19 | RNE Radio 3 | `rner3/main/mp3/high` (RTVE Dispatcher) | Cultura y música alternativa RTVE |

### Comportamiento

- Arranque: WiFi sin power-save (`WiFi.setSleep(false)`), conecta y arranca la emisora por defecto (Onda Cero Vigo).
- Streams AAC vía StreamTheWorld (payload `audio/aacp`, acaban redirigiendo a `live.streamtheworld.com:443` por HTTPS) y MP3 vía icecast directo.
- En standby solo se interrumpe el audio; el standby se entra/sale con la tecla `s` o el botón OK. Desde este build, **`n`/`p` también salen del standby** y cambian de emisora.
- Configuración (emisora + volumen) persistida en NVS.

### Comandos serie (modo pruebas)

| Tecla | Acción |
|---|---|
| `+` | Subir volumen (persiste en NVS) |
| `-` | Bajar volumen |
| `n` | Siguiente emisora (saca de standby) |
| `p` | Emisora anterior (saca de standby) |
| `s` | Standby / reanudar |

### Parámetros de comportamiento (`config.h`)

- `VOLUME_STEPS` 21 (0–20), `DEFAULT_VOLUME` 8, `DEFAULT_STATION` 1
- `STATION_COUNT_MAX` 7
- Antirrebote cambio de emisora 1200 ms; escritura NVS 1000 ms; overlay de volumen 2000 ms

## Estado actual (10/10/2026)

**Funcionando y confirmado en la última prueba:**
- `AudioEngine` con tarea de audio separada (core 0). **El teclado y los botones físicos responden de forma instantánea desde el arranque**, también mientras la emisora está realizando SSL/redirects/buffering.
- WiFi, arranque de stream, cambio de emisoras por teclado y botones, control de volumen con repetición rápida, standby/wake sin auto-cancelación, persistencia NVS.
- PSRAM activa (≈ 8.38 MB libres) y buffer de entrada de la librería llenándose con fluidez.
- **Rediseño completo de la interfaz OLED (U8g2 / SH1106):**
  - **Modo Reproducción:** cabecera superior con únicamente el dial `n/N` centrado con línea separadora inferior (eliminados `B00` y marco de buffer decorativo). Nombre de emisora centrado. Tercio inferior en dos columnas de igual ancho: columna izquierda con reloj en fuente negrita legible (`7x14B_tf`); columna derecha con icono 12x12 y temperatura de Vigo (`19°C`) con el mismo tamaño tipográfico.
  - **Modo Standby:** eliminados rótulo `[Standby]` y línea separadora. Línea superior despejada (solo muestra `"No wifi"` centrado si hay corte). Centro organizado en dos columnas simétricas con fuente grande de 20 px (`10x20_tf`): hora a la izquierda, icono 12x12 + temperatura a la derecha con igual tamaño de letra. Fecha centrada debajo (`Vie, 9 Oct`).
  - **Sincronización meteorológica continua:** refresco no bloqueante cada 15 min también en reproducción y forzado al entrar en reposo. Cero cortes en audio (aislado en Core 0 con PSRAM). Persistencia de 2 horas ante fallos de conexión antes de ocultar los datos meteorológicos.
- **5 botones físicos operativos y validados:** control de volumen (UP/DOWN con auto-repetición rápida ~120 ms), dial de emisoras (PREV/NEXT con auto-repetición cadenciada ~650 ms) y standby/wake (OK).
- **Arranque seguro en reposo (Standby por defecto):** Al conectar la corriente tras un corte de luz o apagado, la radio arranca de inmediato (<100 ms) en modo Standby con pantalla atenuada (contraste 30), reloj sincronizado y clima de Vigo, con el **audio totalmente silenciado**. Al pulsar cualquier botón físico (OK, NEXT, PREV) o tecla, la pantalla sube a brillo normal (255) y reproduce la emisora guardada.
- **Auto-reconexión robusta ante caídas de stream (`AudioEngine`):** Detección proactiva de interrupciones involuntarias (caídas de CDN tras ~30 min, microcortes de red o fin de stream). La tarea FreeRTOS de audio no entra en bloqueo permanente (`portMAX_DELAY`), sino que reintenta la conexión de forma limpia cada 2 segundos mientras WiFi esté conectado. En reposo/standby voluntario, duerme al 0% de CPU.
- **Telemetría de memoria en tiempo real (`[beat]`):** El monitor serie registra `heap` (SRAM interna libre ≈ 197 KB), `minheap` (mínimo histórico de SRAM para vigilar fugas o fragmentación) y `psram` (PSRAM libre ≈ 8.04 MB).

**Pendiente/abierto:**
- Ruido/distorsión en graves: evaluado, sin resolver con la fuente actual (ver P2).
- 7 emisoras verificadas en la última versión de firmware: **no todas** (solo se ha ejercitado un subconjunto).

## Registro de problemas observados y soluciones intentadas (cronológico, solo hechos)

> Las causas de raíz no están confirmadas; aquí se describen el síntoma, la medida intentada y el resultado observado.

### P1 — «Slow stream, dropouts» (stream lento en SomaFM)
- **Observado:** con `groovesalad-256-mp3`, buffer de la librería oscilando en 1000–2200 B, nunca superando `maxFrameSize` (1600); mensajes `[audio] slow stream, dropouts are possible`; el inicio sonaba con cortes.
- **Intentado 1:** `WiFi.setSleep(false)` (desactivar power-save de WiFi). **Resultado:** el buffer sube pero sigue oscilando (1116–4052 B) y siguen apareciendo mensajes de slow stream.
- **Intentado 2:** cambiar la emisora de prueba a `groovesalad-128-mp3` (128 kbps). **Resultado:** el buffer se llena hasta ≈ 283 KB (límite de la librería), sin dropouts. Se mantiene este cambio.
- **Reobservación (intermitente):** en fechas posteriores, **Onda Cero Vigo** (≈ 195 kbps, 48 kHz) conectada vía un borde concreto de StreamTheWorld (`20073.live.streamtheworld.com`) mostró de nuevo `slow stream` con buffer oscilando bajo (5639 → 1527 → 1442 B). En otro arranque la misma emisora llenó el buffer por completo. No está identificado a qué se debe la diferencia entre nodos/sesiones.

### P2 — Ruido / distorsión del audio (siseo y graves)
- **Observado:** el usuario reporta sonido «sucio»; el siseo escala con el volumen; la distorsión se nota sobre todo en graves y es similar en distintas emisoras.
- **Intentado 1:** reducir la ganancia del MAX98357A conectando `GAIN` a GND (≈ 9 dB → ≈ 3 dB). **Resultado:** mejora algo.
- **Intentado 2 (pendiente de probar):** condensadores de bypass (electrolítico 100–470 µF + cerámico 100 nF sobre VIN/GND del amplificador) y fuente de alimentación aparte de 2A+.
- **Nota pertenenciente al entorno de pruebas:** dado que el siseo no desaparece con la ganancia, no hay confirmación de cuál es la contribución de la cadena analógica vs. la digital.

### P3 — Teclas y pulsaciones con comportamiento irregular durante ~2 min tras el arranque
- **Observado:** durante los primeros minutos tras un arranque (mientras la emisora conecta y llena buffer), el teclado responde mal: entrar/salir de standby o cambiar de emisora parece no funcionar; pasado ese periodo todo responde de forma instantánea.
- **Intentado:** refactor `AudioEngine` al patrón de tarea separada (`separate_audiotask` de la librería): toda la I/O de red y decodificación en core 0, cola de comandos no-bloqueante, loop de UI en core 1 libre. **Resultado:** teclado instantáneo desde el arranque (confirmado por el usuario en la última prueba).
- **Observación de seguimiento:** queda por confirmar si el mismo síntoma se reproduce con los botones físicos en la misma ventana inicial.

### P4 — OLED conectado → arranque congelado [RESUELTO]
- **Observado (varias veces):** con el OLED SH1106 conectado al arrancar, la placa no imprime nada por serie (ni `--- BOOTING RADIO ---`), no hay heartbeat y el puerto/arranque parece congelado. Desconectando el OLED, la placa arranca con normalidad. En algún intento con el OLED conectado, el puerto entraba en un bucle de desconexión/reconexión.
- **Intentado 1:** escáner I2C sobre las 127 direcciones en `DisplayManager::begin()`. **Resultado:** sigue congelado / bucle de reconexión.
- **Intentado 2:** reducir a una sola sonda ACK en `0x3C` con impresión `present=…`. **Resultado:** con OLED conectado, varios arranques siguieron sin heartbeat ni salida serie.
- **Intentado 3:** bajar el I2C a 100 kHz + `Wire.setTimeOut(50)`. **Resultado:** la placa arranca y suena con el OLED conectado; no se ha llegado a observar la línea `[i2c]` en el monitor (no se capturó el arranque desde el principio). No se ha confirmado si el mensaje aparece.
- **Intentado 4:** modo aislado — sonda ACK única y `m_present = false` (U8g2 nunca inicializa/conduce el OLED). **Resultado:** la placa arranca y reproduce con el OLED conectado.
- **Intentado 5:** Hardware I2C con guardián ACK y 100 kHz. **Resultado:** `Wire.endTransmission()` en el ESP-IDF v4.4 entra en *deadlock* en `setup()` cuando las líneas están flotantes o colgadas, congelando la CPU y el USB antes de arrancar.
- **Intentado 6:** migración total a **Software I2C (`SW_I2C`)**:
  1. Uso de `U8G2_SH1106_128X64_NONAME_F_SW_I2C(U8G2_R0, PIN_OLED_SCL, PIN_OLED_SDA)`.
  2. Eliminada toda dependencia del driver `Wire` de ESP-IDF: el bit-banging de U8g2 es inmune a bloqueos del hardware I2C y no detiene la CPU aunque el esclavo no responda o las líneas no tengan pull-up.
  3. Eliminado el spam de `m_disp.sleepOff()` que se ejecutaba en cada ciclo del loop principal.
  4. Añadida espera de sincronización de hasta 1.5 s para el USB CDC nativo en `main.cpp` para no perder la salida serie tras pulsar reset.
- **Resultado:** **RESUELTO Y CONFIRMADO.** La pantalla OLED enciende y muestra la interfaz, el audio reproduce con normalidad y el puerto USB enumera sin problemas.

### P5 — Salida de standby / reinicio a los ~3 segundos (Task Watchdog Reset) [RESUELTO]
- **Observado:** al poner la radio en standby (por botón físico OK o tecla `s`), el standby se cancelaba solo pasados exactamente 3 segundos, volviendo a sonar la emisora.
- **Causa raíz identificada:**
  La tarea FreeRTOS de audio (`audioplay`, Core 0, prioridad 2) corría un bucle `for(;;)` con `xQueueReceive(s_audioQueue, &msg, 0)` (timeout cero). Al detener el audio (`CMD_STOP`), `m_audio.loop()` retornaba de inmediato en 0 µs y la cola no se bloqueaba, convirtiendo el bucle en un giro infinito al 100% de CPU en Core 0. Esto asfixiaba a la tarea del sistema `IDLE0`. Pasados exactamente 3.0 s (timeout por defecto del Task Watchdog Timer de ESP-IDF), el watchdog reiniciaba el chip, provocando un arranque completo con reconexión WiFi y reproducción automática.
- **Solución implementada:**
  En `AudioEngine::taskLoop()`, cuando no se está reproduciendo audio, la tarea espera bloqueada en la cola de mensajes con `portMAX_DELAY` (0.0% uso de CPU).
- **Resultado:** **RESUELTO Y CONFIRMADO.** El modo reposo/standby permanece indefinidamente activo hasta que el usuario pulsa un botón o tecla.

### P6 — Standby: entrada y salida [RESUELTO]
- **Observado:** se requería que tanto los botones físicos (OK, PREV, NEXT) como el teclado (`s`, `n`, `p`) despertaran la radio limpiamente.
- **Solución implementada:** orquestado en `RadioApp::onInputEvent`. Despierta la pantalla, reconecta la emisora y actualiza la sincronización de volumen de forma fluida.
- **Resultado:** **RESUELTO Y CONFIRMADO.**

### P7 — Puertos USB y flasheo sin auto-reset
- **Observado:** la placa re-enumera el puerto USB: en modo app aparece como **COM4** y en modo ROM/download como **COM3**; el monitor/flasheo autodetectados pueden elegir el puerto equivocado (p.ej. COM1 o la app en COM4) y el `upload` falla con "port doesn't exist" si la placa está en modo app.
- **Intentado:** flashear siempre con la placa **en modo download manual** (BOOT + RST + suelta BOOT) y tras confirmación explícita del usuario; abrir el monitor con `-p COM4` explícito. **Resultado:** el flasheo es fiable con esta secuencia. La placa NO resetea por DTR/RTS (USB nativo), de modo que no hay auto-reset: esto es una característica de la placa, no un defecto del proyecto.

### P8 — Arranque en frío (Cold Boot) y mensaje bloqueado "Iniciando..." [RESUELTO]
- **Observado:** Al desconectar físicamente la corriente del ESP32-S3 y volver a conectarla, la radio no ejecutaba el programa o la pantalla se quedaba congelada indefinidamente mostrando el mensaje de arranque inicial `"Radio ESP32-S3 Iniciando..."`, requiriendo pulsar RESET.
- **Causas identificadas:**
  1. **Bloqueo de HWCDC (`ARDUINO_USB_MODE=1`):** Al activar el modo de hardware CDC en `platformio.ini`, si la placa arrancaba de una fuente USB/alimentador sin un terminal serie conectado en el PC, `Serial.print` entraba en un bucle bloqueante por timeout (`write failed due to waiting USB Host`), congelando la CPU y cambiando aleatoriamente a COM3.
  2. **Renderizado tardío de la interfaz OLED:** En `RadioApp::setup()`, la pantalla mostraba el mensaje estático `"Iniciando..."` y no dibujaba la emisora guardada hasta que `WiFi.isConnected()` fuese verdadero. Si tras un arranque en frío el router tardaba en asignar DHCP o se perdía el primer paquete, la pantalla parecía colgada en "Iniciando..." de forma indefinida.
  3. **Rampa de tensión del pin EN (Hardware):** En placas ESP32-S3 DevKit con varios periféricos conectados a 3.3V (OLED + amplificador MAX98357A), el tirón de corriente inicial puede provocar que la subida del raíl de 3.3V sea más lenta que el umbral del pin EN, dejando el SoC en estado indefinido hasta recibir un flanco de RESET manual.
- **Soluciones implementadas:**
  1. Se restableció `-DARDUINO_USB_MODE=0` y `-DARDUINO_USB_CDC_ON_BOOT=1` (TinyUSB OTG), eliminando cualquier bloqueo si el USB host no lee el puerto y estabilizando la enumeración en **COM4**.
  2. Se unificó el motor de dibujo OLED con `clearBuffer()` y `sendBuffer()`.
  3. En `RadioApp::setup()`, nada más cargar NVS se llama a `m_display.renderStation(initSt, ...)` de inmediato (<100 ms). La pantalla muestra la emisora de inmediato sin esperar al WiFi.
  4. Se añadió un reintento proactivo de WiFi cada 8 segundos si tras el arranque en frío no se obtiene IP, evitando esperas de timeout de 60 s.
  5. Se implementó arranque seguro directamente en modo **Standby** (reloj atenuado, 0% CPU en audio, volumen silenciado) para evitar sobresaltos tras cortes de suministro eléctrico nocturnos.
  6. Si persiste en un alimentador sin datos, se documenta la solución hardware estándar: colocar un condensador de **1 µF a 10 µF** entre el pin **EN y GND** para retrasar el inicio hasta que los 3.3V estén estabilizados.
- **Resultado:** **RESUELTO Y CONFIRMADO.** La placa arranca con fluidez, responde a ping en red local y pasa de reposo a reproducción limpiamente al pulsar cualquier botón o tecla.

### P9 — Paradas de reproducción tras períodos largos (~30 min) y Auto-Reconexión [RESUELTO]
- **Observado:** En reproducciones prolongadas (~30 minutos), el audio se detenía repentinamente en silencio sin causa aparente, sospechándose inicialmente una saturación del búfer.
- **Causas identificadas tras auditoría:**
  1. **El mito de la "saturación" de búfer:** En `ESP32-audioI2S`, un búfer lleno (~263 KB / 283 KB en PSRAM) no es saturación ni desbordamiento; es el funcionamiento normal y óptimo del ringbuffer con control de flujo TCP (RFC 793). La telemetría en tiempo real confirmó que el heap interno (~197 KB libres, ~195 KB min) y la PSRAM (>8 MB libres) permanecen totalmente estables y sin fugas de memoria.
  2. **Bloqueo "Zombie" en la tarea FreeRTOS (`AudioEngine`):** Cuando un stream se corta de forma involuntaria (rotación de sesión/token CDN a los 30 min por StreamTheWorld, o micro-corte de red), la librería de audio ejecuta internamente `stopSong()` y pone `m_f_running = false`. La tarea FreeRTOS evaluaba `waitTicks = m_runningCache ? 1 : portMAX_DELAY;`. Al pasar a falso, la tarea entraba en reposo permanente bloqueada en `xQueueReceive(s_audioQueue, &msg, portMAX_DELAY)`, imposibilitando que `m_audio.loop()` volviese a ejecutarse y anulando el mecanismo de reconexión nativo de la librería (`lostStreamDetection`).
  3. **Presión de sockets en peticiones HTTP periódicas:** La consulta meteorológica a Open-Meteo cada 15 min no cerraba de forma explícita el socket TCP con `client.stop()`, dejando sockets lingering en lwIP coincidiendo temporalmente con la marca de 30 minutos.
- **Soluciones implementadas:**
  1. **Máquina de estados desacoplada (`m_active`):** En `AudioEngine`, se diferenció el estado intencional (`m_active`) del estado puntual de la librería (`m_runningCache`). Si el usuario no ha solicitado standby ni stop (`m_active == true`), pero la librería se detiene por corte de stream (`!m_runningCache`), la tarea FreeRTOS no se duerme; cede tiempo con `pdMS_TO_TICKS(100)` e intenta reconectar automáticamente (`m_audio.connecttohost(m_url)`) cada 2000 ms mientras haya WiFi.
  2. En standby voluntario (`m_active = false`), la tarea sí duerme con `portMAX_DELAY` garantizando 0.0% uso de CPU.
  3. **Liberación explícita de sockets:** Se añadió `client.stop()` inmediato tras `http.end()` en `WeatherService`.
  4. **Monitorización continua de memoria:** El log `[beat]` cada 10 s reporta ahora `heap`, `minheap` y `psram` para auditar la salud del sistema.
- **Resultado:** **RESUELTO Y CONFIRMADO.** Ante cualquier caída o corte de CDN, el sistema reanuda la emisión de forma completamente autónoma en 2 segundos sin intervención del usuario.

### P10 — Sintonización y ampliación a 20 emisoras (prioridad local Vigo/Galicia) [RESUELTO]
- **Observado:** La lista original de 7 emisoras contenía canales de prueba en alemán y no reflejaba las preferencias reales: la emisora principal necesaria era **Cadena SER - Radio Vigo** (la más escuchada en el hogar), junto con emisoras de proximidad (Onda Cero Vigo, Radio Galega, Radio Nacional Galicia, COPE Vigo, Radio 5 Galicia), radiofórmulas musicales con desconexión local (Los 40 Vigo, Los 40 Classic Vigo, Europa FM Vigo, Cadena Dial, Kiss FM Galicia, Rock FM, Cadena 100, Radio Galega Música) y una selección de música de autor/calidad sin publicidad comercial (SomaFM Groove Salad, Radio Paradise, Radio Swiss Jazz, Radio Swiss Classic, FIP Radio France y RNE Radio 3).
- **Solución implementada:**
  1. Se verificaron todas las URLs candidatas mediante tests automatizados en tiempo real comprobando protocolo (AAC, MP3, HLS m3u8), código `HTTP 200` y recepción de bytes continuos.
  2. Se fijó `STATION_COUNT_MAX = 20` y `DEFAULT_STATION = 0` (SER Radio Vigo como emisora por defecto al arrancar o restaurar).
  3. Se optimizó el bucle de actualización OTA en `RadioApp.cpp`: eliminado `delay(10)` en favor de `yield()` y escalonado el redibujo del progreso OLED al 10% para evitar cuellos de botella en el stack lwIP durante futuras actualizaciones.
  4. Flasheo validado y aplicado con éxito a 921600 baudios vía UART hardware (`COM5` con auto-reset DTR/RTS).
- **Resultado:** **RESUELTO Y CONFIRMADO.** La radio arranca en reposo, muestra `1/20` (SER Radio Vigo) al despertar y permite navegar fluidamente por las 20 emisoras con los botones PREV/NEXT.

### P11 — Eliminación del chasquido / pop al cambiar de emisora y en standby (Anti-Pop Software) [RESUELTO]
- **Observado:** Al cambiar de emisora o entrar en standby se escuchaba con frecuencia un chasquido mecánico seco (*pop* o *clic*) en el altavoz, especialmente molesto al navegar entre emisoras.
- **Causas identificadas:**
  1. **Discontinuidad DC:** El corte brusco de la onda (`stopSong()` y posterior `i2s_zero_dma_buffer()`) provocaba que muestras de audio que se encontraban en un punto no nulo de su ciclo cayeran instantáneamente a 0 V en una única muestra (22 µs), produciendo un escalón de tensión audible.
  2. **Reconfiguración del PLL I2S:** Al cambiar entre emisoras con distinto sample rate (ej. 44.1 kHz en SER Vigo vs 48.0 kHz en Onda Cero), el ESP32 reconfigura el reloj en caliente (`i2s_set_sample_rates()`). El PLL interno del MAX98357A perdía enganche momentáneo con la señal viva, generando un transitorio audible.
  3. **Ausencia de mute hardware:** El pin `SD_MODE` del amplificador está fijado a `VIN` (etapa de potencia 100% activa).
  4. **Parada doble redundante:** `RadioApp::playStation()` ejecutaba `m_audio.stop()` seguido de `m_audio.play()`, encolando dos paradas bruscas consecutivas.
- **Solución implementada:**
  1. **Fade-out digital rápido (`performFadeOut()`):** Rampa suave de bajada de volumen de nivel actual a 0 en ~35 ms mientras la tarea drena el búfer hacia I2S, aterrizando en 0 V sin salto brusco de tensión.
  2. **Silencio digital absoluto durante la conexión:** Mientras se negocia TLS, se leen cabeceras y se reconfigura la frecuencia I2S, el volumen se mantiene en 0 absoluto.
  3. **Fade-in progresivo tras estabilización:** Se detecta el arranque real de la decodificación (`m_audio.getBitRate() > 0`) y, tras un margen de 4 frames a volumen 0 para estabilizar relojes y filtros, se sube el volumen progresivamente (1 paso cada 8 ms, ~60–80 ms en total) hasta el volumen de usuario.
  4. **Transición atómica:** Eliminado el `stop()` previo en `playStation()` y añadido colapso de comandos `CONNECT` repetidos en la cola si el usuario pulsa rápidamente varias veces.
- **Resultado:** **RESUELTO Y CONFIRMADO.** Cambio de emisora y transición a standby limpios, fluidos y completamente silenciosos sin chasquidos.

## Comandos útiles

```bash
# Compilar
python -m platformio run -d "C:\Users\danie\Documents\Radio ESP32"

# Flashear por USB UART (COM5 con auto-reset automático por DTR/RTS)
python -m platformio run -t upload --upload-port COM5 -d "C:\Users\danie\Documents\Radio ESP32"

# Flashear inalámbricamente por WiFi (OTA)
python -m platformio run -e esp32-s3-n16r8-ota -t upload -d "C:\Users\danie\Documents\Radio ESP32"

# Monitor serie (puerto explícito en modo app)
python -m platformio device monitor -d "C:\Users\danie\Documents\Radio ESP32" -b 115200 -p COM4
```

## Notas

- La credencial WiFi está en `include/config.h` (SSID `BEIRADOMAR`).
- `DisplayManager` usa `U8G2_SH1106_128X64_NONAME_F_SW_I2C` sobre GPIO 8 (SDA) y GPIO 9 (SCL). Totalmente funcional.
- `AudioEngine` usa valores de buffer por defecto de la librería (RAM 8000 B + PSRAM 300000 B); tarea suspendida con `portMAX_DELAY` en standby voluntario y bucle de autoreconexión activo si cae el stream.
- **OTA implementado y validado (`ArduinoOTA`):** Servicio activo en `radio-esp32.local:3232`. Suspende el audio de inmediato durante el flasheo, muestra una barra gráfica de progreso y porcentaje en el OLED, y reinicia de forma autónoma.
- **Reloj por Internet (NTP):** Sincronización automática vía SNTP (`pool.ntp.org` / `time.google.com`) con zona horaria de España (`CET-1CEST,M3.5.0,M10.5.0/3`).
- **Diseño de pantalla OLED (2 columnas simétricas):**
  - **Modo Reproducción:** Encabezado centrado con número de emisora `n/20` y línea divisoria; nombre de la emisora en fuente media; debajo, pantalla dividida en dos columnas de igual anchura: columna izquierda con la hora (`HH:MM`) y columna derecha con clima actual (icono 8x8 y temperatura `XX°C`).
  - **Modo Standby:** Reloj atenuado (contraste 30); centro dividido en dos columnas (hora a la izquierda, icono y temperatura a la derecha con mismo tamaño de fuente); debajo, fecha completa centrada (`Día, DD Mes`); zona superior libre para avisos de estado ("Sin WiFi" si procede).
- **Respuesta continua / auto-repetición de botones:** Pulsación mantenida con retardo inicial (400 ms) y cadencia diferenciada: volumen rápido (120 ms, ~8 pasos/s) y sintonización de emisoras cadenciada (650 ms, ~1.5 emisoras/s). Desacoplado el overlay de volumen para que nunca se superponga al cambiar de emisora. Botón de encendido/standby protegido contra auto-repetición. **Probado y confirmado.**
- **Meteorología (Open-Meteo):** Consulta periódica cada 15 min y forzada al entrar en reposo. Petición HTTP pura por puerto 80 (sin TLS) para Vigo (`lat=42.2328`, `lon=-8.7226`). Retención de datos durante 2 horas en caso de desconexión; si expira, se oculta. **Probado y confirmado.**

## Trabajo futuro / mejoras pendientes

### Puesta a punto pendiente (hardware)
- Ruido/distorsión en graves: fuente aparte 2A+ para el MAX98357A y/o condensadores de bypass (electrolítico 100–470 µF + cerámico 100 nF en VIN/GND). `GAIN→GND` ya probado, mejora parcialmente.
- Verificar exhaustivamente las 7 emisoras de la lista.