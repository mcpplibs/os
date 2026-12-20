// mcpplibs.os.machine on macOS: sysctl, through libSystem (src/macos/darwin.h).
module;
#include "darwin.h"

module mcpplibs.os.machine;

import std;

namespace mcpplibs::os::machine {

namespace {
template <class T>
std::optional<T> sysctl_value(const char* name) {
    T v{};
    unsigned long len = sizeof v;
    if (::sysctlbyname(name, &v, &len, nullptr, 0) != 0) return std::nullopt;
    return v;
}
}  // namespace

std::string arch() {
    // A translated program is told the machine's architecture by asking
    // whether it is translated: the translation is to x86_64 from arm64.
    if (sysctl_value<int>("sysctl.proc_translated").value_or(0) == 1) return "aarch64";
    char m[64] = {};
    unsigned long len = sizeof m;
    if (::sysctlbyname("hw.machine", m, &len, nullptr, 0) != 0) return {};
    std::string s(m);
    return s == "arm64" ? "aarch64" : s;
}

std::optional<std::uint64_t> memory() { return sysctl_value<std::uint64_t>("hw.memsize"); }

// The memory-pressure level, a percentage of the memory, as an ok image is
// told it on macOS (openkal-macos's kal_memory_info): what the system could
// give now without compressing or paging, one definition in both forms
// (0.4.19). Free and inactive pages, the earlier answer, leave out what the
// system reclaims at once (purgeable, speculative) and count what it cannot.
std::optional<std::uint64_t> memory_available() {
    const auto total = memory();
    const auto level = sysctl_value<int>("kern.memorystatus_level");
    if (!total || !level || *level < 0 || *level > 100) return total;
    return *total / 100 * static_cast<std::uint64_t>(*level);
}

processor_count processors() {
    processor_count c;
    c.logical = static_cast<std::uint32_t>(std::max(1, sysctl_value<int>("hw.activecpu").value_or(1)));
    const int physical = sysctl_value<int>("hw.physicalcpu").value_or(0);
    c.physical = physical > 0 ? std::min(static_cast<std::uint32_t>(physical), c.logical) : c.logical;
    c.heterogeneous = sysctl_value<int>("hw.nperflevels").value_or(1) > 1;
    return c;
}

std::optional<std::string> processor_model() {
    char brand[256] = {};
    unsigned long len = sizeof brand;
    if (::sysctlbyname("machdep.cpu.brand_string", brand, &len, nullptr, 0) != 0 || brand[0] == '\0')
        return std::nullopt;
    return std::string(brand);
}

}  // namespace mcpplibs::os::machine
