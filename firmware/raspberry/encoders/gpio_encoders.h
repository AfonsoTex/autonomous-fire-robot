// Translator: counts the encoder pulses with the Pi's own GPIO pins (lgpio).
// Later, a PIO translator can replace it behind the same promise (see hardware decisions).
#pragma once

#include "encoders/encoders.h"
#include <atomic>

class GpioEncoders : public Encoders {
public:
    bool start() override;
    bool read(EncoderReading& reading) override;
    void stop() override;
    ~GpioEncoders() override;

    // Called by lgpio every time pins change; public only because lgpio needs to reach it.
    void pinChanged(int gpio, int level);

private:
    int gpioHandle = -1; // -1 means the pins are not open

    // lgpio calls pinChanged from its own thread while read runs in ours.
    // atomic makes sure a count is never read half written.
    std::atomic<long> counts[MOTOR_COUNT] = {};
    int lastState[MOTOR_COUNT] = {}; // last A and B levels of each motor, as A*2 + B
};
