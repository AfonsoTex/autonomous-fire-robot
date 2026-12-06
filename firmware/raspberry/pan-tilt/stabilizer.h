#pragma once

#include "pan-tilt/servos.h"
#include "aiming/aim_controller.h"
#include "imu/mpu6050.h"

class Stabilizer{
public:
    // main.cpp creates the AimController and hands it here once: Stabilizer stabilizer(aim);
    // The constructor keeps a reference to it, so every function can check aim.state when it needs to.
    Stabilizer(const AimController& aimController, int homePan, int homeTilt);

    // start turns on the tower IMU, but needs no reference to it:
    // tower was created inside this same class, so start already knows where it is (just tower.start();).
    bool start();  // start prepares the tower IMU; false if it fails (the camera must stand still, for the offset)
    // update runs every ~20 ms and does everything in one go:
    // 1. reads how much the IMU turned since the last update (speed × time passed),
    // 2. updates where the servo must be (panPulse, tiltPulse): the opposite of what the camera turned,
    // 3. sends the servo there right away.
    // 4. the pulses go back to home when the AimController brings the camera home (aim.state changes to Search).
    void update(); // update makes one correction: checks if the AimController is aiming, reads the IMU, corrects the servos
    void stop();   // stop turns the tower IMU off at the end

private:
    // const AimController& aim: a reference (&) to main.cpp's AimController, not a copy,
    // so it always shows its current state; const = the stabilizer only reads it, never changes it.
    const AimController& aim;

    int HomePan;
    int HomeTilt;

    // panPulse and tiltPulse: where the servo is now. Each update starts from here, not from home.
    // e.g. home 1500, the car tilts 5° and stays tilted:
    //   update 1: the camera turned 5°, so 1500 - 50 = 1450; the servo goes there and the camera is straight.
    //   update 2: the IMU says 0 (the camera is already straight), so 1450 - 0 = 1450; the servo stays.
    //   Starting from home it would be 1500 - 0 = 1500: the servo would go back and the camera would tilt again.
    // float, not int: one update can move less than 1 µs (e.g. 0.3), and an int would lose it.
    float panPulse = 0;
    float tiltPulse = 0;

    // lastState: aim.state in the previous update, to catch the moment it changes to Search.
    // e.g. last update Cooldown, now Search: the camera just got home and stopped, so the pulses go back to home.
    AimController::State lastState = AimController::State::Cooldown;

    // lastTime: scan.time of the previous IMU read, in seconds; -1 = no read yet.
    // e.g. previous 12.320 s, now 12.345 s: 0.025 s passed, at 10 °/s the camera turned 0.25°.
    // Why lastTime and not a fixed 0.02 s: we ask the Pi to call update() every 20 ms,
    // but it is also running the camera and the LiDAR, so sometimes it comes back at 21 or 25 ms.
    // scan.time says when update() really read the IMU, not when we asked for it.
    double lastTime = -1;

    MPU6050 tower{0x68};
    //In main you would write MPU6050 tower(0x68); inside a class the ( ) becomes { }, same meaning.
    // tower: the IMU that turns with the camera, no AD0 wire, so 0x68.
};


bool check_if_aiming(const AimController &aim);
//nao queremos que o stabilizer vá contra
//o sistema que mete a camara e mangueira apontados para o fogo