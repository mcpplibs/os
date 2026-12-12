// mcpplibs.os.channel on a system: openkal.link's message shape with handles
// (openkal 0.27) of the implementation the program links, each name a
// reference the link must answer, as the keyring's are (src/kal/keyring.cpp).
module mcpplibs.os.channel;

import std;
import openkal.types;
import openkal.stream;
import openkal.fs;
import openkal.process;
import openkal.link;

namespace mcpplibs::os::channel::detail {

namespace {
constexpr auto kShape = kal::link::messages_with_handles;
kal_link as_link(std::uintptr_t c) { return kal_link{ c }; }
kal_place at(std::uintptr_t dir, std::string_view name) { return kal::link::at(kal_dir{ dir }, name.data(), name.size()); }
}  // namespace

bool bound() noexcept { return true; }

int pair(std::uintptr_t& a, std::uintptr_t& b) {
    const auto r = kal::link::pair(kShape);
    if (r.e == kal_ok) { a = r.a.h; b = r.b.h; }
    return r.e;
}

int send(std::uintptr_t c, const void* bytes, std::size_t len, const carried* handles, std::size_t count) {
    static_assert(sizeof(carried) == sizeof(kal_handle));
    kal_message m{ sizeof(kal_message), const_cast<void*>(bytes), len,
                   const_cast<kal_handle*>(reinterpret_cast<const kal_handle*>(handles)), count };
    kal_uintptr sent = 0;
    return kal_link_send(as_link(c), &m, &sent);
}

int receive(std::uintptr_t c, void* bytes, std::size_t room, std::size_t& len, carried* handles, std::size_t slots,
            std::size_t& count) {
    kal_message m{ sizeof(kal_message), bytes, room, reinterpret_cast<kal_handle*>(handles), slots };
    const int rc = kal_link_receive(as_link(c), &m);
    len = m.len;
    count = m.count;
    return rc;
}

void close(std::uintptr_t c) noexcept { kal::link::close(as_link(c)); }

int limits(std::size_t& bytes, std::size_t& handles) {
    kal_uintptr b = 0, h = 0;
    const int rc = kal_link_limits(kShape.bits, &b, &h);
    bytes = b;
    handles = h;
    return rc;
}

int adopt_input(std::uintptr_t& c) {
    const auto r = kal::link::adopt(kal_stdin(), kShape);
    if (r.e == kal_ok) c = r.l.h;
    return r.e;
}

int listen_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& l) {
    const auto r = kal::link::listen(kShape, at(dir, name));
    if (r.e == kal_ok) l = r.l.h;
    return r.e;
}

int accept(std::uintptr_t l, std::uintptr_t& c) {
    const auto r = kal::link::accept(kal_listener{ l });
    if (r.e == kal_ok) c = r.l.h;
    return r.e;
}

int connect_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& c) {
    const auto r = kal::link::connect(kShape, at(dir, name));
    if (r.e == kal_ok) c = r.l.h;
    return r.e;
}

void close_listener(std::uintptr_t l) noexcept { kal::link::close(kal_listener{ l }); }

std::uintptr_t stream_of(const endpoint& e) noexcept {
    return e ? kal::link::stream_of(as_link(e.handle())).h : 0;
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
