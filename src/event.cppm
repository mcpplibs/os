// mcpplibs.os.event --- one thread waits for many sources (openkal.event, openkal 0.27.1).
//
// A program often waits for several things at once: what a pipe or a connection brings, a
// connection at a listener, the end of a program it started, a word from another thread. A queue
// takes OPERATIONS --- a read into a buffer the caller gives, a write, a receive, an accept, the
// wait for a program's end --- each with the function to run when it is done, and the thread that
// calls `run_for' runs those functions as the operations complete. Nothing else of the program
// waits on its behalf.
//
// WHERE THE ENVIRONMENT COMPLETES THE OPERATION, IT DOES (openkal.event: a completion port, or
// epoll and kqueue acted upon inside the wait). Where it does not --- an implementation without
// openkal.event, or a source it does not state (a console; a message-shaped connection on
// Windows) --- the operation is performed by a thread of its own, which hands its result to the
// queue; the function runs on the queue's thread either way, and the caller sees no difference
// but `threads()'.
//
// FROM ANY THREAD. An operation may be submitted, cancelled or posted from any thread; the
// functions run on the one thread that runs the queue (`run_for').
//
// THE BUFFER AND THE SOURCE. A buffer given to an operation is the queue's until its function
// runs; the source stays open until then. Releasing the source (closing the stream, the
// connection, the listener; dropping the process) completes its operation with errc::closed, and
// `cancel' does so without releasing it. A queue closed with operations outstanding runs none of
// their functions, and their buffers are the caller's again when it is closed.
export module mcpplibs.os.event;

import std;
export import mcpplibs.os.error;
export import mcpplibs.os.file;
export import mcpplibs.os.channel;
export import mcpplibs.os.ipc;
export import mcpplibs.os.process;

export namespace mcpplibs::os::event {

// One submitted operation, for `cancel'.
using ticket = std::uint64_t;

// What a receive took: the bytes, in the caller's buffer, and the files that came beside them
// (a connection carrying handles), each the caller's to close.
struct taken {
    std::size_t       bytes = 0;
    std::vector<file> files;
};

class queue {
public:
    static result<queue> open();
    queue() noexcept;
    queue(queue&&) noexcept;
    queue& operator=(queue&&) noexcept;
    queue(const queue&) = delete;
    queue& operator=(const queue&) = delete;
    ~queue();
    bool valid() const noexcept { return core_ != nullptr; }

    // At most `into.size()' bytes, as `read' upon the source reads them: the count, 0 at its end.
    result<ticket> read(const channel::stream& s, std::span<char> into,
                        std::function<void(result<std::size_t>)> done);
    result<ticket> read(const ipc::connection& c, std::span<char> into,
                        std::function<void(result<std::size_t>)> done);
    // All of `bytes', as kal_stream_write moves them: the count, which is the whole buffer, or the
    // condition that prevented it (openkal clause 7.4).
    result<ticket> write(const channel::stream& s, std::span<const char> bytes,
                         std::function<void(result<std::size_t>)> done);
    result<ticket> write(const ipc::connection& c, std::span<const char> bytes,
                         std::function<void(result<std::size_t>)> done);
    // One receive upon a connection, with the files that came beside the bytes.
    result<ticket> receive(const ipc::connection& c, std::span<char> into,
                           std::function<void(result<taken>)> done);
    // The next connection at the listener; it carries what the listener does.
    result<ticket> accept(const ipc::listener& l, std::function<void(result<ipc::connection>)> done);
    // The program's end, as `process::wait' answers it.
    result<ticket> wait(const process::process& p, std::function<void(result<process::exit_status>)> done);

    // `fn' runs on the queue's thread at its next `run_for'; callable from any thread.
    void post(std::function<void()> fn);
    // The operation's function runs with errc::closed, unless it completed first.
    void cancel(ticket t);
    // Runs the functions of what has completed, waiting at most `bound' for the first: how many
    // ran (none when the bound passed). One thread runs a queue at a time.
    result<std::size_t> run_for(std::chrono::nanoseconds bound);

    // How many operations so far were performed by a thread of their own, because the
    // environment does not complete their source.
    std::size_t threads() const noexcept;

    struct core;
private:
    std::shared_ptr<core> core_;
};

}  // namespace mcpplibs::os::event

// THE CALLS OF EACH TARGET (src/kal/event.cpp on a system, src/openkal on an ok image,
// src/emscripten where there is none): openkal.event's, with its words. `open' answers
// kal_err_not_supported where the target or the loader has no openkal.event; `message' is a
// `kal_message', `out' an array of `kal_completion'.
namespace mcpplibs::os::event::detail {
int open(std::uintptr_t& q);
void close(std::uintptr_t q);
int read(std::uintptr_t q, std::uintptr_t stream, void* buf, std::size_t len, std::uint64_t tag);
int write(std::uintptr_t q, std::uintptr_t stream, const void* buf, std::size_t len, std::uint64_t tag);
int recv(std::uintptr_t q, std::uintptr_t conn, void* message, std::uint64_t tag);
int accept(std::uintptr_t q, std::uintptr_t listener, std::uint64_t tag);
int exit(std::uintptr_t q, std::uintptr_t process, std::uint64_t tag);
int post(std::uintptr_t q, std::uint64_t tag);
int cancel(std::uintptr_t q, std::uint64_t tag);
std::intptr_t wait(std::uintptr_t q, void* out, std::size_t count, std::uint64_t timeout_ns);
}  // namespace mcpplibs::os::event::detail
