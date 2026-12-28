// The names a directory holds, committed (openkal 0.27.6, SPEC 7.30: `kal_fs_flush_dir'),
// imported WEAKLY as the keyring's openkal.secret is (src/openkal/keyring.cpp): an
// image runs on a loader that is older than the operation, and there it is not_supported.
module;

extern "C" {
struct okos_names { __UINTPTR_TYPE__ h; };
int kal_fs_flush_dir(okos_names) __attribute__((weak));
}

module mcpplibs.os.fs;

namespace mcpplibs::os::fs::sys {

int commit_names(std::uintptr_t directory, int otherwise) {
    return kal_fs_flush_dir ? kal_fs_flush_dir(okos_names{ directory }) : otherwise;
}

}  // namespace mcpplibs::os::fs::sys
