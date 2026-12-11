#include "InputController.h"

#include "../../include/config.h"

void InputController::begin() {
    uint32_t now = millis();

    // 5 botones de navegación (cruceta):
    // - OK corto: Power / Standby
    // - OK medio (1.5s): Ciclar EQ en modo reproducción
    // - OK largo (8s): Abrir/cerrar portal WiFi de rescate
    m_btns[0] = {PIN_BTN_UP,   Event::VolUp,         Event::None,    0,              Event::None,         0,                  true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[1] = {PIN_BTN_DOWN, Event::VolDown,       Event::None,    0,              Event::None,         0,                  true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[2] = {PIN_BTN_OK,   Event::EncoderClick,  Event::EqCycle, BTN_EQ_HOLD_MS, Event::RescuePortal, BTN_RESCUE_HOLD_MS, false, 0,                          HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[3] = {PIN_BTN_PREV, Event::PrevStation,   Event::None,    0,              Event::None,         0,                  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[4] = {PIN_BTN_NEXT, Event::NextStation,   Event::None,    0,              Event::None,         0,                  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, HIGH, 0, now, 0, 0, false, false, false};

    // 5 botones de presets (GPIO 7, 15-18): pulsación corta = cargar, pulsación larga (>2s) = memorizar
    m_btns[5] = {PIN_PRESET_1, Event::PresetRecall1, Event::None, 0, Event::PresetSave1, BTN_LONG_PRESS_MS, false, 0, HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[6] = {PIN_PRESET_2, Event::PresetRecall2, Event::None, 0, Event::PresetSave2, BTN_LONG_PRESS_MS, false, 0, HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[7] = {PIN_PRESET_3, Event::PresetRecall3, Event::None, 0, Event::PresetSave3, BTN_LONG_PRESS_MS, false, 0, HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[8] = {PIN_PRESET_4, Event::PresetRecall4, Event::None, 0, Event::PresetSave4, BTN_LONG_PRESS_MS, false, 0, HIGH, HIGH, 0, now, 0, 0, false, false, false};
    m_btns[9] = {PIN_PRESET_5, Event::PresetRecall5, Event::None, 0, Event::PresetSave5, BTN_LONG_PRESS_MS, false, 0, HIGH, HIGH, 0, now, 0, 0, false, false, false};

    for (uint8_t i = 0; i < BTN_COUNT; i++) {
        pinMode(m_btns[i].pin, INPUT_PULLUP);
    }
}

void InputController::update() {
    uint32_t now = millis();

    for (uint8_t i = 0; i < BTN_COUNT; i++) {
        Btn& b = m_btns[i];

        bool r = digitalRead(b.pin);

        if (r != b.lastRaw) {
            b.lastRaw = r;
            b.lastChange = now;
            b.confirmSamples = 1;
        } else if (r != b.stable) {
            if (b.confirmSamples < 255) {
                b.confirmSamples++;
            }
            if (b.confirmSamples >= 3 && (now - b.lastChange) >= BTN_DEBOUNCE_MS) {
                b.stable = r;
                b.confirmSamples = 0;

                if (b.stable == LOW) {
                    b.pressTime = now;
                    b.lastRepeatTime = now;
                    b.repeating = false;
                    b.midPressFired = false;
                    b.longPressFired = false;
                    if (b.longPressEv == Event::None && b.midPressEv == Event::None) {
                        push(b.ev);
                    }
                } else {
                    if ((b.longPressEv != Event::None || b.midPressEv != Event::None) &&
                        !b.midPressFired && !b.longPressFired) {
                        push(b.ev);
                    }
                    b.repeating = false;
                    b.midPressFired = false;
                    b.longPressFired = false;
                }
            }
        } else if (b.stable == LOW) {
            if (b.midPressEv != Event::None && !b.midPressFired &&
                (now - b.pressTime) >= b.midPressMs) {
                b.midPressFired = true;
                push(b.midPressEv);
            }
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
