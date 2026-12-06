#include "lidar/rplidar_c1.h"
#include "clock/clock.h" // currentTimeSeconds()
#include <chrono>     // milliseconds
#include <cmath>      // M_PI
#include <thread>     // sleep_for
#include "sl_lidar.h" // Slamtec library
//so that we can talk with the lidar without having to write the code

bool RplidarC1::start() {
    // sl::Result<T> stores a status code in err and a value of type T in value.
    // Here, T is sl::IChannel*, a pointer to the communication channel.
    // createSerialPortChannel returns an sl::Result<sl::IChannel*>.
    // The C1 communicates at 460800 bits per second.
    sl::Result<sl::IChannel*> channelResult =
        sl::createSerialPortChannel("/dev/ttyAMA0", 460800); // pins 8 and 10 (see README, LiDAR port)

    // SL_IS_FAIL checks whether the status code indicates a failure.
    if (SL_IS_FAIL(channelResult.err)) {
        return false;
    }

    // After a successful result, get the channel pointer for connect(channel).
    sl::IChannel* channel = channelResult.value;

    // The channel only carries bytes. The driver knows which bytes to send
    // to the C1 and how to turn the reply into angles and distances.
    // Therefore, we create the driver object provided by the library.
    sl::Result<sl::ILidarDriver*> driverResult = sl::createLidarDriver();

    if (SL_IS_FAIL(driverResult.err)) {
        // start is going to end. When it ends, the variable channel disappears
        // and nobody knows where that object is in memory. It stays there forgotten,
        // taking up space forever, and each time start fails there is one more.
        delete channel;
        // start ends here because it failed, therefore it returns false
        return false;
    }

    sl::ILidarDriver* driver = driverResult.value;

    sl_result connectResult = driver->connect(channel); // connects the driver to the C1 through channel
    // connect can fail, so we delete what we created so it is not left adrift in memory.

    if (SL_IS_FAIL(connectResult)) {
        // start is going to end. When it ends, the variables channel and driver disappear
        // and nobody knows where those objects are in memory. They stay there forgotten,
        // taking up space forever, and each time start fails there are more.
        // The driver goes first because it is the one using channel.
        delete driver;
        delete channel;
        // start ends here because it failed, therefore it returns false
        return false;
    }
    // First value: true measures even before the motor is stable (tests only), false waits for it.
    // Second value: true uses the C1's recommended measuring mode, false an older, worse one.


    sl_result scanResult = driver->startScan(false, true); // starts the motor and the measuring

    // startScan can also fail; same cleanup as connect.
    if (SL_IS_FAIL(scanResult)) {
        delete driver;
        delete channel;
        return false;
    }

    // Everything worked: keep both in the class so readScan and stop can use them.
    savedChannel = channel;
    savedDriver = driver;
    return true;
}

bool RplidarC1::readScan(LidarScan& scan) {
    // savedDriver only gets a value when start works.
    // If start failed or never ran, it is nullptr, and calling grabScanDataHq on it would crash the program.
    // So there is no turn to read, and readScan returns false.
    if (savedDriver == nullptr) {
        return false;
    }

    // sl_lidar_response_measurement_node_hq_t: Slamtec's type for one point measured by the LiDAR.
    // Each one holds the angle, the distance, the quality and a flag saying if it is the first point of the turn.
    // The C1 measures about 5000 points per second at 10 turns per second, so one turn has about 500 points.
    // 8192 is the size Slamtec uses in its example: room to spare for one full turn.
    // count starts as the size of the list; grabScanDataHq changes it to how many points came.
    sl_lidar_response_measurement_node_hq_t nodes[8192];
    size_t count = 8192;

    sl_result grabResult = savedDriver->grabScanDataHq(nodes, count); // reads one full turn

    // Fails if no full turn arrives within 2 s (cable loose, motor stopped); then nodes has no valid points.
    // Nothing to delete: driver and channel stay saved for the next turn.
    if (SL_IS_FAIL(grabResult)) {
        lastTurnFinished = -1; // the next turn does not start where the last good one finished, so it is only a new reference
        return false;
    }

    // currentTimeSeconds() comes from clock/clock.h: seconds since the Raspberry started (e.g. 10.2).
    double now = currentTimeSeconds(); // this turn just finished

    // First turn: there is no last turn yet, so only keep the reference and give no points.
    if (lastTurnFinished < 0) {
        lastTurnFinished = now;
        return false;
    }

    scan.startTime = lastTurnFinished; // this turn started when the last one finished
    scan.endTime = now;                // this turn finished now
    lastTurnFinished = now;            // keep it: the next turn starts here
    // We know when a turn finishes: grabScanDataHq only returns at that moment, so we read the clock right after it.
    // We cannot know when it started: the Slamtec library sees the first point of each turn, but does not save the time it arrived.
    // So we say each turn starts when the last one finished.

    savedDriver->ascendScanData(nodes, count); // sorts the points by angle

    scan.points.clear(); // the project reuses the same scan, so empty the previous turn first

    for (size_t i = 0; i < count; i++) {
        // dist_mm_q2: millimetres x 4. 0 means the laser did not come back, so skip this point.
        if (nodes[i].dist_mm_q2 == 0) {
            continue;
        }

        LidarPoint point;

        // angle_z_q14: 16384 = 90°. Dividing by 16384 gives how many quarter turns, and each quarter turn has 90°.
        float degrees = nodes[i].angle_z_q14 * 90.0f / 16384.0f;
        point.angle = degrees * M_PI / 180.0f; // degrees to radians

        // / 4 gives millimetres, / 1000 gives metres.
        point.distance = nodes[i].dist_mm_q2 / 4.0f / 1000.0f;

        scan.points.push_back(point); // add the point to the turn
    }

    return true; // the turn is good
}

void RplidarC1::stop() {
    // start failed or never ran: there is no driver, so there is nothing to stop.
    if (savedDriver == nullptr) {
        return;
    }

    // savedDriver: the driver object made in start.
    // stop sends the C1 a command to stop measuring (not to stop turning),
    // and ends the library's task that was receiving the points.
    savedDriver->stop();

    // We just told the C1 to stop measuring.
    // We need to make sure it finished, because if another command arrives right behind, the C1 may ignore it.
    // So we wait 200 ms.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    // The C1 stopped measuring, but the motor is still turning: measuring and turning are separate.
    // A motor turning without measuring wastes battery and wears out for nothing.
    // So we set its speed to 0 and it stops.
    savedDriver->setMotorSpeed(0);
}

RplidarC1::~RplidarC1() {
    // The destructor runs by itself when the program ends.
    // The program may end without anyone calling stop, and the C1 would keep turning.
    // So the destructor calls stop to be safe.
    stop();

    // The driver was made in start and stays in memory until someone deletes it.
    // While it exists, the serial connection to the C1 stays open, and next time it may be busy.
    // delete removes the driver, and the driver's own destructor closes the serial connection.
    delete savedDriver;

    // The channel was also made in start, and deleting the driver does not delete it.
    // If it stayed, it would be lost memory.
    // It is deleted after the driver, because the driver is the one using it.
    delete savedChannel;
}