// An image's own of mcpplibs.os.fs: what openkal answers, and what a program of
// the system answers where openkal defines nothing. Durability is the stream's
// flush where the node is a file; nothing is exchanged; the kind of a volume is
// not known to an image.
//
// WHO OWNS A NODE IS ASKED OF THE SYSTEM (0.4.16). openkal defines no owner and
// no permission (its SPEC clause 11 item 6 leaves both to the environment), so
// the image answered "not known" for every node, and a program that decides
// whether to run from a directory by its owner refused every one: mcpp's ok
// image never reused a machine's xlings home ("its owner cannot be read",
// measured with xlings 2026.12.19.1 on Linux and Windows). The answer is the
// system's own program's, at its own path, as mcpplibs.os.posix asks it for the
// effective user and mcpplibs.os.windows for the token: `stat` on Linux and
// macOS, PowerShell's `Get-Acl` and `whoami` on Windows. A program that cannot
// be started, or prints what is not an answer, leaves the owner not known.
module;

module mcpplibs.os.fs;

import std;
import mcpplibs.os.error;
import mcpplibs.os.env;
import mcpplibs.os.platform;
import mcpplibs.os.posix;
import mcpplibs.os.process;

namespace mcpplibs::os::fs::sys {

namespace {

using env_overrides = std::vector<std::pair<std::string, std::optional<std::string>>>;

// The run of a program of the system, when it ran to an end; nothing when it
// is not there or could not be started.
std::optional<process::bounded_output> ran(const std::filesystem::path& program, std::vector<std::string> args,
                                    env_overrides env = {}) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(program, ec)) return std::nullopt;
    process::spawn_options o;
    o.program = program;
    o.args = std::move(args);
    o.env = std::move(env);
    o.in = process::stdio::null;
    o.err = process::stdio::null;
    process::bounds limits;
    limits.hard = std::chrono::seconds{10};
    auto r = process::run(std::move(o), limits);
    if (!r || r->timed_out) return std::nullopt;
    return std::move(*r);
}

// What it printed, when it ended with status 0, without the line's end.
std::optional<std::string> printed(const std::filesystem::path& program, std::vector<std::string> args,
                                   env_overrides env = {}) {
    auto r = ran(program, std::move(args), std::move(env));
    if (!r || !r->status.success()) return std::nullopt;
    std::string out = std::move(r->out);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return out;
}

// The first of the system's spellings of a program that is there.
std::optional<std::filesystem::path> system_program(std::initializer_list<std::string_view> spellings) {
    std::error_code ec;
    for (auto s : spellings)
        if (std::filesystem::is_regular_file(std::filesystem::path(s), ec)) return std::filesystem::path(s);
    return std::nullopt;
}

// `%SystemRoot%\System32\<relative>`, never a name looked for on PATH.
std::optional<std::filesystem::path> system32(std::string_view relative) {
    auto root = env::get("SystemRoot");
    if (!root || root->empty()) return std::nullopt;
    return std::filesystem::path(*root) / "System32" / std::filesystem::path(relative);
}

// `stat -L` (the node a link names, as stat(2)): GNU's and BusyBox's `-c %u`,
// macOS's `-f %u`; the number compared with the effective user's.
owner posix_owner(const std::filesystem::path& node) {
    const auto stat = system_program({ "/usr/bin/stat", "/bin/stat" });
    if (!stat) return owner::unknown;
    const auto out = printed(*stat, { "-L", host() == platform::macos ? "-f" : "-c", "%u", node.native() });
    if (!out) return owner::unknown;
    std::uint32_t uid = 0;
    const auto [end, ec] = std::from_chars(out->data(), out->data() + out->size(), uid);
    if (ec != std::errc{} || end != out->data() + out->size()) return owner::unknown;
    const auto me = posix::effective_user();
    if (me == std::numeric_limits<std::uint32_t>::max()) return owner::unknown;
    if (uid == me) return owner::this_user;
    return uid == 0 ? owner::system : owner::another_user;
}

// This user's SID, the last field of `whoami /user /fo csv /nh`.
const std::string& windows_user() {
    static const std::string answer = [] {
        auto tool = system32("whoami.exe");
        auto out = tool ? printed(*tool, { "/user", "/fo", "csv", "/nh" }) : std::nullopt;
        if (!out) return std::string{};
        const auto at = out->rfind("S-1-");
        if (at == std::string::npos) return std::string{};
        return out->substr(at, out->find('"', at) - at);
    }();
    return answer;
}

