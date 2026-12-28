// mcpplibs.os.fs upon a scratch directory.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;
namespace stdfs = std::filesystem;

// A name no other run of this test uses at once: this program's identifier,
// or on Emscripten, which names no program (no `openkal.process'), random
// bytes; the module's file system is its own there.
static std::string run_tag() {
    if constexpr (os::is_emscripten) return os::random::hex(8).value_or("0");
    else return std::to_string(os::process::self()->id);
}

// 0.4.22: a file is named after the program's statics are destroyed, as a thread that
// still runs then does. Initialized before every static of the library, this one is
// destroyed after them; blocks of the freed sizes are written in between. The order is
// stated by an attribute that Linux' linkers honour.
struct after_the_statics {
    std::vector<std::string> seen;
    ~after_the_statics() {
        if (seen.empty()) return;
        std::vector<std::unique_ptr<std::string>> written;
        for (std::size_t size = 16; size <= 1024; size += 8)
            for (int i = 0; i < 8; ++i) written.push_back(std::make_unique<std::string>(size, 'x'));
        if (os::fs::preopens() != seen) std::_Exit(9);
    }
};
#if defined(__linux__)
[[gnu::init_priority(101)]]
#endif
static after_the_statics g_after;

UTest fs_after_exit{"fs.the supplied directories outlive the program's statics", [] {
    if constexpr (os::is_linux) g_after.seen = os::fs::preopens();
    expect(!os::fs::preopens().empty()) << "a directory is supplied";
}};

