// mcpplibs.os.process --- starting programs, speaking to them, and ending them.
//
// Composed of openkal.process and openkal.timeout (part 2 §4): the argument
// vector arrives unaltered, the started program receives the three streams and
// nothing else, a unit ends with everything its members started, and a bound
// lifetime ends a started program with this one. The convenience here is the
// composition --- a program found on PATH, an environment stated as overrides,
// pipes made and closed in the right order, both outputs read at once.
export module mcpplibs.os.process;

import std;
export import mcpplibs.os.error;
import mcpplibs.os.channel;

export namespace mcpplibs::os::process {

// What a started program's stream is: this program's own, a pipe to this
// program, the null device, (`error') this program's standard error --- for a
// program whose standard output carries a protocol, where what a child writes
// may not reach it --- or (`output', for the error stream only) the stream the
// program's standard output is: one pipe carries both, in the order written,
// which is the order a person reads a compiler's diagnostics in.
enum class stdio { inherit, pipe, null, error, output };

// A DIRECTORY A STARTED PROGRAM RECEIVES (openkal 0.23): the name it knows it
// by, the directory, and what it may do beneath it. A program that reaches
// files only through what it was given is held to these by openkal; one
// started with `confine' is held to them by the system as well.
struct grant {
    // The name, normally the directory's absolute path, by which the program
    // resolves an absolute name beneath it.
    std::string name;
    std::filesystem::path path;
    // Nothing beneath is created, written, removed or renamed.
    bool read_only = false;
    // The caller states that nothing beneath changes while the program runs,
    // so the implementation may keep what it read of it.
    bool unchanging = false;
    // Each name the program reaches beneath, and whether it was there, is
    // appended to this file (openkal's record: `r', `w', `s', `a', `l' and the
    // name, then `e' when the program ends); empty for none.
    std::filesystem::path record;
};

// What a started program spends its machine's resources for (openkal 0.23).
enum class resources { unstated, balanced, performance, economy };

// WHAT A STARTED PROGRAM MAY USE (0.4.20): memory, held on its unit through
// openkal's unit limit (0.20, clause 11 entry 43) --- the whole unit is ended
// when it passes, as openkal ends it --- and processor time, its own user and
// system time, which this module supervises: it reads the program's time every
// 20 ms and ends the program (its unit, where it has one) once past the limit.
// `exit_status::limit' says which limit ended a program.
enum class limit_kind { none, memory, processor };
struct limits {
    // Bytes, as the unit's usage counts them (resident, footprint or committed:
    // the environment's, as openkal states). Needs a unit: `own_unit' or a
    // `declared_unit' (errc::invalid without one; a declared unit takes it as
    // its ceiling).
    std::optional<std::uint64_t> memory;
    // Processor time, user and system: the program's own; and where it runs in
    // a unit (`own_unit', `declared_unit') and the system tells a unit's time
    // (openkal 0.27.2, `unit_time()'), the unit's --- every program it started,
    // those that ended included (0.4.21).
    std::optional<std::chrono::nanoseconds> processor;
};
// How this environment holds a kind of limit: by the system (`held'), by
// observing and ending (`supervised'), or not at all (`none', and a start that
// asks for it is errc::not_supported).
enum class limited { none, supervised, held };
limited how_limited(limit_kind kind) noexcept;
// What a unit uses now: its programs and their memory, as openkal counts it.
struct unit_usage {
    std::uint32_t members = 0;
    std::uint64_t memory = 0;
    // The processor time of every program the unit has held, those that ended
    // included, where the system tells it (`unit_time()', openkal 0.27.2).
    std::optional<std::chrono::nanoseconds> processor;
};
// Whether this system tells a unit's processor time (openkal 0.27.2,
// KAL_PROCESS_PROP_JOB_CPU), so that a processor limit covers the programs a
// unit's member starts (0.4.21).
bool unit_time() noexcept;
// Whether this system can start a program off the network (`no_network', 0.4.21).
bool can_hold_off_network() noexcept;

// A program identity, obtained from self/describe rather than inferred.
struct program {
    std::uint64_t id = 0;
    std::uint64_t started_ns = 0;
    auto operator<=>(const program&) const = default;
};

// An observation is deliberately three-valued. A lost native reference is
// unknown, and cannot authorize output recovery or reuse of a compiler slot.
enum class unit_state { unknown, occupied, empty };
class process;

// Whether a unit can be declared here: false where the system gives this
// program nothing to make a reference from, and `owned_unit::create' is then
// errc::not_supported. A property of where the program runs, asked before
// anything is started (0.4.5, openkal 0.26).
bool units_observable() noexcept;

class unit_observer {
public:
    // errc::not_supported: this program can never observe the unit --- the
    // reference was made in another process space of this start of the
    // system, or the system did not keep the unit's identity once its last
    // holder was lost --- and the answer is the same however long the caller
    // waits. Any other error, and `unit_state::unknown', may pass (0.4.5,
    // openkal 0.26).
    static result<unit_observer> open(std::string_view reference);
    unit_observer() = default;
    unit_observer(unit_observer&&) noexcept;
    unit_observer& operator=(unit_observer&&) noexcept;
    unit_observer(const unit_observer&) = delete;
    unit_observer& operator=(const unit_observer&) = delete;
    ~unit_observer();
    result<unit_state> observe() const;
private:
    std::uintptr_t job_ = 0;
    std::string reference_;
};

// The calling program declares its unit before starting work in it. Its
// reference can be retained by another owner before that work is admitted.
// Closing the object releases a reference and ends no member.
class owned_unit {
public:
    static result<owned_unit> create();
    owned_unit();
    owned_unit(owned_unit&&) noexcept;
    owned_unit& operator=(owned_unit&&) noexcept;
    owned_unit(const owned_unit&) = delete;
    owned_unit& operator=(const owned_unit&) = delete;
    ~owned_unit();
    const std::string& reference() const;
    // Seals admission, then asks whether every external member has ended.
    // Occupied/unknown can be retried. Future spawns into this unit fail.
    // The caller remains alive and may finish its own bookkeeping in the
    // continuation's unit. Its full identity is checked; no stale group is used.
    // Dead, reused or inaccessible continuations yield unknown. This conveys
    // no admission or termination right over the continuation's unit.
    result<unit_state> retire(const program& continuation);
    // Ends every member outright, including this program when it is a member.
    void terminate();
    // The unit's memory ceiling (0.4.20): every member is ended when the unit
    // passes it; zero removes it. errc::not_supported where it cannot be held.
    result<void> limit_memory(std::uint64_t bytes);
    // What the unit uses now (0.4.20).
    result<unit_usage> usage() const;
private:
    friend class process;
    struct state;
    std::shared_ptr<state> state_;
};

struct spawn_options {
    // An absolute name, or a bare one looked for on PATH (`env::find_executable').
    std::filesystem::path program;
    // The arguments after the first; the first is `argv0', or the program's name.
    std::vector<std::string> args;
    std::optional<std::string> argv0;
    // Where the program runs; empty for this program's own working directory,
    // or the root of the program's file system where that has been removed (0.4.11).
    std::filesystem::path cwd;
    // This program's environment, with each override applied: a value sets
    // the variable and nothing removes it. `clear_env' starts from nothing.
    std::vector<std::pair<std::string, std::optional<std::string>>> env;
    bool clear_env = false;
    stdio in = stdio::inherit, out = stdio::pipe, err = stdio::pipe;
    // One end of a channel, placed at the program's input: the program takes it
    // with `channel::endpoint::from_input()', and every further handle reaches
    // it as a message (0.4.11, openkal 0.26.3, clause 7.22). The endpoint stays
    // the caller's, to close once the program started. errc::invalid with an
    // `in' other than `inherit'; errc::not_supported where there are no channels.
    const channel::endpoint* input_channel = nullptr;
    // Streams this program holds, placed at the program's input, output and
    // error (0.4.13): one received on a channel --- another program's terminal
    // or pipes, handed over to run something on --- or an end of a `pipe()'.
    // Each takes its position whatever `stdio' says there, and stays the
    // caller's. errc::invalid with `input_channel' beside an input stream, and
    // with a stream that is not held.
    const channel::stream* in_stream = nullptr;
    const channel::stream* out_stream = nullptr;
    const channel::stream* err_stream = nullptr;
    // A unit of the program and everything it starts, which `kill' ends.
    bool own_unit = false;
    // The program ends when this one ends, however this one ends.
    bool bound_lifetime = false;
    // Where a program receives one string and splits it by rules of its own
    // (Windows), the arguments are joined after the program's name as they are,
    // unquoted: for the command interpreter, whose `/s /c' takes the rest of
    // the line as a command of its own grammar (0.2.0, openkal 0.17.1).
    // errc::not_supported where a program receives a vector.
    bool one_string = false;
    // The directories the program receives, the first being the one it
    // regards as the one it was started in; none given, those the
    // implementation supplies by default. errc::not_supported where the
    // implementation grants no directories, or a right asked for cannot be
    // held (0.2.8, openkal 0.23).
    std::optional<std::vector<grant>> grants;
    // The program is held to its grants by the system, not by openkal alone;
    // errc::not_supported where the system cannot hold it.
    bool confine = false;
    // The program, and every program it starts, opens no network endpoint: no
    // IPv4 or IPv6 socket, the loopback's included; a named connection
    // (`channel'), a pipe and a file stay (0.4.21, openkal 0.27.2, clause 7.25).
    // Held by the system from the program's first instruction (a filter of its
    // calls on Linux, the sandbox on macOS); errc::not_supported where it
    // cannot (`can_hold_off_network()').
    bool no_network = false;
    resources preference = resources::unstated;
    // What the program may use, and is ended past (0.4.20).
    limits limit;
    // Explicitly declared unit, mutually exclusive with own_unit. It must not
    // have begun retirement. end_unit/kill then end this entire unit, including
    // its owner if the owner is a member.
    owned_unit* declared_unit = nullptr;
    // The program's unit holds the foreground of its terminal from its first
    // instruction, where this program holds it (0.4.11, openkal 0.26.3, clause
    // 7.20): a program run in a unit of its own --- to be ended whole --- is not
    // stopped the first time it reads the terminal. It needs a unit (`own_unit'
    // or `declared_unit'); errc::invalid without one. `take_foreground' takes it
    // back once the program has ended. errc::not_supported where the system
    // cannot give it.
    bool foreground = false;
    // The program has no controlling terminal: a question it would ask a person
    // fails at once instead of waiting where nobody answers (0.4.11, openkal
    // 0.26.3, clause 7.21). errc::invalid with a terminal among its streams (give
    // it the null device or pipes), with `foreground', and with a declared unit
    // that has members; errc::not_supported where the system cannot start one so.
    bool no_terminal = false;
};

// Takes the foreground of this program's terminal back once the program given
// it (`spawn_options::foreground') has ended (0.4.11, openkal 0.26.3). Never from
// a program that is running: errc::permission while the unit holding it has a
// member, as for a program in the background of the terminal --- and the program
// given it counts until its `process' is destroyed or detached, so take it back
// after that (openkal 0.26.3, clause 7.20); nothing happens
// where this program holds it already. errc::invalid where this program's input
// is not a terminal; errc::not_supported where the system has no such act.
result<void> take_foreground();

// WINDOWS' COMMAND SCRIPTS (0.4.11). A `.bat' or `.cmd' file runs only through
// the command interpreter, which reads its arguments as its own syntax: `%'
// expands, `^' escapes, `&' and `|' chain, `<' and `>' redirect, and `"' ends a
// quoted span whatever quoting the caller applied (the class of CVE-2024-24576).
// No escape exists for `%' on a command line, so such an argument is refused,
// not escaped. On Windows `spawn' applies this to the program it starts --- named
// or found on PATH by PATHEXT --- through the system's own cmd.exe; the rules are
// stated on every host so that a program can say beforehand what would be refused.
namespace script {
// Whether `program' is a command script (`.bat', `.cmd', any case).
bool is_script(const std::filesystem::path& program);
// The first of `args' holding `%^&|<>"', a carriage return or a line feed,
// described ("argument N ..."); empty when none.
std::string interpreter_problem(std::span<const std::string> args);
// The same for a start: empty when argv[0] is not a script or every argument
// passes; otherwise the problem, naming the script.
std::string problem(std::span<const std::string> argv);
// What follows cmd.exe to run argv[0], a script, with the rest:
// `/d /v:off /s /c ""<script>" <args>"' --- /d skips AutoRun, /v:off keeps `!'
// literal, /s strips exactly the outer quote pair; an argument with white space
// or a delimiter (`,;=') is quoted, backslashes stay (cmd does not read them).
std::string command_line(std::span<const std::string> argv);
}  // namespace script

// How a program ended: the status it returned, or, ended by its environment
// (a signal, a console interrupt, a forced end), that condition's number.
struct exit_status {
    int  code = 0;
    bool by_environment = false;
    // The limit that ended it (0.4.20): `none' where none did.
    limit_kind limit = limit_kind::none;
    bool success() const noexcept { return !by_environment && code == 0; }
    // The number a POSIX shell reports for it (128 + signal when ended so).
    int shell_code() const noexcept { return by_environment ? 128 + (code & 0x7f) : code; }
};

class process {
public:
    // errc::no_space: the system refused the start for the size of its
    // arguments and variables, and the error's context states the number and
    // the bytes of each (0.4.5, openkal 0.26).
    static result<process> spawn(const spawn_options& options);

