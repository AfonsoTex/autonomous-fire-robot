// The promise: count how much each wheel turned, so the robot knows how far it moved.
#pragma once

// Motors 1 and 3 are the left side, 2 and 4 the right side (see hardware/README.md).
// In the arrays below, index 0 is motor 1, index 1 is motor 2, and so on.
constexpr int MOTOR_COUNT = 4;

struct EncoderReading {
    double time;              // seconds, from clock/clock.h (same clock as the LiDAR and IMU)
    long counts[MOTOR_COUNT]; // counts since start; grows going forward, shrinks going back
};

class Encoders {
public:
    virtual ~Encoders() = default;                  // virtual so the translator's destructor runs
    virtual bool start() = 0;                       // false if the pins could not be used
    virtual bool read(EncoderReading& reading) = 0; // project gives its own reading, translator fills it
    virtual void stop() = 0;                        // stops counting and frees the pins
};
