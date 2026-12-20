// mcpplibs.os.machine on Linux: the kernel's calls for the machine's name and
// the processors this program may run on (src/linux/kernel.h), and the
// kernel's files for the rest. A file is read through the program's C library,
// which reads it the same over every kernel layer. The memory and the CPU
// quota are what this program's control groups allow (`linux::allowed', the
// same accounting an image makes on Linux, 0.4.18).
module;
#include "kernel.h"

module mcpplibs.os.machine;

import std;
import mcpplibs.os.linux;

namespace mcpplibs::os::machine {

namespace k = mcpplibs::os::linux_kernel;

namespace {

// The first line of a kernel file, or nothing.
std::string first_line(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    std::getline(in, line);
    return line;
}

// The processors online: a list of ranges, `0-3,8-11'.
std::uint32_t online(std::string_view list) {
    std::uint32_t n = 0;
    while (!list.empty()) {
        const auto comma = list.find(',');
        const auto part = list.substr(0, comma);
        unsigned lo = 0, hi = 0;
        const auto dash = part.find('-');
        const auto [e1, c1] = std::from_chars(part.data(), part.data() + std::min(dash, part.size()), lo);
        hi = lo;
        if (dash != std::string_view::npos) std::from_chars(part.data() + dash + 1, part.data() + part.size(), hi);
        if (c1 == std::errc{} && hi >= lo) n += hi - lo + 1;
        if (comma == std::string_view::npos) break;
        list.remove_prefix(comma + 1);
    }
    return n;
}

int cores_per_package() {
    std::ifstream in("/proc/cpuinfo", std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        if (!line.starts_with("cpu cores")) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos) return 0;
        std::size_t i = colon + 1;
        while (i < line.size() && line[i] == ' ') ++i;
        int cores = 0;
        std::from_chars(line.data() + i, line.data() + line.size(), cores);
        return cores;
    }
    return 0;
}

// Cores whose top frequencies differ, among those this program may run on:
// performance and efficiency cores.
bool hybrid(const std::vector<std::uint32_t>& cpus) {
    if (cpus.size() <= 1) return false;
    std::string first;
    for (const auto i : cpus) {
        const auto v = first_line(std::format("/sys/devices/system/cpu/cpu{}/cpufreq/cpuinfo_max_freq", i).c_str());
        if (v.empty()) return false;
        if (first.empty()) first = v;
        else if (v != first) return true;
    }
    return false;
}

// The processors this program may run on: the kernel's affinity mask. Empty
// where the kernel does not answer.
std::vector<std::uint32_t> affinity() {
    std::vector<unsigned long> mask(16);   // 1024 processors; grown while the kernel says the mask is larger
    long n = 0;
    for (; mask.size() <= 4096; mask.resize(mask.size() * 2)) {
        n = k::sched_getaffinity(mask.size() * sizeof(unsigned long), mask.data());
        if (n != -22 /* EINVAL: the mask is smaller than the kernel's */) break;
    }
    std::vector<std::uint32_t> cpus;
    if (n <= 0) return cpus;
    const std::size_t bits = static_cast<std::size_t>(n) * 8;
    for (std::size_t i = 0; i < bits; ++i)
        if (mask[i / (8 * sizeof(unsigned long))] >> (i % (8 * sizeof(unsigned long))) & 1u)
            cpus.push_back(static_cast<std::uint32_t>(i));
    return cpus;
}

// The value of `key' in /proc/cpuinfo's first processor, or nothing.
std::optional<std::string> cpuinfo(std::string_view key) {
    std::ifstream in("/proc/cpuinfo", std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        if (line.empty()) break;
        if (!line.starts_with(key)) continue;
        const auto colon = line.find(':');
        if (colon == std::string::npos || line.find_first_not_of(" \t", key.size()) != colon) continue;
        const auto begin = line.find_first_not_of(' ', colon + 1);
        if (begin == std::string::npos) return std::nullopt;
        return line.substr(begin);
    }
    return std::nullopt;
}

}  // namespace

std::string arch() {
    k::utsname_t u{};
    if (k::uname(&u) != 0) return {};
    std::string m = u.machine;
    if (m == "arm64") return "aarch64";
    return m;
}

std::optional<std::uint64_t> memory() {
    if (const auto m = linux::allowed().memory) return m;
    k::sysinfo_t s{};
    if (k::sysinfo(&s) != 0) return std::nullopt;
    return s.totalram * (s.mem_unit ? s.mem_unit : 1u);
}

std::optional<std::uint64_t> memory_available() {
    if (const auto m = linux::allowed().memory_available) return m;
    return memory();
}

// The processors this program may run on (the affinity mask; where the kernel
// does not answer, those online), bounded by its CPU quota; the cores and
// their kinds among the same.
processor_count processors() {
    processor_count c;
    auto cpus = affinity();
    c.logical = !cpus.empty() ? static_cast<std::uint32_t>(cpus.size())
                              : online(first_line("/sys/devices/system/cpu/online"));
    if (c.logical == 0) c.logical = std::max(1u, std::thread::hardware_concurrency());
    if (const auto quota = linux::allowed().processor_quota) c.logical = std::min(c.logical, *quota);
    const int cores = cores_per_package();
    c.physical = cores > 0 ? std::min(static_cast<std::uint32_t>(cores), c.logical) : c.logical;
    if (cpus.empty())
        for (std::uint32_t i = 0; i < c.logical; ++i) cpus.push_back(i);
    c.heterogeneous = hybrid(cpus);
    return c;
}

// x86 names the model; aarch64 and riscv64 kernels name the implementer and
// the part (the identification registers), from which a model is a table
// this library does not keep.
std::optional<std::string> processor_model() {
    if (auto model = cpuinfo("model name")) return model;
    const auto implementer = cpuinfo("CPU implementer"), part = cpuinfo("CPU part");
    if (implementer && part) return *implementer + ":" + *part;
    if (auto uarch = cpuinfo("uarch")) return uarch;
    return std::nullopt;
}

}  // namespace mcpplibs::os::machine
