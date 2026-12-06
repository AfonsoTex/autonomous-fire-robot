// Small program to test the IMU, encoders and motors one at a time, without the camera.
//   ./hardware_test imu        prints the chassis IMU 10 times per second (keep the car still for the first second)
//   ./hardware_test encoders   prints the 4 counts; turn the wheels by hand
//   ./hardware_test motors     wheels in the air: 2 s forward at 0.2 m/s, 2 s back, stop; hold a wheel to test "stuck"
#include "clock/clock.h"
#include "encoders/gpio_encoders.h"
#include "imu/mpu6050.h"
#include "motors/motor_logic.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main(int argc, char** argv) {
    if (argc < 2) {
        printf("use: %s imu | encoders | motors\n", argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "imu") == 0) {
        MPU6050 imu(0x68); // chassis IMU
        if (!imu.start()) { printf("IMU did not answer at 0x68\n"); return 1; }
        for (int i = 0; i < 100; i++) {
            IMU_SCAN r;
            if (imu.readScan(r)) {
                printf("t=%.2f  accel %6.2f %6.2f %6.2f m/s2   gyro %6.3f %6.3f %6.3f rad/s\n",
                       r.time, r.acceleration_x, r.acceleration_y, r.acceleration_z,
                       r.rotation_x, r.rotation_y, r.rotation_z);
            }
            sleepMs(100);
        }
        return 0;
    }

    if (strcmp(argv[1], "encoders") == 0) {
        GpioEncoders encoders;
        if (!encoders.start()) { printf("could not open the encoder pins\n"); return 1; }
        for (int i = 0; i < 200; i++) {
            EncoderReading r;
            encoders.read(r);
            printf("t=%.2f  m1 %7ld  m2 %7ld  m3 %7ld  m4 %7ld\n", r.time, r.counts[0], r.counts[1], r.counts[2], r.counts[3]);
            sleepMs(100);
        }
        return 0;
    }

    if (strcmp(argv[1], "motors") == 0) {
        GpioEncoders encoders;
        L293d driver;
        if (!encoders.start() || !driver.start()) { printf("could not open the pins\n"); return 1; }
        MotorLogic motors(driver, encoders);

        double speeds[3] = {0.2, -0.2, 0};
        for (double speed : speeds) {
            motors.setSpeed(LEFT, speed);
            motors.setSpeed(RIGHT, speed);
            double end = currentTimeSeconds() + 2;
            int i = 0;
            while (currentTimeSeconds() < end) {
                motors.update();
                if (i % 10 == 0) {
                    const char* leftState = "";
                    if (motors.isStuck(LEFT)) {
                        leftState = " STUCK";
                    }
                    const char* rightState = "";
                    if (motors.isStuck(RIGHT)) {
                        rightState = " STUCK";
                    }
                    printf("want %5.2f  left %5.2f%s  right %5.2f%s\n", speed,
                           motors.measuredSpeed(LEFT), leftState, motors.measuredSpeed(RIGHT), rightState);
                }
                i++;
                sleepMs(20); // 50 updates per second
            }
        }
        return 0;
    }

    printf("unknown test: %s\n", argv[1]);
    return 1;
}
