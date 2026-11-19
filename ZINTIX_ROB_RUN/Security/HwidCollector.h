#pragma once
#include <string>

namespace Hwid {
    // Returns a stable 16-char hex string identifying this machine.
    // Uses: CPUID processor signature + C: volume serial.
    std::string Collect();
}
