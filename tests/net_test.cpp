// mcpplibs.os.net (0.4.19): the text of addresses, a listener at the unspecified
// address reached on each loopback, and two programs off the loopback: this test
// starts a copy of itself that connects to an address of this machine given in
// OS_NET_ADDRESS (IPv4) and OS_NET_ADDRESS_V6 (IPv6, with its scope where it is
// link-local). CI finds them on each runner.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

namespace {

// The copy: connects to the endpoint, says who it is, reads the answer.
int connect_and_speak(std::string_view text) {
    auto to = os::net::endpoint::parse(text);
    if (!to) return 2;
    auto c = os::net::connect(*to);
    if (!c) {
        (void)os::stdio::write_error(c.error().message());
        return 3;
    }
    if (!c->write("across")) return 4;
    std::string got;
    while (got.size() < 9) {
        auto r = c->read_for(std::chrono::seconds(20));
        if (!r || !*r || (*r)->empty()) return 5;
        got += **r;
    }
    return got == "re:across" ? 0 : 6;
}

child net_child{"net-connect", [](std::vector<std::string> args) {
    return args.size() == 1 ? connect_and_speak(args[0]) : 98;
}};

std::string read_all(os::ipc::connection& c, std::size_t size) {
    std::string got;
    while (got.size() < size) {
        auto r = c.read_for(std::chrono::seconds(20));
        if (!r || !*r || (*r)->empty()) break;
        got += **r;
    }
    return got;
}

void off_the_loopback(std::string_view variable, os::net::family family) {
    const auto given = os::env::get(variable);
    if (!given || given->empty()) {
        std::printf("  (%.*s is not set: two programs off the loopback were not run for this family)\n",
                    static_cast<int>(variable.size()), variable.data());
        return;
    }
    const auto at = os::net::address::parse(*given);
    expect(at && at->kind() == family) << std::format("{} holds an address of its family: {}", variable, *given);
    if (!at || at->kind() != family) return;
    expect(!at->is_loopback() && !at->is_unspecified()) << "and it is neither a loopback nor the unspecified address";
    const auto any = family == os::net::family::v4 ? os::net::address::any_v4() : os::net::address::any_v6();
    auto l = os::net::listen({ any, 0 });
    expect(l.has_value()) << std::format("a listener at every address of the family ({})", l ? "" : l.error().message());
    if (!l) return;
    const auto port = os::net::local(*l);
    expect(port && port->port != 0) << "is given a port";
    if (!port) return;
    const os::net::endpoint to{ *at, port->port };
    const auto again = child_command("net-connect", std::vector<std::string>{ to.to_string() });
    os::process::spawn_options o;
    o.program = again.front();
    o.args.assign(again.begin() + 1, again.end());
    auto p = os::process::process::spawn(o);
    expect(p.has_value()) << "a second program is started";
    if (!p) return;
    auto c = l->accept_for(std::chrono::seconds(20));
    expect(c && *c) << std::format("and connects to {}", to.to_string());
    if (c && *c) {
        auto& accepted = **c;
        const auto from = os::net::peer(accepted);
        expect(from && from->address == *at)
            << std::format("from that address, not a loopback one ({})", from ? from->to_string() : from.error().message());
        const auto mine = os::net::local(accepted);
        expect(mine && mine->address == *at && mine->port == port->port) << "at that address and the listener's port";
        expect(read_all(accepted, 6) == "across") << "its bytes arrive";
        expect(accepted.write("re:across").has_value()) << "and the answer is written";
    }
    auto status = p->wait();
    expect(status && status->success()) << "and the second program reads the answer";
}

}  // namespace

