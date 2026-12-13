// mcpplibs.os.file's mapping on Emscripten: openkal-emscripten provides no openkal.map, so a
// mapping answers not_supported.
module mcpplibs.os.file;

import std;

namespace mcpplibs::os::file_detail {

int map(std::uintptr_t, std::size_t, bool, void**) { return 7; }   // kal_err_not_supported
void unmap(void*, std::size_t) noexcept {}

}  // namespace mcpplibs::os::file_detail
