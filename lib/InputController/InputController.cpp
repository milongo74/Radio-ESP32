#include "InputController.h"

#include "../../include/config.h"

void InputController::begin() {
    m_btns[0] = {PIN_BTN_UP,   Event::VolUp,        true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, 0, 0, 0, false};
    m_btns[1] = {PIN_BTN_DOWN, Event::VolDown,      true,  BTN_REPEAT_RATE_VOL_MS,     HIGH, 0, 0, 0, false};
    m_btns[2] = {PIN_BTN_OK,   Event::EncoderClick, false, 0,                          HIGH, 0, 0, 0, false};
    m_btns[3] = {PIN_BTN_PREV, Event::PrevStation,  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, 0, 0, 0, false};
    m_btns[4] = {PIN_BTN_NEXT, Event::NextStation,  true,  BTN_REPEAT_RATE_STATION_MS, HIGH, 0, 0, 0, false};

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
                    push(b.ev);
                } else {
                    b.repeating = false;
                }
            }
        } else {
            b.lastChange = now;

            if (b.stable == LOW && b.canRepeat) {
                if (!b.repeating) {
                    if ((now - b.pressTime) >= BTN_REPEAT_DELAY_MS) {
                        b.repeating = true;
                        b.lastRepeatTime = now;
                        push(b.ev);
                    }
                } else {
                    if ((now - b.lastRepeatTime) >= b.repeatRateMs) {
                        b.lastRepeatTime = now;
                        push(b.ev);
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