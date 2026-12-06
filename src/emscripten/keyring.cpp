// mcpplibs.os.keyring on Emscripten: a wasm module keeps no secret for a user
// (openkal-emscripten provides no openkal.secret); every operation answers
// not_supported.
module mcpplibs.os.keyring;

import std;

namespace mcpplibs::os::keyring::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
}

int open(std::uintptr_t&) { return kNotSupported; }
void close(std::uintptr_t) {}
int put(std::uintptr_t, const key&, const void*, std::size_t) { return kNotSupported; }
std::intptr_t get(std::uintptr_t, const key&, void*, std::size_t) { return -kNotSupported; }
int remove(std::uintptr_t, const key&) { return kNotSupported; }

}  // namespace mcpplibs::os::keyring::detail
