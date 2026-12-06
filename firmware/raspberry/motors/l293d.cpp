#include "motors/l293d.h"
#include <cmath>      // fabs
#include <filesystem> // exists
#include <fstream>    // ofstream
#include <lgpio.h>
#include <string>

// hardware/README.md: enables on L293D pins 1 and 9, inputs on pins 2/7 and 10/15.
// Enables: GPIO12 (left) and GPIO13 (right); the PWM goes here and gives the power (PWM channels below).
// The pair [i] (PIN_INPUT_FORWARD[i] and PIN_INPUT_BACK[i]) is one side: one is HIGH and the other LOW.
// FORWARD HIGH = the side goes forward, BACK HIGH = it goes back.
constexpr int PIN_INPUT_FORWARD[2] = {16, 21}; // left, right
constexpr int PIN_INPUT_BACK[2] = {20, 26};    // left, right
//althoguh we have 2 l293d(4 enable pins ..... we only need one pin from the rasp)
//because the l293ds share common pins

// The PWM is made by the Pi's PWM hardware, not by the program, so the kernel cannot interrupt it.
// PWMCHIP is the folder of the Pi's PWM: Linux shows the PWM as files,
// we write numbers there and the hardware makes the pulses by itself (like the servos).
static const std::string PWMCHIP = "/sys/class/pwm/pwmchip1";
// CHANNEL: the PWM channels of the enables. pwmchip1 has 4 channels, 0 to 3.
// Each GPIO is wired inside the Pi to a fixed channel: GPIO12 to channel 0 (left), GPIO13 to channel 1 (right).
// The servos use channels 2 (GPIO18) and 3 (GPIO19), so each one has its own.
static const std::string CHANNEL[2] = {"/pwm0", "/pwm1"}; // left, right

// 1000 times per second the enable pin turns on and off; the fraction of time on is the power.
// The motor is too slow to follow each pulse, so it feels the average.
// The files count time in nanoseconds: 1 s / 1000 = 1 000 000 ns.
constexpr long PWM_PERIOD_NS = 1000000;

// writeFile writes one number into one file.
// path is the file and value the number to write, e.g. .../pwm0/duty_cycle and 500000.
// Returns false if the file does not exist or did not accept the number.
static bool writeFile(const std::string& path, long value) {
    // std::ofstream opens the file at path to write.
    // If that file does not exist (e.g. the channel was not created yet), opening fails and !file is true.
    // Each file holds only one number: std::ofstream erases the old one, so the new one takes its place.
    // That is why we never say where in the file the number goes.
    std::ofstream file(path);
    if (!file) {
        return false;
    }
    // file << value puts the number in the file, but it waits in memory.
    // file.flush() sends it to Linux now.
    // These files are not on the disk: when we write in one, Linux passes the number to the PWM hardware,
    // so the pin changes right away.
    file << value;
    file.flush();
    // Linux can refuse the number (e.g. a duty_cycle bigger than the period); then !file is true.
    if (!file) {
        return false;
    }
    return true;
}

bool L293d::start() {
    // We want to put the inputs HIGH or LOW, and a specific chip controls the pins.
    // lgGpiochipOpen asks for access to that chip. 0 says which chip: on the Pi 5 the 40 pins are chip 0 (/dev/gpiochip0).
    // Opening a file by its name is work for Linux: it has to find it and check we have permission.
    // If we used the 0 in every lgGpioWrite, Linux would do that work every time we touch a pin.
    // So it opens it once and returns a number that already points to the open file, like a shortcut (kept in gpioHandle).
    gpioHandle = lgGpiochipOpen(0);
    if (gpioHandle < 0) {
        return false;
    }
    // s = 0 is the left side (pins 16 and 20), s = 1 the right side (pins 21 and 26).
    for (int s = 0; s < 2; s++) {
        // lgGpioClaimOutput takes the pin as an output, only for us.
        // First 0: no special options (HIGH = 3.3 V, LOW = 0 V). Last 0: the pin starts LOW (motor off).
        // It returns a negative number if it failed (e.g. the pin is busy); then stop() frees what we took.
        if (lgGpioClaimOutput(gpioHandle, 0, PIN_INPUT_FORWARD[s], 0) < 0 ||
            lgGpioClaimOutput(gpioHandle, 0, PIN_INPUT_BACK[s], 0) < 0) {
            stop();
            return false;
        }
    }

    // Enables: the PWM channels only appear as folders after we ask for them in the export file.
    for (int s = 0; s < 2; s++) {
        if (!std::filesystem::exists(PWMCHIP + CHANNEL[s])) {
            if (!writeFile(PWMCHIP + "/export", s)) {
                stop();
                return false;
            }
        }
        // Off first, then the period, then 0 power, and only then on: the motor never gets a pulse by surprise.
        if (!writeFile(PWMCHIP + CHANNEL[s] + "/enable", 0) ||
            !writeFile(PWMCHIP + CHANNEL[s] + "/period", PWM_PERIOD_NS) ||
            !writeFile(PWMCHIP + CHANNEL[s] + "/duty_cycle", 0) ||
            !writeFile(PWMCHIP + CHANNEL[s] + "/enable", 1)) {
            stop();
            return false;
        }
    }
    pwmReady = true;
    return true;
}

void L293d::setPower(Side side, float power) {
    if (gpioHandle < 0 || !pwmReady) {
        return;
    }
    if (power > 1) {
        power = 1;
    }
    if (power < -1) {
        power = -1;
    }

    // Forward: forward input HIGH, back input LOW. Back: the opposite. Zero: both LOW, the motor coasts.
    if (power > 0) {
        lgGpioWrite(gpioHandle, PIN_INPUT_FORWARD[side], 1);
        lgGpioWrite(gpioHandle, PIN_INPUT_BACK[side], 0);
    } else if (power < 0) {
        lgGpioWrite(gpioHandle, PIN_INPUT_FORWARD[side], 0);
        lgGpioWrite(gpioHandle, PIN_INPUT_BACK[side], 1);
    } else {
        lgGpioWrite(gpioHandle, PIN_INPUT_FORWARD[side], 0);
        lgGpioWrite(gpioHandle, PIN_INPUT_BACK[side], 0);
    }

    // duty_cycle: how long each pulse stays on, in nanoseconds.
    // The sign is already in the inputs, so only the size counts: e.g. 0.5 gives 500000 of the 1000000.
    long onTime = (long)(fabs(power) * PWM_PERIOD_NS);
    writeFile(PWMCHIP + CHANNEL[side] + "/duty_cycle", onTime);
}

void L293d::stop() {
    // Turn both channels off even if start failed halfway: writing to a channel that is not there does nothing.
    for (int s = 0; s < 2; s++) {
        writeFile(PWMCHIP + CHANNEL[s] + "/duty_cycle", 0);
        writeFile(PWMCHIP + CHANNEL[s] + "/enable", 0);
    }
    pwmReady = false;

    if (gpioHandle < 0) {
        return;
    }
    for (int s = 0; s < 2; s++) {
        lgGpioWrite(gpioHandle, PIN_INPUT_FORWARD[s], 0);
        lgGpioWrite(gpioHandle, PIN_INPUT_BACK[s], 0);
    }
    lgGpiochipClose(gpioHandle);
    gpioHandle = -1;
}

L293d::~L293d() {
    // The program may end without anyone calling stop, and the motors would keep running.
    stop();
}
