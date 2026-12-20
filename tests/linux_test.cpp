// mcpplibs.os.linux: the system-call translator a program runs under, from
// what it reads (the facts), and for this program.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

UTest linux_tests{"linux", [] {
    if constexpr (os::is_linux) {
        using facts = os::linux::translator_facts;
        auto is = [](const facts& f) { return os::linux::classify_translator(f).value_or(""); };
        expect(is(facts{ "TracerPid:\t812\n", "proot\n", {} }) == "proot") << "a program traced by proot is under PRoot";
        expect(is(facts{ "TracerPid:\t812\n", "proot-static", {} }) == "proot") << "whatever proot* is called";
        expect(is(facts{ "TracerPid:\t812\n", "gdb\n", {} }).empty()) << "a debugger is not a translator";
        expect(is(facts{ "TracerPid:\t812\n", "", { "PATH=/bin", "PROOT_TMP_DIR=/tmp" } }) == "proot") << "the PROOT_ variables decide when the tracer cannot be read";
        expect(is(facts{ "", "", { "PROOT_TMP_DIR=/tmp" } }) == "proot") << "and when the status cannot be read";
        expect(is(facts{ "", "", { "PATH=/bin", "NOT_PROOT_X=1" } }).empty()) << "and name nothing without them";
        expect(is(facts{ "Name:\tx\nTracerPid:\t0\n", "", { "PROOT_NO_SECCOMP=1" } }).empty()) << "a PROOT_ variable in a program nothing traces means nothing";
        expect(is(facts{ "TracerPid:\tnot-a-number\n", "proot", {} }).empty()) << "a status that names no tracer names none";
        const auto here = os::linux::translator();
        expect(!here || *here == "proot") << "this program's translator is PRoot or none";
        if (const auto expected = os::env::get("OS_EXPECT_TRANSLATOR"))
            expect(here.value_or("") == *expected) << "this program is under the translator its environment says";
    }
}};

// THE RESOURCES ALLOWED (0.4.18), from fixed texts: the kernel's files as a
// machine without a limit, a cgroup v2 group and its ancestors, v1, a group
// whose file cache fills its limit, and a small quota.
namespace {
using files = std::map<std::string, std::string>;
os::linux::allowance account(const files& f) {
    return os::linux::account([&](const std::string& name) -> std::optional<std::string> {
        const auto it = f.find(name);
        return it == f.end() ? std::nullopt : std::optional<std::string>(it->second);
    });
}
constexpr std::uint64_t GiB = std::uint64_t{1} << 30, MiB = std::uint64_t{1} << 20;
const std::string meminfo_64g = "MemTotal:       67108864 kB\nMemFree:         1048576 kB\nMemAvailable:   50331648 kB\n";
const std::string v2_mount = "29 23 0:26 / /sys/fs/cgroup rw,nosuid,nodev,noexec,relatime shared:4 - cgroup2 cgroup2 rw,nsdelegate\n";
}  // namespace

