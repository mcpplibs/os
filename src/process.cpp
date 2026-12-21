module mcpplibs.os.process;

import std;
import openkal.types;
import openkal.fs;
import openkal.stream;
import openkal.process;
import openkal.timeout;
import mcpplibs.os.platform;
import mcpplibs.os.error;
import mcpplibs.os.env;
import mcpplibs.os.fs;
import mcpplibs.os.channel;
import mcpplibs.os.interrupt;
import mcpplibs.os.terminal;

namespace mcpplibs::os::process {

namespace {

kal_dir as_dir(std::uintptr_t w) { return kal_dir{ static_cast<kal_uintptr>(w) }; }

bool same_name(std::string_view a, std::string_view b, bool fold) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto x = static_cast<unsigned char>(a[i]), y = static_cast<unsigned char>(b[i]);
        if (fold) { x = static_cast<unsigned char>(std::tolower(x)); y = static_cast<unsigned char>(std::tolower(y)); }
        if (x != y) return false;
    }
    return true;
}

// This program's environment with the overrides applied, as `NAME=value'.
std::vector<std::string> environment_for(const spawn_options& o) {
    std::vector<std::string> out = o.clear_env ? std::vector<std::string>{} : env::variables();
    const bool fold = host() == platform::windows;
    for (const auto& [name, value] : o.env) {
        std::erase_if(out, [&](const std::string& e) {
            return same_name(std::string_view(e).substr(0, e.find('=')), name, fold);
        });
        if (value) out.push_back(name + "=" + *value);
    }
    return out;
}

exit_status status_of(int status, int terminated) {
    exit_status out{ status, terminated != 0 };
    if (terminated == kal::process::terminated_limit) out.limit = limit_kind::memory;  // the unit's ceiling (openkal 0.20)
    return out;
}

// OPENKAL 0.27.2 BY VALUE (clause 7.25, 0.4.21): an image's platform group may
// still name openkal 0.27.1, whose headers have neither the names nor the
// field, so the positions and the longer usage record are stated here. An
// implementation of 0.27.1 claims neither property and fills the record's
// first sixteen bytes, as its `self_size' rule says.
constexpr kal_uintptr kNoNetworkProp = kal_uintptr{ 1 } << 20;   // KAL_PROCESS_PROP_NO_NETWORK
constexpr kal_uintptr kJobCpuProp = kal_uintptr{ 1 } << 21;      // KAL_PROCESS_PROP_JOB_CPU
constexpr kal_uintptr kNoNetworkFlag = kal_uintptr{ 1 } << 11;   // KAL_SPAWN_NO_NETWORK
struct unit_record {   // kal_job_usage of 0.27.2
    kal_u32 self_size = sizeof(unit_record), members = 0;
    kal_u64 memory_bytes = 0, cpu_ns = 0;
};
static_assert(sizeof(unit_record) == 24);
int unit_record_of(kal_job job, unit_record& out) {
    out = unit_record{};
    return kal_process_job_usage(job, reinterpret_cast<kal_job_usage*>(&out));
}

// PROCESSOR TIME, SUPERVISED (0.4.20). One thread for every program started
// with a processor limit: every 20 ms it reads each one's time and ends the
// program (its unit, where it has one) once past the limit. A program's entry
// leaves before its handles close (`forget', from the process's destructor).
struct watched {
    kal_process   handle{};
    kal_job       job{};
    bool          has_job = false;
    bool          whole_unit = false;   // the unit's time, not the program's (0.4.21)
    std::uint64_t limit_ns = 0;
    std::atomic<bool> passed{ false };
};
class supervisor {
public:
    void watch(std::shared_ptr<watched> entry) {
        std::lock_guard g(lock_);
        list_.push_back(std::move(entry));
        if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
    }
    void forget(const watched* entry) {
        std::lock_guard g(lock_);
        std::erase_if(list_, [&](const std::shared_ptr<watched>& kept) { return kept.get() == entry; });
    }
    ~supervisor() {
        {
            std::lock_guard g(lock_);
            stopping_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
    }

private:
    void run() {
        std::unique_lock g(lock_);
        while (!stopping_) {
            wake_.wait_for(g, std::chrono::milliseconds(20));
            for (const auto& entry : list_) {
                if (entry->passed.load()) continue;
                kal_program_info info{};
                info.self_size = sizeof info;
                if (kal_process_info(entry->handle, kal::process::info::all, &info) != kal_ok || info.ended != 0) continue;
                std::uint64_t used = info.cpu_ns;
                if (entry->whole_unit) {
                    unit_record unit;
                    if (unit_record_of(entry->job, unit) != kal_ok) continue;
                    used = unit.cpu_ns;
                }
                if (used < entry->limit_ns) continue;
                entry->passed = true;
                if (entry->has_job) kal_process_job_terminate(entry->job);
                else kal_process_terminate(entry->handle);
            }
        }
    }
    std::mutex lock_;
    std::condition_variable wake_;
    std::vector<std::shared_ptr<watched>> list_;
    std::thread thread_;
    bool stopping_ = false;
};
supervisor& processor_supervisor() {
    static supervisor one;
    return one;
}

kal_u64 nanoseconds(std::chrono::milliseconds t) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t).count();
    return static_cast<kal_u64>(ns < 1 ? 1 : ns);
}

// Where a program's stream goes when it is to go nowhere, for an
// implementation that does not give the system's null device at a position
// (before openkal 0.22): a file of the system's own where there is one;
// otherwise a pipe whose far end this program closes (input) or drains
// (output). From 0.22 the start is asked for the device itself
// (`KAL_SPAWN_NULL_*`, process::spawn).
struct null_stream {
    kal_stream child{};
    bool       channel = false;    // `child' is an end this program must release
    kal_file   file{};
};

result<null_stream> open_null(bool for_input) {
    null_stream n;
    if (host() != platform::windows) {
        if (auto l = fs::locate("/dev/null")) {
            const auto flags = for_input ? kal::fs::open::read : kal::fs::open::write;
            if (kal_fs_open(as_dir(l->directory), l->relative.data(), l->relative.size(), flags.bits, &n.file) == kal_ok) {
                n.child = kal::fs::stream_of(n.file);
                return n;
            }
        }
    }
    kal_stream mine{}, theirs{};
    if (const int rc = kal_process_pipe(&mine, &theirs); rc != kal_ok)
        return std::unexpected(from_kal(rc, "making a stream that goes nowhere"));
    n.channel = true;
    if (for_input) {
        n.child = mine;                       // the program reads, and meets the end at once
        kal::process::close_pipe(theirs);
    } else {
        n.child = theirs;                     // the program writes, and a thread discards it
        std::thread([mine] {
            char sink[4096];
            while (kal_stream_read(mine, sink, sizeof sink) > 0) {}
            kal::process::close_pipe(mine);
        }).detach();
    }
    return n;
}

