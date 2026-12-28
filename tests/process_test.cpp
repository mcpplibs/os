// mcpplibs.os.process: this test starts copies of itself.
#include <cstdio>   // `stderr': the C library's own stream, which a capture must also hold
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

// What starts this program again with an errand: the copy is the child below.
os::process::spawn_options copy_of_self(std::string errand) {
    const std::vector<std::string> args{ std::move(errand) };
    const auto again = child_command("errand", args);
    os::process::spawn_options o;
    o.program = again.front();
    o.args.assign(again.begin() + 1, again.end());
    return o;
}

int run_errand(std::string_view errand) {
    if (errand == "end-output") {
        // It speaks, ends its output, goes on, and what it writes after reaches nobody.
        (void)os::stdio::write_output("before");
        if (!os::stdio::end(os::stdio::stream::output)) return 3;
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        (void)os::stdio::write_output("after");
        return 0;
    }
    if (errand == "say") {
        (void)os::stdio::write_output("said");
        return 0;
    }
    if (errand == "spin") {
        // Processor time until something ends it, or ten seconds have passed.
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        volatile std::uint64_t counter = 0;
        while (std::chrono::steady_clock::now() < until) counter = counter + 1;
        return 0;
    }
    if (errand == "listen") {
        // Whether this program may listen at the loopback (0.4.21).
        const auto at = os::net::endpoint::parse("127.0.0.1:0");
        if (!at) return 3;
        (void)os::stdio::write_output(os::net::listen(*at) ? "listened" : "refused");
        return 0;
    }
    if (errand == "spin-below") {
        // A program that uses no time itself while what it started spins (0.4.21).
        auto o = copy_of_self("spin");
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::null;
        auto p = os::process::process::spawn(o);
        if (!p) return 1;
        (void)p->wait();
        return 0;
    }
    if (errand == "hog") {
        // Memory, 16 MiB a step and every page touched, up to 2 GiB, until something ends it.
        std::vector<std::unique_ptr<char[]>> held;
        for (int step = 0; step < 128; ++step) {
            constexpr std::size_t size = 16u << 20;
            held.push_back(std::make_unique<char[]>(size));
            for (std::size_t at = 0; at < size; at += 4096) held.back()[at] = static_cast<char>(at);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return 0;
    }
    if (errand == "relay") {
        // A program whose own output is a protocol: what it starts writes to
        // its error output instead.
        auto o = copy_of_self("say");
        o.out = os::process::stdio::error;
        o.err = os::process::stdio::inherit;
        auto p = os::process::process::spawn(o);
        if (!p) return 1;
        auto st = p->wait();
        return st && st->success() ? 0 : 2;
    }
    if (errand == "leave") {
        // Leaves a program behind that holds this one's output open.
        auto o = copy_of_self("sleep");
        o.out = os::process::stdio::inherit;
        o.err = os::process::stdio::null;
        auto p = os::process::process::spawn(o);
        if (!p) return 1;
        p->detach();
        return 0;
    }
    if (errand == "echo") {
        auto in = os::stdio::read_exactly(5);
        (void)os::stdio::write_output(in.value_or(""));
        (void)os::stdio::write_error("err");
        return 7;
    }
    if (errand == "env") {
        (void)os::stdio::write_output(os::env::get("OS_TEST_VALUE").value_or("<unset>"));
        return 0;
    }
    if (errand == "cwd") {
        (void)os::stdio::write_output(std::filesystem::current_path().filename().string());
        return 0;
    }
    if (errand == "both") {
        // Written in turn to both streams: a reader of one pipe for both sees
        // them in this order.
        (void)os::stdio::write_output("1");
        (void)os::stdio::write_error("2");
        (void)os::stdio::write_output("3");
        return 0;
    }
    if (errand == "become") {
        // This program becomes another copy of itself that returns 7.
        auto o = copy_of_self("seven");
        o.out = os::process::stdio::inherit;
        o.err = os::process::stdio::inherit;
        auto r = os::process::exec(o);
        (void)os::stdio::write_error(r ? "returned" : r.error().message());
        return 1;
    }
    if (errand == "become-waiting") {
        // This program becomes a copy of itself that waits (OS_TEST_DIR as given).
        auto o = copy_of_self("waiting");
        o.in = o.out = o.err = os::process::stdio::inherit;
        o.env = { { "OS_TEST_DIR", os::env::get("OS_TEST_DIR").value_or("") } };
        (void)os::process::exec(o);
        return 1;
    }
    if (errand == "waiting") {
        // Says it has started in OS_TEST_DIR, then waits longer than any starter does.
        const auto dir = os::env::get("OS_TEST_DIR").value_or("");
        (void)os::fs::write(std::filesystem::path(dir) / "started", "x");
        std::this_thread::sleep_for(std::chrono::seconds(60));
        return 0;
    }
    if (errand == "seven") {
        (void)os::stdio::write_output("became");
        return 7;
    }
    if (errand == "wait-input") {
        // Started: the starter writes nothing until it reads this, so the
        // reads below begin before any input can arrive however long the
        // system takes to start a program.
        (void)os::stdio::write_output("ready\n");
        (void)os::stdio::flush_output();
        // A zero bound asks without waiting.
        const auto asked = std::chrono::steady_clock::now();
        auto zero = os::stdio::read_input_for(std::chrono::milliseconds(0));
        if (zero && zero->has_value()) {
            (void)os::stdio::write_output((*zero)->empty() ? std::string("<end>") : "<" + **zero + ">");
            return 6;
        }
        if (std::chrono::steady_clock::now() - asked > std::chrono::seconds(2)) return 7;
        // Nothing arrives within the bound; then the input arrives and is read.
        auto none = os::stdio::read_input_for(std::chrono::milliseconds(100));
        if (none && none->has_value()) {
            // What arrived where nothing should have, for the report.
            (void)os::stdio::write_output((*none)->empty() ? std::string("<end>") : "<" + **none + ">");
            return (*none)->empty() ? 8 : 2;
        }
        if (!none) {
            (void)os::stdio::write_output("<" + none.error().message() + ">");
            return 9;
        }
        auto some = os::stdio::read_input_for(std::chrono::seconds(20));
        (void)os::stdio::write_output(some && some->has_value() ? **some : std::string("<none>"));
        return none ? 0 : 3;
    }
    if (errand == "divert") {
        auto d = os::stdio::output_to_error::begin();
        if (!d) return 4;
        (void)os::stdio::write_output("narration");
        (void)d->write_original("document");
        return 0;
    }
    if (errand == "capture") {
        // Both streams kept, written through openkal, the C library and a started program.
        auto e = os::stdio::capture::begin(os::stdio::stream::error);
        if (!e) {
            (void)os::stdio::write_output("unsupported");
            return 0;
        }
        (void)os::stdio::write_error("kal|");
        std::fputs("libc|", stderr);
        // What was written so far is taken while the stream stays kept (0.4.7).
        const auto first = e->take();
        (void)os::stdio::write_error("<" + first + ">");
        auto o = copy_of_self("say");
        o.out = os::process::stdio::error;
        o.err = os::process::stdio::inherit;
        if (auto p = os::process::process::spawn(o)) (void)p->wait();
        const auto kept = e->text();
        (void)os::stdio::write_error("after");
        (void)os::stdio::write_output("[" + kept + "]");
        return 0;
    }
    if (errand == "use") {
        // 64 MiB touched and some processor time, for the parent's account of
        // its children.
        std::vector<char> block(64u << 20);
        for (std::size_t i = 0; i < block.size(); i += 4096) block[i] = static_cast<char>(i);
        volatile std::uint64_t x = 0;
        for (std::uint64_t i = 0; i < 50'000'000; ++i) x = x + i * static_cast<unsigned char>(block[i % block.size()]);
        return x == 1 ? 9 : 0;
    }
    if (errand == "end-closed") {
        os::interrupt::end_as_output_closed();
        return 5;   // where the system has no such ending
    }
    if (errand == "create") {
        // A file created in the directory OS_TEST_DIR names, through what this
        // program was given.
        const auto dir = os::env::get("OS_TEST_DIR").value_or("");
        auto w = os::fs::write(std::filesystem::path(dir) / "created.txt", "x");
        (void)os::stdio::write_output(w ? "created" : "refused");
        // What it was given, for the starter to show when the outcome is not the one it asked for.
        std::string given;
        for (const auto& name : os::fs::preopens()) given += "[" + name + "] ";
        given += "KAL_PREOPENS=" + os::env::get("KAL_PREOPENS").value_or("(none)");
        given += " KAL_GRANT_RIGHTS=" + os::env::get("KAL_GRANT_RIGHTS").value_or("(none)");
        if (auto me = os::process::self()) given += " pid=" + std::to_string(me->id);
        (void)os::stdio::write_error(given);
        return 0;
    }
    if (errand == "sleep") {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        return 0;
    }
    if (errand == "flood") {
        // More output than a bounded run keeps.
        const std::string block(4096, 'x');
        for (int i = 0; i < 64; ++i) (void)os::stdio::write_output(block);
        (void)os::stdio::write_error("tail");
        return 0;
    }
    if (errand == "token") {
        // A wait that only the request can end, woken by the token at once.
        const auto stop = os::interrupt::token();
        (void)os::stdio::write_output("armed\n");
        std::mutex m;
        std::condition_variable_any cv;
        std::unique_lock lock(m);
        (void)cv.wait_for(lock, stop, std::chrono::seconds(20), [] { return false; });
        if (!stop.stop_requested()) return 4;
        (void)os::stdio::write_output("woken\n");
        return 5;
    }
    if (errand == "interrupt") {
        (void)os::stdio::write_output(os::interrupt::available() ? "armed\n" : "none\n");
        os::interrupt::wait(std::chrono::seconds(20));
        os::interrupt::end_as_requested();
        return 3;
    }
    return 99;
}

// A copy of this program started with an errand does it, and runs no case.
// `count': how many arguments followed the errand and how many of the test's
// variables this program holds.
int count_vectors(const std::vector<std::string>& args) {
    std::size_t variables = 0;
    for (int i = 0; i < 2000; ++i)
        if (os::env::get(std::format("OS_TEST_V{:04}", i)).value_or("").size() == 100) ++variables;
    (void)os::stdio::write_output(std::format("{} {}", args.size() - 1, variables));
    return 0;
}

child errand_child{"errand", [](std::vector<std::string> args) {
    if (!args.empty() && args[0] == "count") return count_vectors(args);
    return args.size() == 1 ? run_errand(args[0]) : 98;
}};

UTest process_tests{"process", [] {
    const auto self = os::env::image();
    expect(self.has_value()) << "this program's image is named";
    if (!self) return;
    // What starts this program again: its image, or in an ok image the loader
    // and the image.
    const auto again = os::env::self_command();
    expect(!again.empty()) << "what starts this program again is known";
    auto copy = [](std::string errand) { return copy_of_self(std::move(errand)); };

    {
        // A program that ends its standard output: its reader sees the end before the program does.
        auto p = os::process::process::spawn(copy("end-output"));
        expect(p.has_value()) << "a copy is started";
        if (p) {
            std::string out;
            for (;;) { auto c = p->read_output(); if (!c || c->empty()) break; out += *c; }
            auto running = p->try_wait();
            expect(eq(out, std::string("before"))) << "what it wrote before ending its output is read, and nothing after";
            auto st = p->wait();
            if (st && st->code == 3) {
                // The errand's answer for errc::not_supported.
                expect(os::is_openkal) << "only an image, whose standard streams are borrowed, declines to end one";
                std::printf("  (an image does not end its standard output)\n");
            } else {
                expect(running && !running->has_value()) << "its reader saw the end while the program still ran";
                expect(st && st->code == 0) << "and the program ended as it chose";
            }
        }
    }
    {
        auto o = copy("echo");
        auto r = os::process::run(o, "hello");
        if (!r) std::printf("  (the start of %s failed: %s)\n", o.program.string().c_str(), r.error().message().c_str());
        expect(r && r->out == "hello") << "a started program reads its input and writes its output";
        expect(r && r->err == "err") << "and its error output is collected beside";
        expect(r && r->status.code == 7 && !r->status.by_environment) << "and its status is the one it returned";
    }
    {
        auto o = copy("env");
        o.env = { { "OS_TEST_VALUE", std::string("set") } };
        auto r = os::process::run(o);
        expect(r && r->out == "set") << "an environment override reaches the program";
        o.env = { { "OS_TEST_VALUE", std::nullopt } };
        r = os::process::run(o);
        expect(r && r->out == "<unset>") << "and a removal removes";
    }
    {
        const auto dir = std::filesystem::temp_directory_path() / "mcpplibs-os-cwd-probe";
        std::filesystem::create_directories(dir);
        auto o = copy("cwd");
        o.cwd = dir;
        auto r = os::process::run(o);
        expect(r && r->out == "mcpplibs-os-cwd-probe") << "a program runs in the directory it is given";
    }
    if (os::host() != os::platform::windows && !os::is_emscripten) {
        // A directory removed under this program: the start is not refused.
        const auto before = std::filesystem::current_path();
        const auto gone = std::filesystem::temp_directory_path() / "mcpplibs-os-cwd-gone";
        std::filesystem::create_directories(gone);
        std::filesystem::current_path(gone);
        std::filesystem::remove(gone);
        auto o = copy("cwd");
        auto r = os::process::run(o);
        std::filesystem::current_path(before);
        expect(r && r->out.empty()) << "a program started from a removed directory runs at the system's root"
                                    << (r ? "" : ": " + r.error().message());
    }
    {
        auto o = copy("sleep");
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.own_unit = true;
        auto p = os::process::process::spawn(o);
        expect(p.has_value()) << "a program is started in a unit of its own";
        if (p) {
            expect(p->id() != 0) << "and has an identifier";
            auto d = os::process::describe(p->id());
            expect(d && !d->ended) << "which another program can ask about";
            auto w = p->wait_for(std::chrono::milliseconds(50));
            expect(w && !w->has_value()) << "a wait with a bound expires while it runs";
            p->kill();
            auto st = p->wait();
            expect(st && !st->success()) << "and the unit, ended, does not report success";
        }
    }
    {
        // 0.4.11 (openkal 0.26.3): a program without a controlling terminal, and the
        // terminal's foreground. A system that has neither says not_supported.
        auto o = copy("say");
        o.in = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.no_terminal = true;
        auto r = os::process::run(o);
        if (!r && r.error().code == os::errc::not_supported) {
            expect(true) << "this system starts no program without a controlling terminal";
        } else {
            expect(r && r->out == "said") << "a program started without a controlling terminal runs";
            o.own_unit = true;
            o.foreground = true;
            r = os::process::run(o);
            expect(!r && r.error().code == os::errc::invalid)
                << "and does not also hold a terminal's foreground";
        }
        auto f = copy("say");
        f.foreground = true;
        auto g = os::process::run(f);
        expect(!g && (g.error().code == os::errc::invalid || g.error().code == os::errc::not_supported))
            << "a foreground asked for without a unit is refused";
        if (!os::terminal::interactive(os::terminal::stream::in)) {
            auto t = os::process::take_foreground();
            expect(!t && (t.error().code == os::errc::invalid || t.error().code == os::errc::not_supported))
                << "no foreground is taken back for an input that is not a terminal";
        }
    }
    {
        // 0.2.1: a run with bounds keeps at most its limits, reads the rest and drops it.
        os::process::bounds limits;
        limits.out_limit = 10000;
        auto r = os::process::run(copy("flood"), limits);
        expect(r && r->status.success() && r->out.size() == 10000 && r->out_truncated && !r->timed_out) << "a bounded run keeps an output to its limit and says it cut it";
        expect(r && r->err == "tail" && !r->err_truncated) << "and keeps the other whole";
    }
    {
        // 0.2.1: past its hard bound a program is ended, and the run says so.
        os::process::bounds limits;
        limits.hard = std::chrono::milliseconds(300);
        limits.grace = std::chrono::milliseconds(300);
        const auto began = std::chrono::steady_clock::now();
        auto r = os::process::run(copy("sleep"), limits);
        const auto took = std::chrono::steady_clock::now() - began;
        expect(r && r->timed_out && !r->status.success()) << "a bounded run ends a program past its hard bound";
        expect(took < std::chrono::seconds(15)) << "and does not wait for it to end by itself";
    }
    {
        // 0.2.1: a program that ends while what it left holds its output open.
        auto o = copy("leave");
        o.in = os::process::stdio::null;
        os::process::bounds limits;
        limits.drain = std::chrono::milliseconds(300);
        auto r = os::process::run(o, limits);
        expect(r && r->status.success() && r->held_open) << "a bounded run says an output was held open, and ends the unit";
    }
    if (os::host() == os::platform::linux && !os::is_openkal) {
        // 0.2.1: the threads of a running program, each with its time.
        const auto me = os::process::self();
        const auto threads = me ? os::process::threads(me->id) : std::vector<os::process::thread_info>{};
        expect(!threads.empty() && std::ranges::any_of(threads, [&](const auto& t) { return t.id == me->id; })) << "the threads of this program are listed, its first among them";
    }
    {
        // 0.2.1: `NAME=value' entries as a started program's environment.
        const std::vector<std::string> entries{ "OS_TEST_VALUE=from-entries", "=C:", "NOEQUALS", "EMPTY=" };
        const auto pairs = os::env::assignments(entries);
        expect(pairs.size() == 2 && pairs[0].first == "OS_TEST_VALUE" && pairs[0].second == "from-entries"
              && pairs[1].first == "EMPTY" && pairs[1].second == "") << "entries become overrides; one without a name before its `=' is left out";
        auto o = copy("env");
        o.env = pairs;
        auto r = os::process::run(o);
        expect(r && r->out == "from-entries") << "and reach the program";
    }
    {
        // 0.2.8: the directories a started program receives (openkal 0.23),
        // its own directories and one of the test's, the second read-only or
        // not: what it may create there follows.
        const auto dir = std::filesystem::temp_directory_path() / "mcpplibs-os-grant-probe";
        std::filesystem::create_directories(dir);
        std::filesystem::remove(dir / "created.txt");
        auto granted = [&](bool read_only) {
            auto o = copy("create");
            o.env = { { "OS_TEST_DIR", os::fs::generic_utf8(dir) } };
            o.cwd = dir;
            std::vector<os::process::grant> gs;
            gs.push_back({ os::fs::generic_utf8(dir), dir, read_only });
            for (const auto& part : again) {
                // The name is in the host's spelling (`fs::absolute'), which in an ok image on Windows
                // the standard library does not take apart: its parent is found on either separator.
                const auto whole = os::fs::generic_utf8(os::fs::absolute(std::filesystem::path(part)));
                const auto cut = whole.find_last_of(os::host() == os::platform::windows ? "/\\" : "/");
                const auto parent = os::fs::from_utf8(cut == std::string::npos ? std::string{} : whole.substr(0, cut));
                if (std::ranges::none_of(gs, [&](const auto& g) { return os::fs::same(g.path, parent); }))
                    gs.push_back({ os::fs::generic_utf8(parent), parent, true });
            }
            o.grants = gs;
            auto r = os::process::run(o);
            if (r && r->out != (read_only ? "refused" : "created"))
            {
                for (const auto& part : again) std::printf("    started as %s\n", part.c_str());
                for (const auto& g : gs) std::printf("    granted %s%s\n", g.name.c_str(), g.read_only ? " (read-only)" : "");
            }
            return r;
        };
        auto ro = granted(true);
        if (!ro && ro.error().code == os::errc::not_supported) {
            std::printf("  (this system grants no directories, or cannot hold one read-only: %s)\n", ro.error().message().c_str());
        } else {
            expect(ro && ro->status.success() && ro->out == "refused") << "a program granted a directory read-only creates nothing in it";
            if (ro && ro->out != "refused") std::printf("    it was given: %s\n", ro->err.c_str());
            expect(!std::filesystem::exists(dir / "created.txt")) << "and nothing is there";
            auto rw = granted(false);
            expect(rw && rw->status.success() && rw->out == "created") << "and granted it to write, creates";
        }
        std::filesystem::remove(dir / "created.txt");
    }
    {
        auto r = os::process::run(copy("relay"));
        expect(r && r->status.success() && r->out.empty() && r->err == "said") << "a program started with its output on the error output writes there";
    }
    {
        auto o = copy("leave");
        o.in = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.own_unit = true;
        auto p = os::process::process::spawn(o);
        expect(p.has_value()) << "a program that leaves another behind is started in a unit";
        if (p) {
            auto st = p->wait();
            expect(st && st->success()) << "and ends";
            auto held = p->read_output_for(std::chrono::milliseconds(300));
            expect(held && !held->has_value()) << "while what it left holds its output open";
            p->end_unit();
            auto end = p->read_output_for(std::chrono::seconds(20));
            expect(end && end->has_value() && (*end)->empty()) << "and ending the rest of its unit closes it";
            expect(p->reads_bounded()) << "and every bounded read here was bounded";
        }
    }
    if (os::interrupt::available()) {
        auto o = copy("interrupt");
        auto p = os::process::process::spawn(o);
        if (p) {
            auto first = p->read_output();
            expect(first && first->starts_with("armed")) << "a started program takes requests to end over";
            p->terminate();
            auto st = p->wait();
            if constexpr (os::is_windows) {
                expect(st.has_value()) << "a program asked to end is awaited";
            } else {
                expect(st && st->by_environment) << "and ends as the request would have ended it";
            }
        }
    }
    if (os::interrupt::available() && os::is_posix) {
        auto o = copy("token");
        auto p = os::process::process::spawn(o);
        if (p) {
            auto first = p->read_output();
            expect(first && first->starts_with("armed")) << "a program takes its stop token";
            p->terminate();
            std::string rest;
            for (;;) { auto c = p->read_output(); if (!c || c->empty()) break; rest += *c; }
            auto st = p->wait();
            expect(rest.find("woken") != std::string::npos && st && st->code == 5 && !st->by_environment)
                << "a request to end wakes a wait on the token at once, and the program finishes as it chooses";
        }
    }
    {
        auto o = copy("both");
        o.out = os::process::stdio::pipe;
        o.err = os::process::stdio::output;
        auto p = os::process::process::spawn(o);
        std::string all;
        if (p) {
            for (;;) { auto c = p->read_output(); if (!c || c->empty()) break; all += *c; }
            (void)p->wait();
        }
        expect(all == "123") << "one pipe carries a program's output and error output in the order written";
    }
    {
        auto o = copy("become");
        auto r = os::process::run(o);
        expect(r && r->out == "became" && r->status.code == 7) << "a program that becomes another ends with that program's status and output";
    }
    if constexpr (os::is_posix) {
        // A file that is no image is refused as not a program, before this
        // program is replaced.
        const auto file = std::filesystem::temp_directory_path() / "os-not-a-program";
        { std::ofstream(file) << "this is not an executable format\n"; }
        expect(os::fs::set_executable(file, true).has_value()) << "the file is made executable";
        os::process::spawn_options o;
        o.program = file;
        o.in = o.out = o.err = os::process::stdio::inherit;
        auto r = os::process::exec(o);
        expect(!r && r.error().code == os::errc::not_program) << "a file that is no image is not a program to become";
        std::filesystem::remove(file);
    }
    if (!os::is_openkal) {
        auto o = copy("wait-input");
        o.in = os::process::stdio::pipe;
        o.out = os::process::stdio::pipe;
        auto p = os::process::process::spawn(o);
        if (p) {
            std::string out;
            while (out.find('\n') == std::string::npos) {
                auto c = p->read_output();
                if (!c || c->empty()) break;
                out += *c;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            (void)p->write("late");
            p->close_input();
            for (;;) { auto c = p->read_output(); if (!c || c->empty()) break; out += *c; }
            auto st = p->wait();
            const bool held = st && st->code == 0 && out == "ready\nlate";
            if (!held)
                std::printf("  (the copy ended with %d and wrote '%s')\n", st ? st->code : -1, out.c_str());
            expect(held) << "a zero bound asks without waiting, a bounded read of input expires, then reads what arrives";
        }
        auto d = os::process::run(copy("divert"));
        expect(d && d->out == "document" && d->err == "narration") << "output sent to the error stream for a while, and the document to the output as it was";
        auto c = os::process::run(copy("capture"));
        const bool kept = c && c->out == "[<kal|libc|>said]" && c->err == "after";
        const bool refused = c && c->out == "unsupported" && os::is_openkal;
        if (!kept && !refused && c)
            std::printf("  (the copy wrote '%s' and '%s')\n", c->out.c_str(), c->err.c_str());
        expect(kept || refused) << "a standard stream kept while it is captured, with what a started program wrote, taken in two parts, then put back";
        // What a program used: its own, and its waited-for children's together.
        auto mine = os::process::resources(os::process::of::self);
        expect(mine ? mine->peak_memory.value_or(0) > 0 : os::is_openkal || os::is_emscripten) << "this program's largest resident set is known";
        auto u = os::process::run(copy("use"));
        auto theirs = os::process::resources(os::process::of::children);
        const bool counted = theirs && theirs->peak_memory.value_or(0) >= (60u << 20)
                          && theirs->user > std::chrono::nanoseconds(0);
        const bool untold = !theirs && (os::host() == os::platform::windows || os::is_openkal || os::is_emscripten);
        if (!counted && !untold && theirs)
            std::printf("  (children: peak %llu, user %lld ns)\n",
                        static_cast<unsigned long long>(theirs->peak_memory.value_or(0)),
                        static_cast<long long>(theirs->user.count()));
        expect(u && (counted || untold)) << "a waited-for child's processor time and memory are accounted to its parent";
    }
    if (os::env::kernel_layer() >= os::env::layer_version{0, 26, 0}) {
        // A start is bounded by the system alone (openkal 0.26, clause 7.6):
        // what is given reaches the program, or the system's refusal for its
        // size is errc::no_space and states both sizes. This package admits
        // the 0.25 family too, whose implementations bound a start at 512
        // entries or read at most 512 variables; under it nothing is asserted.
        auto o = copy("count");
        o.out = os::process::stdio::pipe;
        for (int i = 0; i < 2000; ++i) o.args.push_back("a");
        for (int i = 0; i < 2000; ++i) o.env.emplace_back(std::format("OS_TEST_V{:04}", i), std::string(100, 'x'));
        const auto all = os::process::run(o);
        const auto stated = [](const os::error& e) {
            return e.code == os::errc::no_space && e.context.find(" arguments of ") != std::string::npos
                && e.context.find(" variables of ") != std::string::npos;
        };
        if (!all) std::printf("  (two thousand arguments and variables: %s)\n", all.error().message().c_str());
        else if (all->out != "2000 2000") std::printf("  (the copy counted `%s', status %d)\n", all->out.c_str(), all->status.code);
        expect(all ? all->out == "2000 2000" : stated(all.error()))
            << "two thousand arguments and two thousand variables reach a started program, or the refusal states their sizes";
        auto large = copy("count");
        large.args.push_back(std::string(std::size_t{1} << 20, 'b'));
        const auto one = os::process::run(large);
        if (!one) std::printf("  (an argument of one mebibyte: %s)\n", one.error().message().c_str());
        expect(one ? one->out == "1 0" : stated(one.error()))
            << "an argument of one mebibyte reaches a started program, or the refusal states its size";
    } else {
        const auto layer = os::env::kernel_layer();
        std::printf("  (the kernel layer is openkal %u.%u.%u: a start's bound is its 0.26)\n", layer.major, layer.minor, layer.patch);
    }
    {
        // The command interpreter given a command with quotation marks, joined
        // as it is; refused where a program receives a vector.
        os::process::spawn_options o;
        o.one_string = true;
        if (os::host() == os::platform::windows) {
            o.program = "cmd.exe";
            o.args = { "/d", "/s", "/c", "\"echo \"a b\" && echo c\"" };
            auto r = os::process::run(o);
            expect(r && r->out.find("\"a b\"") != std::string::npos && r->out.find('c') != std::string::npos) << "the command interpreter runs a command with quotation marks as written";
        } else {
            o.program = again.front();
            auto r = os::process::run(o);
            expect(!r && r.error().code == os::errc::not_supported) << "a joined command line is refused where a program receives a vector";
        }
    }
    {
        // A request to end a program that became another reaches the other, and the first ends
        // as the request ends a program: 143 to a shell. In an ok image, which replaces no image,
        // the first passed the request on and ended with the bare number (15) through 0.4.16.
        const auto dir = std::filesystem::temp_directory_path() / std::format("os-become-ended-{}", os::process::self()->id);
        std::filesystem::create_directories(dir);
        auto o = copy("become-waiting");
        o.in = o.out = o.err = os::process::stdio::null;
        o.env = { { "OS_TEST_DIR", os::fs::generic_utf8(dir) } };
        auto p = os::process::process::spawn(o);
        expect(static_cast<bool>(p)) << "the program that becomes another starts";
        if (p) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
            while (!std::filesystem::exists(dir / "started") && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            p->terminate();
            auto st = p->wait_for(std::chrono::seconds(20));
            const bool ended = st && st->has_value();
            if (!ended) p->end_unit();
            expect(ended) << "a request to end a program that became another ends it";
            if (ended && os::host() != os::platform::windows)
                expect((*st)->by_environment && (*st)->shell_code() == 143)
                    << "it ends as the request ends a program: 143 to a shell, not " << (*st)->code;
            else if (ended)
                expect((*st)->by_environment) << "it ends as the request ends a program";
        }
        std::filesystem::remove_all(dir);
    }
    if (!os::is_openkal) {
        auto r = os::process::run(copy("end-closed"));
        if (os::host() == os::platform::windows)
            expect(r && r->status.code == 5) << "Windows has no ending for a closed reader, and the program goes on";
        else
            expect(r && r->status.by_environment && r->status.shell_code() == 141) << "a program ends as a closed reader ends it: 141 to a shell";
    }
    {
        auto me = os::process::self();
        expect(me && me->id != 0) << "this program has an identifier";
        expect(me && os::process::alive(*me)) << "and is alive";
    }
    // The program the system starts: this one, or in an ok image its loader.
    const auto started = os::is_openkal ? os::env::loader() : self;
    if (started) {
        const auto whole = os::fs::absolute(*started);
        expect(os::env::find_executable(whole.filename().string(), whole.parent_path().string()).has_value()) << "a program is found by name in a list of directories";
    }
    {
        // npm's directory holds `npm.cmd' and an extension-less `npm', the
        // POSIX shell script: on Windows the name finds the first.
        const auto dir = std::filesystem::temp_directory_path() / std::format("mcpplibs-os-find-{}", os::process::self()->id);
        std::filesystem::create_directories(dir);
        (void)os::fs::write(dir / "tool", "#!/bin/sh\n");
        (void)os::fs::write(dir / "tool.cmd", "@echo off\n");
        const auto found = os::env::find_executable("tool", os::fs::absolute(dir).string());
        const bool windows = os::host() == os::platform::windows;
        expect(found && found->filename() == (windows ? "tool.cmd" : "tool")) << "a bare name finds what the system starts: on Windows by an extension, never the bare file";
        const auto named = os::env::find_executable("tool.cmd", os::fs::absolute(dir).string());
        expect(named && named->filename() == "tool.cmd") << "and a name with its extension is taken as written";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
}};

// Streams the caller holds, placed at a started program's positions (0.4.13): the copy reads its
// input from one pipe and writes its output and error into two others, which stay the caller's.
UTest process_given_streams_test{"process_given_streams", [] {
    if (!os::channel::available()) return;
    auto in = os::channel::stream::pipe();
    auto out = os::channel::stream::pipe();
    auto err = os::channel::stream::pipe();
    expect(fatal(in && out && err));
    auto o = copy_of_self("echo");
    o.in_stream = &in->first;
    o.out_stream = &out->second;
    o.err_stream = &err->second;
    auto started = os::process::process::spawn(o);
    expect(fatal(started.has_value())) << "a program is started on streams it was given"
                                       << (started ? "" : ": " + started.error().message());
    // This side's copies of the program's ends go, so each read below meets the end of its pipe.
    in->first.close();
    out->second.close();
    err->second.close();
    expect(static_cast<bool>(in->second.write("hello")));
    in->second.close();
    std::string said, complained;
    for (auto r = out->first.read(); r && !r->empty(); r = out->first.read()) said += *r;
    for (auto r = err->first.read(); r && !r->empty(); r = err->first.read()) complained += *r;
    auto st = started->wait();
    expect(st && st->code == 7) << "it ran";
    expect(eq(said, std::string("hello"))) << "reading the input given and writing the output given";
    expect(eq(complained, std::string("err"))) << "and its error into the stream given for it";

    auto both = os::channel::endpoint::pair();
    auto beside = os::channel::stream::pipe();
    expect(fatal(both && beside));
    auto twice = copy_of_self("echo");
    twice.input_channel = &both->second;
    twice.in_stream = &beside->first;
    auto refused = os::process::process::spawn(twice);
    expect(!refused && refused.error().code == os::errc::invalid) << "a channel and a stream at one input are refused";
    os::channel::stream gone;
    auto unheld = copy_of_self("echo");
    unheld.in_stream = &gone;
    auto none = os::process::process::spawn(unheld);
    expect(!none && none.error().code == os::errc::invalid) << "and a stream that is not held";
}};

// A program is started in the root of the file system, `C:/' on Windows (0.4.26).
UTest process_in_a_root_test{"process_in_a_root", [] {
    auto o = copy_of_self("say");
    o.cwd = std::filesystem::current_path().root_path();
    if (!os::fs::locate(o.cwd)) return;
    o.out = os::process::stdio::null;
    auto started = os::process::process::spawn(o);
    expect(fatal(started.has_value())) << o.cwd.string() << (started ? "" : ": " + started.error().message());
    const auto st = started->wait();
    expect(st && st->code == 0);
}};

// A program waited for in one thread is ended from another (0.4.13): the call that ends it does not
// wait for the end it asks for, and the wait then sees it.
UTest process_ended_while_waited_test{"process_ended_while_waited", [] {
    auto o = copy_of_self("sleep");
    o.out = os::process::stdio::null;
    o.err = os::process::stdio::null;
    auto started = os::process::process::spawn(o);
    expect(fatal(started.has_value()));
    std::optional<os::process::exit_status> seen;
    std::jthread waiter([&] { if (auto st = started->wait()) seen = *st; });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto asked = std::chrono::steady_clock::now();
    started->kill();
    expect(lt(std::chrono::steady_clock::now() - asked, std::chrono::seconds(1))) << "ending it returns while it is waited for";
    waiter.join();
    expect(seen.has_value() && seen->by_environment) << "and the wait sees it ended";
    expect(lt(std::chrono::steady_clock::now() - asked, std::chrono::seconds(5)));
}};

UTest process_limits_test{"process_limits", [] {
    auto copy = [](std::string errand) { return copy_of_self(std::move(errand)); };
    "a program past its processor time is ended, and the status says so; one under it ends as it ends"_test = [&] {
        if (os::process::how_limited(os::process::limit_kind::processor) == os::process::limited::none) {
            auto o = copy("say");
            o.limit.processor = std::chrono::milliseconds(100);
            auto refused = os::process::process::spawn(o);
            expect(!refused && refused.error().code == os::errc::not_supported) << "a limit this system cannot hold is refused";
            return;
        }
        auto o = copy("spin");
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.limit.processor = std::chrono::milliseconds(300);
        const auto started = std::chrono::steady_clock::now();
        auto p = os::process::process::spawn(o);
        expect(fatal(p.has_value())) << (p ? "" : p.error().message());
        auto st = p->wait();
        const auto took = std::chrono::steady_clock::now() - started;
        expect(st && !st->success() && st->limit == os::process::limit_kind::processor) << "ended by its processor limit";
        expect(took < std::chrono::seconds(5)) << "well before its ten seconds";
        auto under = copy("say");
        under.limit.processor = std::chrono::seconds(30);
        auto r = os::process::run(under);
        expect(r && r->out == "said" && r->status.success() && r->status.limit == os::process::limit_kind::none) << "a program under its limit ends as it ends";
    };
    "a unit past its memory ceiling is ended; a ceiling without a unit is refused; a unit says what it uses"_test = [&] {
        auto without = copy("say");
        without.limit.memory = 64u << 20;
        auto refused = os::process::process::spawn(without);
        expect(!refused && (refused.error().code == os::errc::invalid || refused.error().code == os::errc::not_supported)) << "a ceiling is a unit's";
        if (os::process::how_limited(os::process::limit_kind::memory) == os::process::limited::none) return;
        auto o = copy("hog");
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.own_unit = true;
        o.limit.memory = 96u << 20;
        auto p = os::process::process::spawn(o);
        expect(fatal(p.has_value())) << (p ? "" : p.error().message());
        auto st = p->wait();
        expect(st && !st->success() && st->limit == os::process::limit_kind::memory) << "ended by its unit's ceiling";
        auto unit = os::process::owned_unit::create();
        if (!unit) return;
        auto sleeper = copy("sleep");
        sleeper.out = os::process::stdio::null;
        sleeper.err = os::process::stdio::null;
        sleeper.declared_unit = &*unit;
        auto q = os::process::process::spawn(sleeper);
        expect(fatal(q.has_value())) << (q ? "" : q.error().message());
        auto used = unit->usage();
        expect(used && used->members >= 1 && used->memory > 0) << "a declared unit's members and memory";
        q->terminate();  // the program alone: the unit holds this test too
        (void)q->wait();
    };
    "where the system tells a unit's time, a processor limit covers what the program starts"_test = [&] {
        if (!os::process::unit_time() || os::process::how_limited(os::process::limit_kind::processor) == os::process::limited::none) return;
        auto o = copy("spin-below");
        o.out = os::process::stdio::null;
        o.err = os::process::stdio::null;
        o.own_unit = true;
        o.limit.processor = std::chrono::milliseconds(300);
        const auto started = std::chrono::steady_clock::now();
        auto p = os::process::process::spawn(o);
        expect(fatal(p.has_value())) << (p ? "" : p.error().message());
        auto st = p->wait();
        const auto took = std::chrono::steady_clock::now() - started;
        expect(st && !st->success() && st->limit == os::process::limit_kind::processor) << "ended for the time its child spent";
        expect(took < std::chrono::seconds(5)) << "well before the child's ten seconds";
        auto unit = os::process::owned_unit::create();
        if (!unit) return;
        auto spinner = copy("spin");
        spinner.out = os::process::stdio::null;
        spinner.err = os::process::stdio::null;
        spinner.declared_unit = &*unit;
        auto q = os::process::process::spawn(spinner);
        expect(fatal(q.has_value())) << (q ? "" : q.error().message());
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        auto used = unit->usage();
        expect(used && used->processor && *used->processor >= std::chrono::milliseconds(100)) << "a unit's time counts a member that spins";
        q->terminate();
        (void)q->wait();
    };
}};

UTest process_network_test{"process_network", [] {
    "a program held off the network cannot listen at the loopback; one not held can"_test = [] {
        auto held = copy_of_self("listen");
        held.no_network = true;
        if (!os::process::can_hold_off_network()) {
            auto refused = os::process::process::spawn(held);
            expect(!refused && refused.error().code == os::errc::not_supported) << "refused where the system cannot hold it";
            return;
        }
        auto off = os::process::run(held);
        expect(off && off->out == "refused") << (off ? off->out : off.error().message());
        auto open = os::process::run(copy_of_self("listen"));
        expect(open && open->out == "listened") << (open ? open->out : open.error().message());
    };
}};
