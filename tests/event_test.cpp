// mcpplibs.os.event: one thread runs what a pipe, a connection, a listener and a started program
// complete, and what another thread posts.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;
using namespace std::chrono_literals;

child event_child{"event-exit", [](std::vector<std::string>) { return 7; }};

namespace {

// Runs the queue until `done' holds or `bound' passes.
bool run_until(os::event::queue& q, const std::function<bool()>& done, std::chrono::milliseconds bound = 5000ms) {
    const auto until = std::chrono::steady_clock::now() + bound;
    while (!done() && std::chrono::steady_clock::now() < until) {
        auto r = q.run_for(100ms);
        if (!r) return false;
    }
    return done();
}

}  // namespace

UTest event_tests{"event", [] {
    auto q = os::event::queue::open();
    expect(q.has_value()) << "a queue is opened";
    if (!q) return;

    {
        // A function posted from another thread runs on the queue's.
        const auto here = std::this_thread::get_id();
        std::thread::id ran_on{};
        std::jthread other([&] { q->post([&] { ran_on = std::this_thread::get_id(); }); });
        other.join();
        expect(run_until(*q, [&] { return ran_on != std::thread::id{}; }) && ran_on == here)
            << "a post from another thread runs on the thread that runs the queue";
    }

    {
        // A pipe: the read completes with what the other end wrote, in the caller's buffer.
        auto p = os::channel::stream::pipe();
        expect(p.has_value()) << "a pipe is made";
        if (p) {
            std::array<char, 16> buf{};
            std::optional<os::result<std::size_t>> got;
            auto t = q->read(p->first, buf, [&](os::result<std::size_t> r) { got = std::move(r); });
            expect(t.has_value()) << "a read is submitted upon a pipe";
            expect(!run_until(*q, [&] { return got.has_value(); }, 100ms)) << "it has not completed while nothing was written";
            expect(p->second.write("queued").has_value()) << "the other end is written";
            expect(run_until(*q, [&] { return got.has_value(); }) && *got && **got == 6
                   && std::string_view(buf.data(), 6) == "queued")
                << "the read completes with the bytes, in the caller's buffer";

            // Cancelled: its function runs with errc::closed.
            got.reset();
            auto c = q->read(p->first, buf, [&](os::result<std::size_t> r) { got = std::move(r); });
            expect(c.has_value()) << "a second read is submitted";
            if (c) q->cancel(*c);
            expect(run_until(*q, [&] { return got.has_value(); }) && !*got && got->error().code == os::errc::closed)
                << "a cancelled read's function runs with errc::closed";

            // The writer ends: the read completes with zero.
            got.reset();
            (void)q->read(p->first, buf, [&](os::result<std::size_t> r) { got = std::move(r); });
            p->second.close();
            expect(run_until(*q, [&] { return got.has_value(); }) && *got && **got == 0)
                << "a read completes with zero when the other end has gone";
        }
    }

    {
        // A listener and a connection at a name: the accept and the receive through the queue.
        const auto dir = std::filesystem::temp_directory_path();
        auto caps = os::fs::caps(dir);
        if (caps && caps->local_endpoint) {
            const auto name = std::format("os-event-{}", os::process::self()->id);
            auto l = os::ipc::listener::listen(dir, name);
            expect(l.has_value()) << "a listener is opened at a name";
            if (l) {
                std::optional<os::result<os::ipc::connection>> accepted;
                auto t = q->accept(*l, [&](os::result<os::ipc::connection> c) { accepted = std::move(c); });
                expect(t.has_value()) << "an accept is submitted";
                auto c = os::ipc::connection::connect(dir, name);
                expect(c.has_value()) << "a connection is made";
                expect(run_until(*q, [&] { return accepted.has_value(); }) && *accepted && (*accepted)->valid())
                    << "the accept completes with the connection";
                if (c && accepted && *accepted) {
                    std::array<char, 16> buf{};
                    std::optional<os::result<os::event::taken>> got;
                    (void)q->receive(**accepted, buf, [&](os::result<os::event::taken> r) { got = std::move(r); });
                    expect(c->write("over").has_value()) << "the other end writes";
                    expect(run_until(*q, [&] { return got.has_value(); }) && *got && (*got)->bytes == 4
                           && std::string_view(buf.data(), 4) == "over" && (*got)->files.empty())
                        << "the receive completes with the bytes and no file";
                }
            }
        } else {
            std::printf("  (the temporary directory's volume holds no local endpoint)\n");
        }
    }

    {
        // A started program's end, as process::wait answers it.
        const auto again = child_command("event-exit", {});
        os::process::spawn_options o;
        o.program = again.front();
        o.args.assign(again.begin() + 1, again.end());
        auto p = os::process::process::spawn(o);
        expect(p.has_value()) << "a copy is started";
        if (p) {
            std::optional<os::result<os::process::exit_status>> ended;
            auto t = q->wait(*p, [&](os::result<os::process::exit_status> s) { ended = std::move(s); });
            expect(t.has_value()) << "its end is submitted";
            expect(run_until(*q, [&] { return ended.has_value(); }, 10000ms) && *ended && (*ended)->code == 7
                   && !(*ended)->by_environment)
                << "it completes with the program's status";
            auto again_status = p->wait();
            expect(again_status && again_status->code == 7) << "and the program is still waited for as before";
        }
    }

    {
        // A queue closed with a read outstanding runs nothing of it.
        auto other = os::event::queue::open();
        auto p = os::channel::stream::pipe();
        if (other && p) {
            std::array<char, 8> buf{};
            bool ran = false;
            (void)other->read(p->first, buf, [&](os::result<std::size_t>) { ran = true; });
            *other = os::event::queue{};
            (void)p->second.write("late");
            std::this_thread::sleep_for(50ms);
            expect(!ran) << "a queue closed with a read outstanding runs none of its functions";
        }
    }
    std::printf("  (operations performed by a thread of their own: %zu)\n", q->threads());
}};