result<std::string> read_chunk(kal_stream s, bool open) {
    if (!open) return std::string{};
    char buf[16384];
    const kal_intptr n = kal_stream_read(s, buf, sizeof buf);
    if (n < 0) {
        if (-n == kal_err_closed) return std::string{};
        return std::unexpected(from_kal(static_cast<int>(-n), "reading a program's output"));
    }
    return std::string(buf, static_cast<std::size_t>(n));
}

result<std::optional<std::string>> read_chunk_for(kal_stream s, bool open, std::chrono::milliseconds t,
                                                   std::atomic<bool>& bounded) {
    if (!open) return std::optional<std::string>{ std::string{} };
    char buf[16384];
    const kal_intptr n = kal_timeout_read(s, buf, sizeof buf, nanoseconds(t));
    if (n < 0) {
        const int code = static_cast<int>(-n);
        if (code == kal_err_again) return std::optional<std::string>{};
        if (code == kal_err_closed) return std::optional<std::string>{ std::string{} };
        if (code == kal_err_not_supported) {
            bounded = false;
            auto r = read_chunk(s, open);
            if (!r) return std::unexpected(r.error());
            return std::optional<std::string>{ std::move(*r) };
        }
        return std::unexpected(from_kal(code, "reading a program's output"));
    }
    return std::optional<std::string>{ std::string(buf, static_cast<std::size_t>(n)) };
}

}  // namespace

namespace {
unit_state unit_state_of(kal_u32 value) {
    return value == kal::process::job_state::empty ? unit_state::empty
         : value == kal::process::job_state::occupied ? unit_state::occupied : unit_state::unknown;
}
}
struct owned_unit::state {
    kal_job job{};
    std::string reference;
    bool sealed = false;
    std::mutex admission;
    ~state() { if (job.h) kal::process::close(job); }
};
owned_unit::owned_unit() = default;
owned_unit::owned_unit(owned_unit&&) noexcept = default;
owned_unit& owned_unit::operator=(owned_unit&&) noexcept = default;
owned_unit::~owned_unit() = default;
bool units_observable() noexcept {
    return (kal::process::properties().bits & kal::process::job_observe.bits) != 0;
}
result<owned_unit> owned_unit::create() {
    auto s = std::make_shared<state>();
    std::string reference(512, '\0'); kal_uintptr used = 0;
    const int rc = kal_process_job_create(&s->job,reference.data(),reference.size(),&used);
    if (rc != kal_ok) return std::unexpected(from_kal(rc,"declaring a process unit"));
    if (used == 0 || used > reference.size()) return std::unexpected(error{errc::io,"invalid process unit reference"});
    reference.resize(used); s->reference = std::move(reference);
    owned_unit result; result.state_ = std::move(s); return result;
}
const std::string& owned_unit::reference() const {
    static const std::string empty;
    return state_ ? state_->reference : empty;
}
result<unit_state> owned_unit::retire(const program& continuation) {
    if (!state_) return std::unexpected(error{errc::invalid,"retiring an empty process unit"});
    std::lock_guard guard(state_->admission); state_->sealed = true;
    kal_u32 observed = kal::process::job_state::unknown;
    const kal_program_identity anchor{continuation.id,continuation.started_ns};
    const int rc = kal_process_job_retire(state_->job,state_->reference.data(),state_->reference.size(),&anchor,&observed);
    if (rc != kal_ok) return std::unexpected(from_kal(rc,"retiring a process unit"));
    return unit_state_of(observed);
}
void owned_unit::terminate() { if (state_) kal_process_job_terminate(state_->job); }
result<void> owned_unit::limit_memory(std::uint64_t bytes) {
    if (!state_) return std::unexpected(error{ errc::invalid, "a ceiling on no unit" });
    if (how_limited(limit_kind::memory) == limited::none)
        return std::unexpected(error{ errc::not_supported, "this system holds no unit to a memory ceiling" });
    if (const int rc = kal_process_job_limit(state_->job, kal::process::limit_memory, bytes); rc != kal_ok)
        return std::unexpected(from_kal(rc, "placing a unit's memory ceiling"));
    return {};
}
result<unit_usage> owned_unit::usage() const {
    if (!state_) return std::unexpected(error{ errc::invalid, "the usage of no unit" });
    unit_record used;
    if (const int rc = unit_record_of(state_->job, used); rc != kal_ok)
        return std::unexpected(from_kal(rc, "asking what a unit uses"));
    unit_usage out{ used.members, used.memory_bytes, std::nullopt };
    if (unit_time()) out.processor = std::chrono::nanoseconds(static_cast<std::int64_t>(used.cpu_ns));
    return out;
}
bool unit_time() noexcept {
    return (kal::process::properties().bits & kJobCpuProp) != 0;
}
bool can_hold_off_network() noexcept {
    return (kal::process::properties().bits & kNoNetworkProp) != 0;
}
limited how_limited(limit_kind kind) noexcept {
    const kal_uintptr props = kal::process::properties().bits;
    if (kind == limit_kind::memory) {
        if ((props & kal::process::job_limit_hard.bits) != 0) return limited::held;
        if ((props & kal::process::job_limit_supervised.bits) != 0) return limited::supervised;
        return limited::none;
    }
    if (kind == limit_kind::processor) {
        // Supervised wherever a program can be ended and its processor time is told: asked of this program once
        // (which has run by now), since openkal states no property for it (an image may report none).
        static const bool told = [] {
            kal_process me{};
            if (kal_process_self(&me) != kal_ok) return false;
            kal_program_info info{};
            info.self_size = sizeof info;
            const int rc = kal_process_info(me, kal::process::info::all, &info);
            kal::process::close(me);
            return rc == kal_ok && info.cpu_ns > 0;
        }();
        return told && (props & kal::process::terminate.bits) != 0 ? limited::supervised : limited::none;
    }
    return limited::none;
}
result<unit_observer> unit_observer::open(std::string_view reference) {
    kal_job job{};
    const int rc = kal_process_job_open(reference.data(),reference.size(),&job);
    if (rc != kal_ok) return std::unexpected(from_kal(rc,"opening a process unit reference"));
    unit_observer result; result.job_ = job.h; result.reference_ = reference; return result;
}
unit_observer::unit_observer(unit_observer&& other) noexcept
    : job_(std::exchange(other.job_,0)), reference_(std::move(other.reference_)) {}
