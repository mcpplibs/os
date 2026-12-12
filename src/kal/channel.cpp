// mcpplibs.os.channel on a system: openkal.channel of the implementation the
// program links (openkal-linux 0.27.5, openkal-macos 0.24.4, openkal-windows
// 0.23.5 and later), each name a reference the link must answer, as the
// keyring's are (src/kal/keyring.cpp).
module mcpplibs.os.channel;

import std;
import openkal.types;
import openkal.stream;
import openkal.fs;
import openkal.process;
import openkal.channel;

namespace mcpplibs::os::channel::detail {

namespace {
kal_channel as_channel(std::uintptr_t c) { return kal_channel{ c }; }
}  // namespace

bool bound() noexcept { return true; }

int pair(std::uintptr_t& a, std::uintptr_t& b) {
    kal_channel x{}, y{};
    const int rc = kal_channel_pair(&x, &y);
    if (rc == kal_ok) { a = x.h; b = y.h; }
    return rc;
}

int send(std::uintptr_t c, const void* bytes, std::size_t len, const carried* handles, std::size_t count) {
    static_assert(sizeof(carried) == sizeof(kal_carried));
    return kal_channel_send(as_channel(c), bytes, len, reinterpret_cast<const kal_carried*>(handles), count);
}

int receive(std::uintptr_t c, void* bytes, std::size_t room, std::size_t& len, carried* handles, std::size_t slots,
            std::size_t& count) {
    kal_uintptr l = 0, n = 0;
    const int rc = kal_channel_receive(as_channel(c), bytes, room, &l, reinterpret_cast<kal_carried*>(handles), slots, &n);
    len = l;
    count = n;
    return rc;
}

void close(std::uintptr_t c) noexcept { kal_channel_close(as_channel(c)); }

int limits(std::size_t& bytes, std::size_t& handles) {
    kal_uintptr b = 0, h = 0;
    const int rc = kal_channel_limits(&b, &h);
    bytes = b;
    handles = h;
    return rc;
}

int adopt_input(std::uintptr_t& c) {
    kal_channel out{};
    const int rc = kal_channel_adopt(kal_stdin(), &out);
    if (rc == kal_ok) c = out.h;
    return rc;
}

int listen_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& l) {
    kal_channel_listener out{};
    const int rc = kal_channel_listen_at(kal_dir{ dir }, name.data(), name.size(), &out);
    if (rc == kal_ok) l = out.h;
    return rc;
}

int accept(std::uintptr_t l, std::uintptr_t& c) {
    kal_channel out{};
    const int rc = kal_channel_accept(kal_channel_listener{ l }, &out);
    if (rc == kal_ok) c = out.h;
    return rc;
}

int connect_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& c) {
    kal_channel out{};
    const int rc = kal_channel_connect_at(kal_dir{ dir }, name.data(), name.size(), &out);
    if (rc == kal_ok) c = out.h;
    return rc;
}

void close_listener(std::uintptr_t l) noexcept { kal_channel_listener_close(kal_channel_listener{ l }); }

std::uintptr_t stream_of(const endpoint& e) noexcept {
    return e ? kal_channel_stream(as_channel(e.handle())).h : 0;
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
