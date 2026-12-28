#pragma once

#include <Arduino.h>

#include "../../include/config.h"

class InputController {
public:
    enum class Event {
        None,
        VolUp,
        VolDown,
        EncoderClick,
        PrevStation,
        NextStation,
        PresetRecall1,
        PresetRecall2,
        PresetRecall3,
        PresetRecall4,
        PresetRecall5,
        PresetSave1,
        PresetSave2,
        PresetSave3,
        PresetSave4,
        PresetSave5,
        RescuePortal,
    };

    void begin();
    void update();
    Event poll();

private:
    static const uint8_t QUEUE_SIZE = 8;
    static const uint8_t BTN_COUNT = 10;

    struct Btn {
        uint8_t  pin;
        Event    ev;
        Event    longPressEv;
        uint16_t longPressMs;
        bool     canRepeat;
        uint16_t repeatDelayMs;
        uint16_t repeatRateMs;
        uint16_t debounceMs;
        uint16_t cooldownMs;
        bool     stable;
        bool     lastRaw;
        uint8_t  confirmSamples;
        uint32_t lastChange;
        uint32_t pressTime;
        uint32_t lastRepeatTime;
        uint32_t lastEventTime;
        bool     hasFired;
        bool     repeating;
        bool     longPressFired;
    };

    Event m_queue[QUEUE_SIZE];
    uint8_t m_head = 0;
    uint8_t m_tail = 0;

    Btn m_btns[BTN_COUNT];

    void push(Event ev);
};