// The owner's SID, as `Get-Acl` reads it. A SID, not an account's name, so
// the answer does not depend on the system's language. The node is handed
// over in the environment, so no spelling of it is read as PowerShell.
owner windows_owner(const std::filesystem::path& node) {
    const auto shell = system32("WindowsPowerShell/v1.0/powershell.exe");
    if (!shell) return owner::unknown;
    const auto sid = printed(*shell,
        { "-NoProfile", "-NonInteractive", "-Command",
          "(Get-Acl -LiteralPath $env:MCPPLIBS_OS_NODE).GetOwner([System.Security.Principal.SecurityIdentifier]).Value" },
        { { "MCPPLIBS_OS_NODE", node.native() } });
    if (!sid || !sid->starts_with("S-1-")) return owner::unknown;
    // Local System, and the Administrators group, as the native build reads them.
    if (*sid == "S-1-5-18" || *sid == "S-1-5-32-544") return owner::system;
    const auto& me = windows_user();
    if (me.empty()) return owner::unknown;
    return *sid == me ? owner::this_user : owner::another_user;
}

}  // namespace

// openkal flushes a stream, which is a file's, and has nothing that flushes a
// directory: until 0.4.26 this answered success and did nothing, and a name that
// was given by a rename was lost with the power (measured on ext4: the file was
// whole beneath its scratch name, and its own name led to the one before it).
// A directory is made durable by a file that is made in it, flushed and removed:
// a volume with one log for all that changes on it (ext4, XFS, APFS) writes that
// log up to there. One that keeps a log for each file (btrfs) need not, until
// openkal can be asked for the directory itself. Windows flushes nothing of a
// directory, there as natively.
result<void> sync(const std::filesystem::path& node) {
    std::error_code ec;
    if (std::filesystem::is_directory(node, ec)) {
        if (host() == platform::windows) return {};
        const auto mark = node / std::format(".sync-{:016x}", (std::uint64_t{ std::random_device{}() } << 32) | std::random_device{}());
        const auto made = publish(mark, "");
        std::filesystem::remove(mark, ec);
        return made ? result<void>{} : std::unexpected(made.error());
    }
    return flush(node);
}
int exchange(const std::filesystem::path&, const std::filesystem::path&) { return -1; }
bool exchange_unsupported(int c) { return c == -1; }
std::string volume_type(const std::filesystem::path&) { return {}; }

owner owner_of(const std::filesystem::path& node) {
    if (host() == platform::windows) return windows_owner(node);
    if (host() == platform::linux || host() == platform::macos) return posix_owner(node);
    return owner::unknown;
}

// POSIX: `test -w`, access(2) as the native build asks it. Elsewhere, and
// where the program is not there, what the system decides when the write is
// made, so true.
bool writable(const std::filesystem::path& node) {
    if (host() != platform::linux && host() != platform::macos) return true;
    const auto test = system_program({ "/usr/bin/test", "/bin/test" });
    if (!test) return true;
    const auto r = ran(*test, { "-w", node.native() });
    return !r || r->status.success();
}


// openkal has no setter for writability (SPEC clause 11 item 6): the system's
// own program makes the tree removable, `chmod -R u+w' on Linux and macOS and
// `attrib -R /S /D' on Windows, each at its own path.
result<void> make_removable(const std::filesystem::path& tree) {
    const std::string doing = std::format("making {} writable", generic_utf8(tree));
    std::optional<process::bounded_output> r;
    if (host() == platform::windows) {
        const auto attrib = system32("attrib.exe");
        if (!attrib) return std::unexpected(error{ errc::not_supported, doing + ": attrib.exe is not there" });
        (void)ran(*attrib, { "-R", tree.native() });
        r = ran(*attrib, { "-R", (tree / "*").native(), "/S", "/D" });
    } else if (host() == platform::linux || host() == platform::macos) {
        const auto chmod = system_program({ "/bin/chmod", "/usr/bin/chmod" });
        if (!chmod) return std::unexpected(error{ errc::not_supported, doing + ": chmod is not there" });
        r = ran(*chmod, { "-R", "u+w", tree.native() });
    } else {
        return std::unexpected(error{ errc::not_supported, doing });
    }
    if (!r || !r->status.success()) return std::unexpected(error{ errc::io, doing });
    return {};
}
}  // namespace mcpplibs::os::fs::sys
