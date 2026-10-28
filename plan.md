# Plan: Radio ESP32 - Preset Presets Expansion

Implementar 5 botones físicos dedicados para presets de emisoras con funcionalidad de "pulsación corta" (cargar) y "pulsación larga" (memorizar).

## Estado Actual
- ✅ Hardware: Pines definidos en `config.h` (GPIO 35-39).
- 🔄 Próximo paso: Ampliar `ConfigStorage` para persistencia de presets (NVS).

## Pasos Completados
1.  **Hardware & Configuración:** Identificados pines 35-39. Configuración actualizada en `include/config.h`.

## Pasos Pendientes
2.  **Persistencia (NVS):**
    *   Ampliar `ConfigStorage` para almacenar un array de 5 `uint8_t` (índices de emisoras) usando la librería `Preferences`.

3.  **Lógica de Input:**
    *   Modificar `InputController` para soportar hasta 10 botones.
    *   Implementar lógica de "pulsación corta" vs "larga" (> 2s).

4.  **Integración App:**
    *   Actualizar `RadioApp.cpp` para procesar eventos de Presets.
    *   Implementar `savePreset(id)` y `recallPreset(id)`.

5.  **Validación & Commit:**
    *   Verificar compilación con PlatformIO.