unit_observer& unit_observer::operator=(unit_observer&& other) noexcept {
    if (this != &other) {
        if (job_) kal::process::close(kal_job{job_});
        job_ = std::exchange(other.job_,0); reference_ = std::move(other.reference_);
    }
    return *this;
}
unit_observer::~unit_observer() { if (job_) kal::process::close(kal_job{job_}); }
result<unit_state> unit_observer::observe() const {
    if (!job_) return std::unexpected(error{errc::invalid,"observing an empty process unit reference"});
    kal_u32 observed = kal::process::job_state::unknown;
    const int rc = kal_process_job_observe(kal_job{job_},reference_.data(),reference_.size(),&observed);
    if (rc != kal_ok) return std::unexpected(from_kal(rc,"observing a process unit"));
    return unit_state_of(observed);
}

struct process::state {
    kal_process handle{};
    kal_stream  input{}, output{}, error{};
    bool        input_open = false, output_open = false, error_open = false;
    kal_job     job{};
    bool        has_job = false;
    std::shared_ptr<owned_unit::state> declared;
    std::optional<exit_status> ended;
    std::atomic<bool> bounded{ true };
    std::mutex  write_lock, wait_lock;
    std::atomic<int> enders{ 0 };   // calls that end the program, waiting for wait_lock
    std::shared_ptr<watched> watch;  // its processor limit, supervised (0.4.20)
    exit_status ended_as(int status, int terminated) const {
        exit_status out = status_of(status, terminated);
        if (watch && watch->passed.load()) out.limit = limit_kind::processor;
        return out;
    }
};

process::process() = default;
std::uintptr_t process::link() const noexcept { return state_ ? static_cast<std::uintptr_t>(state_->handle.h) : 0; }
channel::stream process::output_view() const noexcept {
    return channel::stream::view(state_ && state_->output_open ? static_cast<std::uintptr_t>(state_->output.h) : 0);
}
channel::stream process::error_view() const noexcept {
    return channel::stream::view(state_ && state_->error_open ? static_cast<std::uintptr_t>(state_->error.h) : 0);
}
process::process(process&&) noexcept = default;
process& process::operator=(process&&) noexcept = default;

process::~process() {
    if (!state_) return;
    if (state_->watch) processor_supervisor().forget(state_->watch.get());
    close_input();
    if (!state_->ended) {
        if (state_->has_job) kal_process_job_terminate(state_->job);
        else kal_process_terminate(state_->handle);
        int status = 0, terminated = 0;
        kal_process_wait(state_->handle, &status, &terminated);
    }
    if (state_->output_open) kal::process::close_pipe(state_->output);
    if (state_->error_open) kal::process::close_pipe(state_->error);
    if (state_->has_job) kal::process::close(state_->job);
    kal::process::close(state_->handle);
}

bool process::valid() const noexcept { return static_cast<bool>(state_); }

std::uint64_t process::id() const {
    if (!state_) return 0;
    kal_program_info info{};
    info.self_size = sizeof info;
    if (kal_process_info(state_->handle, kal::process::info::id, &info) != kal_ok) return 0;
    return info.id;
}

