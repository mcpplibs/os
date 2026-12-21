// A kept directory where the system keeps a directory's files already (every
// system's own volume, an ok image's): no store is needed, and keeping one
// changes nothing (fs.cppm, `keep`).
module mcpplibs.os.fs;

import std;

namespace mcpplibs::os::fs::sys {

std::string keep_store_kind() { return {}; }
int keep_load(std::uint32_t, const std::string&, const std::string&) { return 1; }
void keep_put(std::uint32_t, const std::string&, const std::string&, std::span<const char>) {}
void keep_drop(std::uint32_t, const std::string&, const std::string&) {}
int keep_commit(std::uint32_t, const std::string&, std::uint64_t) { return 1; }
void keep_schedule(std::uint32_t, int) {}

}  // namespace mcpplibs::os::fs::sys
