// mcpplibs.os.file --- an open file this program holds, and its contents mapped.
//
// A file reached by its name, or memory with no name (openkal 0.27,
// `KAL_OPEN_ANONYMOUS', clause 7.23): the memory one program hands another,
// mapped by both and carried on a connection with handles (`ipc::connection'
// opened `carrying::handles'). A program that speaks another program's protocol
// itself --- Wayland's shared-memory buffers, a keymap --- makes one here and
// sends it; one it receives arrives as a `file' (0.4.14).
//
// Its stream (`stream()') is a view that is the file's for as long as the file
// is open: a started program's output appended to a log is the log's stream at
// `spawn_options::out_stream'.
export module mcpplibs.os.file;

import std;
export import mcpplibs.os.error;
export import mcpplibs.os.channel;

export namespace mcpplibs::os {

// What an open asks for: reading, writing, and what happens to the file. Every
// file this package opens is closed in a program it starts.
struct open_mode {
    bool read = true;
    bool write = false;
    bool create = false;      // made where it is not, readable and writable by its owner only
    bool truncate = false;
    bool append = false;      // every write at the end
};

class file {
public:
    // The file at `name', beneath a directory this program was given.
    static result<file> open(const std::filesystem::path& name, open_mode mode = {});
    // Memory with no name, of `size' bytes, read and written by mapping it
    // (`mapping'): reading or writing it as a stream fails where the system's
    // object is reached by mapping only (macOS). Its length is given once.
    // errc::not_supported where the system has none.
    static result<file> anonymous(std::size_t size);

    file() noexcept = default;
    file(file&& other) noexcept : h_(std::exchange(other.h_, 0)) {}
    file& operator=(file&& other) noexcept;
    file(const file&) = delete;
    file& operator=(const file&) = delete;
    ~file() { close(); }

    // At most `most' bytes from where the file is, waiting for none: empty at its end.
    result<std::string> read(std::size_t most = 65536);
    // Every byte, or the error that stopped it.
    result<void> write(std::string_view bytes);
    // Its length in bytes.
    result<std::uint64_t> size() const;
    // The file's stream, a view: valid while the file is open, and closing it
    // closes nothing (`channel::stream::view').
    channel::stream stream() const noexcept;
    void close() noexcept;
    explicit operator bool() const noexcept { return h_ != 0; }

    // For the implementation: takes a file of openkal's (one received on a connection).
    static file adopt(std::uintptr_t h) noexcept { file f; f.h_ = h; return f; }
    std::uintptr_t handle() const noexcept { return h_; }
    // Gives the file up without closing it.
    std::uintptr_t release() noexcept { return std::exchange(h_, 0); }

private:
    std::uintptr_t h_ = 0;
};

// The first `size' bytes of a file in this program's memory, shared with every
// other program that maps the file: what one writes, the others read. Released
// when destroyed; the file may be closed first. errc::not_supported where the
// implementation maps nothing (openkal.map is optional: Emscripten, an image on a
// loader without it).
class mapping {
public:
    static result<mapping> map(const file& f, std::size_t size, bool writable = true);

    mapping() noexcept = default;
    mapping(mapping&& other) noexcept
        : data_(std::exchange(other.data_, nullptr)), size_(std::exchange(other.size_, 0)) {}
    mapping& operator=(mapping&& other) noexcept;
    mapping(const mapping&) = delete;
    mapping& operator=(const mapping&) = delete;
    ~mapping() { release(); }

    std::span<std::byte> bytes() const noexcept { return { data_, size_ }; }
    std::byte* data() const noexcept { return data_; }
    std::size_t size() const noexcept { return size_; }
    void release() noexcept;
    explicit operator bool() const noexcept { return data_ != nullptr; }

private:
    std::byte*  data_ = nullptr;
    std::size_t size_ = 0;
};

}  // namespace mcpplibs::os

// What differs by where the program runs: openkal.map bound strongly on a
// system (src/kal/map.cpp), weakly in an image (src/openkal/map.cpp), absent on
// Emscripten (src/emscripten/map.cpp).
namespace mcpplibs::os::file_detail {
int  map(std::uintptr_t file, std::size_t size, bool writable, void** out);
void unmap(void* region, std::size_t size) noexcept;
}  // namespace mcpplibs::os::file_detail
