// The kernel's calls on aarch64 Linux (src/posix/kernel.h, src/linux/kernel.h):
// the trap, and the numbers of the calls this package makes, from the kernel's
// include/uapi/asm-generic/unistd.h.
#include "../kernel.h"
#include "../../posix/kernel.h"

namespace {

long call(long n, long a = 0, long b = 0, long c = 0, long d = 0, long e = 0) {
    register long x8 __asm__("x8") = n;
    register long x0 __asm__("x0") = a;
    register long x1 __asm__("x1") = b;
    register long x2 __asm__("x2") = c;
    register long x3 __asm__("x3") = d;
    register long x4 __asm__("x4") = e;
    __asm__ __volatile__("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory", "cc");
    return x0;
}

constexpr long nr_getrusage = 165,
               nr_openat = 56,
               nr_write = 64,
               nr_close = 57,
               nr_fcntl = 25,
               nr_dup3 = 24,
               nr_rt_sigaction = 134,
               nr_rt_sigprocmask = 135,
               nr_getpid = 172,
               nr_kill = 129,
               nr_uname = 160,
               nr_sysinfo = 179,
               nr_sched_getaffinity = 123,
               nr_fchmodat = 53,
               nr_statfs = 43,
               nr_renameat2 = 276,
               nr_geteuid = 175, nr_umask = 166,
               nr_inotify_init1 = 26, nr_inotify_add_watch = 27, nr_inotify_rm_watch = 28,
               nr_read = 63, nr_ppoll = 73;

constexpr long f_dupfd_cloexec = 1030, sig_unblock = 1;

}  // namespace

namespace mcpplibs::os::kernel {

long dup_above(int fd, int lowest) { return call(nr_fcntl, fd, f_dupfd_cloexec, lowest); }

long dup_onto(int from, int to) {
    if (from == to) return call(nr_fcntl, from, 1 /* F_GETFD */) < 0 ? -9 /* EBADF */ : to;
    return call(nr_dup3, from, to, 0);
}

long write(int fd, const void* bytes, unsigned long count) {
    return call(nr_write, fd, reinterpret_cast<long>(bytes), static_cast<long>(count));
}

long close(int fd) { return call(nr_close, fd); }

long resource_usage(int who, long (&out)[18]) {
    return call(nr_getrusage, who, reinterpret_cast<long>(out));
}

unsigned long maxrss_unit() { return 1024; }   // kilobytes

long open_write(const char* path) {
    // openat(AT_FDCWD, path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600)
    return call(nr_openat, -100, reinterpret_cast<long>(path), 01 | 0100 | 01000 | 02000000, 0600);
}

void default_signal(int signal) {
    // The kernel's `struct sigaction', zero: SIG_DFL, no flags, nothing masked.
    alignas(8) unsigned long long action[4] = {};
    call(nr_rt_sigaction, signal, reinterpret_cast<long>(action), 0, 8);
}

void raise_signal(int signal) {
    unsigned long long set = 1ull << (signal - 1);
    call(nr_rt_sigprocmask, sig_unblock, reinterpret_cast<long>(&set), 0, 8);
    call(nr_kill, call(nr_getpid), signal);
}

unsigned effective_user() { return static_cast<unsigned>(call(nr_geteuid)); }

unsigned creation_mask(unsigned mask) { return static_cast<unsigned>(call(nr_umask, static_cast<long>(mask))); }

long change_mode(const char* path, unsigned mode) {
    return call(nr_fchmodat, -100 /* AT_FDCWD */, reinterpret_cast<long>(path), static_cast<long>(mode));
}

}  // namespace mcpplibs::os::kernel

namespace mcpplibs::os::linux_kernel {

long uname(utsname_t* out) { return call(nr_uname, reinterpret_cast<long>(out)); }

long sysinfo(sysinfo_t* out) { return call(nr_sysinfo, reinterpret_cast<long>(out)); }

long sched_getaffinity(unsigned long size, unsigned long* mask) {
    return call(nr_sched_getaffinity, 0, static_cast<long>(size), reinterpret_cast<long>(mask));
}

long statfs_type(const char* path, unsigned long long* type) {
    // `struct statfs' of a 64-bit kernel begins with `f_type'; 120 bytes, here 256.
    alignas(8) unsigned long long st[32] = {};
    const long r = call(nr_statfs, reinterpret_cast<long>(path), reinterpret_cast<long>(st));
    if (r == 0) *type = st[0];
    return r;
}

long renameat2(int from_dir, const char* from, int to_dir, const char* to, unsigned flags) {
    return call(nr_renameat2, from_dir, reinterpret_cast<long>(from), to_dir, reinterpret_cast<long>(to),
                static_cast<long>(flags));
}

long inotify_open() {
    return call(nr_inotify_init1, 04000 /* IN_NONBLOCK */ | 02000000 /* IN_CLOEXEC */);
}

long inotify_watch(int fd, const char* path, unsigned mask) {
    return call(nr_inotify_add_watch, fd, reinterpret_cast<long>(path), static_cast<long>(mask));
}

long inotify_unwatch(int fd, int watch) { return call(nr_inotify_rm_watch, fd, watch); }

long read(int fd, void* bytes, unsigned long count) {
    return call(nr_read, fd, reinterpret_cast<long>(bytes), static_cast<long>(count));
}

long wait_readable(int fd, long milliseconds) {
    // ppoll: one `struct pollfd' (fd, POLLIN) and a `struct timespec', or none for no bound.
    struct { int fd; short events, revents; } entry{ fd, 1, 0 };
    long timeout[2] = { milliseconds / 1000, (milliseconds % 1000) * 1000000 };
    return call(nr_ppoll, reinterpret_cast<long>(&entry), 1, milliseconds < 0 ? 0 : reinterpret_cast<long>(timeout), 0, 8);
}

}  // namespace mcpplibs::os::linux_kernel
