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
    const std::string big(lim ? std::min<std::size_t>(lim->bytes, 60000) : 4096, 'x');
    expect(b.send(big).has_value());
    auto mb = a.receive();
    expect(mb && mb->bytes == big) << "a large message is received whole";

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
