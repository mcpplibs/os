// mcpplibs.os.event on Emscripten: openkal-emscripten provides no openkal.event, so `open'
// answers not_supported and every operation is performed by a thread of its own
// (src/event.cpp); nothing here is called past `open'.
module mcpplibs.os.event;

import std;

namespace mcpplibs::os::event::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
}

int open(std::uintptr_t&) { return kNotSupported; }
void close(std::uintptr_t) {}
int read(std::uintptr_t, std::uintptr_t, void*, std::size_t, std::uint64_t) { return kNotSupported; }
int write(std::uintptr_t, std::uintptr_t, const void*, std::size_t, std::uint64_t) { return kNotSupported; }
int recv(std::uintptr_t, std::uintptr_t, void*, std::uint64_t) { return kNotSupported; }
int accept(std::uintptr_t, std::uintptr_t, std::uint64_t) { return kNotSupported; }
int exit(std::uintptr_t, std::uintptr_t, std::uint64_t) { return kNotSupported; }
int post(std::uintptr_t, std::uint64_t) { return kNotSupported; }
int cancel(std::uintptr_t, std::uint64_t) { return kNotSupported; }
std::intptr_t wait(std::uintptr_t, void*, std::size_t, std::uint64_t) { return -kNotSupported; }

}  // namespace mcpplibs::os::event::detail