UTest linux_allowance_tests{"linux allowance", [] {
    if constexpr (os::is_linux || os::is_openkal) {
        {
            const auto a = account({ { "/proc/meminfo", meminfo_64g } });
            expect(a.memory == 64 * GiB && a.memory_available == 48 * GiB && !a.processor_quota)
                << "without a group: the machine's memory and the kernel's estimate";
        }
        {
            // The session's group: limited by an ancestor's memory.max and by its
            // own memory.high; 3 GiB held, 2 GiB of it inactive file cache.
            files f{ { "/proc/meminfo", meminfo_64g },
                     { "/proc/self/cgroup", "0::/user.slice/app.scope\n" },
                     { "/proc/self/mountinfo", v2_mount },
                     { "/sys/fs/cgroup/user.slice/app.scope/memory.max", "max\n" },
                     { "/sys/fs/cgroup/user.slice/app.scope/memory.high", std::to_string(12 * GiB) + "\n" },
                     { "/sys/fs/cgroup/user.slice/app.scope/memory.current", std::to_string(3 * GiB) + "\n" },
                     { "/sys/fs/cgroup/user.slice/app.scope/memory.stat", "anon 1073741824\ninactive_file " + std::to_string(2 * GiB) + "\nactive_file 0\n" },
                     { "/sys/fs/cgroup/user.slice/app.scope/cpu.max", "max 100000\n" },
                     { "/sys/fs/cgroup/user.slice/memory.max", std::to_string(16 * GiB) + "\n" },
                     { "/sys/fs/cgroup/user.slice/memory.high", "max\n" },
                     { "/sys/fs/cgroup/user.slice/memory.current", std::to_string(8 * GiB) + "\n" },
                     { "/sys/fs/cgroup/user.slice/memory.stat", "inactive_file 0\n" },
                     { "/sys/fs/cgroup/user.slice/cpu.max", "300000 100000\n" } };
            const auto a = account(f);
            expect(a.memory == 12 * GiB) << "v2: the least limit of the group and its ancestors, memory.high among them";
            expect(a.memory_available == 8 * GiB) << "and what is available is the least room a limited level has";
            expect(a.processor_quota == 3u) << "and an ancestor's quota bounds the processors";
        }
        {
            // A group whose file cache fills its limit: `max - current' is nothing,
            // the working set is small, and the cache is what the kernel reclaims.
            files f{ { "/proc/meminfo", meminfo_64g },
                     { "/proc/self/cgroup", "0::/ci\n" },
                     { "/proc/self/mountinfo", v2_mount },
                     { "/sys/fs/cgroup/ci/memory.max", std::to_string(8 * GiB) },
                     { "/sys/fs/cgroup/ci/memory.current", std::to_string(8 * GiB) },
                     { "/sys/fs/cgroup/ci/memory.stat", "anon 536870912\ninactive_file " + std::to_string(7 * GiB) + "\n" } };
            const auto a = account(f);
            expect(a.memory == 8 * GiB && a.memory_available == 7 * GiB)
                << "a cache that fills the limit is not counted as used";
        }
        {
            // A container: its group is the root its mount shows (cgroup namespace).
            files f{ { "/proc/meminfo", meminfo_64g },
                     { "/proc/self/cgroup", "0::/\n" },
                     { "/proc/self/mountinfo", "1210 1200 0:26 / /sys/fs/cgroup ro,nosuid - cgroup2 cgroup rw\n" },
                     { "/sys/fs/cgroup/memory.max", std::to_string(4 * GiB) },
                     { "/sys/fs/cgroup/memory.current", std::to_string(1 * GiB) },
                     { "/sys/fs/cgroup/memory.stat", "inactive_file 0\n" },
                     { "/sys/fs/cgroup/cpu.max", "50000 100000" } };
            const auto a = account(f);
            expect(a.memory == 4 * GiB && a.memory_available == 3 * GiB) << "a container's own limit, at its root";
            expect(a.processor_quota == 1u) << "and half a processor is one";
        }
        {
            // cgroup v1: the memory and cpu hierarchies, each at its own mount.
            files f{ { "/proc/meminfo", meminfo_64g },
                     { "/proc/self/cgroup", "11:memory:/docker/abc\n4:cpu,cpuacct:/docker/abc\n1:name=systemd:/docker/abc\n" },
                     { "/proc/self/mountinfo",
                       "40 30 0:35 / /sys/fs/cgroup/memory rw - cgroup cgroup rw,memory\n"
                       "41 30 0:36 / /sys/fs/cgroup/cpu,cpuacct rw - cgroup cgroup rw,cpu,cpuacct\n"
                       "42 30 0:37 / /sys/fs/cgroup/systemd rw - cgroup cgroup rw,xattr,name=systemd\n" },
                     { "/sys/fs/cgroup/memory/docker/abc/memory.limit_in_bytes", std::to_string(6 * GiB) },
                     { "/sys/fs/cgroup/memory/docker/abc/memory.usage_in_bytes", std::to_string(5 * GiB) },
                     { "/sys/fs/cgroup/memory/docker/abc/memory.stat",
                       "cache 0\nhierarchical_memory_limit 9223372036854771712\ntotal_inactive_file " + std::to_string(3 * GiB) + "\n" },
                     { "/sys/fs/cgroup/cpu,cpuacct/docker/abc/cpu.cfs_quota_us", "250000" },
                     { "/sys/fs/cgroup/cpu,cpuacct/docker/abc/cpu.cfs_period_us", "100000" },
                     { "/sys/fs/cgroup/cpu,cpuacct/docker/cpu.cfs_quota_us", "-1" },
                     { "/sys/fs/cgroup/cpu,cpuacct/docker/cpu.cfs_period_us", "100000" } };
            const auto a = account(f);
            expect(a.memory == 6 * GiB && a.memory_available == 4 * GiB) << "v1: the group's limit less its working set";
            expect(a.processor_quota == 3u) << "and its CFS quota, rounded up";
        }
        {
            // A limit above the machine's memory, and a working set past a limit.
            files f{ { "/proc/meminfo", "MemTotal: 1048576 kB\nMemAvailable: 524288 kB\n" },
                     { "/proc/self/cgroup", "0::/big\n" },
                     { "/proc/self/mountinfo", v2_mount },
                     { "/sys/fs/cgroup/big/memory.max", std::to_string(4 * GiB) },
                     { "/sys/fs/cgroup/big/memory.current", std::to_string(5 * GiB) },
                     { "/sys/fs/cgroup/big/memory.stat", "inactive_file 0\n" } };
            const auto a = account(f);
            expect(a.memory == 1 * GiB) << "a limit above the machine leaves the machine's memory";
            expect(a.memory_available == 0u) << "and a group past its limit has nothing available";
            (void)MiB;
        }
        {
            const auto here = os::linux::allowed();
            if (os::host() == os::platform::linux)
                expect(here.memory.value_or(0) > 0 && here.memory_available.value_or(0) <= here.memory.value_or(0))
                    << "this program's: some memory, and no more available than allowed";
        }
    }
}};
