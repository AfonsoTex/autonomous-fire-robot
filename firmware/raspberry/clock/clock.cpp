#include "clock/clock.h"

#include <chrono>

double currentTimeSeconds() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
