module mcpplibs.os.net;

import std;
import openkal.types;
import openkal.conn;
import mcpplibs.os.error;
import mcpplibs.os.ipc;

namespace mcpplibs::os::net {

namespace {

error refused(std::string_view text, std::string_view why) {
    return error{ errc::invalid, std::format("\"{}\" is not an address: {}", text, why) };
}

// A decimal number of at most `digits' digits with no leading zero, at most `most'.
std::optional<std::uint32_t> decimal(std::string_view text, std::size_t digits, std::uint64_t most) {
    if (text.empty() || text.size() > digits) return std::nullopt;
    if (text.size() > 1 && text.front() == '0') return std::nullopt;
    std::uint64_t value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + static_cast<std::uint64_t>(c - '0');
    }
    if (value > most) return std::nullopt;
    return static_cast<std::uint32_t>(value);
}

// Four decimal parts into `out' (four bytes), or what is wrong.
std::optional<std::string_view> dotted(std::string_view text, std::uint8_t* out) {
    std::size_t part = 0;
    while (true) {
        const auto dot = text.find('.');
        const auto piece = text.substr(0, dot);
        if (part == 4) return "more than four parts";
        const auto value = decimal(piece, 3, 255);
        if (!value) {
            if (piece.empty()) return "an empty part";
            if (piece.size() > 1 && piece.front() == '0' && piece.find_first_not_of("0123456789") == std::string_view::npos)
                return "a part with a leading zero";
            return "a part that is not a number from 0 to 255";
        }
        out[part++] = static_cast<std::uint8_t>(*value);
        if (dot == std::string_view::npos) break;
        text.remove_prefix(dot + 1);
    }
    if (part != 4) return "fewer than four parts";
    return std::nullopt;
}

std::optional<std::uint16_t> hex_group(std::string_view text) {
    if (text.empty() || text.size() > 4) return std::nullopt;
    std::uint32_t value = 0;
    for (const char c : text) {
        std::uint32_t digit = 0;
        if (c >= '0' && c <= '9') digit = static_cast<std::uint32_t>(c - '0');
        else if (c >= 'a' && c <= 'f') digit = static_cast<std::uint32_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = static_cast<std::uint32_t>(c - 'A' + 10);
        else return std::nullopt;
        value = value * 16 + digit;
    }
    return static_cast<std::uint16_t>(value);
}

// The groups of one side of `::' (or of the whole), into `out' as bytes; an IPv4
// tail is allowed when `last'. The number of bytes written, or what is wrong.
std::expected<std::size_t, std::string_view> groups(std::string_view text, bool last, std::uint8_t* out, std::size_t room) {
    std::size_t written = 0;
    if (text.empty()) return written;
    while (true) {
        const auto colon = text.find(':');
        const auto piece = text.substr(0, colon);
        if (colon == std::string_view::npos && last && piece.find('.') != std::string_view::npos) {
            if (written + 4 > room) return std::unexpected("more than eight groups");
            if (const auto wrong = dotted(piece, out + written)) return std::unexpected(*wrong);
            return written + 4;
        }
        const auto value = hex_group(piece);
        if (!value) return std::unexpected(piece.empty() ? std::string_view{ "an empty group" }
                                                        : std::string_view{ "a group that is not one to four hexadecimal digits" });
        if (written + 2 > room) return std::unexpected("more than eight groups");
        out[written++] = static_cast<std::uint8_t>(*value >> 8);
        out[written++] = static_cast<std::uint8_t>(*value & 0xff);
        if (colon == std::string_view::npos) return written;
        text.remove_prefix(colon + 1);
    }
}

kal_endpoint to_kal(const endpoint& at) {
    kal_endpoint e{};
    const auto bytes = at.address.bytes();
    std::ranges::copy(bytes, e.addr);
    e.addr_len = static_cast<kal_u32>(bytes.size());
    if (at.address.is_v6() && at.address.scope() != 0) {
        for (int i = 0; i < 4; ++i) e.addr[16 + i] = static_cast<kal_u8>((at.address.scope() >> (i * 8)) & 0xffu);
        e.addr_len = 20;
    }
    e.port = at.port;
    return e;
}

result<endpoint> from_kal_endpoint(const kal_endpoint& e, std::string_view what) {
    endpoint out;
    out.port = static_cast<std::uint16_t>(e.port);
    if (e.addr_len == 4) {
        out.address = address::v4(e.addr[0], e.addr[1], e.addr[2], e.addr[3]);
        return out;
    }
    if (e.addr_len == 16 || e.addr_len == 20) {
        std::array<std::uint8_t, 16> bytes{};
        std::copy_n(e.addr, 16, bytes.begin());
        std::uint32_t scope = 0;
        if (e.addr_len == 20)
            for (int i = 0; i < 4; ++i) scope |= static_cast<std::uint32_t>(e.addr[16 + i]) << (i * 8);
        out.address = address::v6(bytes, scope);
        return out;
    }
    return std::unexpected(error{ errc::not_supported, std::format("{}: an endpoint of {} bytes", what, e.addr_len) });
}

}  // namespace