    process();
    process(process&&) noexcept;
    process& operator=(process&&) noexcept;
    process(const process&) = delete;
    process& operator=(const process&) = delete;
    // A program still running when its handle is dropped is ended and awaited,
    // unless it was detached.
    ~process();

    bool valid() const noexcept;
    // The identifier the system gives the program, for a report or a lease.
    std::uint64_t id() const;

    // All of it, or the condition that stopped it (errc::closed when the
    // program no longer reads). Safe from several threads.
    result<void> write(std::string_view bytes);
    void close_input();

    // One chunk of what the program wrote; empty at the end.
    result<std::string> read_output();
    result<std::string> read_error();
    // The same, giving up after `timeout': nothing when it expired.
    result<std::optional<std::string>> read_output_for(std::chrono::milliseconds timeout);
    result<std::optional<std::string>> read_error_for(std::chrono::milliseconds timeout);
    // False once a bounded read met a stream the system cannot bound and read
    // it unbounded instead: a thread waiting there cannot be stopped by its
    // bound, only by the stream's end.
    bool reads_bounded() const noexcept;

    result<exit_status> wait();
    result<std::optional<exit_status>> try_wait();
    result<std::optional<exit_status>> wait_for(std::chrono::milliseconds timeout);

    // A request to end the program, which it may observe and decline.
    void terminate();
    // The program's unit, or the program, ended outright.
    void kill();
    // Everything else in the program's unit ended, whether or not the program
    // itself still runs: a program that left something behind (a descendant
    // holding a pipe open) is exactly the case where it has ended and its unit
    // has not. Nothing happens for a program without a unit.
    void end_unit();
    // Released, and left running.
    void detach();

