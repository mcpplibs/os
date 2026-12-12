// mcpplibs.os.channel in an ok image: openkal.link imported WEAKLY (openkal
// SPEC 12.2), as the keyring's openkal.secret is (src/openkal/keyring.cpp):
// openkal.link is optional, so the image runs on a loader whose implementation
// binds none, and there each operation answers not_supported. The names are
// declared here rather than imported, so that importing them is weak; the
// declarations are clause 7.22's (openkal 0.27). Releasing a link and its
// stream are openkal.stream's kal_close and kal_stream_of, which every loader
// binds.
module;

extern "C" {
struct okos_link { __UINTPTR_TYPE__ h; };
struct okos_listener { __UINTPTR_TYPE__ h; };
struct okos_stream { __UINTPTR_TYPE__ h; };
struct okos_dir { __UINTPTR_TYPE__ h; };
struct okos_place {
    __UINTPTR_TYPE__ size;
    okos_dir dir;
    const char* name;
    __UINTPTR_TYPE__ len;
    const void* endpoint;
};
struct okos_message {
    __UINTPTR_TYPE__ size;
    void* bytes;
    __UINTPTR_TYPE__ len;
    void* handles;
    __UINTPTR_TYPE__ count;
};
int kal_link_pair(__UINTPTR_TYPE__ shape, okos_link* a, okos_link* b) __attribute__((weak));
int kal_link_listen(__UINTPTR_TYPE__ shape, const okos_place* at, okos_listener* out) __attribute__((weak));
int kal_link_accept(okos_listener l, okos_link* out) __attribute__((weak));
int kal_link_connect(__UINTPTR_TYPE__ shape, const okos_place* at, okos_link* out) __attribute__((weak));
int kal_link_adopt(okos_stream s, __UINTPTR_TYPE__ shape, okos_link* out) __attribute__((weak));
int kal_link_send(okos_link l, const okos_message* m, __UINTPTR_TYPE__* sent) __attribute__((weak));
int kal_link_receive(okos_link l, okos_message* m) __attribute__((weak));
int kal_link_limits(__UINTPTR_TYPE__ shape, __UINTPTR_TYPE__* bytes, __UINTPTR_TYPE__* handles) __attribute__((weak));
}

module mcpplibs.os.channel;

import std;
import openkal.types;
import openkal.stream;
import openkal.process;

namespace mcpplibs::os::channel::detail {

namespace {
constexpr int kNotSupported = 7;                   // kal_err_not_supported
constexpr std::uintptr_t kShape = 1u | 2u;         // KAL_LINK_MESSAGE | KAL_LINK_HANDLES
constexpr std::uintptr_t kKindLink = 4, kKindListener = 5;   // KAL_KIND_LINK, KAL_KIND_LISTENER
okos_place at(std::uintptr_t dir, std::string_view name) {
    return okos_place{ sizeof(okos_place), okos_dir{ dir }, name.data(), name.size(), nullptr };
}
}  // namespace

bool bound() noexcept {
    return kal_link_pair != nullptr && kal_link_send != nullptr && kal_link_receive != nullptr &&
           kal_link_limits != nullptr && kal_link_adopt != nullptr;
}

// The rendezvous by a name, bound apart from the pair.
bool named() noexcept {
    return bound() && kal_link_listen != nullptr && kal_link_accept != nullptr && kal_link_connect != nullptr;
}

int pair(std::uintptr_t& a, std::uintptr_t& b) {
    if (!bound()) return kNotSupported;
    okos_link x{}, y{};
    const int rc = kal_link_pair(kShape, &x, &y);
    if (rc == 0) { a = x.h; b = y.h; }
    return rc;
}

int send(std::uintptr_t c, const void* bytes, std::size_t len, const carried* handles, std::size_t count) {
    if (!bound()) return kNotSupported;
    static_assert(sizeof(carried) == 2 * sizeof(std::uintptr_t));
    const okos_message m{ sizeof(okos_message), const_cast<void*>(bytes), len,
                          const_cast<carried*>(handles), count };
    __UINTPTR_TYPE__ sent = 0;
    return kal_link_send(okos_link{ c }, &m, &sent);
}

int receive(std::uintptr_t c, void* bytes, std::size_t room, std::size_t& len, carried* handles, std::size_t slots,
            std::size_t& count) {
    if (!bound()) return kNotSupported;
    okos_message m{ sizeof(okos_message), bytes, room, handles, slots };
    const int rc = kal_link_receive(okos_link{ c }, &m);
    len = m.len;
    count = m.count;
    return rc;
}

void close(std::uintptr_t c) noexcept {
    if (bound()) kal_close(kal_handle{ kKindLink, c });
}

int limits(std::size_t& bytes, std::size_t& handles) {
    if (!bound()) return kNotSupported;
    __UINTPTR_TYPE__ b = 0, h = 0;
    const int rc = kal_link_limits(kShape, &b, &h);
    bytes = b;
    handles = h;
    return rc;
}

int adopt_input(std::uintptr_t& c) {
    if (!bound()) return kNotSupported;
    okos_link out{};
    const int rc = kal_link_adopt(okos_stream{ kal_stdin().h }, kShape, &out);
    if (rc == 0) c = out.h;
    return rc;
}

int listen_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& l) {
    if (!named()) return kNotSupported;
    okos_listener out{};
    const okos_place p = at(dir, name);
    const int rc = kal_link_listen(kShape, &p, &out);
    if (rc == 0) l = out.h;
    return rc;
}

int accept(std::uintptr_t l, std::uintptr_t& c) {
    if (!named()) return kNotSupported;
    okos_link out{};
    const int rc = kal_link_accept(okos_listener{ l }, &out);
    if (rc == 0) c = out.h;
    return rc;
}

int connect_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& c) {
    if (!named()) return kNotSupported;
    okos_link out{};
    const okos_place p = at(dir, name);
    const int rc = kal_link_connect(kShape, &p, &out);
    if (rc == 0) c = out.h;
    return rc;
}

void close_listener(std::uintptr_t l) noexcept {
    if (named()) kal_close(kal_handle{ kKindListener, l });
}

std::uintptr_t stream_of(const endpoint& e) noexcept {
    return e && bound() ? kal_stream_of(kal_handle{ kKindLink, e.handle() }).h : 0;
}

int pipe(std::uintptr_t& read, std::uintptr_t& write) {
    kal_stream r{}, w{};
    const int rc = kal_process_pipe(&r, &w);
    if (rc == kal_ok) { read = r.h; write = w.h; }
    return rc;
}

void close_stream(std::uintptr_t s) noexcept { kal::process::close_pipe(kal_stream{ s }); }

std::uintptr_t standard_stream(int which) noexcept {
    switch (which) {
        case 0: return kal_stdin().h;
        case 1: return kal_stdout().h;
        case 2: return kal_stderr().h;
        default: return 0;
    }
}

void release(const carried& c) noexcept { kal_close(kal_handle{ c.kind, c.h }); }

}  // namespace mcpplibs::os::channel::detail
