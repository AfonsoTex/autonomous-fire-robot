// Translator for the two L293D chips: turns "side, power" into PWM on the enables and HIGH/LOW on the inputs.
#pragma once

enum Side { LEFT = 0, RIGHT = 1 };

class L293d {
public:
    bool start();                        // false if the pins could not be used; motors start off
    void setPower(Side side, float power); // -1 = full back, 0 = off, 1 = full forward
    // Example, turning left:
    //   setPower(LEFT, -0.5);  // GPIO16 LOW, GPIO20 HIGH -> both left motors go back
    //   setPower(RIGHT, 0.5);  // GPIO21 HIGH, GPIO26 LOW -> both right motors go forward
    void stop();                         // both sides off, pins freed
    ~L293d();

private:
    int gpioHandle = -1;   // -1 means the input pins are not open
    bool pwmReady = false; // true once both PWM channels are set up
};
