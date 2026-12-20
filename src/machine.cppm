// mcpplibs.os.machine --- the machine beneath the system, which is not a
// question of the kernel layer (part 2 §7.2, G7 is not in openkal).
//
// Each answer comes from the system's own service, in an implementation unit
// per system (src/<os>/machine.cpp). The processors and the memory are what
// this program is allowed, one definition natively and in an image (0.4.18,
// docs/design.md, the host contract): on Linux both forms make the same
// accounting of the control groups (`linux::account'); elsewhere an image asks
// openkal, whose answer there is the one a native build reads. An image is not
// told the processor's model.
export module mcpplibs.os.machine;

import std;

export namespace mcpplibs::os::machine {

// The processor architecture the machine has, which is not always the one this
// program was built for: a program translated for another (Rosetta, WoW64,
// an emulator registered with the kernel) is told the machine's. `x86_64',
// `aarch64', `riscv64', or the system's own word.
std::string arch();

// The most the environment lets this program use, in bytes: the physical
// memory, or on Linux a smaller limit of its control groups (`memory.max',
// `memory.high' of the group and each ancestor; v1's hierarchical limit).
std::optional<std::uint64_t> memory();

// What the system could give this program now without displacing another
// program or its own working set, in bytes: MemAvailable on Linux, or a
// limited group's room where smaller (its limit less the memory it holds less
// its inactive file cache); the memory-pressure level of the memory on macOS;
// the available physical memory on Windows (0.4.18).
std::optional<std::uint64_t> memory_available();

// The processors this program may run on --- on Linux its affinity mask,
// bounded by its control groups' CPU quota, rounded up (0.4.18) --- the cores
// among them, and whether the cores differ in speed (performance and
// efficiency cores), when a count of cores overstates the work they do
// together (0.2.0).
struct processor_count {
    std::uint32_t logical = 1;
    std::uint32_t physical = 1;
    bool heterogeneous = false;
};
processor_count processors();

// The processor's model as the system names it (`AMD EPYC 7763 64-Core
// Processor', `Apple M2'), so that two machines of one architecture and one
// count of processors are told apart where they differ in speed. Where the
// kernel names no model (Linux on most aarch64 processors) it is the
// processor's implementer and part, `0x41:0xd0c'; an image is told nothing
// (0.4.7).
std::optional<std::string> processor_model();

}  // namespace mcpplibs::os::machine
