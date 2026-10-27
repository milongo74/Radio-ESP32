#pragma once

#include <Arduino.h>

#include "config.h"

class InputController {
public:
    enum class Event {
        None,
        VolUp,
        VolDown,
        EncoderClick,
        PrevStation,
        NextStation,
    };

    void begin();
    void update();
    Event poll();

private:
    static const uint8_t QUEUE_SIZE = 8;
    static const uint8_t BTN_COUNT = 5;

    struct Btn {
        uint8_t  pin;
        Event    ev;
        bool     canRepeat;
        uint16_t repeatRateMs;
        bool     stable;
        uint32_t lastChange;
        uint32_t pressTime;
        uint32_t lastRepeatTime;
        bool     repeating;
    };

    Event m_queue[QUEUE_SIZE];
    uint8_t m_head = 0;
    uint8_t m_tail = 0;

    Btn m_btns[BTN_COUNT];

    void push(Event ev);
};