UTest net_text{"net text", [] {
    using os::net::address;
    const std::pair<std::string_view, std::string_view> same[] = {
        { "0.0.0.0", "0.0.0.0" }, { "192.0.2.1", "192.0.2.1" }, { "255.255.255.255", "255.255.255.255" },
        { "::", "::" }, { "::1", "::1" }, { "2001:db8::1", "2001:db8::1" },
        { "2001:0DB8:0000:0000:0000:0000:0000:0001", "2001:db8::1" },
        { "2001:db8:0:0:1:0:0:1", "2001:db8::1:0:0:1" },        // the first of two equal runs
        { "2001:db8:0:1:1:1:1:1", "2001:db8:0:1:1:1:1:1" },     // one zero group is not `::'
        { "2001:0:0:1:0:0:0:1", "2001:0:0:1::1" },              // the longest run
        { "fe80::1%3", "fe80::1%3" }, { "1::", "1::" }, { "::ffff:192.0.2.1", "::ffff:192.0.2.1" },
        { "::ffff:c000:201", "::ffff:192.0.2.1" }, { "1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7:8" },
        { "1:2:3:4:5:6:192.0.2.1", "1:2:3:4:5:6:c000:201" }, { "::192.0.2.1", "::c000:201" },
    };
    for (const auto& [text, canonical] : same) {
        const auto a = address::parse(text);
        expect(a && a->to_string() == canonical)
            << std::format("{} reads and is written {} ({})", text, canonical, a ? a->to_string() : a.error().message());
        if (a) {
            const auto back = address::parse(a->to_string());
            expect(back && *back == *a) << "and reads back as itself";
        }
    }
    const std::string_view refused[] = {
        "", "1.2.3", "1.2.3.4.5", "256.0.0.1", "01.2.3.4", "1..2.3", "1.2.3.4%1", "a.b.c.d",
        ":", ":::", "1:::2", "1::2::3", "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7", "1:2:3:4::5:6:7:8",
        "12345::", "g::", ":1::", "::1:", "fe80::1%eth0", "fe80::1%", "fe80::1%4294967296", "::1.2.3",
        "1:2:3:4:5:6:7:1.2.3.4",
    };
    for (const auto text : refused) {
        const auto a = address::parse(text);
        expect(!a && a.error().code == os::errc::invalid) << std::format("\"{}\" is refused", text);
    }
    const auto named = address::parse("fe80::1%eth0");
    expect(!named && named.error().context.find("name") != std::string::npos) << "a scope's name is refused, saying so";

    expect(address::loopback_v4().is_loopback() && address::loopback_v6().is_loopback()) << "the loopbacks";
    expect(address::v4(127, 9, 9, 9).is_loopback() && !address::v4(128, 0, 0, 1).is_loopback()) << "127.0.0.0/8";
    expect(address::any_v4().is_unspecified() && address::any_v6().is_unspecified()) << "the unspecified addresses";
    expect(address::parse("fe80::1%2")->is_link_local() && address::v4(169, 254, 1, 1).is_link_local()) << "link-local";
    expect(address::parse("::ffff:10.0.0.1")->is_v4_mapped() && !address::loopback_v6().is_v4_mapped()) << "an IPv4-mapped address";
    expect(*address::parse("fe80::1%2") != *address::parse("fe80::1%3")) << "the scope is part of the address";

    using os::net::endpoint;
    const std::pair<std::string_view, std::string_view> endpoints[] = {
        { "192.0.2.1:80", "192.0.2.1:80" }, { "[2001:db8::1]:443", "[2001:db8::1]:443" },
        { "[fe80::1%3]:0", "[fe80::1%3]:0" }, { "0.0.0.0:65535", "0.0.0.0:65535" },
    };
    for (const auto& [text, canonical] : endpoints) {
        const auto e = endpoint::parse(text);
        expect(e && e->to_string() == canonical) << std::format("{} is an endpoint", text);
    }
    for (const auto text : { "192.0.2.1", "192.0.2.1:", "192.0.2.1:65536", "192.0.2.1:080", "::1:80", "[::1]80",
                             "[::1]:", "[192.0.2.1]:80", "[::1:80" }) {
        expect(!endpoint::parse(text)) << std::format("\"{}\" is not an endpoint", text);
    }
}};

UTest net_tests{"net", [] {
    {
        // At every IPv4 address, reached on the loopback; each end where it is.
        auto l = os::net::listen({ os::net::address::any_v4(), 0 });
        expect(l.has_value()) << "a listener at 0.0.0.0";
        const auto at = l ? os::net::local(*l) : os::result<os::net::endpoint>{};
        expect(at && at->address.is_unspecified() && at->address.is_v4() && at->port != 0)
            << "is at 0.0.0.0 and the port the system chose";
        if (l && at) {
            auto none = l->accept_for(std::chrono::milliseconds(50));
            expect(none && !*none) << "an accept with nobody connecting ends empty at its bound";
            auto c = os::net::connect({ os::net::address::loopback_v4(), at->port });
            expect(c.has_value()) << "a connection to 127.0.0.1 at the port";
            auto accepted = l->accept_for(std::chrono::seconds(10));
            expect(accepted && *accepted) << "is accepted";
            if (c && accepted && *accepted) {
                const auto peer = os::net::peer(**accepted);
                const auto mine = os::net::local(*c);
                expect(peer && mine && *peer == *mine && peer->address == os::net::address::loopback_v4())
                    << "the accepted peer is the connection's own end, on the loopback";
                const auto theirs = os::net::peer(*c);
                expect(theirs && theirs->port == at->port && theirs->address.is_loopback()) << "and its peer is the listener's port";
                expect(c->write("ping").has_value()) << "bytes are written";
                expect(read_all(**accepted, 4) == "ping") << "and read";
                expect((*accepted)->write("pong").has_value()) << "both ways";
                expect(read_all(*c, 4) == "pong") << "and read";
            }
        }
        auto closed = os::net::local(os::ipc::listener{});
        expect(!closed && closed.error().code == os::errc::closed) << "a closed listener has no endpoint";
    }
    if (os::net::ipv6()) {
        auto l = os::net::listen({ os::net::address::any_v6(), 0 });
        expect(l.has_value()) << "a listener at ::";
        const auto at = l ? os::net::local(*l) : os::result<os::net::endpoint>{};
        expect(at && at->address.is_v6() && at->port != 0) << "is at :: and a port";
        if (l && at) {
            auto c = os::net::connect({ os::net::address::loopback_v6(), at->port });
            expect(c.has_value()) << std::format("a connection to [::1] ({})", c ? "" : c.error().message());
            auto accepted = l->accept_for(std::chrono::seconds(10));
            expect(accepted && *accepted) << "is accepted";
            if (c && accepted && *accepted) {
                const auto peer = os::net::peer(**accepted);
                expect(peer && peer->address == os::net::address::loopback_v6()) << "from ::1";
                expect(c->write("six").has_value() && read_all(**accepted, 3) == "six") << "and carries bytes";
            }
        }
    } else {
        std::printf("  (this environment reaches no IPv6 address)\n");
    }
    {
        // Nobody at a port: refused, the endpoint named.
        auto l = os::net::listen({ os::net::address::loopback_v4(), 0 });
        const auto at = l ? os::net::local(*l) : os::result<os::net::endpoint>{};
        if (l && at) {
            l->close();
            auto c = os::net::connect(*at);
            expect(!c && c.error().context.find(at->to_string()) != std::string::npos)
                << "a connection where nobody listens fails, naming the endpoint";
        }
    }
    off_the_loopback("OS_NET_ADDRESS", os::net::family::v4);
    if (os::net::ipv6()) off_the_loopback("OS_NET_ADDRESS_V6", os::net::family::v6);
}};
