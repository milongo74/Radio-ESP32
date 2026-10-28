# Plan: Radio ESP32 - Preset Presets Expansion

Implementar 5 botones físicos dedicados para presets de emisoras con funcionalidad de "pulsación corta" (cargar) y "pulsación larga" (memorizar).

## Estado Actual
- ✅ Hardware: Pines definidos en `config.h` (GPIO 38-42, libres de PSRAM Octal).
- ✅ Persistencia (NVS): Array de 5 `uint8_t` en `ConfigStorage` (`Preferences`).
- ✅ Lógica de Input: `InputController` ampliado a 10 botones con detección de pulsación corta vs larga (> 2s).
- ✅ Integración App: Eventos de presets, `savePreset(id)` y `recallPreset(id)` con aviso en pantalla OLED y doble tono de confirmación I2S.
- ✅ Validación: Compilado con PlatformIO.

## Pasos Completados
1.  **Hardware & Configuración:** Asignados pines GPIO 38-42 en `include/config.h` y añadido soporte STL en `hardware/`.
2.  **Persistencia (NVS):** Ampliado `ConfigStorage` para almacenar un array de 5 `uint8_t` (índices de emisoras) usando la librería `Preferences`.
3.  **Lógica de Input:** Modificado `InputController` para soportar 10 botones con detección de pulsación corta (cargar al soltar) vs larga (> 2s, memorizar).
4.  **Integración App:** Actualizado `RadioApp.cpp`, `DisplayManager` y `AudioEngine` con `savePreset(id)`, `recallPreset(id)`, aviso visual y confirmación auditiva.
5.  **Validación & Commit:** Compilación verificada con PlatformIO.