result<process> process::spawn(const spawn_options& o) {
    if (o.in == stdio::error || o.in == stdio::output)
        return std::unexpected(error{ errc::invalid, "a program's input cannot be an output of this program" });
    if (o.out == stdio::output)
        return std::unexpected(error{ errc::invalid, "a program's output cannot be its own output" });
    // The program, by name or by its place.
    std::filesystem::path program = o.program;
    if (!fs::names_a_place(fs::generic_utf8(o.program))) {
        auto found = env::find_executable(fs::generic_utf8(program));
        if (!found) return std::unexpected(error{ errc::not_found, std::format("{} is not on PATH", fs::generic_utf8(program)) });
        program = *found;
    }
    std::error_code ec;
    program = fs::absolute(program).lexically_normal();
    // A command script on Windows starts through the system's cmd.exe, its
    // arguments held to the interpreter's rule (script::problem); cmd.exe is
    // not a script, so the start below is reached once.
    if (host() == platform::windows && script::is_script(program)) {
        if (!std::filesystem::exists(program, ec))
            return std::unexpected(error{ errc::not_found, std::format("starting {}: no such script", fs::generic_utf8(program)) });
        std::vector<std::string> named{ fs::utf8(program) };
        named.insert(named.end(), o.args.begin(), o.args.end());
        if (auto refused = script::problem(named); !refused.empty())
            return std::unexpected(error{ errc::invalid, std::format("starting {}: {}", fs::generic_utf8(program), refused) });
        auto root = env::get("SystemRoot");
        if (!root || root->empty())
            return std::unexpected(error{ errc::not_found, std::format(
                "starting {}: a command script runs through the system's cmd.exe, and SystemRoot is not set",
                fs::generic_utf8(program)) });
        spawn_options through = o;
        through.program = fs::from_utf8(*root) / "System32" / "cmd.exe";
        through.argv0 = "cmd.exe";
        through.one_string = true;
        through.args = { script::command_line(named) };
        return spawn(through);
    }
    const auto where = fs::locate(program);
    if (!where) return std::unexpected(error{ errc::not_found,
        std::format("starting {}: beneath no directory this program was given", fs::generic_utf8(program)) });

    // THIS PROGRAM'S DIRECTORY, OR THE SYSTEM'S ROOT WHERE IT HAS BEEN REMOVED
    // (0.4.11). A directory removed under this program has no name any more, and
    // a start is not refused for it as a program not found: the program starts
    // at the root of the directory the system's names begin from. Where the C
    // library keeps the name itself (an ok image), the name is still answered,
    // and the directory is found gone only when it is opened.
    const bool own_directory = o.cwd.empty();
    auto cwd_path = o.cwd;
    if (own_directory) {
        cwd_path = std::filesystem::current_path(ec);
        if (ec || cwd_path.empty()) cwd_path = program.root_path();
    }
    auto cwd = fs::locate(cwd_path);
    if (!cwd) return std::unexpected(error{ errc::not_found,
        std::format("starting {}: {} is beneath no directory this program was given",
                    fs::generic_utf8(program), fs::generic_utf8(cwd_path)) });
    kal_dir work = as_dir(cwd->directory);
    bool close_work = false;
    if (cwd->relative != ".") {
        int rc = kal_fs_open_dir(work, cwd->relative.data(), cwd->relative.size(), &work);
        if (rc == kal_err_not_found && own_directory) {
            if (const auto root = fs::locate(program.root_path()); root) {
                cwd = root;
                work = as_dir(cwd->directory);
                rc = cwd->relative == "." ? kal_ok
                   : kal_fs_open_dir(work, cwd->relative.data(), cwd->relative.size(), &work);
            }
        }
        if (rc != kal_ok)
            return std::unexpected(from_kal(rc, std::format("starting {} in {}", fs::generic_utf8(program), fs::generic_utf8(cwd_path))));
        close_work = cwd->relative != ".";
    }
    struct closer { kal_dir d; bool on; ~closer() { if (on) kal::fs::close(d); } } work_guard{ work, close_work };

    auto s = std::make_unique<state>();
    std::vector<kal_stream> release;                 // the program's ends, released after the start
    std::vector<null_stream> nulls;
    // THE SYSTEM'S NULL DEVICE AT A POSITION (openkal 0.22): asked of the start
    // where the implementation states it, so nothing here holds a pipe or a
    // thread for a program whose stream goes nowhere.
    const bool device = (kal::process::properties().bits & kal::process::null_streams.bits) != 0;
    kal_uintptr null_at = 0;
    kal_stream child_in{}, child_out{}, child_err{};
    auto fail_streams = [&](const error& e) {
        for (auto st : release) kal::process::close_pipe(st);
        if (s->input_open) kal::process::close_pipe(s->input);
        if (s->output_open) kal::process::close_pipe(s->output);
        if (s->error_open) kal::process::close_pipe(s->error);
        return std::unexpected(e);
    };
    // A CHANNEL AT THE INPUT (openkal 0.26.3): the endpoint as the stream it is,
    // which the start conveys as it conveys any stream; the endpoint is the caller's.
    if (o.input_channel) {
        if (o.in != stdio::inherit)
            return fail_streams(error{ errc::invalid, std::format(
                "starting {}: its input is either a channel or a stream, and both were asked for", fs::generic_utf8(program)) });
        if (!*o.input_channel)
            return fail_streams(error{ errc::invalid, std::format(
                "starting {}: the channel for its input is not held", fs::generic_utf8(program)) });
        child_in = kal_stream{ channel::detail::stream_of(*o.input_channel) };
        if (child_in.h == 0)
            return fail_streams(error{ errc::not_supported, std::format(
                "starting {}: this program has no channels to place", fs::generic_utf8(program)) });
    }
    // STREAMS THE CALLER HOLDS (0.4.13), each taking its position whatever
    // `stdio' says there; they stay the caller's, so nothing here releases them.
    const struct { const channel::stream* s; const char* where; } given[] = {
        { o.in_stream, "input" }, { o.out_stream, "output" }, { o.err_stream, "error output" } };
    for (const auto& g : given)
        if (g.s != nullptr && !*g.s)
            return fail_streams(error{ errc::invalid, std::format(
                "starting {}: the stream for its {} is not held", fs::generic_utf8(program), g.where) });
    if (o.in_stream && o.input_channel)
        return fail_streams(error{ errc::invalid, std::format(
            "starting {}: its input is either a channel or a stream, and both were asked for", fs::generic_utf8(program)) });
    const stdio in_how = o.in_stream ? stdio::inherit : o.in;
    const stdio out_how = o.out_stream ? stdio::inherit : o.out;
    const stdio err_how = o.err_stream ? stdio::inherit : o.err;
    if (o.in_stream) child_in = kal_stream{ o.in_stream->handle() };
    if (o.out_stream) child_out = kal_stream{ o.out_stream->handle() };
    // A channel is one way: the first end reads what the second writes.
    if (in_how == stdio::pipe) {
        if (const int rc = kal_process_pipe(&child_in, &s->input); rc != kal_ok)
            return fail_streams(from_kal(rc, "making the program's input"));
        s->input_open = true; release.push_back(child_in);
    } else if (in_how == stdio::null && device) {
        null_at |= kal::process::null_in_flag.bits;
    } else if (in_how == stdio::null) {
        auto n = open_null(true);
        if (!n) return fail_streams(n.error());
        child_in = n->child; nulls.push_back(*n);
    }
    if (out_how == stdio::pipe) {
        if (const int rc = kal_process_pipe(&s->output, &child_out); rc != kal_ok)
            return fail_streams(from_kal(rc, "making the program's output"));
        s->output_open = true; release.push_back(child_out);
    } else if (out_how == stdio::null && device) {
        null_at |= kal::process::null_out_flag.bits;
    } else if (out_how == stdio::null) {
        auto n = open_null(false);
        if (!n) return fail_streams(n.error());
        child_out = n->child; nulls.push_back(*n);
    } else if (out_how == stdio::error) {
        child_out = kal_stderr();
    }
    if (o.err_stream) {
        child_err = kal_stream{ o.err_stream->handle() };
    } else if (err_how == stdio::output) {
        if (out_how == stdio::inherit && !o.out_stream) child_err = kal_stdout();
        else if (null_at & kal::process::null_out_flag.bits) null_at |= kal::process::null_err_flag.bits;
        else child_err = child_out;
    } else if (err_how == stdio::pipe) {
        if (const int rc = kal_process_pipe(&s->error, &child_err); rc != kal_ok)
            return fail_streams(from_kal(rc, "making the program's error output"));
        s->error_open = true; release.push_back(child_err);
    } else if (err_how == stdio::null && device) {
        null_at |= kal::process::null_err_flag.bits;
    } else if (err_how == stdio::null) {
        auto n = open_null(false);
        if (!n) return fail_streams(n.error());
        child_err = n->child; nulls.push_back(*n);
    } else if (err_how == stdio::error) {
        child_err = kal_stderr();
    }

    // The vector, the first element in the system's own spelling: a program
    // that reads its own command line takes a forward slash for a switch.
    std::string first = o.argv0.value_or(fs::utf8(program));
    if (!o.argv0 && host() == platform::windows) std::ranges::replace(first, '/', '\\');
    std::vector<std::string> argv_storage{ std::move(first) };
    for (const auto& a : o.args) argv_storage.push_back(a);
    std::vector<const char*> argv; std::vector<kal_uintptr> argv_lens;
    for (const auto& a : argv_storage) { argv.push_back(a.data()); argv_lens.push_back(a.size()); }

    const auto environment = environment_for(o);
    std::vector<const char*> envp; std::vector<kal_uintptr> envp_lens;
    for (const auto& e : environment) { envp.push_back(e.data()); envp_lens.push_back(e.size()); }

    const kal_uintptr props = kal::process::properties().bits;
    const bool bind = o.bound_lifetime && (props & kal::process::bound_lifetime.bits) != 0;
    if (o.one_string && (props & kal::process::one_string.bits) == 0)
        return fail_streams(error{ errc::not_supported,
            std::format("starting {}: a program here receives a vector, not one string", fs::generic_utf8(program)) });
    // THE DIRECTORIES THE PROGRAM RECEIVES (0.2.8, openkal 0.23), each opened
    // and given the rights asked for, and released once the program started.
    struct granted {
        std::vector<kal_dir> dirs;
        std::vector<kal_file> records;
        std::vector<kal_preopen> preopens;
        ~granted() {
            for (auto d : dirs) kal::fs::close(d);
            for (auto f : records) kal::fs::close(f);
        }
    } g;
    if (o.grants) {
        if ((props & kal::process::grant_dir.bits) == 0)
            return fail_streams(error{ errc::not_supported,
                std::format("starting {}: this system grants a started program no directories", fs::generic_utf8(program)) });
        g.preopens.reserve(o.grants->size());
        for (const auto& gr : *o.grants) {
            const auto at = fs::locate(fs::absolute(gr.path).lexically_normal());
            if (!at) return fail_streams(error{ errc::not_found,
                std::format("granting {}: beneath no directory this program was given", fs::generic_utf8(gr.path)) });
            kal_dir d{};
            if (const int rc = kal_fs_open_dir(as_dir(at->directory), at->relative.data(), at->relative.size(), &d); rc != kal_ok)
                return fail_streams(from_kal(rc, std::format("granting {}", fs::generic_utf8(gr.path))));
            g.dirs.push_back(d);
            kal_dir_rights rights{};
            rights.self_size = sizeof rights;
            if (gr.read_only) rights.flags |= kal::fs::dir_read_only.bits;
            if (gr.unchanging) rights.flags |= kal::fs::dir_unchanging.bits;
            if (!gr.record.empty()) {
                const auto r = fs::locate(fs::absolute(gr.record).lexically_normal());
                if (!r) return fail_streams(error{ errc::not_found,
                    std::format("recording {}: beneath no directory this program was given", fs::generic_utf8(gr.record)) });
                kal_file rec{};
                const auto how_open = kal::fs::open::write | kal::fs::open::create | kal::fs::open::append;
                if (const int rc = kal_fs_open(as_dir(r->directory), r->relative.data(), r->relative.size(), how_open.bits, &rec); rc != kal_ok)
                    return fail_streams(from_kal(rc, std::format("recording {}", fs::generic_utf8(gr.record))));
                g.records.push_back(rec);
                rights.flags |= kal::fs::dir_recorded.bits;
                rights.record = rec;
            }
            if (rights.flags != 0) {
                if ((kal_fs_props(d) & kal::fs::attenuate.bits) == 0)
                    return fail_streams(error{ errc::not_supported,
                        std::format("granting {}: this system cannot hold a directory to rights", fs::generic_utf8(gr.path)) });
                kal_dir held{};
                if (const int rc = kal_fs_dir_attenuate(d, &rights, &held); rc != kal_ok)
                    return fail_streams(from_kal(rc, std::format("granting {}", fs::generic_utf8(gr.path))));
                g.dirs.push_back(held);
                d = held;
            }
            g.preopens.push_back(kal_preopen{ d, gr.name.data(), gr.name.size() });
        }
    }
    if (o.confine && (props & kal::process::confine.bits) == 0)
        return fail_streams(error{ errc::not_supported,
            std::format("starting {}: this system cannot hold a program to its grants", fs::generic_utf8(program)) });
    if (o.no_network && (props & kNoNetworkProp) == 0)
        return fail_streams(error{ errc::not_supported,
            std::format("starting {}: this system cannot hold a program off the network", fs::generic_utf8(program)) });
    const kal_uintptr preference =
          o.preference == resources::balanced    ? kal::process::balanced_flag.bits
        : o.preference == resources::performance ? kal::process::performance_flag.bits
        : o.preference == resources::economy     ? kal::process::economy_flag.bits : kal_uintptr{ 0 };
    kal_spawn how{ as_dir(where->directory), work, nullptr,
                   o.grants ? g.preopens.data() : nullptr, o.grants ? g.preopens.size() : 0,
                   (bind ? kal::process::bound_lifetime_flag.bits : kal_uintptr{ 0 })
                   | (o.one_string ? kal::process::one_string_flag.bits : kal_uintptr{ 0 })
                   | (o.confine ? kal::process::confine_flag.bits : kal_uintptr{ 0 })
                   | (o.no_network ? kNoNetworkFlag : kal_uintptr{ 0 })
                   | (o.foreground ? detail::terminal().foreground_flag : kal_uintptr{ 0 })
                   | (o.no_terminal ? detail::terminal().no_terminal_flag : kal_uintptr{ 0 })
                   | preference | null_at };
    std::unique_lock<std::mutex> admission;
    if (o.declared_unit) {
        if (o.own_unit || !o.declared_unit->state_)
            return fail_streams(error{errc::invalid,"a declared process unit conflicts with own_unit or is empty"});
        s->declared = o.declared_unit->state_;
        admission = std::unique_lock(s->declared->admission);
        if (s->declared->sealed)
            return fail_streams(error{errc::closed,"a retired process unit accepts no new program"});
    }
    // WHAT IT MAY USE (0.4.20): a memory ceiling is a unit's, so it needs one; a
    // limit this system cannot hold is refused, never ignored.
    if (o.limit.memory) {
        if (!o.own_unit && !o.declared_unit)
            return fail_streams(error{ errc::invalid, std::format(
                "starting {}: a memory limit is a unit's, and none was asked for (own_unit or declared_unit)", fs::generic_utf8(program)) });
        if (how_limited(limit_kind::memory) == limited::none)
            return fail_streams(error{ errc::not_supported, std::format(
                "starting {}: this system holds no program to a memory ceiling", fs::generic_utf8(program)) });
    }
    if (o.limit.memory && o.own_unit && (props & kal::process::job.bits) == 0)
        return fail_streams(error{ errc::not_supported, std::format(
            "starting {}: this system gives a program no unit to hold to a ceiling", fs::generic_utf8(program)) });
    if (o.limit.processor && how_limited(limit_kind::processor) == limited::none)
        return fail_streams(error{ errc::not_supported, std::format(
            "starting {}: this system cannot end a program past a processor time", fs::generic_utf8(program)) });
    if (o.limit.memory && s->declared)
        if (const int rc = kal_process_job_limit(s->declared->job, kal::process::limit_memory, *o.limit.memory); rc != kal_ok)
            return fail_streams(from_kal(rc, std::format("starting {}: placing its unit's memory ceiling", fs::generic_utf8(program))));
    kal_job job{};
    const bool unit = o.own_unit && (props & kal::process::job.bits) != 0;
    if (unit) how.job = &job;
    else if (s->declared) how.job = &s->declared->job;
    // A TERMINAL'S FOREGROUND, AND NONE (openkal 0.26.3): asked of a system that
    // cannot is refused rather than ignored; the foreground needs a unit.
    if (o.foreground && (props & detail::terminal().foreground_prop) == 0)
        return fail_streams(error{ errc::not_supported, std::format(
            "starting {}: this system cannot give a program the terminal's foreground", fs::generic_utf8(program)) });
    if (o.no_terminal && (props & detail::terminal().no_terminal_prop) == 0)
        return fail_streams(error{ errc::not_supported, std::format(
            "starting {}: this system cannot start a program without a controlling terminal", fs::generic_utf8(program)) });
    if (o.foreground && how.job == nullptr)
        return fail_streams(error{ errc::invalid, std::format(
            "starting {}: the terminal's foreground is given to a unit, and none was asked for", fs::generic_utf8(program)) });
    const kal_spawn_streams streams{ child_in, child_out, child_err };

    const int rc = kal_process_spawn(&how, where->relative.data(), where->relative.size(),
                                     argv.data(), argv_lens.data(), argv.size(),
                                     envp.data(), envp_lens.data(), envp.size(),
                                     &streams, &s->handle);
    for (auto st : release) kal::process::close_pipe(st);
    release.clear();
    for (auto& n : nulls) {
        if (n.file.h) kal::fs::close(n.file);
        else if (n.channel && n.child.h) kal::process::close_pipe(n.child);
    }
    if (rc == kal_err_no_space) {
        // The system refused the start for the size of what it was given
        // (openkal 0.26, clause 7.6); the two sizes are what a caller acts upon.
        std::size_t argument_bytes = 0, variable_bytes = 0;
        for (const auto n : argv_lens) argument_bytes += n;
        for (const auto n : envp_lens) variable_bytes += n;
        return fail_streams(from_kal(rc, std::format(
            "starting {} with {} arguments of {} bytes and {} variables of {} bytes",
            fs::generic_utf8(program), argv.size(), argument_bytes, envp.size(), variable_bytes)));
    }
    if (rc != kal_ok) return fail_streams(from_kal(rc, std::format("starting {}", fs::generic_utf8(program))));
    if (unit) { s->job = job; s->has_job = true; }
    if (o.limit.memory && unit)
        if (const int rc = kal_process_job_limit(s->job, kal::process::limit_memory, *o.limit.memory); rc != kal_ok) {
            // Not left running unbounded: ended, waited for and let go.
            process unbounded;
            unbounded.state_ = std::move(s);
            unbounded.kill();
            (void)unbounded.wait();
            return std::unexpected(from_kal(rc, std::format("starting {}: placing its unit's memory ceiling", fs::generic_utf8(program))));
        }
    if (o.limit.processor) {
        auto entry = std::make_shared<watched>();
        entry->handle = s->handle;
        entry->job = s->declared ? s->declared->job : s->job;
        entry->has_job = s->declared || s->has_job;
        entry->whole_unit = entry->has_job && unit_time();
        const auto ns = o.limit.processor->count();
        entry->limit_ns = ns < 0 ? 0 : static_cast<std::uint64_t>(ns);
        s->watch = entry;
        processor_supervisor().watch(std::move(entry));
    }
    process p;
    p.state_ = std::move(s);
    return p;
}

