#pragma once

struct IMU_SCAN{
    float acceleration_x; // m/s²
    float acceleration_y; // m/s²
    float acceleration_z; // m/s²

    float rotation_x; // rad/s
    float rotation_y; // rad/s
    float rotation_z; // rad/s

    double time; // seconds, when the values were measured (same clock as the LiDAR)
};

class IMU{
public:
    virtual ~IMU() = default;
    virtual bool start() = 0;
    // readScan fills the project's own IMU_SCAN, only when the project calls it,
    // so the values never change while the project is reading them.
    virtual bool readScan(IMU_SCAN& scan) = 0;
    virtual void stop() = 0;
};
