// mcpplibs.os.machine in an ok image: see src/openkal/openkal.cpp.
module mcpplibs.os.machine;

import std;
import mcpplibs.os.platform;
import openkal.types;
import openkal.task;
import openkal.memory;

namespace mcpplibs::os::machine {

std::string arch() { return std::string(name(ARCH)); }

// The memory as the environment states it (kal_memory_info, openkal 0.23): the most this program
// may use, the machine's or a smaller limit set on it, and what can be given to it now. Every
// system okrun runs on states both (0.4.18); before, an image answered neither, and a program
// that sized its work by the memory available took that for none (mcpp ran one compiler at once).
std::optional<std::uint64_t> memory() {
    const auto s = kal::memory_status();
    if (!(s.present & kal::mstatus::total) || s.total_bytes == 0) return std::nullopt;
    return s.total_bytes;
}

std::optional<std::uint64_t> memory_available() {
    const auto s = kal::memory_status();
    if (!(s.present & kal::mstatus::available)) return std::nullopt;
    return s.available_bytes;
}

// The parallelism the environment offers, which is all an image is told of the processors.
processor_count processors() {
    processor_count c;
    const auto n = kal_task_parallelism();
    c.logical = c.physical = n > 0 ? static_cast<std::uint32_t>(n) : 1u;
    return c;
}

// An image is told nothing of the processor beneath it.
std::optional<std::string> processor_model() { return std::nullopt; }

}  // namespace mcpplibs::os::machine