result<address> address::parse(std::string_view text) {
    if (text.find(':') == std::string_view::npos) {
        if (text.find('%') != std::string_view::npos) return std::unexpected(refused(text, "a scope belongs to an IPv6 address"));
        std::uint8_t bytes[4]{};
        if (const auto wrong = dotted(text, bytes)) return std::unexpected(refused(text, *wrong));
        return v4(bytes[0], bytes[1], bytes[2], bytes[3]);
    }
    std::string_view body = text;
    std::uint32_t scope = 0;
    if (const auto percent = text.find('%'); percent != std::string_view::npos) {
        const auto given = text.substr(percent + 1);
        const auto number = decimal(given, 10, 0xffffffffull);
        if (!number) {
            if (!given.empty() && given.find_first_not_of("0123456789") != std::string_view::npos)
                return std::unexpected(refused(text, "a scope is given by its number; an interface's name is not looked up"));
            return std::unexpected(refused(text, "a scope that is not a number below 2^32"));
        }
        scope = *number;
        body = text.substr(0, percent);
    }
    std::array<std::uint8_t, 16> bytes{};
    const auto gap = body.find("::");
    if (gap == std::string_view::npos) {
        const auto n = groups(body, true, bytes.data(), 16);
        if (!n) return std::unexpected(refused(text, n.error()));
        if (*n != 16) return std::unexpected(refused(text, "fewer than eight groups, and no `::'"));
        return v6(bytes, scope);
    }
    if (body.find("::", gap + 1) != std::string_view::npos) return std::unexpected(refused(text, "`::' more than once"));
    const auto left = body.substr(0, gap), right = body.substr(gap + 2);
    if ((!left.empty() && left.back() == ':') || (!right.empty() && right.front() == ':'))
        return std::unexpected(refused(text, "`:::'"));
    std::array<std::uint8_t, 16> tail{};
    const auto head_n = groups(left, false, bytes.data(), 14);
    if (!head_n) return std::unexpected(refused(text, head_n.error()));
    const auto tail_n = groups(right, true, tail.data(), 14);
    if (!tail_n) return std::unexpected(refused(text, tail_n.error()));
    if (*head_n + *tail_n > 14) return std::unexpected(refused(text, "`::' stands for no group"));
    std::copy_n(tail.begin(), *tail_n, bytes.begin() + static_cast<std::ptrdiff_t>(16 - *tail_n));
    return v6(bytes, scope);
}

std::string address::to_string() const {
    if (is_v4()) return std::format("{}.{}.{}.{}", bytes_[0], bytes_[1], bytes_[2], bytes_[3]);
    std::string out;
    if (is_v4_mapped()) {
        out = std::format("::ffff:{}.{}.{}.{}", bytes_[12], bytes_[13], bytes_[14], bytes_[15]);
    } else {
        std::array<std::uint16_t, 8> group{};
        for (std::size_t i = 0; i < 8; ++i)
            group[i] = static_cast<std::uint16_t>((bytes_[2 * i] << 8) | bytes_[2 * i + 1]);
        // The longest run of two or more zero groups, the first of equal runs (RFC 5952 4.2).
        std::size_t best_at = 8, best_length = 1;
        for (std::size_t i = 0; i < 8;) {
            if (group[i] != 0) { ++i; continue; }
            std::size_t end = i;
            while (end < 8 && group[end] == 0) ++end;
            if (end - i > best_length) { best_at = i; best_length = end - i; }
            i = end;
        }
        for (std::size_t i = 0; i < 8; ++i) {
            if (i == best_at) {
                out += "::";
                i += best_length - 1;
                continue;
            }
            if (!out.empty() && out.back() != ':') out += ':';
            out += std::format("{:x}", group[i]);
        }
    }
    if (scope_ != 0) out += std::format("%{}", scope_);
    return out;
}

bool address::is_loopback() const noexcept {
    if (is_v4()) return bytes_[0] == 127;
    return bytes_ == loopback_v6().bytes_;
}

bool address::is_unspecified() const noexcept {
    return std::ranges::all_of(bytes(), [](std::uint8_t b) { return b == 0; });
}

bool address::is_link_local() const noexcept {
    if (is_v4()) return bytes_[0] == 169 && bytes_[1] == 254;
    return bytes_[0] == 0xfe && (bytes_[1] & 0xc0) == 0x80;
}

bool address::is_v4_mapped() const noexcept {
    if (!is_v6()) return false;
    for (std::size_t i = 0; i < 10; ++i)
        if (bytes_[i] != 0) return false;
    return bytes_[10] == 0xff && bytes_[11] == 0xff;
}

