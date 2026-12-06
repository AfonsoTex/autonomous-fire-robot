// Motor logic: turns the speed the navigation asks for into power for the L293D,
// using the encoders to check the wheels really turn at that speed.
#pragma once

#include "encoders/encoders.h"
#include "motors/l293d.h"

// Wheel and encoder numbers, used to turn counts into metres.
constexpr double WHEEL_DIAMETER = 0.065;        // metres; measure the real tyre
constexpr double COUNTS_PER_WHEEL_TURN = 2340;  // Yahboom TT 1:45 with 13-line encoder, counting all 4 edges

class MotorLogic {
public:
    MotorLogic(L293d& driver, Encoders& encoders);

    void setSpeed(Side side, double metresPerSecond); // what the navigation wants
    void update();                       // call often (e.g. 50 times per second): measures and corrects the power
    bool isStuck(Side side) const;       // true after a stuck wheel made this side stop
    double measuredSpeed(Side side) const; // m/s, average of the two wheels of this side

private:
    L293d& driver;
    Encoders& encoders;

    double targetSpeed[2] = {0, 0};
    float power[2] = {0, 0};
    double speedErrorSum[2] = {0, 0}; // the error added over time, for the slow correction
    bool stuck[2] = {false, false};
    double stoppedSince[MOTOR_COUNT] = {-1, -1, -1, -1}; // when each wheel stopped turning while powered; -1 = it is turning

    EncoderReading lastReading = {};
    bool hasLastReading = false;
    double wheelSpeed[MOTOR_COUNT] = {0, 0, 0, 0}; // m/s of each wheel
};
