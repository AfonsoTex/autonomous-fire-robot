#include "pan-tilt/stabilizer.h"
#include <algorithm> // std::clamp
#include <cmath>     // M_PI

// US_PER_DEGREE: how many µs of pulse turn the servo 1°. 10 is only a guess: measure it on the robot.
constexpr float US_PER_DEGREE = 10.0f;

// aim does not keep a copy: it is a link to main.cpp's AimController.
// C++ only lets a link choose what it points to at the moment it is created, which is after the ':';
// inside the { } it is too late, so aim(aimController) must go here.
Stabilizer::Stabilizer(const AimController& aimController, int homePan, int homeTilt)
    : aim(aimController)
{
    // HomePan and HomeTilt keep a copy of the number (e.g. 1500); a copy can be written at any time, so here is fine.
    HomePan = homePan;
    HomeTilt = homeTilt;
    // The servos start at home, so the pulses start there too.
    panPulse = homePan;
    tiltPulse = homeTilt;
}

void Stabilizer::update(){
    // aim.state just changed to Search: the AimController brought the camera home and it stopped.
    // That is the reference point, so the pulses start again from home (the errors gathered so far are gone).
    if (aim.state == AimController::State::Search && lastState != AimController::State::Search) {
        panPulse = HomePan;
        tiltPulse = HomeTilt;
    }
    lastState = aim.state;

    // Track, Hold and Return: the AimController is moving the servos, so the stabilizer does not touch them.
    // It only corrects in Search and Cooldown, when the camera is at home.
    if (aim.state == AimController::State::Track ||
        aim.state == AimController::State::Hold ||
        aim.state == AimController::State::Return) {
        // While the AimController works, the stabilizer forgets its pulses and its last read,
        // so when it starts again it begins from home and does not count the time it was off.
        panPulse = HomePan;
        tiltPulse = HomeTilt;
        lastTime = -1;
        return;
    }

    // 1. Read how much the IMU turned since the last update.
    IMU_SCAN scan;
    if (!tower.readScan(scan)) {
        return; // no read this time; the next update tries again
    }
    // First read: there is no previous time to compare with, so only keep the time.
    if (lastTime < 0) {
        lastTime = scan.time;
        return;
    }
    // Time that really passed since the last read, e.g. 12.345 - 12.320 = 0.025 s.
    double timePassed = scan.time - lastTime;
    lastTime = scan.time;

    // speed × time = how much the camera turned, e.g. 10 °/s × 0.025 s = 0.25°.
    // The IMU gives rad/s, so × 180/π turns it into °/s.
    // Which IMU axis is pan and which is tilt is still a guess (z = pan, y = tilt): check it on the robot.
    float panTurned = scan.rotation_z * 180.0f / (float)M_PI * timePassed;
    float tiltTurned = scan.rotation_y * 180.0f / (float)M_PI * timePassed;

    // 2. Update where the servo must be: the opposite of what the camera turned.
    // e.g. servo at 1450, the camera turned 0.25°: 1450 - 0.25 × 10 = 1447.5.
    // If the servo goes the wrong way on the robot, change - to +.
    panPulse = panPulse - panTurned * US_PER_DEGREE;
    tiltPulse = tiltPulse - tiltTurned * US_PER_DEGREE;
    // std::clamp keeps the pulse between 1000 and 2000 µs: setServoPulse refuses anything outside.
    panPulse = std::clamp(panPulse, (float)MIN_PULSE_US, (float)MAX_PULSE_US);
    tiltPulse = std::clamp(tiltPulse, (float)MIN_PULSE_US, (float)MAX_PULSE_US);

    // 3. Send the servos there right away. setServoPulse takes whole µs, so 1447.5 becomes 1448.
    setServoPulse(GPIO_PAN, (int)std::lround(panPulse));
    setServoPulse(GPIO_TILT, (int)std::lround(tiltPulse));
}
