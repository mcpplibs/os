// What Linux, macOS and Emscripten share of mcpplibs.os.fs's own, from the C
// library: durability, ownership, whether a node may be written.
module;
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "kernel.h"

module mcpplibs.os.fs;

import std;
import mcpplibs.os.error;
import mcpplibs.os.platform;

namespace mcpplibs::os::fs::sys {

result<void> sync(const std::filesystem::path& node) {
    const int fd = ::open(node.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return std::unexpected(error{ errno == ENOENT ? errc::not_found : errc::io,
        std::format("making {} durable: {}", node.generic_string(), std::generic_category().message(errno)), errno });
    // A volume that keeps nothing durable for this node says so; it is not a failure.
    if (::fsync(fd) != 0 && errno != EINVAL && errno != EROFS && errno != ENOTSUP && errno != EOPNOTSUPP) {
        const int e = errno;
        ::close(fd);
        return std::unexpected(error{ errc::io, std::format("making {} durable: {}", node.generic_string(),
                                                            std::generic_category().message(e)), e });
    }
    ::close(fd);
    return {};
}

owner owner_of(const std::filesystem::path& node) {
    struct stat st {};
    if (::stat(node.c_str(), &st) != 0) return owner::unknown;
    if (st.st_uid == ::getuid()) return owner::this_user;
    return st.st_uid == 0 ? owner::system : owner::another_user;
}

bool writable(const std::filesystem::path& node) { return ::access(node.c_str(), W_OK) == 0; }


// Each directory made the owner's to change (0700) by the kernel's own call: a C
// library on openkal changes no mode but "every class may start it" and "none may"
// (0.4.18). A file's mode does not decide its removal on POSIX. Emscripten's file
// system keeps no owner, and its C library is the only one there.
result<void> make_removable(const std::filesystem::path& tree) {
    std::error_code ec;
    auto open_up = [&](const std::filesystem::path& dir) -> long {
        if constexpr (is_emscripten) {
            std::filesystem::permissions(dir, std::filesystem::perms::owner_all, std::filesystem::perm_options::add, ec);
            return ec ? -1 : 0;
        } else {
            return kernel::change_mode(dir.c_str(), 0700);
        }
    };
    if (!std::filesystem::is_directory(tree, ec)) return {};
    long failed = open_up(tree);
    for (std::filesystem::recursive_directory_iterator it(tree, std::filesystem::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec))
        if (!it->is_symlink(ec) && it->is_directory(ec) && failed == 0) failed = open_up(it->path());
    if (failed != 0 || ec)
        return std::unexpected(error{ errc::io, std::format("making {} removable: {}", generic_utf8(tree),
            ec ? ec.message() : std::generic_category().message(static_cast<int>(-failed))) });
    return {};
}

}  // namespace mcpplibs::os::fs::sys
