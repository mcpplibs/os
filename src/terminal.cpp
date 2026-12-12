module mcpplibs.os.terminal;

import std;
import openkal.types;
import openkal.stream;
import openkal.terminal;
import mcpplibs.os.env;

namespace mcpplibs::os::terminal {

namespace {
kal_stream handle(stream s) {
    switch (s) {
        case stream::in:  return kal_stdin();
        case stream::out: return kal_stdout();
        case stream::err: return kal_stderr();
    }
    return kal_stdout();
}
}  // namespace

bool interactive(stream s) {
    kal_uintptr mode = 0;
    return kal_terminal_get_mode(handle(s), &mode) == kal_ok;
}

std::optional<dimensions> size(stream s) {
    kal_uintptr cols = 0, rows = 0;
    if (kal_terminal_size(handle(s), &cols, &rows) != kal_ok || cols == 0) return std::nullopt;
    return dimensions{ cols, rows };
}

bool sequences(stream s) {
    const kal_stream h = handle(s);
    kal_uintptr mode = 0;
    if (kal_terminal_get_mode(h, &mode) != kal_ok) return false;
    const auto want = kal::terminal::sequences.bits;
    if ((mode & want) == 0) {
        kal_terminal_set_mode(h, mode | want);
        if (kal_terminal_get_mode(h, &mode) != kal_ok) return false;
    }
    return (mode & want) != 0;
}

bool color(stream s) {
    if (const auto v = env::get("NO_COLOR"); v && !v->empty()) return false;
    if (const auto v = env::get("CLICOLOR_FORCE"); v && !v->empty() && *v != "0") return true;
    return interactive(s) && sequences(s);
}

bool foreground() { return foreground(stream::in); }
bool foreground(stream s) {
    return interactive(s) && sys::foreground(s == stream::in ? 0 : s == stream::out ? 1 : 2);
}

result<raw_mode> raw_mode::enter(raw_options options) {
    const kal_stream in = kal_stdin();
    kal_uintptr previous = 0;
    if (const int rc = kal_terminal_get_mode(in, &previous); rc != kal_ok)
        return std::unexpected(from_kal(rc, "reading the terminal's mode"));
    const kal_uintptr raw = options.keep_interrupt
        ? kal::terminal::pass_input.bits
        : (kal::terminal::pass_control | kal::terminal::pass_input).bits;
    if (const int rc = kal_terminal_set_mode(in, raw); rc != kal_ok)
        return std::unexpected(from_kal(rc, "setting the terminal's mode"));
    raw_mode r;
    r.previous_ = previous;
    r.active_ = true;
    if (options.pass_output) {
        // openkal 0.26.4's KAL_TERM_PASS_OUTPUT, written as its value: this package builds against
        // every openkal of its range, and an implementation that predates the position ignores it
        // and reads it back as clear, which is what `passes_output' then says.
        constexpr kal_uintptr pass_output = kal_uintptr{1} << 5;
        const kal_stream out = kal_stdout();
        kal_uintptr before = 0;
        if (kal_terminal_get_mode(out, &before) == kal_ok &&
            kal_terminal_set_mode(out, before | pass_output) == kal_ok) {
            r.previous_output_ = before;
            r.output_active_ = true;
            kal_uintptr now = 0;
            r.passes_output_ = kal_terminal_get_mode(out, &now) == kal_ok && (now & pass_output) != 0;
        }
    }
    return r;
}

namespace {
// The output's mode first, then the input's: where both are one terminal, the input's earlier mode
// is the one that remains.
void restore(bool active, std::uintptr_t previous, bool output_active, std::uintptr_t previous_output) {
    if (output_active) kal_terminal_set_mode(kal_stdout(), static_cast<kal_uintptr>(previous_output));
    if (active) kal_terminal_set_mode(kal_stdin(), static_cast<kal_uintptr>(previous));
}
}  // namespace

raw_mode::raw_mode(raw_mode&& o) noexcept
    : previous_(o.previous_), previous_output_(o.previous_output_), active_(std::exchange(o.active_, false)),
      output_active_(std::exchange(o.output_active_, false)), passes_output_(o.passes_output_) {}

raw_mode& raw_mode::operator=(raw_mode&& o) noexcept {
    if (this != &o) {
        restore(active_, previous_, output_active_, previous_output_);
        previous_ = o.previous_;
        previous_output_ = o.previous_output_;
        active_ = std::exchange(o.active_, false);
        output_active_ = std::exchange(o.output_active_, false);
        passes_output_ = o.passes_output_;
    }
    return *this;
}

raw_mode::~raw_mode() { restore(active_, previous_, output_active_, previous_output_); }

result<kept_mode> kept_mode::keep() {
    kept_mode k;
    kal_uintptr in = 0, out = 0;
    if (const int rc = kal_terminal_get_mode(kal_stdin(), &in); rc != kal_ok)
        return std::unexpected(from_kal(rc, "reading the terminal's mode"));
    k.input_ = in;
    k.active_ = true;
    if (kal_terminal_get_mode(kal_stdout(), &out) == kal_ok) {
        k.output_ = out;
        k.output_active_ = true;
    }
    return k;
}

kept_mode::kept_mode(kept_mode&& o) noexcept
    : input_(o.input_), output_(o.output_), active_(std::exchange(o.active_, false)),
      output_active_(std::exchange(o.output_active_, false)) {}

kept_mode& kept_mode::operator=(kept_mode&& o) noexcept {
    if (this != &o) {
        restore(active_, input_, output_active_, output_);
        input_ = o.input_;
        output_ = o.output_;
        active_ = std::exchange(o.active_, false);
        output_active_ = std::exchange(o.output_active_, false);
    }
    return *this;
}

kept_mode::~kept_mode() { restore(active_, input_, output_active_, output_); }

}  // namespace mcpplibs::os::terminal
