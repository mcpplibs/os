// mcpplibs.os.fs keep: a directory kept across runs. Where its files are in
// memory (Emscripten under node here; a page in a browser), a reload is the
// directory emptied and kept again: what was written comes back, what was not
// does not, and nothing more is lost. Where the system keeps files (the
// systems' own volumes), keeping changes nothing.
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;
namespace stdfs = std::filesystem;

namespace {
std::string run_tag() {
    if constexpr (os::is_emscripten) return os::random::hex(8).value_or("0");
    else return std::to_string(os::process::self()->id);
}
std::string text_of(const stdfs::path& file) { return os::fs::read(file).value_or("<absent>"); }
// An asynchronous store (a page's OPFS) answers while the page runs: the test lets it run (a page's build suspends,
// -sASYNCIFY) until `done` holds or five seconds pass. A synchronous store has answered already.
template <class Done>
bool settle(Done done) {
    for (int waited = 0; waited < 500 && !done(); ++waited) {
#ifdef __EMSCRIPTEN__
        emscripten_sleep(10);
#endif
    }
    return done();
}
}  // namespace

UTest keep_test{"keep", [] {
    const auto tag = run_tag();
    const auto dir = stdfs::temp_directory_path() / std::format("mcpplibs-os-kept-{}", tag);
    const os::fs::keep_options options{ .store = std::format("keep-test-{}", tag) };
    stdfs::remove_all(dir);

    "a store is one name"_test = [&] {
        const auto bad = os::fs::keep(dir, os::fs::keep_options{ .store = "a/b" });
        expect(!bad && bad.error().code == os::errc::invalid);
    };

    "what was written is there when the directory is kept again; what was not is not, and nothing more is lost"_test = [&] {
        auto first = os::fs::keep(dir, options);
        expect(fatal(first.has_value())) << (first ? "" : first.error().message());
        expect(settle([&] { return first->loaded(); })) << "loaded: at once on a synchronous store or the system's own";
        if (first->store_kind() == "disk") {
            // The system keeps the files: nothing is pending, a flush writes nothing.
            expect(os::fs::write(dir / "a.txt", "first").has_value());
            expect(first->pending() == 0 && first->flush().has_value() && first->written() == 0);
            stdfs::remove_all(dir);
            return;
        }
        std::vector<std::uint64_t> told;
        first->on_written([&](std::uint64_t generation) { told.push_back(generation); });
        expect(os::fs::write(dir / "a.txt", "first").has_value());
        stdfs::create_directories(dir / "nested" / "deeper");
        expect(os::fs::write(dir / "nested" / "deeper" / "b.txt", "second").has_value());
        expect(eq(first->pending(), std::size_t{ 2 })) << "two files changed";
        expect(first->flush().has_value());
        // A store that answers later has nothing yet: both count until it has them.
        if (first->written() == 0) expect(eq(first->pending(), std::size_t{ 2 })) << "begun is not written";
        expect(settle([&] { return first->written() == 1; }) && told == std::vector<std::uint64_t>{ 1 }) << "written, and told";
        expect(eq(first->pending(), std::size_t{ 0 }));
        expect(first->flush().has_value() && first->written() == 1) << "nothing changed: nothing written";
#ifdef __EMSCRIPTEN__
        // A write the store refuses: its files stay pending, and are written once it takes them again.
        if (first->store_kind() == "node") {
            EM_ASM({ const fs = process.getBuiltinModule ? process.getBuiltinModule('fs') : require('fs'); globalThis.keepWrites = fs.writeFileSync; fs.writeFileSync = () => { throw new Error('full'); }; });
            expect(os::fs::write(dir / "d.txt", "refused at first").has_value());
            stdfs::remove(dir / "a.txt");
            expect(!first->flush().has_value() && first->written() == 1);
            expect(eq(first->pending(), std::size_t{ 2 })) << "neither the file nor the removal is held as written";
            EM_ASM({ const fs = process.getBuiltinModule ? process.getBuiltinModule('fs') : require('fs'); fs.writeFileSync = globalThis.keepWrites; });
            expect(first->flush().has_value() && first->pending() == 0u) << "written with nothing changed since";
            stdfs::remove(dir / "d.txt");
            expect(os::fs::write(dir / "a.txt", "first").has_value() && first->flush().has_value());
        }
#endif
        expect(os::fs::write(dir / "c.txt", "never written").has_value());
        // The page ends before the write behind runs: c.txt is not kept.
        first = std::unexpected(os::error{});
        stdfs::remove_all(dir);

        auto second = os::fs::keep(dir, options);
        expect(fatal(second.has_value()));
        expect(settle([&] { return second->loaded(); }));
        expect(text_of(dir / "a.txt") == "first" && text_of(dir / "nested" / "deeper" / "b.txt") == "second") << "what was written came back";
        expect(!stdfs::exists(dir / "c.txt")) << "what was not, did not";
        expect(eq(second->pending(), std::size_t{ 0 })) << "what was loaded is what the store holds";
        stdfs::remove(dir / "a.txt");
        expect(second->flush().has_value() && settle([&] { return second->written() == 1; })) << "a removal is written";
        second = std::unexpected(os::error{});
        stdfs::remove_all(dir);

        // A file the program writes before the load is its own: the store's copy does not replace it.
        stdfs::create_directories(dir / "nested" / "deeper");
        expect(os::fs::write(dir / "nested" / "deeper" / "b.txt", "mine").has_value());
        auto third = os::fs::keep(dir, options);
        expect(fatal(third.has_value()));
        expect(settle([&] { return third->loaded(); }));
        expect(!stdfs::exists(dir / "a.txt")) << "the removal was kept";
        expect(text_of(dir / "nested" / "deeper" / "b.txt") == "mine");
        // Cleared, the store holds nothing.
        stdfs::remove_all(dir / "nested");
        expect(third->flush().has_value() && settle([&] { return third->written() == 1; }));
        third = std::unexpected(os::error{});
        stdfs::remove_all(dir);
        auto last = os::fs::keep(dir, options);
        expect(last && settle([&] { return last->loaded(); }) && stdfs::is_empty(dir)) << "an emptied store loads nothing";
        if (last) expect(last->store_kind() == (os::is_emscripten ? last->store_kind() : std::string_view("disk")));
        std::println("keep: the store was {}", last ? last->store_kind() : std::string_view("?"));
        stdfs::remove_all(dir);
    };
}};
