// One clock for the whole robot: LiDAR, IMU, encoders and aiming read the time from here,
// so their times can be compared. steady_clock never jumps back when the system time changes.
#pragma once

double currentTimeSeconds(); // seconds since the Raspberry started, as a double
