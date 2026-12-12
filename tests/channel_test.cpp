// mcpplibs.os.channel (0.4.11, openkal 0.26.3): messages whole and in order, a
// channel and a stream carried with the bytes, a message larger than the first
// room, the end of the other side, and a channel placed at a started program's
// input --- a copy of this test, which answers on it.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;
namespace channel = mcpplibs::os::channel;

// The started side: takes its input as a channel, answers each message with its
// bytes reversed, and writes "pong" into every stream that came with one.
child channel_child{"channel-echo", [](std::vector<std::string>) {
    auto ch = channel::endpoint::from_input();
    if (!ch) return 2;
    for (;;) {
        auto m = ch->receive();
        if (!m) return m.error().code == os::errc::closed ? 0 : 3;
        for (auto& s : m->streams) (void)s.write("pong");
        std::string back(m->bytes.rbegin(), m->bytes.rend());
        if (!ch->send(back)) return 4;
    }
}};

// A program that reaches a service by its name: connects, says who it is,
// and ends when the service answers.
child channel_connect_child{"channel-connect", [](std::vector<std::string> args) {
    if (args.size() != 1) return 2;
    auto ch = channel::endpoint::connect(args[0], "svc");
    if (!ch) return 3;
    if (!ch->send("joined")) return 4;
    auto m = ch->receive();
    return m && m->bytes == "welcome" ? 0 : 5;
}};

