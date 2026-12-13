// mcpplibs.os.event in an ok image: openkal.event imported WEAKLY (openkal SPEC 12.2), as the
// keyring imports openkal.secret. A weak import is bound where the loader's implementation
// provides the interface and is zero otherwise, so an image that uses a queue still runs on a
// loader without openkal.event: `open' answers not_supported there, and every operation is
// performed by a thread of its own (src/event.cpp).
//
// The names are declared here rather than imported from openkal.event, so that importing them is
// weak. The declarations are clause 3's, with each handle's one word passed as the specification
// passes it; a queue is released with kal_close (KAL_KIND_EVENT), which every loader binds.
module;

extern "C" {
struct okos_event { __UINTPTR_TYPE__ h; };
struct okos_word { __UINTPTR_TYPE__ h; };
int kal_event_open(okos_event* out) __attribute__((weak));
int kal_event_read(okos_event q, okos_word s, void* buf, __UINTPTR_TYPE__ len, unsigned long long tag) __attribute__((weak));
int kal_event_write(okos_event q, okos_word s, const void* buf, __UINTPTR_TYPE__ len, unsigned long long tag) __attribute__((weak));
int kal_event_recv(okos_event q, okos_word c, void* m, unsigned long long tag) __attribute__((weak));
int kal_event_accept(okos_event q, okos_word l, unsigned long long tag) __attribute__((weak));
int kal_event_exit(okos_event q, okos_word p, unsigned long long tag) __attribute__((weak));
int kal_event_post(okos_event q, unsigned long long tag) __attribute__((weak));
int kal_event_cancel(okos_event q, unsigned long long tag) __attribute__((weak));
__INTPTR_TYPE__ kal_event_wait(okos_event q, void* out, __UINTPTR_TYPE__ count, unsigned long long timeout_ns) __attribute__((weak));
}

module mcpplibs.os.event;

import std;
import openkal.types;
import openkal.stream;

namespace mcpplibs::os::event::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
bool bound() {
    return kal_event_open && kal_event_read && kal_event_write && kal_event_recv && kal_event_accept
        && kal_event_exit && kal_event_post && kal_event_cancel && kal_event_wait;
}
}  // namespace

int open(std::uintptr_t& q) {
    if (!bound()) return kNotSupported;
    okos_event e{};
    const int rc = kal_event_open(&e);
    if (rc == 0) q = e.h;
    return rc;
}

void close(std::uintptr_t q) {
    if (bound()) kal_close(kal_handle{ 11 /* KAL_KIND_EVENT */, q });
}

int read(std::uintptr_t q, std::uintptr_t stream, void* buf, std::size_t len, std::uint64_t tag) {
    return kal_event_read(okos_event{ q }, okos_word{ stream }, buf, len, tag);
}

int write(std::uintptr_t q, std::uintptr_t stream, const void* buf, std::size_t len, std::uint64_t tag) {
    return kal_event_write(okos_event{ q }, okos_word{ stream }, buf, len, tag);
}

int recv(std::uintptr_t q, std::uintptr_t conn, void* message, std::uint64_t tag) {
    return kal_event_recv(okos_event{ q }, okos_word{ conn }, message, tag);
}

int accept(std::uintptr_t q, std::uintptr_t listener, std::uint64_t tag) {
    return kal_event_accept(okos_event{ q }, okos_word{ listener }, tag);
}

int exit(std::uintptr_t q, std::uintptr_t process, std::uint64_t tag) {
    return kal_event_exit(okos_event{ q }, okos_word{ process }, tag);
}

int post(std::uintptr_t q, std::uint64_t tag) { return kal_event_post(okos_event{ q }, tag); }

int cancel(std::uintptr_t q, std::uint64_t tag) { return kal_event_cancel(okos_event{ q }, tag); }

std::intptr_t wait(std::uintptr_t q, void* out, std::size_t count, std::uint64_t timeout_ns) {
    return kal_event_wait(okos_event{ q }, out, count, timeout_ns);
}

}  // namespace mcpplibs::os::event::detail
