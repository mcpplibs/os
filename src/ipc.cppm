// mcpplibs.os.ipc --- programs on one machine speaking at a name.
//
// A listener and a connection meet at a name in a directory (openkal 0.17;
// openkal.conn's stream shape since 0.27, `kal_conn_listen' at a `kal_place'), reachable by a program that holds the directory and by
// no other --- unlike an address on the loopback, which every program on the
// machine reaches. Composed here: the runtime directory (`dirs::runtime'),
// removal of a name a listener that ended left behind, and the first of
// several instances becoming the one the others connect to.
export module mcpplibs.os.ipc;

import std;
export import mcpplibs.os.error;
export import mcpplibs.os.file;

export namespace mcpplibs::os::ipc {

// What a connection carries beside its bytes: nothing, or handles (openkal.conn's
// `KAL_CONN_HANDLES', 0.4.14) --- for a protocol another program defines that passes
// descriptors beside its bytes (Wayland's shared-memory buffers and keymaps). A handle
// travels as a file. errc::not_supported where the environment has no such convention
// (Windows; a loader whose implementation does not claim `KAL_CONN_PROP_STREAM_HANDLES').
enum class carrying { bytes, handles };

// Bytes read, and the files that came beside them.
struct received {
    std::string       bytes;
    std::vector<file> files;
};

class connection {
public:
    static result<connection> connect(const std::filesystem::path& directory, std::string_view name,
                                      carrying what = carrying::bytes);
    connection() = default;
    connection(connection&&) noexcept;
    connection& operator=(connection&&) noexcept;
    connection(const connection&) = delete;
    connection& operator=(const connection&) = delete;
    ~connection();
    bool valid() const noexcept { return conn_ != 0; }
    // One chunk; empty at the end.
    result<std::string> read(std::size_t at_most = 65536);
    result<std::optional<std::string>> read_for(std::chrono::milliseconds timeout, std::size_t at_most = 65536);
    result<void> write(std::string_view bytes);
    // On a connection carrying handles: the bytes with `files' beside their first byte, the files
    // staying this program's. errc::invalid on one carrying bytes alone.
    result<void> write(std::string_view bytes, std::span<const file* const> files);
    // The same with streams beside the bytes: a pipe's end handed to the other program to write
    // into or read from (Wayland's data transfer, clause 7.22), each staying this program's; the
    // other program receives its own.
    result<void> write(std::string_view bytes, std::span<const channel::stream* const> streams);
    // On a connection carrying handles: one chunk and the files that came beside it, each this
    // program's to close; empty bytes and no file at the end.
    result<received> read_with(std::size_t at_most = 65536);
    void shutdown_write();
    // Both directions ended: a thread reading is woken with the end, a thread
    // writing fails. Safe from another thread while one reads or writes; the
    // handle itself is released by `close', once nothing uses it.
    void shutdown();
    void close();
    // A connection openkal made elsewhere (a stream-shaped `kal_conn', carried as its word),
    // adopted: this object releases it. `what' is what it carries.
    static connection adopt(std::uintptr_t link, carrying what = carrying::bytes);
    // For the implementation (os.event): the `kal_conn' word, and whether it carries handles.
    std::uintptr_t link() const noexcept { return conn_; }
    bool carries_handles() const noexcept { return handles_; }
private:
    friend class listener;
    std::uintptr_t conn_ = 0;
    bool           handles_ = false;
    std::mutex     write_lock_;
};

class listener {
public:
    // At `name' in `directory'. A name left behind by a listener that has
    // ended --- nothing answers at it --- is removed and taken. Its connections carry what
    // the listener does.
    static result<listener> listen(const std::filesystem::path& directory, std::string_view name,
                                   carrying what = carrying::bytes);
    listener() = default;
    listener(listener&&) noexcept;
    listener& operator=(listener&&) noexcept;
    listener(const listener&) = delete;
    listener& operator=(const listener&) = delete;
    // Closed, and the name removed.
    ~listener();
    bool valid() const noexcept { return listener_ != 0; }
    result<connection> accept();
    result<std::optional<connection>> accept_for(std::chrono::milliseconds timeout);
    void close();
    // A listener openkal made elsewhere (a stream-shaped `kal_listener', carried as its word;
    // `net::listen'), adopted: this object releases it and removes no name. Its connections
    // carry what `what' says.
    static listener adopt(std::uintptr_t link, carrying what = carrying::bytes);
    // For the implementation (os.event): the `kal_listener' word, and whether its connections
    // carry handles.
    std::uintptr_t link() const noexcept { return listener_; }
    bool carries_handles() const noexcept { return handles_; }
private:
    std::uintptr_t        listener_ = 0;
    bool                  handles_ = false;
    std::filesystem::path where_;
};

// The first program to ask becomes the listener; a later one is connected to
// it. The name is in `dirs::runtime()' unless a directory is given.
using instance = std::variant<listener, connection>;
result<instance> single_instance(std::string_view name, std::filesystem::path directory = {});

}  // namespace mcpplibs::os::ipc
