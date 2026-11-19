#include "pch.h"
#include "HwidCollector.h"
#include <intrin.h>
#include <sstream>
#include <iomanip>

namespace Hwid {

// FNV-1a 64-bit hash
static uint64_t FnvHash(const std::string& s)
{
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

std::string Collect()
{
    // ── 1. CPU signature via CPUID leaf 1 ─────────────────────────────────
    int cpuInfo[4] = {};
    __cpuid(cpuInfo, 1);

    // ── 2. Volume serial number of C: ─────────────────────────────────────
    DWORD volSerial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &volSerial, nullptr, nullptr, nullptr, 0);

    // ── 3. Combine raw components and hash ────────────────────────────────
    std::ostringstream raw;
    raw << std::hex
        << cpuInfo[0] << cpuInfo[1] << cpuInfo[2] << cpuInfo[3]
        << volSerial;

    const uint64_t hash = FnvHash(raw.str());

    std::ostringstream out;
    out << std::hex << std::uppercase
        << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

} // namespace Hwid