result<endpoint> endpoint::parse(std::string_view text) {
    std::string_view host, port;
    if (!text.empty() && text.front() == '[') {
        const auto close = text.find(']');
        if (close == std::string_view::npos || close + 1 >= text.size() || text[close + 1] != ':')
            return std::unexpected(error{ errc::invalid, std::format("\"{}\" is not an endpoint: `[address]:port'", text) });
        host = text.substr(1, close - 1);
        port = text.substr(close + 2);
    } else {
        const auto colon = text.rfind(':');
        if (colon == std::string_view::npos)
            return std::unexpected(error{ errc::invalid, std::format("\"{}\" is not an endpoint: no port", text) });
        host = text.substr(0, colon);
        port = text.substr(colon + 1);
        if (host.find(':') != std::string_view::npos)
            return std::unexpected(error{ errc::invalid, std::format("\"{}\" is not an endpoint: an IPv6 address is written in brackets", text) });
    }
    auto at = net::address::parse(host);
    if (!at) return std::unexpected(at.error());
    if (text.front() == '[' && !at->is_v6())
        return std::unexpected(error{ errc::invalid, std::format("\"{}\" is not an endpoint: brackets hold an IPv6 address", text) });
    const auto number = decimal(port, 5, 65535);
    if (!number) return std::unexpected(error{ errc::invalid, std::format("\"{}\" is not an endpoint: a port is a number from 0 to 65535", text) });
    return endpoint{ *at, static_cast<std::uint16_t>(*number) };
}

std::string endpoint::to_string() const {
    return address.is_v6() ? std::format("[{}]:{}", address.to_string(), port)
                           : std::format("{}:{}", address.to_string(), port);
}

bool ipv6() { return kal::conn::has(kal::conn::ipv6); }

result<ipc::listener> listen(const endpoint& at) {
    const kal_endpoint where = to_kal(at);
    const auto [l, rc] = kal::conn::listen(kal::conn::stream, kal::conn::at(where));
    if (rc != kal_ok) return std::unexpected(from_kal(rc, std::format("listening on {}", at.to_string())));
    return ipc::listener::adopt(static_cast<std::uintptr_t>(l.h));
}

result<ipc::connection> connect(const endpoint& to) {
    const kal_endpoint where = to_kal(to);
    const auto [c, rc] = kal::conn::open(kal::conn::stream, kal::conn::at(where));
    if (rc != kal_ok) return std::unexpected(from_kal(rc, std::format("connecting to {}", to.to_string())));
    return ipc::connection::adopt(static_cast<std::uintptr_t>(c.h));
}

result<endpoint> local(const ipc::listener& listener) {
    if (!listener.valid()) return std::unexpected(error{ errc::closed, "the endpoint of a closed listener" });
    const auto [e, rc] = kal::conn::local(kal_listener{ listener.link() });
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "the endpoint of a listener"));
    return from_kal_endpoint(e, "the endpoint of a listener");
}

result<endpoint> local(const ipc::connection& connection) {
    if (!connection.valid()) return std::unexpected(error{ errc::closed, "the endpoint of a closed connection" });
    const auto [e, rc] = kal::conn::local(kal_conn{ connection.link() });
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "the local endpoint of a connection"));
    return from_kal_endpoint(e, "the local endpoint of a connection");
}

result<endpoint> peer(const ipc::connection& connection) {
    if (!connection.valid()) return std::unexpected(error{ errc::closed, "the peer of a closed connection" });
    const auto [e, rc] = kal::conn::peer(kal_conn{ connection.link() });
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "the peer of a connection"));
    return from_kal_endpoint(e, "the peer of a connection");
}

result<loopback_listener> loopback_listener::listen(std::uint16_t port) {
    const kal_endpoint at = to_kal(endpoint{ address::loopback_v4(), port });
    const auto [l, rc] = kal::conn::listen(kal::conn::stream, kal::conn::at(at));
    if (rc != kal_ok) return std::unexpected(from_kal(rc, std::format("listening on 127.0.0.1:{}", port)));
    loopback_listener out;
    out.listener_ = static_cast<std::uintptr_t>(l.h);
    out.port_ = static_cast<std::uint16_t>(kal::conn::local(l).ep.port);
    return out;
}

loopback_listener::loopback_listener(loopback_listener&& o) noexcept
    : listener_(std::exchange(o.listener_, 0)), port_(o.port_) {}
loopback_listener& loopback_listener::operator=(loopback_listener&& o) noexcept {
    if (this != &o) { close(); listener_ = std::exchange(o.listener_, 0); port_ = o.port_; }
    return *this;
}
loopback_listener::~loopback_listener() { close(); }

result<ipc::connection> loopback_listener::accept() {
    if (!listener_) return std::unexpected(error{ errc::closed, "accepting on a closed listener" });
    const auto [c, rc] = kal::conn::accept(kal_listener{ listener_ });
    if (rc != kal_ok) return std::unexpected(from_kal(rc, "accepting a loopback connection"));
    return ipc::connection::adopt(static_cast<std::uintptr_t>(c.h));
}

void loopback_listener::close() {
    if (listener_) { kal::conn::close(kal_listener{ listener_ }); listener_ = 0; }
}

result<ipc::connection> connect_loopback(std::uint16_t port) {
    return connect(endpoint{ address::loopback_v4(), port });
}

}  // namespace mcpplibs::os::net
