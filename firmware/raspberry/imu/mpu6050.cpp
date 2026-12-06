#include "imu/mpu6050.h"
#include "clock/clock.h" // currentTimeSeconds
#include <cmath>   // M_PI
#include <cstdint> // int16_t, uint8_t
#include <lgpio.h>

// Register numbers from the MPU6050 register map.
constexpr int REG_WHO_AM_I = 0x75; // WHO_AM_I holds the chip's ID: always 0x68 on an MPU6050 (even the tower one)
constexpr int REG_PWR_MGMT_1 = 0x6B; // PWR_MGMT_1 decides if the chip sleeps and which clock it uses
constexpr int CONFIG = 0x1A; // CONFIG decides if the chip gives each measurement alone or the average of the last milliseconds (0x03 = ~5 ms)
constexpr int GYRO_CONFIG = 0x1B; // GYRO_CONFIG decides how many °/s the number 32767 means
// 0x00 = up to ±250 °/s (1 °/s = 131), 0x18 = up to ±2000 °/s (1 °/s = 16.4)
// The chip always has the same 32767 numbers for one direction.
// ±250 °/s: they are spread over 0-250, so from one number to the next the rotation changes 250 / 32767 ≈ 0.008 °/s.
// ±2000 °/s: they are spread over 0-2000, so it changes 2000 / 32767 ≈ 0.06 °/s; smaller changes are lost.

// Each axis uses 2 registers because the measurement has 16 bits and each register holds only 8.
constexpr int Register_Measure_X_rotation_HIGH = 0x43;
constexpr int Register_Measure_X_rotation_LOW = 0x44;
constexpr int Register_Measure_Y_rotation_HIGH = 0x45;
constexpr int Register_Measure_Y_rotation_LOW = 0x46;
constexpr int Register_Measure_Z_rotation_HIGH = 0x47;
constexpr int Register_Measure_Z_rotation_LOW = 0x48;

constexpr int ACCEL_CONFIG = 0x1C; // ACCEL_CONFIG decides how many g the number 32767 means (0x00 = up to ±2 g, 1 g = 16384)
// ACCEL_X_HIGH is where the readScan block starts: 14 registers in a row, from 0x3B to 0x48:
// accel X, Y, Z (0x3B-0x40), temperature (0x41-0x42, not used), rotation X, Y, Z (0x43-0x48).
constexpr int ACCEL_X_HIGH = 0x3B;

constexpr float GYRO_PER_DEG_S = 131.0f;   // at ±250 °/s, 1 °/s arrives as 131
constexpr float ACCEL_PER_G = 16384.0f;    // at ±2 g, 1 g arrives as 16384
constexpr float GRAVITY = 9.80665f;        // 1 g in m/s²
constexpr int OFFSET_SAMPLES = 500;        // OFFSET_SAMPLES = how many times start() reads the rotation to average the offset

// joinBytes joins the high and the low register of one measurement into one number.
// high and low are uint8_t (0 to 255, no sign): each byte alone has no sign, only the full number does.
// high << 8 moves the high byte 8 places to the left (bits 8-15); bits 0-7 become 0.
// | low puts the low byte in bits 0-7; the high byte stays, because OR with 0 changes nothing.
// (int16_t) reads the 16 bits with sign: if the leftmost bit is 1, the number is negative (turning the other way).
static int16_t joinBytes(uint8_t high, uint8_t low) {
    return (int16_t)((high << 8) | low);
}

// The chip does not give the rotation in rad/s, it gives a number; gyroToRadS turns it into rad/s.
// e.g. the chip gives 1310:
//   1310 / 131 = 10 °/s
//   131 comes from the ±250 °/s range: 32767 numbers for 250 °/s, so 32767 / 250 = 131 numbers for each 1 °/s
//   10 × π/180 = 0.17 rad/s (degrees to radians)
// rad/s because it is what imu.h promises.
static float gyroToRadS(int16_t raw) {
    return raw / GYRO_PER_DEG_S * (float)M_PI / 180.0f;
}

MPU6050::MPU6050(int address){
    // this->address is the class's variable; address alone is the number that came in.
    this->address = address;
}

