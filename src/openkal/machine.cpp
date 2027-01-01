// mcpplibs.os.machine in an ok image: see src/openkal/openkal.cpp.
//
// ONE DEFINITION IN BOTH FORMS (0.4.19). On Linux the image makes the
// accounting a native build makes (`linux::allowed': the control groups'
// limits over the kernel's estimate, read from the kernel's files, which the
// image reads as a program on Linux does); elsewhere openkal states the
// memory (kal_memory_info: on macOS the memory-pressure level, on Windows the
// system's figures, each what a native build reads). The answer is then this
// library's, whatever okrun loads the image. A system that starts images
// itself has Linux's conventions (`host()') and none of the kernel's files:
// openkal answers there too (0.4.28).
module mcpplibs.os.machine;

import std;
import mcpplibs.os.platform;
import mcpplibs.os.linux;
import openkal.types;
import openkal.task;
import openkal.memory;

namespace mcpplibs::os::machine {

std::string arch() { return std::string(name(ARCH)); }

std::optional<std::uint64_t> memory() {
    if (host() == platform::linux)
        if (const auto allowed = linux::allowed().memory) return allowed;
    const auto s = kal::memory_status();
    if (!(s.present & kal::mstatus::total) || s.total_bytes == 0) return std::nullopt;
    return s.total_bytes;
}

std::optional<std::uint64_t> memory_available() {
    if (host() == platform::linux)
        if (const auto allowed = linux::allowed().memory_available) return allowed;
    const auto s = kal::memory_status();
    if (!(s.present & kal::mstatus::available)) return std::nullopt;
    return s.available_bytes;
}

// The parallelism the environment offers (the processors this program may run
// on), which is all an image is told of the processors; on Linux bounded by
// the CPU quota, as natively.
processor_count processors() {
    processor_count c;
    const auto n = kal_task_parallelism();
    c.logical = c.physical = n > 0 ? static_cast<std::uint32_t>(n) : 1u;
    if (host() == platform::linux)
        if (const auto quota = linux::allowed().processor_quota) c.logical = c.physical = std::min(c.logical, *quota);
    return c;
}

// An image is told nothing of the processor beneath it.
std::optional<std::string> processor_model() { return std::nullopt; }

}  // namespace mcpplibs::os::machine
