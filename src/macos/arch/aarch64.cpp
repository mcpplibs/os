// The kernel's calls on aarch64 macOS (src/posix/kernel.h, src/macos/kernel.h): the trap, and the
// numbers of the calls this package makes, from the kernel's
// bsd/kern/syscalls.master --- the same on both architectures, and the ones
// openkal-macos issues.
#include "../kernel.h"
#include "../../posix/kernel.h"

namespace {

long call(long n, long a = 0, long b = 0, long c = 0, long d = 0, long e = 0, long f = 0) {
    register long x16 __asm__("x16") = n;
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x3 __asm__("x3") = d;
    register long x4 __asm__("x4") = e;
    register long x5 __asm__("x5") = f;
    long failed;
    // The carry flag reports a failure and x0 is then the error number; x1
    // comes back too, so it is an output as well.
    __asm__ __volatile__("svc #0x80\n\tcset %2, cs"
                         : "+r"(x0), "+r"(x1), "=r"(failed)
                         : "r"(x16), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                         : "memory", "cc");
    return failed ? -x0 : x0;
}

constexpr long nr_getrusage = 117, nr_open = 5, nr_write = 4, nr_close = 6, nr_getpid = 20, nr_kill = 37, nr_sigaction = 46,
               nr_sigprocmask = 48, nr_dup2 = 90, nr_fcntl = 92, nr_statfs64 = 345, nr_renameatx_np = 488,
               nr_geteuid = 25, nr_umask = 60, nr_chmod = 15, nr_kqueue = 362, nr_kevent = 363;

constexpr long f_dupfd_cloexec = 67, sig_unblock = 2;

}  // namespace

namespace mcpplibs::os::kernel {

long dup_above(int fd, int lowest) { return call(nr_fcntl, fd, f_dupfd_cloexec, lowest); }

long dup_onto(int from, int to) { return call(nr_dup2, from, to); }

long write(int fd, const void* bytes, unsigned long count) {
    return call(nr_write, fd, reinterpret_cast<long>(bytes), static_cast<long>(count));
}

long close(int fd) { return call(nr_close, fd); }

long resource_usage(int who, long (&out)[18]) {
    return call(nr_getrusage, who, reinterpret_cast<long>(out));
}

unsigned long maxrss_unit() { return 1; }   // bytes

long open_write(const char* path) {
    // open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600)
    return call(nr_open, reinterpret_cast<long>(path), 0x1 | 0x200 | 0x400 | 0x1000000, 0600);
}

void default_signal(int signal) {
    // The kernel's `struct __sigaction' (handler, trampoline, mask, flags),
    // zero: SIG_DFL, which the kernel enters no trampoline for.
    struct { void* handler; void* trampoline; unsigned int mask; int flags; } action{};
    call(nr_sigaction, signal, reinterpret_cast<long>(&action), 0);
}

void raise_signal(int signal) {
    unsigned int set = 1u << (signal - 1);
    call(nr_sigprocmask, sig_unblock, reinterpret_cast<long>(&set), 0);
    call(nr_kill, call(nr_getpid), signal, 1 /* POSIX */);
}

unsigned effective_user() { return static_cast<unsigned>(call(nr_geteuid)); }

unsigned creation_mask(unsigned mask) { return static_cast<unsigned>(call(nr_umask, static_cast<long>(mask))); }

long change_mode(const char* path, unsigned mode) {
    return call(nr_chmod, reinterpret_cast<long>(path), static_cast<long>(mode));
}

}  // namespace mcpplibs::os::kernel

namespace mcpplibs::os::macos_kernel {

long statfs(const char* path, statfs_t* out) {
    return call(nr_statfs64, reinterpret_cast<long>(path), reinterpret_cast<long>(out));
}

long renameatx_np(int from_dir, const char* from, int to_dir, const char* to, unsigned flags) {
    return call(nr_renameatx_np, from_dir, reinterpret_cast<long>(from), to_dir, reinterpret_cast<long>(to),
                static_cast<long>(flags));
}

long kqueue() { return call(nr_kqueue); }

long kevent(int kq, const kevent_t* changes, int count, kevent_t* events, int capacity, long milliseconds) {
    long timeout[2] = { milliseconds / 1000, (milliseconds % 1000) * 1000000 };
    return call(nr_kevent, kq, reinterpret_cast<long>(changes), count, reinterpret_cast<long>(events), capacity,
                milliseconds < 0 ? 0 : reinterpret_cast<long>(timeout));
}

long open_events(const char* path) {
    // open(path, O_EVTONLY | O_CLOEXEC): a descriptor for notices only, which
    // does not keep a volume from being unmounted.
    return call(nr_open, reinterpret_cast<long>(path), 0x8000 | 0x1000000);
}

}  // namespace mcpplibs::os::macos_kernel
