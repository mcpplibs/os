// mcpplibs.os.file's mapping on a system: openkal.map of the implementation the program links,
// each name a reference the link must answer, as the channel's are (src/kal/channel.cpp).
module mcpplibs.os.file;

import std;
import openkal.types;
import openkal.fs;
import openkal.map;

namespace mcpplibs::os::file_detail {

int map(std::uintptr_t file, std::size_t size, bool writable, void** out) {
    const auto how = writable ? (kal::map::shared | kal::map::write) : kal::map::shared;
    const auto r = kal::map::file(kal_file{ static_cast<kal_uintptr>(file) }, 0, size, how);
    if (r.e == kal_ok) *out = r.region;
    return r.e;
}

void unmap(void* region, std::size_t size) noexcept { kal::map::release(region, size); }

}  // namespace mcpplibs::os::file_detail
