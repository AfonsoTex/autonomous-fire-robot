#pragma once

#include "lidar/lidar.h"
#include "sl_lidar.h"


class RplidarC1 : public Lidar {
public:
    bool start() override;
    // override: the promise's start, made here (no = 0); already virtual because it comes from the promise
    bool readScan(LidarScan& scan) override;
    void stop() override;
    ~RplidarC1() override;

private:
    // Kept here by start so readScan and stop can use them later.
    sl::IChannel* savedChannel = nullptr;
    sl::ILidarDriver* savedDriver = nullptr;

    double lastTurnFinished = -1; // time the last turn finished; -1 means there is no last turn yet
};