result<void> process::write(std::string_view bytes) {
    if (!state_ || !state_->input_open) return std::unexpected(error{ errc::closed, "writing to a program's input" });
    std::lock_guard g(state_->write_lock);
    std::size_t done = 0;
    while (done < bytes.size()) {
        const kal_intptr n = kal_stream_write(state_->input, bytes.data() + done, bytes.size() - done);
        if (n <= 0) return std::unexpected(from_kal(n < 0 ? static_cast<int>(-n) : kal_err_io, "writing to a program's input"));
        done += static_cast<std::size_t>(n);
    }
    return {};
}

void process::close_input() {
    if (!state_) return;
    std::lock_guard g(state_->write_lock);
    if (state_->input_open) { kal::process::close_pipe(state_->input); state_->input_open = false; }
}

result<std::string> process::read_output() {
    if (!state_) return std::string{};
    return read_chunk(state_->output, state_->output_open);
}
result<std::string> process::read_error() {
    if (!state_) return std::string{};
    return read_chunk(state_->error, state_->error_open);
}
result<std::optional<std::string>> process::read_output_for(std::chrono::milliseconds t) {
    if (!state_) return std::optional<std::string>{ std::string{} };
    return read_chunk_for(state_->output, state_->output_open, t, state_->bounded);
}
result<std::optional<std::string>> process::read_error_for(std::chrono::milliseconds t) {
    if (!state_) return std::optional<std::string>{ std::string{} };
    return read_chunk_for(state_->error, state_->error_open, t, state_->bounded);
}

