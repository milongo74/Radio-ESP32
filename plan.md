# Plan: Radio ESP32 - Preset Presets Expansion

Implementar 5 botones físicos dedicados para presets de emisoras con funcionalidad de "pulsación corta" (cargar) y "pulsación larga" (memorizar).

## Pasos

1.  **Hardware & Configuración:**
    *   Identificar 5 pines GPIO libres en el ESP32.
    *   Actualizar `include/config.h` para definir los nuevos pines `PIN_PRESET_1` a `PIN_PRESET_5`.

2.  **Persistencia (NVS):**
    *   Ampliar `ConfigStorage` para almacenar un array de 5 `uint8_t` (índices de emisoras) usando la librería `Preferences`.

3.  **Lógica de Input:**
    *   Modificar `InputController` para:
        *   Soportar hasta 10 botones (5 actuales + 5 nuevos).
        *   Detectar el tiempo de presión:
            *   < 1s = Evento `PresetRecall(id)`
            *   > 2s = Evento `PresetSave(id)`

4.  **Integración App:**
    *   Actualizar `RadioApp.cpp` para procesar los nuevos eventos `PresetRecall` y `PresetSave`.
    *   Implementar `savePreset(id)` y `recallPreset(id)`.

5.  **Validación & Commit:**
    *   Verificar compilación con PlatformIO.
    *   Commit & Push.
