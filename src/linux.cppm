// mcpplibs.os.linux --- what Linux has and the others do not. Declared on every
// target and defined only on Linux (R5): a use outside `if constexpr
// (os::is_linux)' on another system is a link error, never a branch at run time.
export module mcpplibs.os.linux;

import std;

export namespace mcpplibs::os::linux {

// The system-call translator this program runs under, by name (`proot'), for a
// report of why something behaves as it does; nothing when there is none. There
// is no portable notion of a translator, which is why this is here.
std::optional<std::string> translator();

// What `translator' reads, and its answer from them: this program's
// /proc/self/status, the name of the program tracing it (/proc/<TracerPid>/comm,
// when there is one and it can be read), and the environment as `NAME=value'.
// A tracer named proot* is PRoot and another tracer (a debugger) is none; the
// PROOT_ variables decide only when the tracer cannot be read (a hidden
// /proc), and in a program nothing traces they mean nothing.
struct translator_facts {
    std::string              status;
    std::string              tracer_name;
    std::vector<std::string> environment;
};
std::optional<std::string> classify_translator(const translator_facts& facts);

// THE RESOURCES THIS PROGRAM IS ALLOWED (0.4.19): the machine's memory and the
// kernel's estimate of what is available, each bounded by the control groups
// the program is in, and the processors the groups' CPU quota allows. There is
// no portable notion of a control group, which is why this is here; `machine'
// answers from it on Linux, natively and in an image.
//
// A group's limit is the least of `memory.max' and `memory.high' (v2) or
// `memory.limit_in_bytes' and the hierarchical limit (v1), over the group and
// every ancestor its mount shows. What a limited group can still be given is
// its limit less its working set: the memory it holds (`memory.current',
// `memory.usage_in_bytes') less its inactive file cache, which the kernel
// reclaims before it fails an allocation --- the quantity Kubernetes evicts
// by. A quota is `cpu.max' (v2) or `cpu.cfs_quota_us' over `cpu.cfs_period_us'
// (v1), rounded up. Without a limit an answer is the system's own.
struct allowance {
    std::optional<std::uint64_t> memory;            // MemTotal, or a smaller limit
    std::optional<std::uint64_t> memory_available;  // MemAvailable, or less where a limit is near
    std::optional<std::uint32_t> processor_quota;   // nothing when no quota is set
};
// A kernel file's text by its absolute name, or nothing where it cannot be read.
using file_reader = std::function<std::optional<std::string>(const std::string& name)>;
// The answer from the files `read' gives: /proc/meminfo, /proc/self/cgroup,
// /proc/self/mountinfo and the groups' files beneath the mounts it names.
allowance account(const file_reader& read);
// This program's, from the kernel's files. A group's limits are read once per
// program; its use, and /proc/meminfo, at each call.
allowance allowed();

}  // namespace mcpplibs::os::linux
