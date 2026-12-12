// mcpplibs.os.channel --- a pair of endpoints that carries messages, each of
// bytes and of the handles sent with them: openkal.conn's message shape with
// handles (KAL_CONN_MESSAGE | KAL_CONN_HANDLES, openkal 0.27, clause 7.22).
//
//   using namespace mcpplibs::os;
//   auto [mine, theirs] = *channel::endpoint::pair();
//   process::spawn_options o{ .program = "service" };
//   o.input_channel = &theirs;                         // the program's input is that end
//   auto p = process::process::spawn(o);
//   theirs.close();                                    // it is the program's now
//   auto [r, w] = *channel::stream::pipe();
//   mine.send("logs", {}, { &w });                     // a handle travels with the bytes
//   auto m = mine.receive();                           // m->bytes, m->channels, m->streams
//
//   // in the started program
//   auto ch = channel::endpoint::from_input();
//
//   // a service reached by a name in a directory both hold
//   auto l = channel::listener::listen(dir, "service");
//   auto c = channel::endpoint::connect(dir, "service");   // in another program
//   auto peer = l->accept();
//
// WHAT IT IS FOR. A protocol between programs passes handles as well as bytes:
// the terminal a session hands to whoever joins it, a buffer, a further channel.
// This is the mechanism and nothing of any protocol: what a message means is the
// protocol's.
//
// A MESSAGE IS WHOLE: received entire, its bytes and every handle sent with it,
// in the order sent. A handle sent is still the sender's; the receiver gets one
// of its own to the same resource, and each side releases its own.
//
// WHAT TRAVELS: channels (`endpoint') and streams (`stream'). openkal carries a
// directory and a file as well; this surface holds neither, so one received is
// released on arrival and counted in `message::released'.
//
// WHERE THERE IS NONE, `available()' says why: errc::not_supported for a target
// without one (Emscripten) and for an ok image run by a loader that binds no
// openkal.conn (an implementation without the optional interface).
export module mcpplibs.os.channel;

import std;
export import mcpplibs.os.error;

export namespace mcpplibs::os::channel {

// The largest message the system carries: its bytes and its handles (at least
// 4096 and 16).
struct sizes {
    std::size_t bytes = 0;
    std::size_t handles = 0;
};

// Whether this program has channels, or why not (above).
result<void> available();
result<sizes> limits();

// A stream this program holds: one end of a pipe, or one received on a channel.
class stream {
public:
    // A pipe: the first reads what the second writes.
    static result<std::pair<stream, stream>> pipe();
    // This program's own standard input, output or error (0, 1, 2) as a stream to send: the
    // stream stays this program's, and closing the view does not close it (0.4.12). A program
    // that hands its terminal to another --- a session's caller, a broker's --- sends these.
    static stream standard(int which) noexcept;

    stream() noexcept = default;
    stream(stream&& other) noexcept
        : h_(std::exchange(other.h_, 0)), held_(std::exchange(other.held_, false)),
          owned_(std::exchange(other.owned_, true)) {}
    stream& operator=(stream&& other) noexcept;
    stream(const stream&) = delete;
    stream& operator=(const stream&) = delete;
    ~stream() { close(); }

    // At most `most' bytes, waiting for some; empty at the stream's end.
    result<std::string> read(std::size_t most = 65536);
    // Every byte, or the error that stopped it.
    result<void> write(std::string_view bytes);
    void close() noexcept;
    explicit operator bool() const noexcept { return held_; }

    // For the implementation: takes a stream of openkal's.
    static stream adopt(std::uintptr_t h) noexcept { stream s; s.h_ = h; s.held_ = true; return s; }
    // A view of a stream another object holds (a file's, `file::stream()'): usable while that
    // object is, and closing the view closes nothing (0.4.14).
    static stream view(std::uintptr_t h) noexcept {
        stream s; s.h_ = h; s.held_ = h != 0; s.owned_ = false; return s;
    }
    std::uintptr_t handle() const noexcept { return h_; }

private:
    std::uintptr_t h_ = 0;
    bool held_ = false;
    bool owned_ = true;   // false for a view of a standard stream
};

class endpoint;

// What one receive took.
struct message {
    std::string bytes;
    std::vector<endpoint> channels;
    std::vector<stream> streams;
    // Directories and files that came with it, which this surface does not
    // hold: released as they arrived.
    std::size_t released = 0;
};

// One end of a channel.
class endpoint {
public:
    // Two ends of one channel: a message sent on one is received on the other.
    static result<std::pair<endpoint, endpoint>> pair();
    // The started side: this program's standard input taken as the channel its
    // starter placed there (`process::spawn_options::input_channel').
    // errc::invalid where the input is not one; the input is not read again.
    static result<endpoint> from_input();
    // The end of a channel whose other end a `listener' at `name' in `directory'
    // accepts; a message sent before it is accepted waits for it.
    // errc::not_found where nothing listens there.
    static result<endpoint> connect(const std::filesystem::path& directory, std::string_view name);