result<exit_status> process::wait() {
    if (!state_) return std::unexpected(error{ errc::invalid, "waiting for no program" });
    // In slices, the lock given up between them (0.4.13): a program waited for
    // in one thread is ended from another (`terminate', `kill') without that
    // call waiting for the end it asks for. Where the system cannot wait with
    // a bound, one wait as before.
    for (;;) {
        {
            std::lock_guard g(state_->wait_lock);
            if (state_->ended) return *state_->ended;
            int status = 0, terminated = 0;
            int rc = kal_timeout_wait_process(state_->handle, nanoseconds(std::chrono::milliseconds(50)),
                                              &status, &terminated);
            if (rc == kal_err_not_supported) rc = kal_process_wait(state_->handle, &status, &terminated);
            if (rc != kal_err_again) {
                if (rc != kal_ok) return std::unexpected(from_kal(rc, "waiting for a program"));
                state_->ended = state_->ended_as(status, terminated);
                return *state_->ended;
            }
        }
        if (state_->enders.load() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

result<std::optional<exit_status>> process::wait_for(std::chrono::milliseconds t) {
    if (!state_) return std::unexpected(error{ errc::invalid, "waiting for no program" });
    std::lock_guard g(state_->wait_lock);
    if (state_->ended) return std::optional<exit_status>{ *state_->ended };
    int status = 0, terminated = 0;
    const int rc = kal_timeout_wait_process(state_->handle, nanoseconds(t), &status, &terminated);
    if (rc == kal_err_again) return std::optional<exit_status>{};
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "waiting for a program"));
    state_->ended = state_->ended_as(status, terminated);
    return std::optional<exit_status>{ *state_->ended };
}

result<std::optional<exit_status>> process::try_wait() { return wait_for(std::chrono::milliseconds(0)); }

void process::terminate() {
    if (!state_) return;
    ++state_->enders;
    struct done { std::atomic<int>& n; ~done() { --n; } } leaving{ state_->enders };
    std::lock_guard g(state_->wait_lock);
    if (!state_->ended) kal_process_terminate(state_->handle);
}

void process::kill() {
    if (!state_) return;
    ++state_->enders;
    struct done { std::atomic<int>& n; ~done() { --n; } } leaving{ state_->enders };
    std::lock_guard g(state_->wait_lock);
    if (state_->ended) return;
    if (state_->declared) kal_process_job_terminate(state_->declared->job);
    else if (state_->has_job) kal_process_job_terminate(state_->job);
    else kal_process_terminate(state_->handle);
}

bool process::reads_bounded() const noexcept { return !state_ || state_->bounded.load(); }

void process::end_unit() {
    if (!state_) return;
    if (state_->declared) kal_process_job_terminate(state_->declared->job);
    else if (state_->has_job) kal_process_job_terminate(state_->job);
}

void process::detach() {
    if (!state_) return;
    // A program let go is no longer supervised: its handle closes here.
    if (state_->watch) processor_supervisor().forget(state_->watch.get());
    close_input();
    if (state_->output_open) kal::process::close_pipe(state_->output);
    if (state_->error_open) kal::process::close_pipe(state_->error);
    if (state_->has_job) kal::process::close(state_->job);
    kal::process::close(state_->handle);
    state_.reset();
}

result<output> run(spawn_options options, std::string_view input) {
    if (!input.empty()) options.in = stdio::pipe;
    options.out = stdio::pipe;
    options.err = stdio::pipe;
    auto p = process::spawn(options);
    if (!p) return std::unexpected(p.error());
    output out;
    std::jthread feeder;
    if (!input.empty()) {
        feeder = std::jthread([&p, input] { (void)p->write(input); p->close_input(); });
    } else {
        p->close_input();
    }
    std::jthread err_reader([&p, &out] {
        for (;;) { auto c = p->read_error(); if (!c || c->empty()) break; out.err += *c; }
    });
    for (;;) { auto c = p->read_output(); if (!c || c->empty()) break; out.out += *c; }
    err_reader.join();
    if (feeder.joinable()) feeder.join();
    auto st = p->wait();
    if (!st) return std::unexpected(st.error());
    out.status = *st;
    return out;
}

namespace {
// One output of a bounded run, read by a thread of its own in slices, so that
// the run can stop it once the program has ended and the drain has passed.
struct capture {
    std::mutex  lock;
    std::string data;
    std::size_t limit = 0;
    bool        truncated = false;
};
struct collection {
    std::mutex              lock;
    std::condition_variable changed;
    int                     open = 2;
    std::atomic<bool>       stop{ false };
};
constexpr std::chrono::milliseconds read_slice{ 50 };

void collect(std::shared_ptr<process> p, std::shared_ptr<capture> into,
             std::shared_ptr<collection> all, bool output) {
    while (!all->stop.load(std::memory_order_relaxed)) {
        auto chunk = output ? p->read_output_for(read_slice) : p->read_error_for(read_slice);
        if (!chunk) break;               // the stream failed: nothing more arrives
        if (!chunk->has_value()) continue;
        if ((*chunk)->empty()) break;    // its end
        std::lock_guard g(into->lock);
        if (into->data.size() >= into->limit) { into->truncated = true; continue; }
        const std::size_t room = into->limit - into->data.size();
        if ((*chunk)->size() > room) {
            into->data.append((*chunk)->data(), room);
            into->truncated = true;
        } else {
            into->data += **chunk;
        }
    }
    {
        std::lock_guard g(all->lock);
        --all->open;
    }
    all->changed.notify_all();
}
}  // namespace

result<bounded_output> run(spawn_options options, const bounds& limits, std::string_view input) {
    options.in = stdio::pipe;
    options.out = stdio::pipe;
    options.err = stdio::pipe;
    options.own_unit = true;
    const auto started = std::chrono::steady_clock::now();
    auto spawned = process::spawn(options);
    if (!spawned) return std::unexpected(spawned.error());
    auto p = std::make_shared<process>(std::move(*spawned));
    if (!input.empty()) (void)p->write(input);
    p->close_input();

    auto out = std::make_shared<capture>();
    out->limit = limits.out_limit;
    auto err = std::make_shared<capture>();
    err->limit = limits.err_limit;
    auto all = std::make_shared<collection>();
    std::thread(collect, p, out, all, true).detach();
    std::thread(collect, p, err, all, false).detach();

    bounded_output result;
    auto waited = p->wait_for(limits.hard);
    if (!waited) return std::unexpected(waited.error());
    if (!waited->has_value()) {
        result.timed_out = true;
        p->terminate();                                   // asked
        (void)p->wait_for(limits.grace);
        p->end_unit();
        auto ended = p->wait();
        result.status = ended ? *ended : exit_status{ -1, true };
    } else {
        result.status = **waited;
    }
    {
        std::unique_lock g(all->lock);
        all->changed.wait_for(g, limits.drain, [&] { return all->open == 0; });
        result.held_open = all->open != 0;
    }
    if (result.held_open) {
        p->end_unit();                                    // the program is gone; its unit is not
        all->stop.store(true, std::memory_order_relaxed);
        std::unique_lock g(all->lock);
        all->changed.wait_for(g, read_slice * 4, [&] { return all->open == 0; });
    }
    {
        std::lock_guard g(out->lock);
        result.out = out->data;
        result.out_truncated = out->truncated;
    }
    {
        std::lock_guard g(err->lock);
        result.err = err->data;
        result.err_truncated = err->truncated;
    }
    result.duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
    return result;
}

result<void> exec(spawn_options o) {
    if (o.in != stdio::inherit || o.out != stdio::inherit || o.err != stdio::inherit)
        return std::unexpected(error{ errc::invalid,
            "a program this one becomes has this program's own streams" });
    std::filesystem::path program = o.program;
    if (!fs::names_a_place(fs::generic_utf8(o.program))) {
        auto found = env::find_executable(fs::generic_utf8(program));
        if (!found) return std::unexpected(error{ errc::not_found, std::format("{} is not on PATH", fs::generic_utf8(program)) });
        program = *found;
    }
    program = fs::absolute(program).lexically_normal();
    std::vector<std::string> argv{ o.argv0.value_or(fs::utf8(program)) };
    for (const auto& a : o.args) argv.push_back(a);
    if (auto r = sys::replace_image(program, argv, environment_for(o), o.cwd);
        r || r.error().code != errc::not_supported)
        return r;   // returned: the image was not replaced
    // No replacement here: the program runs in a unit bound to this one, and
    // this one ends as it ended. The unit is given what a replaced image keeps
    // (0.4.15). The terminal's foreground, where this program holds it: in a
    // unit of its own the program was stopped the first time it read the
    // terminal, and the terminal's interrupt reached this program instead of
    // it. And a request to end this program, passed on: a system that cannot
    // bind a lifetime (macOS refuses KAL_SPAWN_BOUND_LIFETIME) left the program
    // running after Ctrl-C or a termination of this one (measured with mcpp's
    // ok image on macos-15, 2026-12-19). An end this program cannot observe (a
    // kill) is passed on only where the system binds the lifetime.
    o.own_unit = true;
    o.bound_lifetime = true;
    o.program = program;
    o.foreground = terminal::interactive(terminal::stream::in) && terminal::foreground(terminal::stream::in);
    const bool passes = interrupt::available();
    if (passes) (void)interrupt::requested();   // the request is taken over before the program starts
    auto p = process::spawn(o);
    if (!p && o.foreground && p.error().code == errc::not_supported) {
        o.foreground = false;
        p = process::spawn(o);
    }
    if (!p) return std::unexpected(p.error());
    std::optional<exit_status> ended;
    bool passed = false;
    while (!ended) {
        if (!passes) {
            auto st = p->wait();
            if (!st) return std::unexpected(st.error());
            ended = *st;
            break;
        }
        auto st = p->wait_for(std::chrono::milliseconds(50));
        if (!st) return std::unexpected(st.error());
        if (*st) ended = **st;
        else if (!passed && interrupt::requested()) { p->terminate(); passed = true; }
    }
    if (o.foreground) {
        p->detach();
        (void)take_foreground();
    }
    // This program ends as the program ended. Ended by the request this one passed on, it ends as
    // that request ends a program (a shell sees 130 or 143). Otherwise with the program's status,
    // where a program a signal ended has the number a shell reports for it, 128 + n: the bare
    // number (2 for an interrupt, 15 for a termination) read as an ordinary failure (0.4.17). A
    // Windows program's status is its code either way.
    if (passed && ended->by_environment) interrupt::end_as_requested();
    std::exit(host() == platform::windows ? ended->code : ended->shell_code());
}

result<program> self() {
    kal_process me{};
    if (const int rc = kal_process_self(&me); rc != kal_ok) return std::unexpected(from_kal(rc, "naming this program"));
    kal_program_info info{};
    info.self_size = sizeof info;
    const int rc = kal_process_info(me, kal::process::info::all, &info);
    kal::process::close(me);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "naming this program"));
    return program{ info.id, info.started_ns };
}