    // For the implementation (os.event): the `kal_process' word; 0 for no program.
    std::uintptr_t link() const noexcept;
    // The program's output and error as views of the pipes this object holds (an empty view where
    // the position is not a pipe), for a queue to read (os.event) while this object is held.
    channel::stream output_view() const noexcept;
    channel::stream error_view() const noexcept;

private:
    struct state;
    std::unique_ptr<state> state_;
};

// Starts a program, gives it `input', and collects both outputs until it ends.
struct output {
    exit_status status;
    std::string out;
    std::string err;
};
result<output> run(spawn_options options, std::string_view input = {});

// A RUN WITH BOUNDS (0.2.1), for a program that may not end, may leave a
// descendant holding its output open, or may write without end. It runs in a
// unit of its own. Past `hard' it is asked to end and, `grace' later, its unit
// is ended. Its outputs are read for `drain' after it has ended; one a
// descendant still holds open then ends the unit as well (`held_open'). Each
// output keeps at most its limit, and what is past it is read and dropped, so
// the program never waits on a full pipe.
struct bounds {
    std::chrono::milliseconds hard  { std::chrono::seconds { 60 } };
    std::chrono::milliseconds grace { std::chrono::seconds { 2 } };
    std::chrono::milliseconds drain { std::chrono::seconds { 1 } };
    std::size_t out_limit = std::size_t { 256 } << 20;
    std::size_t err_limit = std::size_t { 1 } << 20;
};
struct bounded_output {
    exit_status status;
    std::string out;
    std::string err;
    bool timed_out     = false;  // `hard' passed and the program was ended
    bool held_open     = false;  // an output stayed open after the program ended
    bool out_truncated = false;
    bool err_truncated = false;
    std::chrono::milliseconds duration { 0 };
};
result<bounded_output> run(spawn_options options, const bounds& limits, std::string_view input = {});

// Becomes the program: returns only when it could not be started. Where the
// system replaces a program's image (Linux, macOS) this program's image is
// replaced, keeping its identity, its terminal and its place among the
// processes that wait for it; elsewhere the program is started with this
// program's three streams, in a unit bound to this program, and this program
// ends as it ended. There the unit holds the terminal's foreground where this
// program holds it, and a request to end this program is passed on to the
// program (0.4.15). Either way the status a caller sees is the program's own:
// ended by the request, this program ends as the request ends a program, and a
// program a signal ended reads 128 + n to a shell (0.4.17).
// Streams other than `inherit' are refused: nothing remains to read them.
result<void> exec(spawn_options options);

// --- programs this one did not start (openkal 0.17) ------------------------

// A program, named so that a later one given the same identifier is another.


struct program_info {
    program       who;
    std::uint64_t cpu_ns = 0;
    bool          ended = false;
};

// WHAT A PROGRAM HAS USED (0.4.1): processor time, the largest resident set and
// the bytes moved by its reads and writes. `of::self' is this program so far;
// `of::children' the programs it started, waited for and whose handles it has
// closed (which reaps them), together, as the kernel accounts them (Linux and
// macOS). A runner that starts one program and
// asks for its children has that program's use. A field the system does not
// tell is absent; errc::not_supported where nothing is told (an image, the Web,
// a Windows program's children).
enum class of { self, children };
struct usage {
    std::chrono::nanoseconds user{0}, system{0};
    std::optional<std::uint64_t> peak_memory;     // bytes
    std::optional<std::uint64_t> read_bytes, written_bytes;
};
result<usage> resources(of who = of::self);

// This program.
result<program> self();
// What is known of the program with this identifier now; errc::not_found
// when there is none.
result<program_info> describe(std::uint64_t id);
// Whether that program is still the one that was named.
bool alive(const program& p);

// THE THREADS OF A PROGRAM and the processor time each has used (0.2.1), where
// the system tells them apart (Linux: /proc/<id>/task); none elsewhere, where
// `describe' gives the program's whole time.
struct thread_info {
    std::uint64_t id = 0;
    std::string   name;
    std::uint64_t cpu_ns = 0;
};
std::vector<thread_info> threads(std::uint64_t id);

}  // namespace mcpplibs::os::process