    endpoint() noexcept = default;
    endpoint(endpoint&& other) noexcept
        : h_(std::exchange(other.h_, 0)), held_(std::exchange(other.held_, false)) {}
    endpoint& operator=(endpoint&& other) noexcept;
    endpoint(const endpoint&) = delete;
    endpoint& operator=(const endpoint&) = delete;
    ~endpoint() { close(); }

    // One message: the bytes, then the channels and the streams in the order
    // given, which stay this program's. errc::invalid beyond `limits()';
    // errc::closed once the other end has gone.
    result<void> send(std::string_view bytes, std::span<const endpoint* const> channels = {},
                      std::span<const stream* const> streams = {});
    // The next message, waiting for one; errc::closed once the other end has
    // gone and nothing is left.
    result<message> receive();
    // The other end then receives what was sent before, and after it closed.
    void close() noexcept;
    explicit operator bool() const noexcept { return held_; }

    // For the implementation: takes a channel of openkal's.
    static endpoint adopt(std::uintptr_t h) noexcept { endpoint e; e.h_ = h; e.held_ = true; return e; }
    std::uintptr_t handle() const noexcept { return h_; }

private:
    std::uintptr_t h_ = 0;
    bool held_ = false;
};

// A CHANNEL REACHED BY A NAME in a directory (openkal 0.26.3): whoever can
// reach the directory can connect, so a service's directory is what is granted.
// A server that must stop waiting in `accept' connects to its own name.
class listener {
public:
    // At `name' in `directory'. A name left behind by a listener that has
    // ended --- nothing answers at it --- is removed and taken; one in use is
    // errc::exists.
    static result<listener> listen(const std::filesystem::path& directory, std::string_view name);
    listener() noexcept = default;
    listener(listener&& other) noexcept
        : h_(std::exchange(other.h_, 0)), held_(std::exchange(other.held_, false)), where_(std::move(other.where_)) {}
    listener& operator=(listener&& other) noexcept;
    listener(const listener&) = delete;
    listener& operator=(const listener&) = delete;
    // Closed, and the name removed.
    ~listener() { close(); }
    // The next program that connected, waiting for one.
    result<endpoint> accept();
    void close() noexcept;
    explicit operator bool() const noexcept { return held_; }
    const std::filesystem::path& where() const noexcept { return where_; }

private:
    std::uintptr_t h_ = 0;
    bool held_ = false;
    std::filesystem::path where_;
};

}  // namespace mcpplibs::os::channel

// THE CALLS OF EACH TARGET (src/kal/channel.cpp on a system, src/openkal on an
// ok image, src/emscripten where there is none): openkal.conn's message shape
// with handles (openkal 0.27; openkal.channel before it). Each answers
// kal_err_not_supported where the target or the loader has no openkal.conn. `stream_of' is mcpplibs.os.process's too: the endpoint as
// the stream a start places, zero where there is none.
export namespace mcpplibs::os::channel::detail {
std::uintptr_t stream_of(const endpoint& e) noexcept;
}  // namespace mcpplibs::os::channel::detail

namespace mcpplibs::os::channel::detail {
struct carried {
    std::uintptr_t kind;
    std::uintptr_t h;
};
// A handle's kind (KAL_KIND_*, openkal 0.27): a stream is sent as borrowed and
// received as owned, the receiver's to release.
inline constexpr std::uintptr_t kStream = 1, kDir = 2, kFile = 3, kChannel = 4, kStreamOwned = 10;
bool bound() noexcept;
int pair(std::uintptr_t& a, std::uintptr_t& b);
int send(std::uintptr_t c, const void* bytes, std::size_t len, const carried* handles, std::size_t count);
int receive(std::uintptr_t c, void* bytes, std::size_t room, std::size_t& len, carried* handles, std::size_t slots,
            std::size_t& count);
void close(std::uintptr_t c) noexcept;
int limits(std::size_t& bytes, std::size_t& handles);
int adopt_input(std::uintptr_t& c);
int listen_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& l);
int accept(std::uintptr_t l, std::uintptr_t& c);
int connect_at(std::uintptr_t dir, std::string_view name, std::uintptr_t& c);
void close_listener(std::uintptr_t l) noexcept;
// The streams and the handles of other kinds (openkal.stream, openkal.process, openkal.fs).
int pipe(std::uintptr_t& read, std::uintptr_t& write);
void close_stream(std::uintptr_t s) noexcept;
// This program's standard stream `which' (0, 1, 2); zero where there is none.
std::uintptr_t standard_stream(int which) noexcept;
void release(const carried& c) noexcept;
}  // namespace mcpplibs::os::channel::detail
