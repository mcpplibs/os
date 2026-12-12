// mcpplibs.os.file and a connection carrying handles (0.4.14): a file opened by its name,
// memory with no name mapped twice, and a file carried beside bytes and mapped by the receiver.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

// A name no other run of this test uses at once: this program's identifier, or on
// Emscripten, which names no program (no `openkal.process'), random bytes.
static std::string run_tag() {
    if constexpr (os::is_emscripten) return os::random::hex(8).value_or("0");
    else return std::to_string(os::process::self()->id);
}

UTest file_tests{"file", [] {
    const auto dir = std::filesystem::temp_directory_path() / std::format("os-file-{}", run_tag());
    std::filesystem::create_directories(dir);
    {
        auto f = os::file::open(dir / "log", { .read = false, .write = true, .create = true, .append = true });
        expect(f.has_value()) << "a file is opened to append, made where it is not";
        if (f) {
            expect(f->write("one\n").has_value() && f->write("two\n").has_value()) << "and written twice";
            auto n = f->size();
            expect(n && *n == 8) << "its length is what was written";
            auto s = f->stream();
            expect(static_cast<bool>(s)) << "its stream is a view while it is open";
        }
        auto r = os::file::open(dir / "log");
        auto got = r ? r->read() : os::result<std::string>{};
        expect(got && *got == "one\ntwo\n") << "the file reads back in the order written";
        auto none = os::file::open(dir / "absent");
        expect(!none && none.error().code == os::errc::not_found) << "a name that is not there is not found";
    }
    {
        auto m = os::file::anonymous(4096);
        if (!m && m.error().code == os::errc::not_supported) {
            std::printf("  (memory with no name is not supported here)\n");
        } else {
            expect(m.has_value()) << "memory with no name is made";
            auto a = m ? os::mapping::map(*m, 4096) : os::result<os::mapping>{};
            auto b = m ? os::mapping::map(*m, 4096) : os::result<os::mapping>{};
            if (a && b) {
                std::ranges::fill(a->bytes(), std::byte{ 0x5a });
                expect(b->bytes()[4095] == std::byte{ 0x5a }) << "what one mapping writes, another reads";
                m->close();
                a->bytes()[0] = std::byte{ 1 };
                expect(b->bytes()[0] == std::byte{ 1 }) << "and both stay mapped once the file is closed";
            } else {
                expect((a || a.error().code == os::errc::not_supported)) << "a mapping is made, or not supported";
            }
        }
    }
    {
        auto caps = os::fs::caps(dir);
        const auto name = "os-file-carry";
        auto l = (caps && caps->local_endpoint) ? os::ipc::listener::listen(dir, name, os::ipc::carrying::handles)
                                                : os::result<os::ipc::listener>{ std::unexpected(os::error{ os::errc::not_supported, "no local endpoint" }) };
        if (!l) {
            std::printf("  (no connection carrying handles here: %s)\n", l.error().message().c_str());
        } else {
            std::optional<os::result<os::ipc::received>> got;
            std::jthread server([&] {
                auto c = l->accept();
                if (c) got = c->read_with();
            });
            auto c = os::ipc::connection::connect(dir, name, os::ipc::carrying::handles);
            expect(c.has_value()) << "a connection carrying handles is made";
            auto m = os::file::anonymous(64);
            if (c && m) {
                if (auto w = os::mapping::map(*m, 64)) (*w).bytes()[7] = std::byte{ 42 };
                const os::file* carried[] = { &*m };
                expect(c->write("buffer", carried).has_value()) << "bytes are written with a file beside them";
            }
            server.join();
            expect(got && *got && (*got)->bytes == "buffer") << "the bytes arrive";
            if (got && *got && !(*got)->files.empty()) {
                auto r = os::mapping::map((*got)->files.front(), 64, false);
                expect(r && r->bytes()[7] == std::byte{ 42 }) << "and the file beside them maps the same memory";
            } else {
                expect(false) << "a file arrives beside the bytes";
            }
            const os::file* none[] = { nullptr };
            os::ipc::connection closed;
            expect(!closed.write("x", none)) << "a closed connection writes nothing";

            // A pipe's end carried: the other side writes into it (Wayland's data transfer).
            std::optional<os::result<os::ipc::received>> sent;
            std::jthread writer([&] {
                auto c2 = l->accept();
                if (!c2) return;
                sent = c2->read_with();
                if (*sent && !(*sent)->files.empty()) (void)(*sent)->files.front().write("selection");
                if (*sent) (*sent)->files.clear();
            });
            auto c2 = os::ipc::connection::connect(dir, name, os::ipc::carrying::handles);
            auto ends = os::channel::stream::pipe();
            if (c2 && ends) {
                const os::channel::stream* carried[] = { &ends->second };
                expect(c2->write("receive", carried).has_value()) << "bytes are written with a stream beside them";
                ends->second.close();
            }
            writer.join();
            expect(sent && *sent && (*sent)->bytes == "receive") << "and arrive";
            std::string read;
            if (ends)
                for (;;) {
                    auto r = ends->first.read();
                    if (!r || r->empty()) break;
                    read += *r;
                }
            expect(read == "selection") << "what the receiver writes into the stream is read from the pipe";
        }
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}};