// Each system's own (src/<os>/exec.cpp): the image replaced by the program at
// `program', or errc::not_supported where the system does not replace one.
namespace mcpplibs::os::process::sys {
result<void> replace_image(const std::filesystem::path& program,
                           const std::vector<std::string>& argv,
                           const std::vector<std::string>& environment,
                           const std::filesystem::path& cwd);
// What `resources' reports, asked of the system (src/<os>/exec.cpp).
result<usage> resources(of who);
}  // namespace mcpplibs::os::process::sys

// THE TERMINAL'S FOREGROUND AND A START WITHOUT ONE (openkal 0.26.3, clauses 7.20
// and 7.21), from the unit of each target: src/kal/foreground.cpp on a system,
// src/openkal/foreground.cpp in an ok image --- built against the openkal of its
// platform's version group, which may predate them, so the act is imported weakly
// and the bits are clause 3's --- and src/emscripten, which starts no program.
namespace mcpplibs::os::process::detail {
struct terminal_bits {
    std::uintptr_t foreground_prop = 0, foreground_flag = 0;     // KAL_PROCESS_PROP_FOREGROUND, KAL_SPAWN_FOREGROUND
    std::uintptr_t no_terminal_prop = 0, no_terminal_flag = 0;   // KAL_PROCESS_PROP_NO_TERMINAL, KAL_SPAWN_NO_TERMINAL
};
terminal_bits terminal() noexcept;
// kal_process_job_foreground(kal_stdin(), nullptr).
int take_foreground();
}  // namespace mcpplibs::os::process::detail
