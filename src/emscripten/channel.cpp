// mcpplibs.os.channel on Emscripten: a wasm module starts no program and has no
// channel (openkal-emscripten provides no openkal.channel); every operation
// answers not_supported.
module mcpplibs.os.channel;

import std;

namespace mcpplibs::os::channel::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
}

bool bound() noexcept { return false; }
int pair(std::uintptr_t&, std::uintptr_t&) { return kNotSupported; }
int send(std::uintptr_t, const void*, std::size_t, const carried*, std::size_t) { return kNotSupported; }
int receive(std::uintptr_t, void*, std::size_t, std::size_t&, carried*, std::size_t, std::size_t&) { return kNotSupported; }
void close(std::uintptr_t) noexcept {}
int limits(std::size_t&, std::size_t&) { return kNotSupported; }
int adopt_input(std::uintptr_t&) { return kNotSupported; }
int listen_at(std::uintptr_t, std::string_view, std::uintptr_t&) { return kNotSupported; }
int accept(std::uintptr_t, std::uintptr_t&) { return kNotSupported; }
int connect_at(std::uintptr_t, std::string_view, std::uintptr_t&) { return kNotSupported; }
void close_listener(std::uintptr_t) noexcept {}
std::uintptr_t stream_of(const endpoint&) noexcept { return 0; }
int pipe(std::uintptr_t&, std::uintptr_t&) { return kNotSupported; }
void close_stream(std::uintptr_t) noexcept {}
std::uintptr_t standard_stream(int) noexcept { return 0; }
void release(const carried&) noexcept {}

}  // namespace mcpplibs::os::channel::detail