UTest channel_rendezvous_test{"channel_rendezvous", [] {
    if (!channel::available()) return;
    const auto dir = std::filesystem::temp_directory_path() / std::format("mcpplibs-os-rv-{}", os::process::self()->id);
    std::filesystem::create_directories(dir);
    {
        auto none = channel::endpoint::connect(dir, "svc");
        expect(!none && none.error().code == os::errc::not_found) << "nothing listening at a name is not_found";
        auto l = channel::listener::listen(dir, "svc");
        if (!l && l.error().code == os::errc::not_supported) {
            expect(true) << "this directory holds no local endpoint";
            return;
        }
        expect(l.has_value()) << "a listener at a name" << (l ? "" : ": " + l.error().message());
        if (!l) return;
        auto c = channel::endpoint::connect(dir, "svc");
        expect(c.has_value()) << "a connection at the name";
        auto pipe = channel::stream::pipe();
        if (c && pipe) {
            const channel::stream* streams[] = { &pipe->first };
            expect(c->send("before", {}, streams).has_value()) << "a message is sent before it is accepted";
            pipe->first.close();
            auto s = l->accept();
            expect(s.has_value()) << "and the listener accepts";
            if (s) {
                auto m = s->receive();
                expect(m && m->bytes == "before" && m->streams.size() == 1) << "and receives it with its stream";
                if (m && m->streams.size() == 1) {
                    expect(pipe->second.write("x").has_value());
                    pipe->second.close();
                    auto r = m->streams[0].read();
                    expect(r && *r == "x") << "the stream carried through a connection made at a name reads its pipe";
                }
            }
        }
        // Another program reaches the service by its name.
        const std::vector<std::string> where_args{ os::fs::generic_utf8(dir) };
        const auto again_cmd = child_command("channel-connect", where_args);
        os::process::spawn_options o;
        o.program = again_cmd.front();
        o.args.assign(again_cmd.begin() + 1, again_cmd.end());
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::inherit;
        auto started = os::process::process::spawn(o);
        expect(started.has_value()) << "a program is started that connects by the name";
        if (started) {
            auto peer = l->accept();
            auto hello = peer ? peer->receive() : std::unexpected(peer.error());
            expect(hello && hello->bytes == "joined") << "another program reaches the service by its name";
            if (peer) (void)peer->send("welcome");
            if (!hello) started->kill();
            auto st = started->wait();
            expect(st && st->code == 0) << "and hears its answer";
        }
        // A name in use is found so by a connection, which then waits to be
        // accepted as any connector that ended does.
        auto again = channel::listener::listen(dir, "svc");
        expect(!again && again.error().code == os::errc::exists) << "a name in use is exists";
        const auto where = l->where();
        l->close();
        expect(!std::filesystem::exists(where)) << "a listener closed removes its name";
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}};

// A standard stream handed to another (0.4.12): the view sends this program's own stream, the
// receiver writes through the copy it got, and the view closing leaves this program's open.
UTest channel_standard_stream_test{"channel_standard_stream", [] {
    if (!channel::available()) return;
    auto ends = channel::endpoint::pair();
    expect(fatal(static_cast<bool>(ends)));
    auto& [a, b] = *ends;
    {
        const auto err = channel::stream::standard(2);
        expect(static_cast<bool>(err));
        const channel::stream* handed[] = {&err};
        expect(fatal(static_cast<bool>(a.send("stderr", {}, handed))));
    }   // the view goes: standard error is still this program's
    auto got = b.receive();
    expect(fatal(static_cast<bool>(got)));
    expect(fatal(eq(got->streams.size(), 1u)));
    expect(static_cast<bool>(got->streams[0].write("channel_standard_stream: through the copy\n")));
    got->streams[0].close();
    expect(static_cast<bool>(channel::stream::standard(2).write("channel_standard_stream: and still here\n")));
    expect(!static_cast<bool>(channel::stream::standard(3))) << "only 0, 1 and 2 are standard";
}};

UTest channel_test{"channel", [] {
    if (auto here = channel::available(); !here) {
        // An ok image on a loader older than openkal 0.26.3.
        expect(here.error().code == os::errc::not_supported) << "no channel is said as not_supported";
        expect(!channel::endpoint::pair() && channel::endpoint::pair().error().code == os::errc::not_supported);
        return;
    }
    const auto lim = channel::limits();
    expect(lim && lim->bytes >= 4096 && lim->handles >= 16) << "a message of 4096 bytes and 16 handles at least";

    auto p = channel::endpoint::pair();
    expect(p.has_value()) << "a pair is made" << (p ? "" : ": " + p.error().message());
    if (!p) return;
    auto& [a, b] = *p;
    expect(a.send("one").has_value() && a.send("").has_value() && a.send("three").has_value());
    auto m1 = b.receive();
    auto m2 = b.receive();
    auto m3 = b.receive();
    expect(m1 && m1->bytes == "one" && m2 && m2->bytes.empty() && m3 && m3->bytes == "three")
        << "messages arrive whole, an empty one too, in the order sent";

    // A message larger than the first room the receiver offers.
    // Sent while the other end receives, as a program does: a send may wait for
    // the reader where the system holds less than a message.
    const std::string big(lim ? std::min<std::size_t>(lim->bytes, 60000) : 4096, 'x');
    bool sent = false;
    {
        std::jthread sender([&] { sent = b.send(big).has_value(); });
        auto mb = a.receive();
        expect(mb && mb->bytes == big) << "a large message is received whole";
    }
    expect(sent) << "and was sent";

    // A channel and a stream carried with the bytes.
    auto inner = channel::endpoint::pair();
    auto pipe = channel::stream::pipe();
    expect(inner && pipe) << "a second channel and a pipe";
    if (inner && pipe) {
        auto& [r, w] = *pipe;
        const channel::endpoint* chans[] = { &inner->second };
        const channel::stream* streams[] = { &r };
        expect(a.send("handles", chans, streams).has_value()) << "handles are sent";
        inner->second.close();
        r.close();
        auto got = b.receive();
        expect(got && got->bytes == "handles" && got->channels.size() == 1 && got->streams.size() == 1
               && got->released == 0) << "and received with their bytes, each of its kind";
        if (got && got->channels.size() == 1 && got->streams.size() == 1) {
            expect(inner->first.send("through").has_value());
            auto t = got->channels[0].receive();
            expect(t && t->bytes == "through") << "the channel received is the one sent";
            expect(w.write("piped").has_value());
            w.close();
            auto text = got->streams[0].read();
            expect(text && *text == "piped") << "and the stream received reads what the pipe's other end wrote";
        }
    }

    // The other end gone.
    a.close();
    auto end = b.receive();
    expect(!end && end.error().code == os::errc::closed) << "a closed other end is the channel's end";
    expect(!b.send("x") && b.send("x").error().code == os::errc::closed) << "and refuses what is sent to it";

    // Across a start: one end at the input of a copy of this program.
    auto q = channel::endpoint::pair();
    if (!q) return;
    auto& [mine, theirs] = *q;
    const auto again = child_command("channel-echo", {});
    os::process::spawn_options o;
    o.program = again.front();
    o.args.assign(again.begin() + 1, again.end());
    o.out = os::process::stdio::null;
    o.err = os::process::stdio::inherit;
    o.input_channel = &theirs;
    auto started = os::process::process::spawn(o);
    expect(started.has_value()) << "a program is started with a channel at its input"
                                << (started ? "" : ": " + started.error().message());
    if (!started) return;
    theirs.close();
    auto rp = channel::stream::pipe();
    expect(rp.has_value());
    if (rp) {
        const channel::stream* streams[] = { &rp->second };
        expect(mine.send("olleh", {}, streams).has_value());
        rp->second.close();
        auto back = mine.receive();
        expect(back && back->bytes == "hello") << "the started program answers on the channel";
        auto pong = rp->first.read();
        expect(pong && *pong == "pong") << "and wrote into the stream it received";
    }
    mine.close();
    auto st = started->wait();
    expect(st && st->code == 0) << "and ends when the channel does";

    o.in = os::process::stdio::pipe;
    auto both = os::process::process::spawn(o);
    expect(!both && both.error().code == os::errc::invalid) << "a channel and a pipe at one input are refused";
}};
