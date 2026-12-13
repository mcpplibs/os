// mcpplibs.os.file's mapping in an ok image: openkal.map imported WEAKLY (openkal SPEC 12.2), as
// the channel's openkal.conn is (src/openkal/channel.cpp): the image runs on a loader whose
// implementation binds none, and there a mapping answers not_supported. The names are declared
// here rather than imported, so that importing them is weak; the declarations are openkal.map's.
module;

extern "C" {
struct okos_file { __UINTPTR_TYPE__ h; };
int  kal_map_file(okos_file f, unsigned long long offset, __UINTPTR_TYPE__ length, __UINTPTR_TYPE__ flags,
                  void** out) __attribute__((weak));
void kal_map_release(void* region, __UINTPTR_TYPE__ length) __attribute__((weak));
}

module mcpplibs.os.file;

import std;

namespace mcpplibs::os::file_detail {

namespace {
constexpr int kNotSupported = 7;                       // kal_err_not_supported
constexpr __UINTPTR_TYPE__ kWrite = 1u, kShared = 2u;  // KAL_MAP_WRITE, KAL_MAP_SHARED
}  // namespace

int map(std::uintptr_t file, std::size_t size, bool writable, void** out) {
    if (kal_map_file == nullptr || kal_map_release == nullptr) return kNotSupported;
    return kal_map_file(okos_file{ file }, 0, size, writable ? (kShared | kWrite) : kShared, out);
}

void unmap(void* region, std::size_t size) noexcept {
    if (kal_map_release != nullptr) kal_map_release(region, size);
}

}  // namespace mcpplibs::os::file_detail
