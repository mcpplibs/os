// mcpplibs.os.net --- TCP at an address: a listener and a connection at any IPv4
// or IPv6 address and port (openkal.conn's stream at a `kal_endpoint'), read and
// written as `ipc' reads and writes them, and the loopback's own short forms for
// a peer on this machine that speaks TCP (an editor's language client, a
// debugger). A program that chooses both ends on one machine uses `ipc', which
// only the holders of a directory reach; an address here is reached by every
// program that can route to it.
//
// Addresses are numbers: there is no resolution of a host name, as openkal has
// no resolver (design 2026-12-21).
export module mcpplibs.os.net;

import std;
export import mcpplibs.os.error;
export import mcpplibs.os.ipc;

export namespace mcpplibs::os::net {

enum class family { v4, v6 };

// An IPv4 address, or an IPv6 address with its scope (the index of the interface a
// link-local address is on; zero for none). Bytes in network order.
class address {
public:
    // 0.0.0.0.
    constexpr address() noexcept = default;
    static constexpr address v4(std::uint8_t a, std::uint8_t b, std::uint8_t c, std::uint8_t d) noexcept {
        address out;
        out.bytes_ = { a, b, c, d };
        return out;
    }
    static constexpr address v6(const std::array<std::uint8_t, 16>& bytes, std::uint32_t scope = 0) noexcept {
        address out;
        out.bytes_ = bytes;
        out.scope_ = scope;
        out.family_ = family::v6;
        return out;
    }
    static constexpr address loopback_v4() noexcept { return v4(127, 0, 0, 1); }
    static constexpr address loopback_v6() noexcept {
        return v6({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 });
    }
    // The unspecified address: a listener there is at every address of its family.
    static constexpr address any_v4() noexcept { return {}; }
    static constexpr address any_v6() noexcept { return v6({}); }

    // `192.0.2.1'; `2001:db8::1', `::ffff:192.0.2.1', `fe80::1%3' (RFC 4291 section 2.2,
    // a decimal scope after `%'). errc::invalid, saying what is wrong, for anything else:
    // a part with a leading zero, a scope given by an interface's name.
    static result<address> parse(std::string_view text);

    // RFC 5952's form for IPv6 (lower case, the longest run of zero groups as `::'),
    // the scope after `%'; four decimal parts for IPv4.
    std::string to_string() const;

    constexpr family kind() const noexcept { return family_; }
    constexpr bool is_v4() const noexcept { return family_ == family::v4; }
    constexpr bool is_v6() const noexcept { return family_ == family::v6; }
    // Four bytes for IPv4, sixteen for IPv6.
    constexpr std::span<const std::uint8_t> bytes() const noexcept {
        return std::span<const std::uint8_t>(bytes_.data(), is_v4() ? 4 : 16);
    }
    constexpr std::uint32_t scope() const noexcept { return scope_; }

    // 127.0.0.0/8, ::1.
    bool is_loopback() const noexcept;
    // 0.0.0.0, ::.
    bool is_unspecified() const noexcept;
    // 169.254.0.0/16, fe80::/10.
    bool is_link_local() const noexcept;
    // ::ffff:0:0/96, an IPv4 address as IPv6 writes it.
    bool is_v4_mapped() const noexcept;

    friend constexpr bool operator==(const address&, const address&) noexcept = default;
    friend constexpr auto operator<=>(const address&, const address&) noexcept = default;

private:
    family                        family_ = family::v4;
    std::array<std::uint8_t, 16>  bytes_{};
    std::uint32_t                 scope_ = 0;
};

// An address and a port.
struct endpoint {
    net::address  address;
    std::uint16_t port = 0;

    // `192.0.2.1:80', `[2001:db8::1]:80', `[fe80::1%3]:80'.
    static result<endpoint> parse(std::string_view text);
    std::string to_string() const;

    // Written out: a defaulted comparison here, where the member is named as its type is,
    // stops GCC 16.1 in a program that imports the module (an internal compiler error).
    friend constexpr bool operator==(const endpoint& a, const endpoint& b) noexcept {
        return a.address == b.address && a.port == b.port;
    }
    friend constexpr std::strong_ordering operator<=>(const endpoint& a, const endpoint& b) noexcept {
        if (const auto first = a.address <=> b.address; first != 0) return first;
        return a.port <=> b.port;
    }
};

// Whether this environment reaches IPv6 addresses (openkal.conn's KAL_CONN_PROP_IPV6).
bool ipv6();

// A listener at the endpoint: a port of zero asks the system for one, which
// `local' then reports; the unspecified address listens at every address of its
// family (and, at `::', at IPv4's as well where the system's default is so: Linux
// and macOS, not Windows). Its connections carry bytes.
result<ipc::listener> listen(const endpoint& at);

// A connection to the endpoint. It waits as long as the system does for an
// address that does not answer: openkal has no bounded open.
result<ipc::connection> connect(const endpoint& to);

// Where each end is.
result<endpoint> local(const ipc::listener& listener);
result<endpoint> local(const ipc::connection& connection);
result<endpoint> peer(const ipc::connection& connection);

// A listener on 127.0.0.1, at the port given or, for zero, one the system
// chooses; and a connection to such a port. Both read and write as
// `ipc::connection' does.
class loopback_listener {
public:
    static result<loopback_listener> listen(std::uint16_t port = 0);
    loopback_listener() = default;
    loopback_listener(loopback_listener&&) noexcept;
    loopback_listener& operator=(loopback_listener&&) noexcept;
    loopback_listener(const loopback_listener&) = delete;
    loopback_listener& operator=(const loopback_listener&) = delete;
    ~loopback_listener();
    std::uint16_t port() const noexcept { return port_; }
    result<ipc::connection> accept();
    void close();
private:
    std::uintptr_t listener_ = 0;
    std::uint16_t  port_ = 0;
};

result<ipc::connection> connect_loopback(std::uint16_t port);

}  // namespace mcpplibs::os::net
