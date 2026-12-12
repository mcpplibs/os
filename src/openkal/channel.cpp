// mcpplibs.os.channel in an ok image: openkal.channel imported WEAKLY (openkal
// SPEC 12.2), as the keyring's openkal.secret is (src/openkal/keyring.cpp): the
// image runs on a loader that binds no openkal.channel --- one older than
// openkal 0.26.3, or over an implementation without one --- and there each
// operation answers not_supported. The names are declared here rather than
// imported, for an image built against an openkal that predates the interface;
// the declarations are clause 3's.
module;

extern "C" {
struct okos_channel { __UINTPTR_TYPE__ h; };
struct okos_carried { __UINTPTR_TYPE__ kind; __UINTPTR_TYPE__ h; };
struct okos_stream { __UINTPTR_TYPE__ h; };
int  kal_channel_pair(okos_channel* a, okos_channel* b) __attribute__((weak));
int  kal_channel_send(okos_channel c, const void* bytes, __UINTPTR_TYPE__ len, const okos_carried* handles,
                      __UINTPTR_TYPE__ count) __attribute__((weak));
int  kal_channel_receive(okos_channel c, void* bytes, __UINTPTR_TYPE__ room, __UINTPTR_TYPE__* len,
                         okos_carried* handles, __UINTPTR_TYPE__ slots, __UINTPTR_TYPE__* count) __attribute__((weak));
void kal_channel_close(okos_channel c) __attribute__((weak));
int  kal_channel_limits(__UINTPTR_TYPE__* bytes, __UINTPTR_TYPE__* handles) __attribute__((weak));
okos_stream kal_channel_stream(okos_channel c) __attribute__((weak));
int  kal_channel_adopt(okos_stream s, okos_channel* out) __attribute__((weak));
struct okos_channel_listener { __UINTPTR_TYPE__ h; };
struct okos_dir { __UINTPTR_TYPE__ h; };
int  kal_channel_listen_at(okos_dir base, const char* name, __UINTPTR_TYPE__ len, okos_channel_listener* out)
    __attribute__((weak));
int  kal_channel_accept(okos_channel_listener l, okos_channel* out) __attribute__((weak));
int  kal_channel_connect_at(okos_dir base, const char* name, __UINTPTR_TYPE__ len, okos_channel* out)
    __attribute__((weak));
void kal_channel_listener_close(okos_channel_listener l) __attribute__((weak));
}

module mcpplibs.os.channel;

import std;
import openkal.types;
import openkal.stream;
import openkal.fs;
import openkal.process;

namespace mcpplibs::os::channel::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
}  // namespace

bool bound() noexcept {
    return kal_channel_pair != nullptr && kal_channel_send != nullptr && kal_channel_receive != nullptr &&
           kal_channel_close != nullptr && kal_channel_limits != nullptr && kal_channel_stream != nullptr &&
           kal_channel_adopt != nullptr;
}

int pair(std::uintptr_t& a, std::uintptr_t& b) {
    if (!bound()) return kNotSupported;
    okos_channel x{}, y{};
    const int rc = kal_channel_pair(&x, &y);
    if (rc == 0) { a = x.h; b = y.h; }
    return rc;
}

int send(std::uintptr_t c, const void* bytes, std::size_t len, const carried* handles, std::size_t count) {
    if (!bound()) return kNotSupported;
    static_assert(sizeof(carried) == sizeof(okos_carried));
    return kal_channel_send(okos_channel{ c }, bytes, len, reinterpret_cast<const okos_carried*>(handles), count);
}

int receive(std::uintptr_t c, void* bytes, std::size_t room, std::size_t& len, carried* handles, std::size_t slots,
            std::size_t& count) {
    if (!bound()) return kNotSupported;
    __UINTPTR_TYPE__ l = 0, n = 0;
    const int rc = kal_channel_receive(okos_channel{ c }, bytes, room, &l, reinterpret_cast<okos_carried*>(handles),
                                       slots, &n);
    len = l;
    count = n;
    return rc;
}

void close(std::uintptr_t c) noexcept {
    if (bound()) kal_channel_close(okos_channel{ c });
}

int limits(std::size_t& bytes, std::size_t& handles) {
    if (!bound()) return kNotSupported;
    __UINTPTR_TYPE__ b = 0, h = 0;
    const int rc = kal_channel_limits(&b, &h);
    bytes = b;
    handles = h;
    return rc;
}

int adopt_input(std::uintptr_t& c) {
    if (!bound()) return kNotSupported;
    okos_channel out{};
    const int rc = kal_channel_adopt(okos_stream{ kal_stdin().h }, &out);
    if (rc == 0) c = out.h;
    return rc;
}

// The rendezvous by a name, bound apart from the pair: a loader of an earlier
// 0.26.3 build may bind the pair without it.
bool named() noexcept {
    return bound() && kal_channel_listen_at != nullptr && kal_channel_accept != nullptr &&
           kal_channel_connect_at != nullptr && kal_channel_listener_close != nullptr;
}

int listen_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& l) {
    if (!named()) return kNotSupported;
    okos_channel_listener out{};
    const int rc = kal_channel_listen_at(okos_dir{ dir }, name.data(), name.size(), &out);
    if (rc == 0) l = out.h;
    return rc;
}

int accept(std::uintptr_t l, std::uintptr_t& c) {
    if (!named()) return kNotSupported;
    okos_channel out{};
    const int rc = kal_channel_accept(okos_channel_listener{ l }, &out);
    if (rc == 0) c = out.h;
    return rc;
}

int connect_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& c) {
    if (!named()) return kNotSupported;
    okos_channel out{};
    const int rc = kal_channel_connect_at(okos_dir{ dir }, name.data(), name.size(), &out);
    if (rc == 0) c = out.h;
    return rc;
}

void close_listener(std::uintptr_t l) noexcept {
    if (named()) kal_channel_listener_close(okos_channel_listener{ l });
}

std::uintptr_t stream_of(const endpoint& e) noexcept {
    return e && bound() ? kal_channel_stream(okos_channel{ e.handle() }).h : 0;
}

int pipe(std::uintptr_t& read, std::uintptr_t& write) {
    kal_stream r{}, w{};
    const int rc = kal_process_channel(&r, &w);
    if (rc == kal_ok) { read = r.h; write = w.h; }
    return rc;
}

void close_stream(std::uintptr_t s) noexcept { kal_process_channel_close(kal_stream{ s }); }

std::uintptr_t standard_stream(int which) noexcept {
    switch (which) {
        case 0: return kal_stdin().h;
        case 1: return kal_stdout().h;
        case 2: return kal_stderr().h;
        default: return 0;
    }
}

void release(const carried& c) noexcept {
    if (c.kind == kDir) kal_fs_close_dir(kal_dir{ c.h });
    else if (c.kind == kFile) kal_fs_close_file(kal_file{ c.h });
}

}  // namespace mcpplibs::os::channel::detail
