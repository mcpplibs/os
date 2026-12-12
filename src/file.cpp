// mcpplibs.os.file over openkal.fs (every implementation) and openkal.map (src/kal/map.cpp,
// src/openkal/map.cpp, src/emscripten/map.cpp).
module mcpplibs.os.file;

import std;
import openkal.types;
import openkal.fs;
import openkal.stream;
import mcpplibs.os.error;
import mcpplibs.os.fs;
import mcpplibs.os.channel;

namespace mcpplibs::os {

namespace {

kal_file as_file(std::uintptr_t h) { return kal_file{ static_cast<kal_uintptr>(h) }; }

kal::fs::open_flags flags_of(const open_mode& m) {
    kal::fs::open_flags f{ 0 };
    if (m.read) f = f | kal::fs::open::read;
    if (m.write || m.append) f = f | kal::fs::open::write;
    if (m.create) f = f | kal::fs::open::create;
    if (m.truncate) f = f | kal::fs::open::truncate;
    if (m.append) f = f | kal::fs::open::append;
    return f;
}

}  // namespace

result<file> file::open(const std::filesystem::path& name, open_mode mode) {
    const std::string doing = std::format("opening {}", fs::generic_utf8(name));
    auto l = fs::locate(name);
    if (!l) return std::unexpected(error{ errc::not_found, doing + ": beneath no directory this program was given" });
    kal_file f{};
    const int rc = kal::fs::open_file(kal_dir{ static_cast<kal_uintptr>(l->directory) }, l->relative.data(),
                                      l->relative.size(), flags_of(mode), &f);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, doing));
    return adopt(static_cast<std::uintptr_t>(f.h));
}

result<file> file::anonymous(std::size_t size) {
    kal_file f{};
    const int rc = kal::fs::open_file(kal::fs::working(), nullptr, 0,
                                      kal::fs::open::anonymous | kal::fs::open::read | kal::fs::open::write, &f);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "making memory with no name"));
    file out = adopt(static_cast<std::uintptr_t>(f.h));
    if (const int t = kal_fs_truncate(f, size); t != kal_ok)
        return std::unexpected(from_kal(t, std::format("giving memory with no name its {} bytes", size)));
    return out;
}

file& file::operator=(file&& other) noexcept {
    if (this != &other) { close(); h_ = std::exchange(other.h_, 0); }
    return *this;
}

result<std::string> file::read(std::size_t most) {
    if (!h_) return std::unexpected(error{ errc::closed, "reading a file" });
    std::string out(most, '\0');
    const kal_intptr n = kal_stream_read(kal::fs::stream_of(as_file(h_)), out.data(), out.size());
    if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), "reading a file"));
    out.resize(static_cast<std::size_t>(n));
    return out;
}

result<void> file::write(std::string_view bytes) {
    if (!h_) return std::unexpected(error{ errc::closed, "writing a file" });
    const auto s = kal::fs::stream_of(as_file(h_));
    while (!bytes.empty()) {
        const kal_intptr n = kal_stream_write(s, bytes.data(), bytes.size());
        if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), "writing a file"));
        if (n == 0) return std::unexpected(error{ errc::io, "writing a file: nothing was written" });
        bytes.remove_prefix(static_cast<std::size_t>(n));
    }
    return {};
}

result<std::uint64_t> file::size() const {
    if (!h_) return std::unexpected(error{ errc::closed, "the length of a file" });
    auto info = kal::fs::info_for_caller();
    if (const int rc = kal_fs_file_info(as_file(h_), kal::fs::field::size, &info); rc != kal_ok)
        return std::unexpected(from_kal(rc, "the length of a file"));
    return static_cast<std::uint64_t>(info.size);
}

channel::stream file::stream() const noexcept {
    return channel::stream::view(h_ ? static_cast<std::uintptr_t>(kal::fs::stream_of(as_file(h_)).h) : 0);
}

void file::close() noexcept {
    if (h_) { kal::fs::close(as_file(h_)); h_ = 0; }
}

result<mapping> mapping::map(const file& f, std::size_t size, bool writable) {
    if (!f) return std::unexpected(error{ errc::closed, "mapping a file" });
    void* p = nullptr;
    if (const int rc = file_detail::map(f.handle(), size, writable, &p); rc != kal_ok)
        return std::unexpected(from_kal(rc, std::format("mapping {} bytes of a file", size)));
    mapping m;
    m.data_ = static_cast<std::byte*>(p);
    m.size_ = size;
    return m;
}

mapping& mapping::operator=(mapping&& other) noexcept {
    if (this != &other) {
        release();
        data_ = std::exchange(other.data_, nullptr);
        size_ = std::exchange(other.size_, 0);
    }
    return *this;
}

void mapping::release() noexcept {
    if (data_) file_detail::unmap(data_, size_);
    data_ = nullptr;
    size_ = 0;
}

}  // namespace mcpplibs::os
