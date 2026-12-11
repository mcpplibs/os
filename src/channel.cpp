module mcpplibs.os.channel;

import std;
import openkal.types;
import openkal.stream;
import mcpplibs.os.error;

namespace mcpplibs::os::channel {

namespace {

constexpr int kNotSupported = 7;   // kal_err_not_supported

error none(int rc, std::string_view what) {
    if (rc == kNotSupported)
        return error{ errc::not_supported,
                      std::format("{} (this program's openkal has no openkal.channel: a target without one, "
                                  "or a loader older than openkal 0.26.3)", what), rc };
    return from_kal(rc, what);
}

}  // namespace

result<void> available() {
    if (!detail::bound()) return std::unexpected(none(kNotSupported, "reaching a channel"));
    return {};
}

result<sizes> limits() {
    sizes s;
    if (const int rc = detail::limits(s.bytes, s.handles); rc != kal_ok)
        return std::unexpected(none(rc, "asking the size of a channel's message"));
    return s;
}

// --- stream ----------------------------------------------------------------

result<std::pair<stream, stream>> stream::pipe() {
    std::uintptr_t r = 0, w = 0;
    if (const int rc = detail::pipe(r, w); rc != kal_ok) return std::unexpected(none(rc, "making a pipe"));
    return std::pair{ stream::adopt(r), stream::adopt(w) };
}

stream& stream::operator=(stream&& other) noexcept {
    if (this != &other) {
        close();
        h_ = std::exchange(other.h_, 0);
        held_ = std::exchange(other.held_, false);
    }
    return *this;
}

result<std::string> stream::read(std::size_t most) {
    if (!held_) return std::unexpected(error{ errc::closed, "reading a stream" });
    std::string out(most, '\0');
    const kal_intptr n = kal_stream_read(kal_stream{ h_ }, out.data(), out.size());
    if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), "reading a stream"));
    out.resize(static_cast<std::size_t>(n));
    return out;
}

result<void> stream::write(std::string_view bytes) {
    if (!held_) return std::unexpected(error{ errc::closed, "writing a stream" });
    std::size_t done = 0;
    while (done < bytes.size()) {
        const kal_intptr n = kal_stream_write(kal_stream{ h_ }, bytes.data() + done, bytes.size() - done);
        if (n <= 0) return std::unexpected(from_kal(n < 0 ? static_cast<int>(-n) : kal_err_io, "writing a stream"));
        done += static_cast<std::size_t>(n);
    }
    return {};
}

void stream::close() noexcept {
    if (held_) detail::close_stream(h_);
    held_ = false;
    h_ = 0;
}

// --- endpoint --------------------------------------------------------------

result<std::pair<endpoint, endpoint>> endpoint::pair() {
    std::uintptr_t a = 0, b = 0;
    if (const int rc = detail::pair(a, b); rc != kal_ok) return std::unexpected(none(rc, "making a channel"));
    return std::pair{ endpoint::adopt(a), endpoint::adopt(b) };
}

result<endpoint> endpoint::from_input() {
    std::uintptr_t c = 0;
    if (const int rc = detail::adopt_input(c); rc != kal_ok)
        return std::unexpected(none(rc, "taking this program's input as a channel"));
    return endpoint::adopt(c);
}

endpoint& endpoint::operator=(endpoint&& other) noexcept {
    if (this != &other) {
        close();
        h_ = std::exchange(other.h_, 0);
        held_ = std::exchange(other.held_, false);
    }
    return *this;
}

result<void> endpoint::send(std::string_view bytes, std::span<const endpoint* const> channels,
                            std::span<const stream* const> streams) {
    if (!held_) return std::unexpected(error{ errc::closed, "sending on a channel" });
    std::vector<detail::carried> carried;
    carried.reserve(channels.size() + streams.size());
    for (const auto* c : channels) {
        if (c == nullptr || !*c) return std::unexpected(error{ errc::invalid, "sending a channel that is not held" });
        carried.push_back({ detail::kChannel, c->h_ });
    }
    for (const auto* s : streams) {
        if (s == nullptr || !*s) return std::unexpected(error{ errc::invalid, "sending a stream that is not held" });
        carried.push_back({ detail::kStream, s->handle() });
    }
    if (const int rc = detail::send(h_, bytes.data(), bytes.size(), carried.data(), carried.size()); rc != kal_ok)
        return std::unexpected(none(rc, std::format("sending {} bytes and {} handles on a channel", bytes.size(),
                                                    carried.size())));
    return {};
}

result<message> endpoint::receive() {
    if (!held_) return std::unexpected(error{ errc::closed, "receiving on a channel" });
    // Room for a usual message; one larger stays in the channel and is taken
    // again with the room it says it needs.
    std::string bytes(4096, '\0');
    std::vector<detail::carried> carried(16);
    std::size_t len = 0, count = 0;
    for (;;) {
        const int rc = detail::receive(h_, bytes.data(), bytes.size(), len, carried.data(), carried.size(), count);
        if (rc == kal_ok) break;
        if (rc == kal_err_no_space && (len > bytes.size() || count > carried.size())) {
            bytes.resize(std::max(len, bytes.size()));
            carried.resize(std::max(count, carried.size()));
            continue;
        }
        return std::unexpected(none(rc, "receiving on a channel"));
    }
    message m;
    bytes.resize(len);
    m.bytes = std::move(bytes);
    for (std::size_t i = 0; i < count; ++i) {
        const auto& c = carried[i];
        if (c.kind == detail::kChannel) m.channels.push_back(endpoint::adopt(c.h));
        else if (c.kind == detail::kStream) m.streams.push_back(stream::adopt(c.h));
        else { detail::release(c); ++m.released; }
    }
    return m;
}

void endpoint::close() noexcept {
    if (held_) detail::close(h_);
    held_ = false;
    h_ = 0;
}

}  // namespace mcpplibs::os::channel
