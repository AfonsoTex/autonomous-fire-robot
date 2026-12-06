#pragma once

#include "imu/imu.h"

class MPU6050 : public IMU{
public:
    // Both IMUs share SDA and SCL (same pins) to save pins; only the one whose address matches answers.
    // Both are MPU6050, so both start at 0x68: AD0 on 3.3 V moves the tower one to 0x69.
    // e.g. MPU6050 chassis(0x68); MPU6050 tower(0x69);
    MPU6050(int address);

    bool start() override;
    bool readScan(IMU_SCAN& scan) override;
    void stop() override;
    // Each class has its own destructor name; override links ~MPU6050 to the virtual ~IMU,
    // so deleting an MPU6050 through an IMU runs both.
    ~MPU6050() override;

private:
    int address;

    // In start(), we ask Linux to open the I2C link to this IMU. Linux writes a line
    // "I2C, IMU 0x68" in this program's table and returns that line's number: the handle.
    // So we don't ask to open the link to 0x68 on every read; each read just says "line 3".
    // -1 = the link is not open yet.
    int handle = -1;

    // offset = what the gyro reads with the car stopped (should be 0 but never is).
    // start() measures it once; readScan() subtracts it from every read.
    float offset_x, offset_y, offset_z;

};