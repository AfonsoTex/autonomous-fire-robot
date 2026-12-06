#include "encoders/gpio_encoders.h"
#include "clock/clock.h" // currentTimeSeconds()
#include <lgpio.h>

// Phase A and phase B pins of each motor (hardware/README.md, encoder signals).
constexpr int PIN_A[MOTOR_COUNT] = {22, 27, 5, 24};
constexpr int PIN_B[MOTOR_COUNT] = {23, 4, 6, 25};

// The right motors are mirrored, so going forward they turn the other way and would count down.
// -1 flips them, so every motor counts up going forward. Check on the first test and swap if needed.
constexpr int DIRECTION[MOTOR_COUNT] = {1, -1, 1, -1};

// A and B are two square waves, a quarter step apart.
// Looking at the old levels and the new ones tells which way the wheel moved:
// going forward the pair goes 00 -> 01 -> 11 -> 10 -> 00, going back the other way.
// Index = old state * 4 + new state. +1 forward, -1 back, 0 no move (or a skipped step, which we cannot tell).
constexpr int STEP[16] = {
     0, +1, -1,  0,
    -1,  0,  0, +1,
    +1,  0,  0, -1,
     0, -1, +1,  0,
};

// lgpio calls this function, not a method, so it gets the object back through userdata.
static void onAlert(int count, lgGpioAlert_p alerts, void* userdata) {
    GpioEncoders* encoders = (GpioEncoders*)userdata;
    for (int i = 0; i < count; i++) {
        encoders->pinChanged(alerts[i].report.gpio, alerts[i].report.level);
    }
}

bool GpioEncoders::start() {
    gpioHandle = lgGpiochipOpen(0); // gpiochip0: the Pi 5's GPIO pins, same as the pump
    if (gpioHandle < 0) {
        return false;
    }

    for (int m = 0; m < MOTOR_COUNT; m++) {
        int pins[2] = {PIN_A[m], PIN_B[m]};
        for (int pin : pins) {
            // The encoder only pulls the wire down; the pull-up keeps it at 3.3 V the rest of the time.
            // BOTH_EDGES: warn us when the pin goes up and when it goes down, so no step is missed.
            if (lgGpioClaimAlert(gpioHandle, LG_SET_PULL_UP, LG_BOTH_EDGES, pin, -1) < 0 ||
                lgGpioSetAlertsFunc(gpioHandle, pin, onAlert, this) < 0) {
                stop();
                return false;
            }
        }
        // Read where the wheel is now, so the first change is compared with the real old state.
        lastState[m] = lgGpioRead(gpioHandle, PIN_A[m]) * 2 + lgGpioRead(gpioHandle, PIN_B[m]);
        counts[m] = 0;
    }
    return true;
}

void GpioEncoders::pinChanged(int gpio, int level) {
    for (int m = 0; m < MOTOR_COUNT; m++) {
        int newState = lastState[m];
        if (gpio == PIN_A[m]) {
            newState = level * 2 + (lastState[m] & 1); // A changed, B stays
        } else if (gpio == PIN_B[m]) {
            newState = (lastState[m] & 2) + level;     // B changed, A stays
        } else {
            continue; // this pin is not from motor m
        }
        counts[m] += STEP[lastState[m] * 4 + newState] * DIRECTION[m];
        lastState[m] = newState;
        return;
    }
}

bool GpioEncoders::read(EncoderReading& reading) {
    if (gpioHandle < 0) {
        return false;
    }
    reading.time = currentTimeSeconds();
    for (int m = 0; m < MOTOR_COUNT; m++) {
        reading.counts[m] = counts[m];
    }
    return true;
}

void GpioEncoders::stop() {
    if (gpioHandle < 0) {
        return;
    }
    // Closing the chip frees every pin and stops the warnings.
    lgGpiochipClose(gpioHandle);
    gpioHandle = -1;
}

GpioEncoders::~GpioEncoders() {
    // The program may end without anyone calling stop, so the destructor does it.
    stop();
}
