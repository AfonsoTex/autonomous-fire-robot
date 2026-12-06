#include "pan-tilt/servos.h"

#include <filesystem>
#include <fstream>
#include <string>

// On the current Pi configuration, pwmchip1 is PWM0 (device 1f00098000.pwm).
// GPIO18 uses channel 2 and GPIO19 uses channel 3. pwmchip0 belongs to the fan.
// Check this path again after reboot or PWM configuration changes.
static const std::string PWMCHIP = "/sys/class/pwm/pwmchip1";

// writeFile writes one number into one file.
// path is the file and value the number to write, e.g. .../pwm2/duty_cycle and 1500000.
// Returns false if the file does not exist or did not accept the number.
static bool writeFile(const std::string& path, long value) {
    // std::ofstream opens the file at path to write.
    // If that file does not exist (e.g. the channel was not created yet), opening fails and !file is true.
    // Each file holds only one number: std::ofstream erases the old one, so the new one takes its place.
    std::ofstream file(path);
    if (!file) {
        return false;
    }
    // file << value puts the number in the file, but it waits in memory; file.flush() sends it to Linux now.
    // These files are not on the disk: Linux passes the number to the PWM hardware, so the pin changes right away.
    file << value;
    file.flush();
    // Linux can refuse the number (e.g. a duty_cycle bigger than the period); then !file is true.
    if (!file) {
        return false;
    }
    return true;
}

bool initializeServos(int pan_us, int tilt_us)
{
    if (pan_us < MIN_PULSE_US || pan_us > MAX_PULSE_US || tilt_us < MIN_PULSE_US || tilt_us > MAX_PULSE_US) {
        return false;
        //must be within a certain range
        //servo position is within 1000 to 2000 us, cant be lower or higher
    }

    // The Pi's hardware PWM is the folder /sys/class/pwm/pwmchip1.
    // Each PWM channel shows up there as a folder, e.g. pwm2 for the pan and pwm3 for the tilt,
    // but these folders only exist after we ask for them.
    // To ask for a channel, we write its number in the export file: writing 2 creates the folder pwm2.
    // std::filesystem::exists checks the folder first: asking again for a channel that already exists fails.
    if (!std::filesystem::exists(PWMCHIP + "/pwm2") && !writeFile(PWMCHIP + "/export", 2)) {
        return false;
    }
    if (!std::filesystem::exists(PWMCHIP + "/pwm3") && !writeFile(PWMCHIP + "/export", 3)) {
        return false;
    }

    // Disable both outputs before changing their period or initial position.
    if (!writeFile(PWMCHIP + "/pwm2/enable", 0) || !writeFile(PWMCHIP + "/pwm3/enable", 0)) {
        return false;
    }

    // period 20000000 ns = 20 ms, one pulse every 20 ms; duty_cycle = pulse in us * 1000 (ns); then on.
    if (!writeFile(PWMCHIP + "/pwm2/period", 20000000) ||
        !writeFile(PWMCHIP + "/pwm2/duty_cycle", pan_us * 1000) ||
        !writeFile(PWMCHIP + "/pwm2/enable", 1)) {
        return false;
    }
    if (!writeFile(PWMCHIP + "/pwm3/period", 20000000) ||
        !writeFile(PWMCHIP + "/pwm3/duty_cycle", tilt_us * 1000) ||
        !writeFile(PWMCHIP + "/pwm3/enable", 1)) {
        return false;
    }

    return true;
}

bool setServoPulse(int gpio, int pulse_us)
{
    // Accepts only the pins selected in servos.h.
    if (gpio != GPIO_PAN and gpio != GPIO_TILT) {
        return false;
    }

    // Invalid requests leave any existing pulse signal unchanged.
    if (pulse_us < MIN_PULSE_US or pulse_us > MAX_PULSE_US) {
        return false;
    }

    // Each GPIO pin is wired by the hardware to one PWM channel.
    std::string channel;
    if (gpio == GPIO_PAN) {
        channel = "/pwm2";
    } else if (gpio == GPIO_TILT) {
        channel = "/pwm3";
    }

    // Converts microseconds to nanoseconds, the unit sysfs accepts.
    return writeFile(PWMCHIP + channel + "/duty_cycle", pulse_us * 1000);
}

void shutdownServos()
{
    // Attempt both channels even if one cannot be disabled.
    writeFile(PWMCHIP + "/pwm2/enable", 0);
    writeFile(PWMCHIP + "/pwm3/enable", 0);
}
