#include "motors/motor_logic.h"
#include <cmath> // M_PI, fabs

// Fastest speed of the car at full power, to guess the starting power (measure on the first test).
constexpr double MAX_SPEED = 0.5; // m/s

// How hard the power corrects the speed error.
// FAST: right away, in proportion to the error. SLOW: the error adds up over time, so a small error that
// stays (e.g. a heavier side) slowly gets more power.
constexpr double FAST_CORRECTION = 1.0; // power per m/s of error
constexpr double SLOW_CORRECTION = 2.0; // power per m of error added up

// Stuck wheel: powered, but not turning.
// The L293D gives at most 0.6 A per motor and a stuck motor pulls 1.4 A, so the chip heats and can burn.
// So, first the slow correction raises the power to try to get it moving;
// if it is still stopped after STUCK_SECONDS, the whole side stops (both wheels share the same pins).
constexpr float STUCK_MIN_POWER = 0.3f;  // below this the wheel may just be too weak to move, not stuck
constexpr double STOPPED_SPEED = 0.01;   // m/s; slower than this counts as stopped
constexpr double STUCK_SECONDS = 0.5;

// Motors 1 and 3 are on the left, 2 and 4 on the right.
constexpr Side SIDE_OF[MOTOR_COUNT] = {LEFT, RIGHT, LEFT, RIGHT};

MotorLogic::MotorLogic(L293d& driver, Encoders& encoders) : driver(driver), encoders(encoders) {}

void MotorLogic::setSpeed(Side side, double metresPerSecond) {
    // Asking for 0 is how the navigation says "I saw it was stuck": the side is allowed to move again.
    if (metresPerSecond == 0) {
        stuck[side] = false;
    }
    // A new direction starts the slow correction from zero, so old error does not push the wrong way.
    if (metresPerSecond * targetSpeed[side] <= 0) {
        speedErrorSum[side] = 0;
    }
    targetSpeed[side] = metresPerSecond;
}

void MotorLogic::update() {
    EncoderReading reading;
    if (!encoders.read(reading)) {
        // Without encoders we cannot see a stuck wheel, so we do not risk powering the motors.
        driver.setPower(LEFT, 0);
        driver.setPower(RIGHT, 0);
        return;
    }
    // First call: no old reading to compare with, so only keep this one.
    if (!hasLastReading) {
        lastReading = reading;
        hasLastReading = true;
        return;
    }

    double seconds = reading.time - lastReading.time;
    if (seconds <= 0) {
        return;
    }

    // Counts that changed / counts per turn = turns; turns * wheel perimeter = metres; / time = m/s.
    for (int m = 0; m < MOTOR_COUNT; m++) {
        double turns = (reading.counts[m] - lastReading.counts[m]) / COUNTS_PER_WHEEL_TURN;
        wheelSpeed[m] = turns * M_PI * WHEEL_DIAMETER / seconds;
    }
    lastReading = reading;

    for (int s = 0; s < 2; s++) {
        Side side = (Side)s;

        if (stuck[side] || targetSpeed[side] == 0) {
            power[side] = 0;
            driver.setPower(side, 0);
            continue;
        }

        // Starting guess (e.g. half of MAX_SPEED = half power), then the two corrections.
        double error = targetSpeed[side] - measuredSpeed(side);
        speedErrorSum[side] += error * seconds;
        double newPower = targetSpeed[side] / MAX_SPEED + FAST_CORRECTION * error + SLOW_CORRECTION * speedErrorSum[side];
        if (newPower > 1) newPower = 1;
        if (newPower < -1) newPower = -1;
        power[side] = (float)newPower;
        driver.setPower(side, power[side]);
    }

    // Look for a stuck wheel: its side has power, but the wheel is not turning.
    double now = reading.time;
    for (int m = 0; m < MOTOR_COUNT; m++) {
        Side side = SIDE_OF[m];
        bool powered = fabs(power[side]) >= STUCK_MIN_POWER;
        bool stopped = fabs(wheelSpeed[m]) < STOPPED_SPEED;

        if (!powered || !stopped) {
            stoppedSince[m] = -1; // turning, or not pushed hard enough to tell
            continue;
        }
        if (stoppedSince[m] < 0) {
            stoppedSince[m] = now; // it just stopped: start counting
        }
        if (now - stoppedSince[m] >= STUCK_SECONDS) {
            // Still stopped after the power went up: stop the side before the L293D burns.
            stuck[side] = true;
            power[side] = 0;
            speedErrorSum[side] = 0;
            driver.setPower(side, 0);
            stoppedSince[m] = -1;
        }
    }
}

bool MotorLogic::isStuck(Side side) const {
    return stuck[side];
}

double MotorLogic::measuredSpeed(Side side) const {
    // Each side has two wheels; motors 1 and 3 on the left, 2 and 4 on the right.
    if (side == LEFT) {
        return (wheelSpeed[0] + wheelSpeed[2]) / 2;
    }
    return (wheelSpeed[1] + wheelSpeed[3]) / 2;
}
