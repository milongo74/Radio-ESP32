#include "InputController.h"

#include "../../include/config.h"

void InputController::begin() {
    // 5 botones de navegación (cruceta). OK largo (8s) abre/cierra el portal WiFi de rescate
    m_btns[0] = {PIN_BTN_UP,   Event::VolUp,         Event::None,         0,                  true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, 0, 0, 0, false, false};
    m_btns[1] = {PIN_BTN_DOWN, Event::VolDown,       Event::None,         0,                  true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, 0, 0, 0, false, false};
    m_btns[2] = {PIN_BTN_OK,   Event::EncoderClick,  Event::RescuePortal, BTN_RESCUE_HOLD_MS, false, 0,                          HIGH, 0, 0, 0, false, false};
    m_btns[3] = {PIN_BTN_PREV, Event::PrevStation,   Event::None,         0,                  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, 0, 0, 0, false, false};
    m_btns[4] = {PIN_BTN_NEXT, Event::NextStation,   Event::None,         0,                  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, 0, 0, 0, false, false};

    // 5 botones de presets (GPIO 7, 15-18): pulsación corta = cargar, pulsación larga (>2s) = memorizar
    m_btns[5] = {PIN_PRESET_1, Event::PresetRecall1, Event::PresetSave1,  BTN_LONG_PRESS_MS,  false, 0,                          HIGH, 0, 0, 0, false, false};
    m_btns[6] = {PIN_PRESET_2, Event::PresetRecall2, Event::PresetSave2,  BTN_LONG_PRESS_MS,  false, 0,                          HIGH, 0, 0, 0, false, false};
    m_btns[7] = {PIN_PRESET_3, Event::PresetRecall3, Event::PresetSave3,  BTN_LONG_PRESS_MS,  false, 0,                          HIGH, 0, 0, 0, false, false};
    m_btns[8] = {PIN_PRESET_4, Event::PresetRecall4, Event::PresetSave4,  BTN_LONG_PRESS_MS,  false, 0,                          HIGH, 0, 0, 0, false, false};
    m_btns[9] = {PIN_PRESET_5, Event::PresetRecall5, Event::PresetSave5,  BTN_LONG_PRESS_MS,  false, 0,                          HIGH, 0, 0, 0, false, false};

    for (uint8_t i = 0; i < BTN_COUNT; i++) {
        pinMode(m_btns[i].pin, INPUT_PULLUP);
    }
}

void InputController::update() {
    uint32_t now = millis();

    for (uint8_t i = 0; i < BTN_COUNT; i++) {
        Btn& b = m_btns[i];

        bool r = digitalRead(b.pin);

        if (r != b.stable) {
            if ((now - b.lastChange) >= BTN_DEBOUNCE_MS) {
                b.stable = r;
                b.lastChange = now;

                if (b.stable == LOW) {
                    b.pressTime = now;
                    b.lastRepeatTime = now;
                    b.repeating = false;
                    b.longPressFired = false;
                    if (b.longPressEv == Event::None) {
                        push(b.ev);
                    }
                } else {
                    if (b.longPressEv != Event::None && !b.longPressFired) {
                        push(b.ev);
                    }
                    b.repeating = false;
                    b.longPressFired = false;
                }
            }
        } else {
            b.lastChange = now;

            if (b.stable == LOW) {
                if (b.longPressEv != Event::None) {
                    uint16_t threshold = b.longPressMs ? b.longPressMs : BTN_LONG_PRESS_MS;
                    if (!b.longPressFired && (now - b.pressTime) >= threshold) {
                        b.longPressFired = true;
                        push(b.longPressEv);
                    }
                } else if (b.canRepeat) {
                    if (!b.repeating) {
                        if ((now - b.pressTime) >= BTN_REPEAT_DELAY_MS) {
                            b.repeating = true;
                            b.lastRepeatTime = now;
                            push(b.ev);
                        }
                    } else {
                        // Compensar posibles bloqueos breves de loop() (p. ej. refresco OLED SW I2C)
                        // sin perder cadencia de repetición continua, acotando a 3 pasos por iteración.
                        uint8_t emitted = 0;
                        while ((now - b.lastRepeatTime) >= b.repeatRateMs && emitted < 3) {
                            b.lastRepeatTime += b.repeatRateMs;
                            push(b.ev);
                            emitted++;
                        }
                        if ((now - b.lastRepeatTime) > (uint32_t)b.repeatRateMs * 3) {
                            b.lastRepeatTime = now;
                        }
                    }
                }
            }
        }
    }
}

InputController::Event InputController::poll() {
    if (m_head == m_tail) return Event::None;
    Event ev = m_queue[m_head];
    m_head = (m_head + 1) % QUEUE_SIZE;
    return ev;
}

void InputController::push(Event ev) {
    uint8_t nextIdx = (uint8_t)((m_tail + 1) % QUEUE_SIZE);
    if (nextIdx == m_head) return; // cola llena
    m_queue[m_tail] = ev;
    m_tail = nextIdx;
}
