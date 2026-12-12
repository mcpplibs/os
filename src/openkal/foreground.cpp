// The terminal's foreground and a start without one in an ok image (openkal
// 0.26.3, clauses 7.20 and 7.21). The image is built against the openkal of its
// platform's version group, which may predate them: the bits are clause 3's, and
// the act is imported WEAKLY (SPEC 12.2), bound where the loader's
// implementation provides it. A loader that does not claims neither property, so
// a start that asks for them is refused before the act is reached.
module;

extern "C" {
struct okos_job;
struct okos_fg_stream { __UINTPTR_TYPE__ h; };
int kal_process_job_foreground(okos_fg_stream terminal, const okos_job* unit) __attribute__((weak));
}

module mcpplibs.os.process;

import std;
import openkal.stream;

namespace mcpplibs::os::process::detail {

terminal_bits terminal() noexcept {
    constexpr std::uintptr_t one = 1;
    return { one << 17, one << 9, one << 18, one << 10 };
}

int take_foreground() {
    constexpr int kNotSupported = 7;   // kal_err_not_supported
    if (kal_process_job_foreground == nullptr) return kNotSupported;
    return kal_process_job_foreground(okos_fg_stream{ kal_stdin().h }, nullptr);
}

}  // namespace mcpplibs::os::process::detail