bool MPU6050::start(){
    // Inside the Pi there are several I2C controllers, each wired to its own pins.
    // Pins 3 and 5 (GPIO2/GPIO3) are wired to controller number 1, so we pass 1.
    // Other pins could use another controller (e.g. pins 27/28 use controller 0).
    // address = which IMU, 0 = no options.
    // lgI2cOpen returns the handle, or a negative number if it failed.
    handle = lgI2cOpen(1, address, 0);
    if (handle < 0) {
        return false;
    }

    // lgI2cOpen does not talk to the IMU, so it works even if the IMU is unplugged.
    // Reading WHO_AM_I is the first real talk with the IMU.
    // id != 0x68 catches both errors: a negative id (no answer) and a wrong id (not an MPU6050).
    int id = lgI2cReadByteData(handle, REG_WHO_AM_I);
    if (id != 0x68) {
        lgI2cClose(handle); // lgI2cClose frees the line in Linux's table
        handle = -1;
        return false;
    }

    // The chip starts asleep and measures nothing.
    // The datasheet says: write 0x01 in PWR_MGMT_1 to wake it up and use the gyro X clock (the most stable).
    int value_to_wake_up = 0x01;
    int result = lgI2cWriteByteData(handle, REG_PWR_MGMT_1, value_to_wake_up);
    if (result < 0) {
        lgI2cClose(handle);
        handle = -1;
        return false;
    }
    lguSleep(0.1); // lguSleep waits 0.1 s so the measurements settle after waking up, as the datasheet says

    // The motor shaking must not reach the measurements: the average of the last ~5 ms cancels it.
    // Still needs to be checked, and adjusted if needed, by seeing if the motor shaking reaches the rotation measurements.
    int value_to_measure_average_of_last_5ms = 0x03;
    result = lgI2cWriteByteData(handle, CONFIG, value_to_measure_average_of_last_5ms);
    if(result < 0){
        lgI2cClose(handle);
        handle = -1;
        return false;
    }

    // The car never turns more than 250 °/s, so we trade the higher range for more precision:
    // up to ±250 °/s, 1 °/s = 131 (instead of 16.4 at ±2000 °/s).
    int value_to_measure_up_to_250_but_more_precision = 0x00;
    result = lgI2cWriteByteData(handle, GYRO_CONFIG, value_to_measure_up_to_250_but_more_precision);
    if(result < 0){
        lgI2cClose(handle);
        handle = -1;
        return false;
    }

    // ACCEL_CONFIG (0x1C): writing 0x00 gives up to ±2 g, the most precise range (1 g = 16384).
    // The car never accelerates more than 2 g, so the same trade as the gyro.
    int value_to_measure_up_to_2g_but_more_precision = 0x00;
    result = lgI2cWriteByteData(handle, ACCEL_CONFIG, value_to_measure_up_to_2g_but_more_precision);
    if(result < 0){
        lgI2cClose(handle);
        handle = -1;
        return false;
    }

    // Offset: standing still, the gyro should give 0 but never does; that error would go into every read.
    // One read is not enough (each one has noise), so we read OFFSET_SAMPLES times and keep the average.
    // The car must stand still here: start() is the only moment we are sure of that.
    float sum_x = 0, sum_y = 0, sum_z = 0;
    for (int i = 0; i < OFFSET_SAMPLES; i++) {
        // The 6 rotation registers must be read at the same time: the chip measures 1000 times per second,
        // so reading them one by one, a new measurement can arrive halfway and mix the high byte of one
        // measurement with the low byte of another. lgI2cReadI2CBlockData reads them all in one go,
        // and the chip does not change them until it finishes.
        // It starts at reg 0x43 and reads 6 registers in a row into buf, in the same order:
        // buf[0] = X high, buf[1] = X low, buf[2] = Y high, buf[3] = Y low, buf[4] = Z high, buf[5] = Z low.
        char buf[6];
        if (lgI2cReadI2CBlockData(handle, Register_Measure_X_rotation_HIGH, buf, 6) != 6) {
            lgI2cClose(handle);
            handle = -1;
            return false;
        }
        sum_x += gyroToRadS(joinBytes(buf[0], buf[1]));
        sum_y += gyroToRadS(joinBytes(buf[2], buf[3]));
        sum_z += gyroToRadS(joinBytes(buf[4], buf[5]));
        lguSleep(0.002); // lguSleep waits 2 ms so each read gets a new measurement
    }
    offset_x = sum_x / OFFSET_SAMPLES;
    offset_y = sum_y / OFFSET_SAMPLES;
    offset_z = sum_z / OFFSET_SAMPLES;

    return true;
}

bool MPU6050::readScan(IMU_SCAN& scan){
    if (handle < 0) {
        return false; // start() did not open the IMU
    }

    // All 14 registers in one go, so acceleration and rotation are from the same instant (same reason as above).
    // buf[0..5] = accel X, Y, Z (high, low), buf[6..7] = temperature (not used), buf[8..13] = rotation X, Y, Z.
    char buf[14];
    if (lgI2cReadI2CBlockData(handle, ACCEL_X_HIGH, buf, 14) != 14) {
        return false;
    }
    // currentTimeSeconds is the robot's one clock, the same the LiDAR uses, so SLAM can match them.
    scan.time = currentTimeSeconds();

    // The chip does not give m/s², it gives a number; / ACCEL_PER_G * GRAVITY turns it into m/s² (what imu.h promises).
    // e.g. standing still, the vertical axis gives 16384:
    //   / ACCEL_PER_G: 16384 / 16384 = 1 g
    //     (16384 comes from the ±2 g range: 32767 numbers for 2 g, so 32767 / 2 = 16384 numbers for each 1 g)
    //   * GRAVITY: 1 g × 9.80665 = 9.81 m/s²
    scan.acceleration_x = joinBytes(buf[0], buf[1]) / ACCEL_PER_G * GRAVITY;
    scan.acceleration_y = joinBytes(buf[2], buf[3]) / ACCEL_PER_G * GRAVITY;
    scan.acceleration_z = joinBytes(buf[4], buf[5]) / ACCEL_PER_G * GRAVITY;

    // The offset measured in start() is taken away, so standing still gives 0.
    scan.rotation_x = gyroToRadS(joinBytes(buf[8], buf[9])) - offset_x;
    scan.rotation_y = gyroToRadS(joinBytes(buf[10], buf[11])) - offset_y;
    scan.rotation_z = gyroToRadS(joinBytes(buf[12], buf[13])) - offset_z;

    // These are the chip's own axes. Which one is the car's front, right and down depends on how
    // the IMU is fixed: still to be checked on the built car (standing still, the down axis gives ~9.8).
    return true;
}

void MPU6050::stop(){
    // If start() failed or stop() already ran, there is nothing open to close.
    if (handle < 0) {
        return;
    }
    lgI2cClose(handle);
    handle = -1;
}

MPU6050::~MPU6050(){
    // The program may end without anyone calling stop(); the link must be closed anyway.
    stop();
}