result<usage> resources(of who) { return sys::resources(who); }

namespace script {

bool is_script(const std::filesystem::path& program) {
    auto ext = fs::utf8(program.extension());
    for (auto& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".bat" || ext == ".cmd";
}

std::string interpreter_problem(std::span<const std::string> args) {
    constexpr std::string_view syntax = "%^&|<>\"\r\n";
    for (std::size_t i = 0; i < args.size(); ++i)
        if (const auto at = args[i].find_first_of(syntax); at != std::string::npos) {
            const char c = args[i][at];
            const auto shown = c == '\r' ? std::string("a carriage return")
                             : c == '\n' ? std::string("a line feed")
                             : std::format("`{}`", c);
            return std::format("argument {} ('{}') holds {}, which the command interpreter reads as its own syntax",
                               i + 1, args[i], shown);
        }
    return {};
}

std::string problem(std::span<const std::string> argv) {
    if (argv.empty() || !is_script(fs::from_utf8(argv.front()))) return {};
    auto found = interpreter_problem(argv.subspan(1));
    if (!found.empty())
        found += std::format("; {} is a command script, which receives its arguments through cmd.exe",
                             fs::utf8(fs::from_utf8(argv.front()).filename()));
    return found;
}

std::string command_line(std::span<const std::string> argv) {
    std::string inner;
    for (std::size_t i = 0; i < argv.size(); ++i) {
        if (i) inner += ' ';
        const auto& arg = argv[i];
        if (i == 0 || arg.empty() || arg.find_first_of(" \t,;=") != std::string::npos)
            inner += '"' + arg + '"';
        else
            inner += arg;
    }
    return "/d /v:off /s /c \"" + inner + "\"";
}

}  // namespace script

result<void> take_foreground() {
    if ((kal::process::properties().bits & detail::terminal().foreground_prop) == 0)
        return std::unexpected(error{ errc::not_supported, "this system has no terminal foreground to take back" });
    if (const int rc = detail::take_foreground(); rc != kal_ok)
        return std::unexpected(from_kal(rc, "taking the terminal's foreground back"));
    return {};
}

result<program_info> describe(std::uint64_t id) {
    kal_process p{};
    if (const int rc = kal_process_open_id(id, &p); rc != kal_ok)
        return std::unexpected(from_kal(rc, std::format("asking about program {}", id)));
    kal_program_info info{};
    info.self_size = sizeof info;
    const int rc = kal_process_info(p, kal::process::info::all, &info);
    kal::process::close(p);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, std::format("asking about program {}", id)));
    return program_info{ program{ info.id, info.started_ns }, info.cpu_ns, info.ended != 0 };
}

