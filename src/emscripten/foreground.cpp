// The terminal's foreground on Emscripten: a wasm module starts no program and
// holds no terminal's foreground; no property is claimed.
module mcpplibs.os.process;

import std;

namespace mcpplibs::os::process::detail {

terminal_bits terminal() noexcept { return {}; }
int take_foreground() { return 7; }   // kal_err_not_supported

}  // namespace mcpplibs::os::process::detail
