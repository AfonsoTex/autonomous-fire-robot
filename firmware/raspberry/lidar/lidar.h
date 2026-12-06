// The promise: what any LiDAR must give the rest of the program.
#pragma once

#include <vector>

struct LidarPoint {
    float angle;     // radians; 0 = front of the car, increases to the right (our choice, the translator converts)
    float distance;  // meters (our choice, the translator converts)
};

struct LidarScan {
    double startTime;               // seconds, when the first point was measured (same clock as the encoders and IMU)
    double endTime;                 // seconds, when the last point was measured
    std::vector<LidarPoint> points; // one full turn, in the order they were measured
};

class Lidar {
public:
    virtual ~Lidar() = default;   // runs by itself when the program ends; virtual so the translator's destructor runs
    virtual bool start() = 0;     // each lidar turns on differently (C1: A5 20); bool so the project knows if it failed
    virtual bool readScan(LidarScan& scan) = 0; // project gives its own turn, translator fills it; project decides when it's overwritten
    virtual void stop() = 0;      // each lidar turns off differently (C1: A5 25); void: nothing to do if it fails
};