UTest fs_tests{"fs", [] {
    const auto dir = stdfs::temp_directory_path() / std::format("mcpplibs-os-fs-{}", run_tag());
    stdfs::remove_all(dir);
    stdfs::create_directories(dir);

    const auto l = os::fs::locate(dir);
    expect(l.has_value()) << "the scratch directory lies beneath a supplied directory";
    // 0.4.26: `C:/' is a root and `C:' a name in the working directory.
    if (const auto root = os::fs::locate(dir.root_path()))
        expect(eq(root->relative, std::string("."))) << "a root is the directory supplied for it, in " << root->preopen;

    const auto file = dir / "a.txt";
    expect(os::fs::write(file, "one").has_value()) << "a file is written";
    expect(os::fs::read(file).value_or("") == "one") << "and read back";
    expect(os::fs::write_atomic(file, "two").has_value()) << "and replaced all at once";
    expect(os::fs::read(file).value_or("") == "two") << "and the replacement is read";
    // 0.2.1: a read with a bound.
    expect(os::fs::read(file, 3).value_or("") == "two") << "a file within the bound is read whole";
    {
        const auto over = os::fs::read(file, 2);
        expect(!over && over.error().code == os::errc::too_large) << "and one past it is refused as too large";
    }
    // 0.2.1: the name a node is known by.
    {
        const auto canonical = os::fs::canonical(dir / "." / "sub" / ".." / file.filename());
        expect(os::fs::same(canonical, os::fs::canonical(file)) && os::fs::is_absolute(canonical)) << "a name and another of the same node have one canonical name";
        const auto missing = os::fs::canonical(dir / "not-there" / "deeper");
        expect(os::fs::generic(missing).ends_with("not-there/deeper")) << "and the part that does not exist is kept as written";
        if constexpr (os::is_posix) {
            std::error_code ec;
            stdfs::create_directory_symlink(dir, dir.parent_path() / std::format("{}-link", dir.filename().string()), ec);
            if (!ec) {
                const auto through = os::fs::canonical(dir.parent_path() / std::format("{}-link", dir.filename().string()) / file.filename());
                expect(os::fs::same(through, os::fs::canonical(file))) << "a link is followed";
                stdfs::remove(dir.parent_path() / std::format("{}-link", dir.filename().string()), ec);
            }
        }
    }

    const auto caps = os::fs::caps(dir);
    expect(caps.has_value()) << "the volume says what it can do";
    const auto pub = dir / "published.txt";
    auto first = os::fs::publish(pub, "first");
    expect(first.has_value()) << "a name nobody has taken is published";
    if (caps && caps->rename_no_replace) expect(first && first->atomic) << "and atomically where the volume can";
    auto second = os::fs::publish(pub, "second");
    expect(!second && second.error().code == os::errc::exists) << "a published name is not replaced";
    expect(os::fs::read(pub).value_or("") == "first") << "and keeps what was published first";

    // Locks where the volume has them (every native volume here); a volume
    // without them (MEMFS, Emscripten) refuses rather than pretending.
    if (!caps || caps->locks) {
        auto a = os::fs::lock::acquire(dir / "lock", os::fs::lock::kind::exclusive, false);
        expect(a.has_value() && a->held()) << "an exclusive lock is taken";
    } else {
        auto a = os::fs::lock::acquire(dir / "lock", os::fs::lock::kind::exclusive, false);
        expect(!a && a.error().code == os::errc::not_supported) << "a volume without locks refuses one";
    }
    auto again = os::fs::lock::acquire(dir / "lock", os::fs::lock::kind::exclusive, false);
    expect(again.has_value() || (caps && !caps->locks)) << "and is taken again once released";
    // A lock held for the rest of the program: the directory is removed below
    // while it is held, where the volume removes a held name at once.

    const auto s = os::fs::stamp_of(file);
    expect(s && s->size == 3) << "a stamp reports the size";
    const auto i1 = os::fs::identity_of(file);
    const auto i2 = os::fs::identity_of(dir / "." / "a.txt");
    expect(i1 && i2 && *i1 == *i2) << "two names of one node have one identity";

    if (caps && caps->make_links) {
        stdfs::create_directories(dir / "target");
        const auto made = os::fs::create_link("target", dir / "link", true);
        expect(made.has_value() || made.error().code == os::errc::permission) << "a directory link is made where the volume can";
        if (made) {
            const auto t = os::fs::read_link(dir / "link");
            expect(t && t->find("target") != std::string::npos) << "and reads back its target";
            expect(stdfs::exists(dir / "link" / ".")) << "and reaches the directory";
        }
        // A link's own stamp: one that names nothing has one, and what it
        // would finally refer to has none.
        if (os::fs::create_link("nowhere", dir / "dangling", false)) {
            expect(os::fs::stamp_of(dir / "dangling", false).has_value()) << "a dangling link has a stamp of its own";
            expect(!os::fs::stamp_of(dir / "dangling").has_value()) << "and what it refers to has none";
        }
    }
    if (!caps || caps->rename_no_replace) {
        expect(os::fs::rename(file, dir / "b.txt", false).has_value()) << "a rename that does not replace renames to a free name";
    } else {
        // A volume that cannot test and rename as one act refuses, and renames nothing.
        const auto r = os::fs::rename(file, dir / "b.txt", false);
        expect(!r && r.error().code == os::errc::not_supported && stdfs::exists(file) && !stdfs::exists(dir / "b.txt")) << "a rename that does not replace is refused where the volume cannot, and renames nothing";
        expect(os::fs::rename(file, dir / "b.txt", true).has_value()) << "and a rename that replaces renames";
    }

    expect(os::fs::names_a_place("bin/tool") && !os::fs::names_a_place("tool")) << "a name with a separator says where a file is, a bare one does not";
    expect(os::fs::names_a_place("C:tool") == (os::host() == os::platform::windows)
              && os::fs::names_a_place("bin\\tool") == (os::host() == os::platform::windows)) << "a drive and a backslash say where a file is on Windows and nowhere else";

    {
        // Names in the host's rules, without the file system.
        const bool windows = os::host() == os::platform::windows;
        expect(os::fs::generic("a/./b/../c/") == "a/c") << "a name is spelt with its dots resolved and no trailing separator";
        expect(os::fs::generic("/x/../../y") == "/y") << "and nothing is above the root";
        expect(os::fs::is_absolute("/usr/bin") == !windows) << "a leading separator is a root on POSIX";
        if (windows) {
            expect(os::fs::generic("C:\\Users\\x\\") == "C:/Users/x") << "a Windows name is spelt with forward separators";
            expect(os::fs::native("C:/Users/x") == "C:\\Users\\x") << "and the host's separator for a person or a program";
            expect(os::fs::is_absolute("C:/x") && !os::fs::is_absolute("C:x") && os::fs::is_absolute("//srv/share/x")) << "a drive and a separator, or a share, is a root; a drive alone is not";
            expect(os::fs::same("C:/Users/X", "c:\\users\\x")) << "names are the same without regard to case";
        } else {
            expect(os::fs::native("a/b") == "a/b") << "a POSIX name is its own native spelling";
            expect(os::fs::same("/a/b", "/a/./b/") && (os::fs::same("/a/B", "/a/b") == (os::host() == os::platform::macos))) << "names compare by components, and by case where the host's names do";
        }
        expect(os::fs::within("/a/b/c", "/a/b") && os::fs::within("/a/b", "/a/b") && !os::fs::within("/a/bc", "/a/b")) << "a name is within a directory by components";
        // The root and the parent in the host's rules (0.4.19), which an image's standard library
        // answers by POSIX's on every system (mcpp#1115 W1).
        expect(os::fs::parent("/a/b") == "/a" && os::fs::parent("/a") == "/" && os::fs::parent("a/b") == "a"
               && os::fs::parent("a").empty()) << "a name's parent is the name without its last component";
        if (windows) {
            expect(os::fs::root("C:\\x\\y") == "C:/" && os::fs::root("C:x") == "C:" && os::fs::root("//srv/share/x") == "//srv/share/"
                   && os::fs::root("x/y").empty()) << "a drive and a separator, a drive alone, a share, or nothing is a Windows root";
            expect(os::fs::parent("C:/x/y") == "C:/x" && os::fs::parent("C:/x") == "C:/" && os::fs::parent("C:/") == "C:/"
                   && os::fs::parent("//srv/share/x") == "//srv/share/") << "and the parents of a Windows name end at its root";
        } else {
            expect(os::fs::root("/a/b") == "/" && os::fs::root("a/b").empty()) << "a leading separator, or nothing, is a POSIX root";
            expect(os::fs::parent("/") == "/") << "and the root is its own parent";
        }
        const char sep = os::conventions().path_list_separator;
        const std::string list = std::string("/x") + sep + sep + " /y " + sep + (windows ? "\"C:/with space\"" : "/z");
        const auto parts = os::env::split_list(list);
        expect(parts.size() == 3 && parts[0] == "/x" && parts[1] == "/y") << "a list splits at the host's separator and skips empty entries";
        if (windows) expect(parts.size() == 3 && parts[2] == "C:/with space") << "and an entry quoted whole is unquoted";
        const std::vector<std::filesystem::path> dirs{ "/p", "/q" };
        expect(os::env::split_list(os::env::join_list(dirs)).size() == 2) << "and joining is its inverse";
    }

    {
        // Names the Windows code page cannot spell, both ways through the
        // system: UTF-8 in and out on every host, never the ANSI code page.
        const std::string name = "\xE4\xB8\xAD\xE6\x96\x87 \xE3\x81\xAB\xE3\x81\xBB\xE3\x82\x93 \xD0\xBA\xD0\xB8\xD1\x80 \xE0\xA4\x95";
        expect(os::fs::utf8(os::fs::from_utf8(name)) == name) << "a UTF-8 name survives the trip through a path";
        const auto sub = dir / os::fs::from_utf8(name);
        stdfs::create_directories(sub);
        const auto f = sub / os::fs::from_utf8(name + ".txt");
        expect(os::fs::write(f, "\xE4\xBD\xA0\xE5\xA5\xBD").has_value()) << "a file whose name is not ASCII is written";
        expect(os::fs::read(f).value_or("") == "\xE4\xBD\xA0\xE5\xA5\xBD") << "and read back";
        expect(stdfs::exists(f)) << "and the system sees it under that name";
        expect(os::fs::write_atomic(f, "again").has_value() && os::fs::read(f).value_or("") == "again") << "replaced all at once";
        const auto moved = sub / os::fs::from_utf8("\xE6\x96\xB0 " + name);
        expect(os::fs::rename(f, moved, caps && !caps->rename_no_replace).has_value() && stdfs::exists(moved)) << "and renamed";
        const auto missing = os::fs::read(sub / os::fs::from_utf8("\xE6\xB2\xA1\xE6\x9C\x89"));
        expect(!missing && missing.error().message().contains("\xE6\xB2\xA1\xE6\x9C\x89")) << "an error names the file in UTF-8";
        expect(os::fs::generic_utf8(os::fs::absolute(sub)).ends_with(name)) << "absolute keeps the name";
    }

    if (caps && caps->remove_open) {
        std::error_code ec;
        stdfs::remove_all(dir, ec);
        expect(!ec && !stdfs::exists(dir)) << "a directory holding a file held open is removed";
    } else {
        if (again) again->release();
        stdfs::remove_all(dir);
    }
        {
        // 0.2.0: appending, durability, measured volumes, placing, exchanging.
        const auto dir = std::filesystem::temp_directory_path()
            / std::format("mcpplibs-os-fs2-{}", run_tag());
        std::filesystem::create_directories(dir);
        expect(os::fs::append(dir / "log", "a").has_value() && os::fs::append(dir / "log", "b").has_value()
                  && os::fs::read(dir / "log").value_or("") == "ab") << "appends land whole at the end, the file created by the first";
        expect(os::fs::sync(dir / "log").has_value() && os::fs::sync(dir).has_value()) << "a file and a directory are made durable";
        expect(std::ranges::distance(stdfs::directory_iterator{dir}) == 1) << "and nothing of it is left there";
        expect(!os::fs::sync(dir / "never").has_value()) << "what is not there is not made durable";
        const auto b = os::fs::measure(dir);
        expect(b.measured) << "a writable directory's volume is measured";
        // The kind of a volume is the system's to name; an image is not told it.
        if constexpr (!os::is_openkal)
            expect(!b.type.empty() && b.type != "0x0") << "and its kind is named by the system";
        (void)os::fs::write(dir / "x", "x");
        expect(os::fs::place(dir / "x", dir / "y").has_value() && os::fs::read(dir / "y").value_or("") == "x"
                  && !std::filesystem::exists(dir / "x")) << "an entry is placed under a free name";
        (void)os::fs::write(dir / "z", "z");
        const auto refused = os::fs::place(dir / "z", dir / "y");
        expect(!refused && os::fs::read(dir / "y").value_or("") == "x") << "and never over one that is there";
        (void)os::fs::write(dir / "p", "p");
        (void)os::fs::write(dir / "q", "q");
        expect(os::fs::exchange(dir / "p", dir / "q").has_value()
                  && os::fs::read(dir / "p").value_or("") == "q" && os::fs::read(dir / "q").value_or("") == "p") << "two entries trade places";
        // In an image too (0.4.16): the system's program answers what openkal does not define.
        expect(os::fs::owner_of(dir) == os::fs::owner::this_user) << "a directory this program made is its user's";
        expect(os::fs::writable(dir)) << "and this user may write it";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
    expect(os::fs::windows_extended("C:/a/./b/../c") == "\\\\?\\C:\\a\\c") << "a drive name in the long spelling, resolved";
    expect(os::fs::windows_extended("//server/share/x") == "\\\\?\\UNC\\server\\share\\x") << "a share in the long spelling";
    expect(os::fs::windows_extended("C:/..") == "\\\\?\\C:\\") << "and `..' never climbs above the drive";
    expect(os::fs::windows_extended("rel/x") == "rel/x") << "a relative name is not this rule's";
    if (os::host() != os::platform::windows) expect(os::fs::extended("/a/b") == "/a/b") << "elsewhere the name is itself";

    // THE LONG SPELLING NAMES THE SAME FILE (0.3.1). Every operation that
    // locates a name accepts the name `extended' produces.
    if (os::host() == os::platform::windows) {
        const auto base = stdfs::temp_directory_path() / std::format("mcpplibs-os-long-{}", run_tag());
        std::error_code ec;
        stdfs::create_directories(base, ec);
        const auto plain = base / "a.txt";
        const auto longer = os::fs::extended(plain);
        expect(longer != plain) << "the long spelling is produced";
        const auto at = os::fs::locate(longer);
        expect(at && at->relative.find(':') == std::string::npos) << "it is located beneath a drive, not beneath the shares";
        expect(os::fs::write(longer, "one").has_value()) << "a file is written through it";
        expect(os::fs::read(longer).value_or("") == "one" && os::fs::read(plain).value_or("") == "one") << "and read through either spelling";
        expect(os::fs::stamp_of(longer).has_value() && os::fs::identity_of(longer).has_value()) << "its stamp and identity are read";
        const auto moved = os::fs::extended(base / "b.txt");
        expect(os::fs::rename(longer, moved, true).has_value() && stdfs::exists(base / "b.txt")) << "and it is renamed";
        stdfs::remove_all(base, ec);
    }
}};

// A COPY KEEPS WHETHER THE FILE MAY BE STARTED (0.4.19). The standard library's
// copy carries a POSIX mode, which an ok image does not keep: its copy was not
// executable there, and it failed over an existing file (mcpp#1113).
UTest fs_copy_tests{"fs copies", [] {
    const auto dir = stdfs::temp_directory_path() / std::format("mcpplibs-os-copy-{}", run_tag());
    std::error_code ec;
    stdfs::remove_all(dir, ec);
    stdfs::create_directories(dir / "src" / "sub", ec);
    const auto caps = os::fs::caps(dir);
    const bool records = caps && caps->executable;
    // Linux's and macOS's volumes record it, natively and in an image; so the
    // assertions below are reached there.
    if (!os::is_emscripten && os::host() != os::platform::windows)
        expect(records) << "a POSIX volume records whether a node may be started";
    auto starts = [](const stdfs::path& p) {
        std::error_code e;
        return (stdfs::status(p, e).permissions() & stdfs::perms::owner_exec) != stdfs::perms::none;
    };

    const auto program = dir / "src" / "program";
    expect(os::fs::write(program, "#!/bin/sh\nexit 0\n").has_value()) << "a program is written";
    if (records) expect(os::fs::set_executable(program, true).has_value() && starts(program)) << "and may be started";
    const auto copy = dir / "copy";
    expect(os::fs::copy_file(program, copy).has_value()) << "a file is copied";
    expect(os::fs::read(copy).value_or("") == "#!/bin/sh\nexit 0\n") << "with its bytes";
    if (records) expect(starts(copy)) << "and the copy of a program may be started";

    expect(os::fs::write(dir / "src" / "other", "other").has_value()) << "another file is written";
    expect(os::fs::copy_file(dir / "src" / "other", copy).has_value()) << "a copy over an existing file succeeds";
    expect(os::fs::read(copy).value_or("") == "other") << "and replaces it";
    if (records) expect(!starts(copy)) << "and the copy of a file that may not be started may not be";
    {
        const auto kept = os::fs::copy_file(program, copy, false);
        expect(!kept && kept.error().code == os::errc::exists) << "without replacing, an existing file is refused";
        expect(os::fs::read(copy).value_or("") == "other") << "and left as it was";
        expect(os::fs::copy_file(program, dir / "fresh", false).has_value()) << "and a name that is not there is copied to";
        if (records) expect(starts(dir / "fresh")) << "keeping whether it may be started";
    }
    {
        // The name is replaced, not the file: a file's other name keeps its content.
        if (os::fs::measure(dir).hard_links) {
            expect(os::fs::write(dir / "shared", "shared").has_value()) << "a file with two names is written";
            stdfs::create_hard_link(dir / "shared", dir / "shared-too", ec);
            expect(!ec) << "and linked";
            expect(os::fs::copy_file(program, dir / "shared").has_value()) << "a copy over one of its names succeeds";
            expect(os::fs::read(dir / "shared-too").value_or("") == "shared") << "and its other name keeps the content";
        }
        // A link at the destination is replaced, not the node it reaches.
        if (caps && caps->make_links && os::fs::write(dir / "reached", "reached").has_value()
            && os::fs::create_link("reached", dir / "link", false).has_value()) {
            expect(os::fs::copy_file(dir / "src" / "other", dir / "link").has_value()) << "a copy over a link succeeds";
            expect(!stdfs::is_symlink(dir / "link", ec) && os::fs::read(dir / "link").value_or("") == "other")
                << "and the link is replaced by the copy";
            expect(os::fs::read(dir / "reached").value_or("") == "reached") << "and the node it reached is left as it was";
        }
        // A scratch name a program ended mid-copy left is taken by no later copy.
        const auto left = dir / "later.tmp-0123456789abcdef";
        expect(os::fs::write(left, "left").has_value()) << "a scratch name is left beside a destination";
        expect(os::fs::copy_file(program, dir / "later").has_value()) << "a copy to that destination succeeds";
        expect(os::fs::read(left).value_or("") == "left") << "and the scratch name left is not taken";
    }
    {
        // The modification time is the copy's, as the standard library's: no
        // caller asked for the source's.
        const auto before = os::fs::stamp_of(program);
        expect(os::fs::copy_file(program, dir / "timed").has_value()) << "a copy is made";
        const auto after = os::fs::stamp_of(dir / "timed");
        if (!os::is_emscripten && before && after)
            expect(after->modified_ns >= before->modified_ns) << "with the time of the copy";
    }
    {
        const auto missing = os::fs::copy_file(dir / "absent", dir / "x");
        expect(!missing && missing.error().code == os::errc::not_found) << "a missing source is reported";
        const auto folder = os::fs::copy_file(dir / "src", dir / "y");
        expect(!folder && folder.error().code == os::errc::is_directory) << "and a directory is not a file to copy";
    }

    expect(os::fs::write(dir / "src" / "sub" / "deep", "deep").has_value()) << "a nested file is written";
    if (caps && caps->make_links) {
        (void)os::fs::create_link("program", dir / "src" / "alias", false);
        (void)os::fs::create_link("nowhere", dir / "src" / "reaches-nothing", false);
    }
    expect(os::fs::copy_tree(dir / "src", dir / "tree").has_value()) << "a tree is copied";
    expect(os::fs::read(dir / "tree" / "sub" / "deep").value_or("") == "deep") << "with its nested files";
    if (records) expect(starts(dir / "tree" / "program")) << "and its programs may be started";
    if (stdfs::is_symlink(dir / "src" / "alias", ec))
        expect(stdfs::is_symlink(dir / "tree" / "alias", ec) && os::fs::read_link(dir / "tree" / "alias").value_or("") == "program")
            << "and its links are made again";
    if (stdfs::is_symlink(dir / "src" / "reaches-nothing", ec))
        expect(os::fs::read_link(dir / "tree" / "reaches-nothing").value_or("") == "nowhere")
            << "one that reaches nothing among them";
    expect(os::fs::copy_tree(dir / "src", dir / "tree").has_value()) << "a tree is copied again over its copy";
    {
        const auto kept = os::fs::copy_tree(dir / "src", dir / "tree", { .replace = false });
        expect(!kept && kept.error().code == os::errc::exists) << "and, without replacing, refused over it";
    }
    // A NODE OF ANY KIND: an entry a caller walks to is copied without asking
    // its kind first, as the standard library's `copy' copies it.
    expect(os::fs::copy_tree(dir / "src" / "sub" / "deep", dir / "single").has_value()) << "a file is copied as a node";
    expect(os::fs::read(dir / "single").value_or("") == "deep") << "with its bytes";
    if (stdfs::is_symlink(dir / "src" / "alias", ec)) {
        expect(os::fs::copy_tree(dir / "src" / "alias", dir / "alias-copy").has_value()) << "a link is copied as a node";
        expect(stdfs::is_symlink(dir / "alias-copy", ec)) << "and made again as a link";
        expect(os::fs::copy_tree(dir / "src" / "alias", dir / "alias-followed", { .follow_links = true }).has_value())
            << "or followed";
        expect(!stdfs::is_symlink(dir / "alias-followed", ec) && starts(dir / "src" / "program") == starts(dir / "alias-followed"))
            << "to a copy of the file it reaches";
    }
    {
        const auto missing = os::fs::copy_tree(dir / "absent", dir / "z");
        expect(!missing && missing.error().code == os::errc::not_found) << "and a missing node is reported";
    }

    // A BOUNDED COST OVER THE STANDARD LIBRARY'S: a scratch name and a rename for
    // each file, two operations on the directory where the standard library
    // makes one (ext4: 96 ms against 26 ms for 2000 files of 1 KiB), and no
    // write to the disk's storage awaited, which cost 22 times. A native build
    // only: an image's standard library copies without the mode.
    if constexpr (!os::is_openkal && !os::is_emscripten) {
        const auto many = dir / "many";
        stdfs::create_directories(many / "in", ec);
        const std::string bytes(1024, 'x');
        for (int i = 0; i < 2000; ++i) (void)os::fs::write(many / "in" / std::format("f{:04}", i), bytes);
        using clock = std::chrono::steady_clock;
        const auto t0 = clock::now();
        stdfs::copy(many / "in", many / "std", stdfs::copy_options::recursive, ec);
        const auto t1 = clock::now();
        const bool copied = os::fs::copy_tree(many / "in", many / "os").has_value();
        const auto t2 = clock::now();
        const auto ms = [](auto d) { return std::chrono::duration_cast<std::chrono::milliseconds>(d).count(); };
        std::printf("  note  2000 files: the standard library %lld ms, copy_tree %lld ms\n",
                    static_cast<long long>(ms(t1 - t0)), static_cast<long long>(ms(t2 - t1)));
        expect(copied && !ec) << "2000 small files are copied both ways";
        expect(t2 - t1 <= 5 * (t1 - t0) + std::chrono::milliseconds(100))
            << "and copy_tree takes at most five times the standard library's time";
    }
    stdfs::remove_all(dir, ec);
}};

// A TREE WITH READ-ONLY NODES IS REMOVED (0.4.19), natively and as an image on
// every host: a file the system marks read-only (a git pack file on Windows),
// and on POSIX a directory without its owner's write, each made so by the
// system's own program, since openkal has no setter for writability. Whether
// the standard library's removal alone removes it is noted, not asserted: on
// POSIX it does not, in either form.
UTest fs_read_only_tests{"fs removes read-only trees", [] {
    if constexpr (!os::is_emscripten) {   // Emscripten starts no program
        const auto dir = stdfs::temp_directory_path() / std::format("mcpplibs-os-ro-{}", run_tag());
        std::error_code ec;
        stdfs::remove_all(dir, ec);
        const bool windows = os::host() == os::platform::windows;
        const auto make = [&](const stdfs::path& tree) {
            stdfs::create_directories(tree / "locked", ec);
            expect(os::fs::write(tree / "pack", "pack").has_value()) << "a file is written";
            expect(os::fs::write(tree / "locked" / "inner", "inner").has_value()) << "and one in a directory";
            os::process::spawn_options mark;
            if (windows) {
                const auto root = os::env::get("SystemRoot").value_or("C:\\Windows");
                mark.program = os::fs::from_utf8(root + "\\System32\\attrib.exe");
                mark.args = { "+R", os::fs::utf8(tree / "pack") };
            } else {
                mark.program = "/bin/chmod";
                mark.args = { "a-w", os::fs::utf8(tree / "pack"), os::fs::utf8(tree / "locked") };
            }
            const auto marked = os::process::run(mark);
            expect(marked && marked->status.success()) << "the system's program makes them read-only";
        };
        make(dir / "by-std");
        stdfs::remove_all(dir / "by-std", ec);
        std::printf("  note  the standard library's removal of a read-only tree: %s\n", ec ? ec.message().c_str() : "removed");
        make(dir / "by-os");
        const auto removed = os::fs::remove_tree(dir / "by-os");
        expect(removed.has_value() && !stdfs::exists(dir / "by-os", ec))
            << "remove_tree removes it: " << (removed ? std::string("removed") : removed.error().message());
        expect(os::fs::remove_tree(dir / "absent").has_value()) << "and a tree that is not there is removed";
        expect(os::fs::remove_tree(dir).has_value() && !stdfs::exists(dir, ec)) << "as is what the standard library left";
    }
}};