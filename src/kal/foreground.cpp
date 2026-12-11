// The terminal's foreground and a start without one on a system: openkal 0.26.3
// of the implementation the program links (clauses 7.20 and 7.21).
module mcpplibs.os.process;

import std;
import openkal.types;
import openkal.stream;
import openkal.process;

namespace mcpplibs::os::process::detail {

terminal_bits terminal() noexcept {
    return { kal::process::foreground.bits, kal::process::foreground_flag.bits,
             kal::process::no_terminal.bits, kal::process::no_terminal_flag.bits };
}

int take_foreground() { return kal_process_job_foreground(kal_stdin(), nullptr); }

}  // namespace mcpplibs::os::process::detail