bool alive(const program& p) {
    auto d = describe(p.id);
    if (!d || d->ended) return false;
    return p.started_ns == 0 || d->who.started_ns == 0 || d->who.started_ns == p.started_ns;
}

std::vector<thread_info> threads(std::uint64_t id) {
    std::vector<thread_info> out;
    if (host() != platform::linux || id == 0) return out;
    // /proc/<id>/task/<tid>/stat: `<tid> (<name>) <state> ...', utime and stime
    // the 12th and 13th fields after the name, in ticks of USER_HZ (100).
    constexpr std::uint64_t ns_per_tick = 10'000'000;
    const auto number = [](std::string_view text) -> std::optional<std::uint64_t> {
        std::uint64_t v = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
        if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
        return v;
    };
    std::error_code ec;
    const std::filesystem::path tasks = std::format("/proc/{}/task", id);
    for (std::filesystem::directory_iterator it(tasks, ec), end; !ec && it != end; it.increment(ec)) {
        const auto stat = fs::read(it->path() / "stat");
        if (!stat) continue;
        const auto open = stat->find('(');
        const auto close = stat->rfind(')');
        if (open == std::string::npos || close == std::string::npos || close < open || close + 2 >= stat->size()) continue;
        std::vector<std::string_view> fields;
        std::string_view rest = std::string_view(*stat).substr(close + 2);
        while (!rest.empty()) {
            const auto space = rest.find(' ');
            if (const auto field = rest.substr(0, space); !field.empty()) fields.push_back(field);
            rest = space == std::string_view::npos ? std::string_view{} : rest.substr(space + 1);
        }
        if (fields.size() < 13) continue;
        const auto tid = number(std::string_view(*stat).substr(0, open > 0 ? open - 1 : 0));
        const auto user = number(fields[11]);
        const auto system = number(fields[12]);
        if (!tid || !user || !system) continue;
        out.push_back(thread_info{ *tid, stat->substr(open + 1, close - open - 1), (*user + *system) * ns_per_tick });
    }
    return out;
}

}  // namespace mcpplibs::os::process
