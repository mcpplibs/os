// Conventions of the host, and the terminal's colour policy.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

UTest dirs_terminal_tests{"dirs_terminal", [] {
    expect(os::dirs::home().has_value()) << "a home directory is named";
    expect(os::dirs::config().has_value()) << "a configuration directory is named";
    expect(os::dirs::cache().has_value()) << "a cache directory is named";
    expect(!os::dirs::temp().empty()) << "a temporary directory is named";
    if constexpr (os::is_linux) {
        expect(os::dirs::cache()->generic_string().ends_with(".cache") || os::env::get("XDG_CACHE_HOME")) << "Linux follows XDG";
    }
    // Not a terminal here (CI); colour follows NO_COLOR and CLICOLOR_FORCE.
    const bool forced = os::env::get("CLICOLOR_FORCE").value_or("0") != "0";
    expect(os::terminal::color(os::terminal::stream::out) == (forced || os::terminal::interactive(os::terminal::stream::out))) << "colour is written to a terminal or when forced";
    for (const auto s : { os::terminal::stream::in, os::terminal::stream::out, os::terminal::stream::err }) {
        if (!os::terminal::interactive(s))
            expect(!os::terminal::foreground(s)) << "a stream that is not a terminal holds no terminal's foreground (0.4.11)";
    }
    expect(os::terminal::foreground() == os::terminal::foreground(os::terminal::stream::in))
        << "the foreground of the input is the foreground";
}};

// The terminal's modes kept and put back (0.4.12): where the input is a terminal they are read and
// nothing changes; where it is not, there is nothing to keep and the answer says so.
UTest terminal_kept_mode_test{"terminal_kept_mode", [] {
    namespace terminal = mcpplibs::os::terminal;
    auto kept = terminal::kept_mode::keep();
    if (terminal::interactive(terminal::stream::in)) {
        expect(static_cast<bool>(kept));
    } else {
        expect(!static_cast<bool>(kept));
    }
}};
